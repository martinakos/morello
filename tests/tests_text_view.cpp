/*
 * tests_text_view.cpp
 *
 * Copyright 2026
 * martinakos
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 */


#include "ct_buffer_converter.h"
#include "ct_image.h"
#include "ct_object_host.h"
#include "ct_text_iter_util.h"
#include "ct_text_view.h"
#include "tests_common.h"
#include <QElapsedTimer>
#include <QInputMethodEvent>
#include <QMimeData>
#include <QScrollBar>
#include <QTest>

namespace {

class Context : public CtPageContext
{
public:
    using CtPageContext::CtPageContext;
    bool page_is_read_only() const override { return readOnly; }
    int64_t get_node_id_from_name(const CtString& name) const override { return "a page" == name ? 7 : 0; }
    void link_clicked(CtTextView&, const CtString& link, bool) override { clicked = link; }
    void object_clicked(CtAnchoredWidget* pWidget, Qt::MouseButton, bool, const QPoint&) override { pClicked = pWidget; }
    void text_undo_point(CtTextView&) override { ++undoPoints; }
    bool readOnly{false};
    CtString clicked;
    CtAnchoredWidget* pClicked{nullptr};
    int undoPoints{0};
};

class TextViewTest : public ::testing::Test
{
protected:
    TextViewTest() {
        config.rtFont = "DejaVu Sans 12";
        context.apply_fonts();
        view.resize(500, 300);
        view.set_buffer(buffer);
        view.show();
        view.setFocus();
        (void)QTest::qWaitForWindowActive(&view);
    }
    void type(const char* text) { for (const char* p = text; *p; ++p) QTest::keyClick(&view, '\n' == *p ? char{'\r'} : *p); }
    void key(const Qt::Key k, const Qt::KeyboardModifiers m = Qt::NoModifier) { QTest::keyClick(&view, k, m); }
    std::string text() { return buffer->get_slice(buffer->begin(), buffer->end()).raw(); }
    void cursor(const int offset) { buffer->place_cursor(buffer->get_iter_at_offset(offset)); }
    int cursor() { return buffer->property_cursor_position(); }
    std::string tag_names(const int offset) {
        std::string names;
        for (const auto& pTag : buffer->get_iter_at_offset(offset).get_tags()) names += pTag->property_name().raw() + " ";
        return names;
    }
    void add(const std::string& text, const std::map<std::string, std::string>& attributes = {}) { buffer->insert_with_attributes(buffer->end(), text, attributes); }
    CtAnchoredWidget* add_object(const CtWidgetDesc& desc, const int offset = -1) { return dynamic_cast<CtAnchoredWidget*>(insertObject(buffer, buffer->get_iter_at_offset(offset), desc)->pObject.get()); }
    static CtPixbufPtr picture(const int w, const int h) { auto p = CtPixbuf::create(w, h); p->fill(0xff8800ff); return p; }
    void heading(const int level, const std::string& name) {
        add(name, {{"scale", "h" + std::to_string(level)}});
        add_object(CtImageAnchor::make_desc("h" + std::to_string(level) + "-" + std::to_string(++headings)));
        add("\n");
    }
    CtImageAnchor* anchor(const int number) {
        for (CtAnchoredWidget* pWidget : get_anchored_widgets(buffer)) {
            auto pAnchor = dynamic_cast<CtImageAnchor*>(pWidget);
            if (pAnchor and str::endswith(pAnchor->get_anchor_name(), "-" + std::to_string(number))) return pAnchor;
        }
        return nullptr;
    }
    std::string visible_text() {
        std::string ret;
        for (QTextBlock block = buffer->document()->begin(); block.isValid(); block = block.next()) {
            if (block.isVisible()) ret += CtString{block.text().remove(QChar::ObjectReplacementCharacter)}.raw() + "|";
        }
        return ret;
    }
    void expect_in_place() {
        QCoreApplication::processEvents();
        view.get_object_host()->place_widgets();
        for (CtAnchoredWidget* pWidget : get_anchored_widgets(buffer)) {
            const QRect rect = view.get_object_host()->anchor_rect(buffer->get_iter_at_child_anchor(pWidget->getTextChildAnchor()));
            const bool inView = rect.bottom() >= 0 and rect.top() <= view.viewport()->height();
            const QTextBlock block = buffer->document()->findBlock(pWidget->getOffset());
            EXPECT_EQ(inView and block.isVisible(), pWidget->isVisible()) << pWidget->getOffset();
            if (pWidget->isVisible()) {
                EXPECT_EQ(rect, pWidget->geometry());
                EXPECT_EQ(pWidget->get_object_size(), pWidget->size());
            }
        }
    }

    CtConfig config{"/nonexistent/morello_test.cfg"};
    Context context{&config, CtTextTagTable::create(&config)};
    CtTextBufferPtr buffer{context.get_new_text_buffer()};
    CtTextView view{&context};
    int headings{0};
};

} // namespace

TEST_F(TextViewTest, TypingAndDeleting)
{
    type("one two");
    EXPECT_EQ("one two", text());
    key(Qt::Key_Backspace);
    EXPECT_EQ("one tw", text());
    key(Qt::Key_Backspace, Qt::ControlModifier);
    EXPECT_EQ("one ", text());
    key(Qt::Key_Home);
    key(Qt::Key_Delete);
    EXPECT_EQ("ne ", text());
    key(Qt::Key_Delete, Qt::ControlModifier);
    EXPECT_EQ(" ", text());
    type("a\nb");
    EXPECT_EQ("a\nb ", text());
    view.insert_typed_text(CtString{"😀é"});
    EXPECT_EQ("a\nb😀é ", text());
    key(Qt::Key_Left);
    key(Qt::Key_Backspace); // a whole emoji
    EXPECT_EQ("a\nbé ", text());
    buffer->select_range(buffer->begin(), buffer->end());
    type("x");
    EXPECT_EQ("x", text());
    EXPECT_EQ(1, cursor());

    context.readOnly = true;
    type("y\n");
    key(Qt::Key_Backspace);
    EXPECT_EQ("x", text());
}

TEST_F(TextViewTest, CursorIsTheSameInBoth)
{
    add("first line\nsecond line");
    int moves{0};
    buffer->signal_mark_set().connect([&](const CtTextIter&, const CtTextMarkPtr& pMark) { if (pMark == buffer->get_insert()) ++moves; });
    cursor(3);
    EXPECT_EQ(3, view.textCursor().position());
    key(Qt::Key_Right);
    EXPECT_EQ(4, cursor());
    key(Qt::Key_Right, Qt::ShiftModifier);
    CtTextIter start, end;
    ASSERT_TRUE(buffer->get_selection_bounds(start, end));
    EXPECT_EQ(4, start.get_offset());
    EXPECT_EQ(5, end.get_offset());
    EXPECT_EQ(3, moves);
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, view.get_iter_rect(buffer->get_iter_at_offset(13)).topLeft() + QPoint{1, 5});
    EXPECT_EQ(13, cursor());
    // Text that our code inserts before the cursor moves it in both
    buffer->insert(buffer->begin(), "abc");
    EXPECT_EQ(16, cursor());
    EXPECT_EQ(16, view.textCursor().position());
}

// It must be there before anything is typed, in a new page and in a new cell of a table
TEST_F(TextViewTest, CursorIsDrawnInAnEmptyText)
{
    CtTextView cell{&context, nullptr, CtTextView::Kind::TableCell};
    cell.resize(200, 60);
    view.resize(500, 600); // without a scroll bar, which would make Qt lay out the text again
    for (CtTextView* const pView : {&view, &cell}) {
        pView->show();
        pView->activateWindow();
        ASSERT_TRUE(QTest::qWaitForWindowActive(pView));
        pView->set_buffer(context.get_new_text_buffer()); // in a view that is already shown
        QTest::mouseClick(pView->viewport(), Qt::LeftButton, Qt::NoModifier, {100, 40});
        EXPECT_TRUE(pView->hasFocus());
        // it blinks, so it may have to be waited for
        EXPECT_TRUE(QTest::qWaitFor([pView]() {
            const QImage image = pView->viewport()->grab().toImage();
            const QRect line = pView->cursorRect();
            return line.height() > 12 and image.pixelColor(line.left(), line.center().y()).lightness() < 128;
        }, 3000)) << (pView == &cell ? "cell" : "page");
    }
}

TEST_F(TextViewTest, FormatOfTypedText)
{
    add("aa");
    add("BB", {{"weight", "heavy"}});
    add("cc");
    // As in GTK: new text has a format only when the text at both sides has it
    for (const auto& [offset, bold] : std::vector<std::pair<int, bool>>{{2, false}, {4, true}, {6, false}, {0, false}}) {
        cursor(offset);
        type("x");
        EXPECT_EQ(bold, buffer->get_iter_at_offset(offset).has_tag(buffer->get_tag_table()->lookup("weight_heavy"))) << offset;
    }
    EXPECT_EQ("xaaxBxBxcc", text());
}

TEST_F(TextViewTest, InputMethod)
{
    add("ab");
    cursor(1);
    {
        QInputMethodEvent composing{QString::fromUtf8("か"), {}};
        QCoreApplication::sendEvent(&view, &composing);
    }
    EXPECT_EQ("ab", text()); // what is being composed is not in the text
    EXPECT_EQ(QString::fromUtf8("か"), view.textCursor().block().layout()->preeditAreaText());
    {
        QInputMethodEvent commit;
        commit.setCommitString(QString::fromUtf8("漢字"));
        QCoreApplication::sendEvent(&view, &commit);
    }
    EXPECT_EQ("a漢字b", text());
    EXPECT_TRUE(view.textCursor().block().layout()->preeditAreaText().isEmpty());
    EXPECT_EQ(3, cursor());
    {
        QInputMethodEvent replace;
        replace.setCommitString(QString::fromUtf8("é"), -1, 1); // a dead key on some systems
        QCoreApplication::sendEvent(&view, &replace);
    }
    EXPECT_EQ("a漢éb", text());
    // The composed text replaces the selection
    buffer->select_range(buffer->begin(), buffer->get_iter_at_offset(2));
    QInputMethodEvent composing{"x", {}};
    QCoreApplication::sendEvent(&view, &composing);
    EXPECT_EQ("éb", text());
}

TEST_F(TextViewTest, ReplacementsWhileTyping)
{
    for (const auto& [typed, expected] : std::vector<std::pair<const char*, const char*>>{
        {"\"quoted\" ", "“quoted” "}, {"a 'b' ", "a ‘b’ "}, {"* item", "• item"}, {"[] do", "☐ do"}, {":: x", "▪ x"}, {"<> x", "◇ x"},
        {"-> x", "→ x"}, {"=> x", "⇒ x"}, {"a -> b", "a -> b"}, {"a --> b", "a → b"}, {"a <-- b", "a ← b"}, {"a <-> b", "a ↔ b"}, {"a ==> b", "a ⇒ b"},
        {"a <== b", "a ⇐ b"}, {"a <=> b", "a ⇔ b"}, {"(c) (R) (tm) ", "© ® ™ "}, {"x* y", "x* y"}, {"it's", "it's"}})
    {
        buffer->set_text("");
        type(typed);
        EXPECT_EQ(expected, text());
    }
    config.enableSymbolAutoreplace = config.autoSmartQuotes = false;
    buffer->set_text("");
    type("\"a\" --> ");
    EXPECT_EQ("\"a\" --> ", text());
}

TEST_F(TextViewTest, Lists)
{
    type("* one\ntwo\n");
    EXPECT_EQ("• one\n• two\n• ", text());
    key(Qt::Key_Tab);
    type("in\n");
    EXPECT_EQ("• one\n• two\n   ◇ in\n   ◇ ", text());
    key(Qt::Key_Return);
    key(Qt::Key_Return);
    EXPECT_EQ("• one\n• two\n   ◇ in\n", text());
    buffer->set_text("1. one\n2. two");
    cursor(6);
    key(Qt::Key_Return);
    type("new");
    EXPECT_EQ("1. one\n2. new\n3. two", text());
    buffer->set_text("  indented");
    cursor(buffer->get_char_count());
    type("\nx");
    EXPECT_EQ("  indented\n  x", text());
    buffer->set_text("• a");
    cursor(3);
    key(Qt::Key_Return, Qt::ShiftModifier);
    type("b");
    EXPECT_EQ("• a\n   b", text());
    buffer->set_text("text");
    cursor(4);
    key(Qt::Key_Tab);
    EXPECT_EQ("text\t", text());
}

TEST_F(TextViewTest, ToDoBox)
{
    add("☐ task\n☐ other");
    const QPoint box = view.get_iter_rect(buffer->begin()).center();
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, box);
    EXPECT_EQ("☑ task\n☐ other", text());
    QTest::qWait(QApplication::doubleClickInterval() + 50);
    cursor(10);
    key(Qt::Key_Space, Qt::ControlModifier);
    EXPECT_EQ("☑ task\n☑ other", text());
    QTest::mouseMove(view.viewport(), box);
    EXPECT_EQ(Qt::PointingHandCursor, view.viewport()->cursor().shape());
}

TEST_F(TextViewTest, Links)
{
    type("see www.example.com, ");
    EXPECT_EQ("link_webs http://www.example.com ", tag_names(6));
    EXPECT_EQ("", tag_names(19)); // the comma
    EXPECT_EQ(21, cursor());
    type("[[a page]] ");
    EXPECT_EQ("see www.example.com, a page ", text());
    EXPECT_EQ("link_node 7 ", tag_names(22));
    EXPECT_EQ(28, cursor());
    type("(http://a.b/c_(d)) ");
    EXPECT_EQ("link_webs http://a.b/c_(d) ", tag_names(30));

    const QPoint link = view.get_iter_rect(buffer->get_iter_at_offset(6)).center();
    QTest::mouseMove(view.viewport(), link);
    EXPECT_EQ(Qt::PointingHandCursor, view.viewport()->cursor().shape());
    EXPECT_EQ(6, view.get_hovering_link_offset());
    QTest::mouseMove(view.viewport(), view.get_iter_rect(buffer->begin()).center());
    EXPECT_TRUE(QTest::qWaitFor([&]() { return Qt::IBeamCursor == view.viewport()->cursor().shape(); }));
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, link);
    QCoreApplication::processEvents();
    EXPECT_EQ("webs http://www.example.com", context.clicked);
}

TEST_F(TextViewTest, HomeAndEnd)
{
    add("  some text  ");
    cursor(5);
    for (const int expected : {0, 2, 0}) { key(Qt::Key_Home); EXPECT_EQ(expected, cursor()); }
    for (const int expected : {13, 11, 13}) { key(Qt::Key_End); EXPECT_EQ(expected, cursor()); }
}

TEST_F(TextViewTest, TripleClickSelectsTheParagraph)
{
    add("one\n\nfirst line\nsecond line\n\nlast");
    const QPoint pos = view.get_iter_rect(buffer->get_iter_at_offset(18)).center();
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, pos);
    QTest::mouseDClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, pos);
    EXPECT_EQ("second", CtTextIterUtil::get_selected_text(buffer));
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, pos);
    EXPECT_EQ("first line\nsecond line\n", CtTextIterUtil::get_selected_text(buffer));
}

TEST_F(TextViewTest, ObjectsFollowTheText)
{
    add("before ");
    CtAnchoredWidget* pImage = add_object(CtImagePng::make_desc(picture(80, 60)));
    add(" after\n");
    CtAnchoredWidget* pLine = add_object(CtHorizLine::make_desc());
    add("\n");
    CtAnchoredWidget* pFile = add_object(CtImageEmbFile::make_desc("notes.txt", "hello", 0));
    expect_in_place();
    ASSERT_TRUE(pImage and pLine and pFile);
    EXPECT_EQ(QSize(80, 60), pImage->size());
    EXPECT_EQ(view.viewport()->width() - 14, pLine->width());
    const QPoint before = pImage->pos();

    cursor(0);
    type("\n\nmore ");
    expect_in_place();
    EXPECT_GT(pImage->y(), before.y());
    EXPECT_GT(pImage->x(), before.x());

    static_cast<CtImagePng*>(pImage)->set_display_size(120, 200);
    expect_in_place();
    EXPECT_EQ(QSize(120, 200), pImage->size());

    view.verticalScrollBar()->setValue(150);
    expect_in_place();
    EXPECT_LT(pImage->y(), 0);

    view.resize(300, 300);
    expect_in_place();
    EXPECT_EQ(view.viewport()->width() - 14, pLine->width());

    context.zoom_text(true);
    context.zoom_text(true);
    expect_in_place();
    EXPECT_EQ(static_cast<int>(120 * 13.0 / 12.0), pImage->width());

    // Deleting the text deletes the object
    const QPointer<CtAnchoredWidget> guard{pImage};
    const int offset = pImage->getOffset();
    buffer->erase(buffer->get_iter_at_offset(offset), buffer->get_iter_at_offset(offset + 1));
    EXPECT_FALSE(guard and guard->isVisible());
    expect_in_place();
}

TEST_F(TextViewTest, ObjectsKeepTheirData)
{
    CtNodeContent content;
    content.insertText(0, "a", {});
    CtWidgetDesc image = CtImagePng::make_desc(picture(10, 10), "webs http://x.y", "center");
    image.setProperty("ocr_text", "words");
    content.insertWidget(1, image);
    CtWidgetDesc table{CtAnchWidgType::TableRich};
    table.setProperty("justification", "left");
    table.richTableData = {{CtCellContent{}, CtCellContent{}}};
    content.insertWidget(2, table);
    content.insertText(3, "b", {});
    buildBufferFromContent(content, buffer);
    const CtNodeContent read = buildContentFromBuffer(buffer);
    view.set_buffer(nullptr);   // without widgets the data is in the text
    const CtNodeContent readWithout = buildContentFromBuffer(buffer);
    view.set_buffer(buffer);
    for (const CtNodeContent& c : {read, readWithout, buildContentFromBuffer(buffer)}) {
        ASSERT_EQ(4u, c.getElements().size());
        EXPECT_EQ("words", c.getElements()[1].widget.getProperty("ocr_text"));
        EXPECT_EQ("center", c.getElements()[1].widget.getJustification());
        EXPECT_EQ(image.getContent(), c.getElements()[1].widget.getContent());
        EXPECT_EQ(1u, c.getElements()[2].widget.richTableData.size());
    }
}

TEST_F(TextViewTest, ClickOnAnObject)
{
    add("text ");
    CtAnchoredWidget* pImage = add_object(CtImagePng::make_desc(picture(80, 60)));
    add(" text");
    expect_in_place();
    QTest::mouseClick(pImage, Qt::LeftButton);
    EXPECT_EQ(pImage, context.pClicked);
    CtTextIter start, end;
    ASSERT_TRUE(buffer->get_selection_bounds(start, end));
    EXPECT_EQ(5, start.get_offset());
    EXPECT_EQ(6, end.get_offset());
    expect_in_place();
    EXPECT_TRUE(pImage->get_selected());
    // The arrow keys pass over it
    cursor(5);
    key(Qt::Key_Right);
    EXPECT_EQ(6, cursor());
    key(Qt::Key_Backspace);
    EXPECT_EQ("text  text", text());
}

TEST_F(TextViewTest, ManyObjects)
{
    CtNodeContent content;
    const CtWidgetDesc image = CtImagePng::make_desc(picture(200, 100));
    for (int i = 0; i < 500; ++i) {
        content.insertText(static_cast<int>(content.length()), CtString{"A line of text with an image "}, {});
        content.insertWidget(static_cast<int>(content.length()), image);
        content.insertText(static_cast<int>(content.length()), CtString{"\n"}, {});
    }
    view.set_buffer(nullptr);
    buildBufferFromContent(content, buffer);
    QElapsedTimer timer;
    timer.start();
    view.set_buffer(buffer);
    QCoreApplication::processEvents();
    const qint64 opening = timer.restart();
    for (int i = 0; i < 100; ++i) {
        view.verticalScrollBar()->setValue(i * 400);
        QCoreApplication::processEvents();
    }
    const qint64 scrolling = timer.restart();
    cursor(10);
    for (int i = 0; i < 50; ++i) type("x");
    QCoreApplication::processEvents();
    const qint64 typing = timer.elapsed();
    printf("500 objects: opening %lld ms, 100 scrolls %lld ms, 50 keys %lld ms\n", opening, scrolling, typing);
    EXPECT_LT(opening, 3000);
    EXPECT_LT(scrolling / 100, 60);
    EXPECT_LT(typing / 50, 60);
    expect_in_place();
}

TEST_F(TextViewTest, CollapsedHeadings)
{
    add("intro\n");
    heading(1, "A");           // 1
    add("a1\na2\n");
    heading(2, "B");           // 2
    add("b1\n");
    add_object(CtHorizLine::make_desc());
    add("\n");
    heading(2, "C");           // 3
    add("c1\n");
    heading(1, "D");           // 4
    add("d1");
    const std::string all = "intro|A|a1|a2|B|b1||C|c1|D|d1|";
    EXPECT_EQ(all, visible_text());

    anchor(2)->toggle_exp_coll_state();
    EXPECT_EQ("intro|A|a1|a2|B|C|c1|D|d1|", visible_text());
    expect_in_place();
    anchor(1)->toggle_exp_coll_state();
    EXPECT_EQ("intro|A|D|d1|", visible_text());
    expect_in_place();

    // It is saved, and the ones inside others are not lost
    const CtNodeContent content = buildContentFromBuffer(buffer);
    const CtNodeContent again = CtNodeContent::fromXml(content.toXml());
    buildBufferFromContent(again, buffer);
    EXPECT_EQ("intro|A|D|d1|", visible_text());
    anchor(1)->toggle_exp_coll_state();
    EXPECT_EQ("intro|A|a1|a2|B|C|c1|D|d1|", visible_text());
    anchor(2)->toggle_exp_coll_state();
    EXPECT_EQ(all, visible_text());
    expect_in_place();

    // The last one hides until the end
    anchor(4)->toggle_exp_coll_state();
    EXPECT_EQ("intro|A|a1|a2|B|b1||C|c1|D|", visible_text());
    QTest::mouseClick(anchor(4), Qt::LeftButton);
    EXPECT_EQ(all, visible_text());
}

TEST_F(TextViewTest, KeysAroundCollapsedText)
{
    add("intro\n");
    heading(1, "A");
    add("a1\na2\n");
    heading(1, "D");
    add("d1");
    anchor(1)->toggle_exp_coll_state();
    const int endOfA = 6 + 2;                // intro\n A <object>
    const int startOfD = endOfA + 1 + 6;
    auto f_char = [&](const int offset) { return CtString(1u, buffer->get_iter_at_offset(offset).get_char()).raw(); };
    ASSERT_EQ("\n", f_char(endOfA));
    ASSERT_EQ("D", f_char(startOfD));

    cursor(endOfA);
    key(Qt::Key_Right);
    EXPECT_EQ(startOfD, cursor());
    key(Qt::Key_Left);
    EXPECT_EQ(endOfA, cursor());
    cursor(6);
    key(Qt::Key_Down);
    EXPECT_EQ(startOfD, cursor());
    key(Qt::Key_Up);
    EXPECT_EQ(6, cursor());
    key(Qt::Key_Down, Qt::ShiftModifier);
    EXPECT_EQ(startOfD, cursor());
    EXPECT_TRUE(buffer->get_has_selection());
    cursor(0);
    key(Qt::Key_PageDown);
    EXPECT_GE(cursor(), startOfD);
    key(Qt::Key_PageUp);
    EXPECT_LE(cursor(), 6);

    // A key does not delete what cannot be seen
    cursor(startOfD);
    const std::string before = text();
    key(Qt::Key_Backspace);
    EXPECT_EQ(before, text());
    EXPECT_EQ("intro|A|a1|a2|D|d1|", visible_text());
    anchor(1)->toggle_exp_coll_state();
    cursor(endOfA);
    key(Qt::Key_Delete);  // the end of the heading, that can be seen
    EXPECT_NE(before, text());

    // Find opens it
    buffer->set_text("");
    headings = 0;
    heading(1, "A");
    add("hidden words\n");
    anchor(1)->toggle_exp_coll_state();
    view.set_selection_at_offset_n_delta(3, 6);
    EXPECT_EQ("hidden", CtTextIterUtil::get_selected_text(buffer));
    EXPECT_EQ("A|hidden words||", visible_text());

    // Deleting a collapsed heading deletes its text
    anchor(1)->toggle_exp_coll_state();
    add("rest");
    buffer->remove_all_tags(buffer->get_iter_at_offset(16), buffer->end());
    buffer->select_range(buffer->begin(), buffer->get_iter_at_offset(2));
    key(Qt::Key_Delete);
    EXPECT_EQ("rest", text());
}

TEST_F(TextViewTest, LatexHelpers)
{
    EXPECT_TRUE(CtImageLatex::isLatexTextSafe(CtImageLatex::LatexTextDefault));
    EXPECT_FALSE(CtImageLatex::isLatexTextSafe("\\input{/etc/passwd}"));
}

TEST_F(TextViewTest, Picture)
{
    // For looking at it: MORELLO_TEST_PICTURES=folder
    const char* folder = std::getenv("MORELLO_TEST_PICTURES");
    if (not folder) GTEST_SKIP();
    config.rtFont = "Sans 12";
    context.apply_fonts();
    heading(1, "A heading");
    add("Plain ");
    add("bold ", {{"weight", "heavy"}});
    add("italic ", {{"style", "italic"}});
    add("mono ", {{"family", "monospace"}});
    add("red ", {{"foreground", "#ff0000"}});
    add("yellow", {{"background", "#ffff00"}});
    add(" x", {});
    add("2", {{"scale", "sup"}});
    add(" H");
    add("2", {{"scale", "sub"}});
    add("O link ", {});
    add("example", {{"link", "webs http://example.com"}});
    add("\nA picture ");
    add_object(CtImagePng::make_desc(picture(80, 50), "webs http://a.b"));
    add(" a file ");
    add_object(CtImageEmbFile::make_desc("notes.txt", "hello", 0));
    add(" a formula ");
    add_object(CtImageLatex::make_desc(CtImageLatex::LatexTextDefault));
    add("\n");
    add_object(CtHorizLine::make_desc());
    add("\n• a list item that is long enough to go on in the next line, where it starts a bit more to the right\n");
    heading(2, "Collapsed");
    add("hidden");
    anchor(2)->toggle_exp_coll_state();
    view.resize(600, 420);
    buffer->select_range(buffer->get_iter_at_offset(30), buffer->get_iter_at_offset(75));
    QTest::qWait(50);
    view.grab().save(QString::fromUtf8(folder) + "/text_view.png");
}
