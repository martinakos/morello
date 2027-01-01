/*
 * tests_text_view.cpp
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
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
#include "ct_headings.h"
#include "ct_list.h"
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
    void heading(const int level, const std::string& name) { add(name + "\n", {{"scale", "h" + std::to_string(level)}}); }
    void expect_in_place() {
        QCoreApplication::processEvents();
        view.get_object_host()->place_widgets();
        for (CtAnchoredWidget* pWidget : get_anchored_widgets(buffer)) {
            const QRect rect = view.get_object_host()->anchor_rect(buffer->get_iter_at_child_anchor(pWidget->getTextChildAnchor()));
            const bool inView = rect.bottom() >= 0 and rect.top() <= view.viewport()->height();
            EXPECT_EQ(inView, pWidget->isVisible()) << pWidget->getOffset();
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

// Select all, or another selection, while an accent waits for its letter
TEST_F(TextViewTest, SelectionDuringAComposition)
{
    const auto f_compose = [this](const char* composed) {
        QInputMethodEvent event{composed, {}};
        QCoreApplication::sendEvent(&view, &event);
    };
    const auto f_composed = [this]() {
        std::string all;
        for (QTextBlock block = view.document()->begin(); block.isValid(); block = block.next()) all += block.layout()->preeditAreaText().toStdString();
        return all;
    };
    int numErased{0}, numWillChange{0};
    CtConnection connErase = buffer->signal_erase().connect([&](const CtTextIter&, const CtTextIter&) { ++numErased; }, false);
    CtConnection connWill = buffer->signal_will_change().connect([&]() { ++numWillChange; });
    const std::string before = "first line\nsecond line";
    for (const int place : {3, 14}) { // the cursor is in another line after "select all", or in the same one
        for (const bool reverse : {false, true}) {
            SCOPED_TRACE(std::to_string(place) + (reverse ? " reverse" : ""));
            buffer->set_text(before);
            const auto f_select_all = [&]() {
                if (reverse) buffer->select_range(buffer->end(), buffer->begin());
                else key(Qt::Key_A, Qt::ControlModifier);
            };
            // a key that is not a letter ends the accent
            cursor(place);
            f_compose("´");
            EXPECT_EQ("´", f_composed());
            f_select_all();
            f_compose("");
            EXPECT_EQ(before, text());
            EXPECT_EQ("", f_composed());
            EXPECT_EQ(before, CtTextIterUtil::get_selected_text(buffer).raw());
            EXPECT_EQ(before, CtString{view.textCursor().selectedText().replace(QChar::ParagraphSeparator, '\n')}.raw());
            // the letter replaces the selection, and the buffer tells it
            cursor(place);
            f_compose("´");
            f_select_all();
            numErased = numWillChange = 0;
            QInputMethodEvent commit;
            commit.setCommitString(QString::fromUtf8("á"));
            QCoreApplication::sendEvent(&view, &commit);
            EXPECT_EQ("á", text());
            EXPECT_EQ("", f_composed());
            EXPECT_EQ(1, numErased);
            EXPECT_EQ(2, numWillChange);
            // the program ends the composition, for example before a lock
            buffer->set_text(before);
            cursor(place);
            f_compose("´");
            f_select_all();
            view.commit_composition();
            EXPECT_EQ(before.substr(0, static_cast<size_t>(place)) + "´" + before.substr(static_cast<size_t>(place)), text());
            EXPECT_EQ("", f_composed());
        }
    }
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

// Numbers that do not follow each other are no list: dates, years, the numbers of some questions
TEST_F(TextViewTest, NumbersThatAreNoList)
{
    struct Case { const char* before; int cursor; Qt::Key key; Qt::KeyboardModifiers modifiers; const char* after; };
    for (const Case& test : std::vector<Case>{
        {"3. Mai a\n7. Mai b\n12. Mai c", 8, Qt::Key_Return, Qt::NoModifier, "3. Mai a\n4. \n7. Mai b\n12. Mai c"},
        {"1969. a\n1989. b\n2001. c", 7, Qt::Key_Return, Qt::NoModifier, "1969. a\n1970. \n1989. b\n2001. c"},
        {"3. a\n7. b\n12. c", 4, Qt::Key_Tab, Qt::NoModifier, "   1) a\n7. b\n12. c"},
        {"3. a\n4. \n7. b\n12. c", 8, Qt::Key_Return, Qt::NoModifier, "3. a\n\n7. b\n12. c"},
        // the list goes on until a number does not follow
        {"1. a\n2. b\n3. c\n1969. d", 4, Qt::Key_Return, Qt::NoModifier, "1. a\n2. \n3. b\n4. c\n1969. d"},
        {"1. a\n2. b\n   more\n   1) c\n3. d\n1. e", 4, Qt::Key_Return, Qt::NoModifier, "1. a\n2. \n3. b\n   more\n   1) c\n4. d\n1. e"},
        {"1. a\n2. b\n3. c\n4. d", 5, Qt::Key_Tab, Qt::NoModifier, "1. a\n   1) b\n2. c\n3. d"},
        {"1. a\n   1) b\n2. c\n3. d", 9, Qt::Key_Tab, Qt::ShiftModifier, "1. a\n2. b\n3. c\n4. d"},
        {"1. a\n2. b\n   1) c\n   2) d", 5, Qt::Key_Tab, Qt::NoModifier, "1. a\n   1) b\n   2) c\n   3) d"},
        {"1. a\n   1) x\n2. b\n   1) c\n   2) d", 13, Qt::Key_Tab, Qt::NoModifier, "1. a\n   1) x\n   2) b\n   3) c\n   4) d"}})
    {
        SCOPED_TRACE(test.before);
        buffer->set_text(test.before);
        cursor(test.cursor);
        key(test.key, test.modifiers);
        EXPECT_EQ(test.after, text());
    }
}

// The alignment, the indent and the heading of a line are those of its first character
TEST_F(TextViewTest, ListLinesKeepTheirFormat)
{
    const std::map<std::string, std::string> format{{"scale", "h2"}, {"justification", "center"}, {"indent", "2"}};
    const auto f_check = [&](const char* before, const char* after, const std::function<void()>& f_change) {
        SCOPED_TRACE(before);
        buffer->set_text("");
        add(before, format);
        f_change();
        EXPECT_EQ(after, text());
        for (int line = 0; line < 3; ++line) {
            const CtTextIter iter = buffer->get_iter_at_line(line);
            if (iter.get_line() != line or iter.ends_line()) continue;
            EXPECT_EQ(format, iter.get_attributes()) << "line " << line;
            EXPECT_EQ(Qt::AlignHCenter, view.document()->findBlockByNumber(line).blockFormat().alignment()) << "line " << line;
        }
    };
    const auto f_key = [&](const int offset, const Qt::Key k, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        return [=]() { cursor(offset); key(k, modifiers); };
    };
    for (const auto& [before, after] : {std::pair{"☐ a", "☑ a"}, std::pair{"☑ a", "☒ a"}, std::pair{"☒ a", "☐ a"}}) {
        f_check(before, after, f_key(3, Qt::Key_Space, Qt::ControlModifier));
        f_check(before, after, [this]() {
            QTest::qWait(QApplication::doubleClickInterval() + 50);
            QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, view.get_iter_rect(buffer->begin()).center());
        });
    }
    f_check("• a\n   more", "   ◇ a\n      more", f_key(3, Qt::Key_Tab));
    f_check("   ◇ a\n      more", "• a\n   more", f_key(6, Qt::Key_Tab, Qt::ShiftModifier));
    f_check("☐ a", "   ☐ a", f_key(3, Qt::Key_Tab));
    f_check("   ☐ a", "☐ a", f_key(6, Qt::Key_Tab, Qt::ShiftModifier));
    f_check("1. a\n2. b\n3. c", "   1) a\n1. b\n2. c", f_key(4, Qt::Key_Tab));
    f_check("   1) a\n1. b\n2. c", "1. a\n2. b\n3. c", f_key(7, Qt::Key_Tab, Qt::ShiftModifier));
    f_check("\"a", "“a”", [this]() { cursor(2); type("\""); });
    // the numbers below a new item
    buffer->set_text("1. a\n");
    add("2. b", format);
    cursor(4);
    key(Qt::Key_Return);
    EXPECT_EQ("1. a\n2. \n3. b", text());
    EXPECT_EQ(format, buffer->get_iter_at_line(2).get_attributes());
}

// What is put at the start of a line takes its heading, alignment and indentation, which the first character decides
TEST_F(TextViewTest, StartOfALineKeepsItsFormat)
{
    using Attributes = std::map<std::string, std::string>;
    const Attributes format{{"scale", "h2"}, {"justification", "center"}, {"indent", "2"}};
    Attributes bold = format;
    bold["weight"] = "heavy";
    const auto f_alignment = [this](const int line) { return view.document()->findBlockByNumber(line).blockFormat().alignment(); };
    const auto f_commit = [this](const char* text) {
        QInputMethodEvent commit;
        commit.setCommitString(QString::fromUtf8(text));
        QCoreApplication::sendEvent(&view, &commit);
    };
    const std::vector<std::pair<const char*, std::function<void()>>> ways{
        {"letter", [this]() { type("x"); }},
        {"input method", [&]() { f_commit("漢字"); }},
        {"emoji", [this]() { view.insert_typed_text(CtString{"😀"}); }},
    };
    for (const auto& [name, f_way] : ways) {
        for (const std::string before : {"", "a\n", "\n"}) {
            SCOPED_TRACE(std::string{name} + ", after '" + before + "'");
            const int start = static_cast<int>(before.size()), line = before.empty() ? 0 : 1;
            buffer->set_text(before);
            add("Head", bold);
            add("\nbelow");
            cursor(start);
            f_way();
            EXPECT_EQ(format, buffer->get_iter_at_offset(start).get_attributes()) << "the bold is of the letters";
            EXPECT_EQ(Qt::AlignHCenter, f_alignment(line));
            // and the next letter has the format on both sides
            const int next = cursor();
            EXPECT_GT(next, start);
            type("y");
            EXPECT_EQ(format, buffer->get_iter_at_offset(next).get_attributes());
            EXPECT_EQ(bold, buffer->get_iter_at_offset(next + 1).get_attributes());
            // in the middle and at the end of a line it is as before
            cursor(next + 3);
            type("z");
            EXPECT_EQ(bold, buffer->get_iter_at_offset(next + 3).get_attributes());
            cursor(buffer->get_char_count());
            type("z");
            EXPECT_EQ(Attributes{}, buffer->get_iter_at_offset(buffer->get_char_count() - 1).get_attributes());
        }
    }
    // Enter makes an empty line above, and the heading stays
    for (const std::string before : {"", "a\n"}) {
        SCOPED_TRACE(before);
        const int start = static_cast<int>(before.size()), line = before.empty() ? 0 : 1;
        buffer->set_text(before);
        add("Head", format);
        cursor(start);
        key(Qt::Key_Return);
        EXPECT_EQ(before + "\nHead", text());
        EXPECT_EQ(Attributes{}, buffer->get_iter_at_offset(start).get_attributes());
        EXPECT_EQ(format, buffer->get_iter_at_offset(start + 1).get_attributes());
        EXPECT_EQ(Qt::AlignHCenter, f_alignment(line + 1));
        // what is typed in it is normal text, and Backspace takes the line away again
        cursor(start);
        type("x");
        EXPECT_EQ(Attributes{}, buffer->get_iter_at_offset(start).get_attributes());
        key(Qt::Key_Backspace);
        cursor(start + 1);
        key(Qt::Key_Backspace);
        EXPECT_EQ(before + "Head", text());
        EXPECT_EQ(format, buffer->get_iter_at_offset(start).get_attributes());
        EXPECT_EQ(Qt::AlignHCenter, f_alignment(line));
    }
    // A new line of a list, in the middle of a line with a format
    buffer->set_text("");
    add("1. one two", format);
    cursor(6);
    key(Qt::Key_Return);
    EXPECT_EQ("1. one\n2.  two", text());
    EXPECT_EQ(format, buffer->get_iter_at_line(1).get_attributes());
    // Two lines that become one: each part has its own format, and the first one decides
    buffer->set_text("plain\n");
    add("Head", format);
    cursor(6);
    key(Qt::Key_Backspace);
    EXPECT_EQ("plainHead", text());
    EXPECT_EQ(Attributes{}, buffer->begin().get_attributes());
    EXPECT_EQ(format, buffer->get_iter_at_offset(5).get_attributes());
    cursor(5);
    type("x");
    EXPECT_EQ(Attributes{}, buffer->get_iter_at_offset(5).get_attributes());
    // An empty line has a format when its line end has it
    for (const bool has : {false, true}) {
        buffer->set_text("a\n");
        add("\n", has ? format : Attributes{});
        add("b");
        cursor(2);
        type("x");
        EXPECT_EQ("a\nx\nb", text());
        EXPECT_EQ(has ? format : Attributes{}, buffer->get_iter_at_offset(2).get_attributes());
    }
    // The first letters are replaced
    buffer->set_text("a\n");
    add("Head", format);
    buffer->select_range(buffer->get_iter_at_offset(2), buffer->get_iter_at_offset(4));
    type("x");
    EXPECT_EQ("a\nxad", text());
    EXPECT_EQ(format, buffer->get_iter_at_offset(2).get_attributes());
    // Text of several lines: only its last one becomes a part of the line
    buffer->set_text("");
    add("Head", format);
    buffer->insert(buffer->begin(), "one\ntwo ");
    EXPECT_EQ("one\ntwo Head", text());
    EXPECT_EQ(Attributes{}, buffer->begin().get_attributes());
    EXPECT_EQ(Attributes{}, buffer->get_iter_at_offset(3).get_attributes());
    EXPECT_EQ(format, buffer->get_iter_at_offset(4).get_attributes());
    EXPECT_EQ(format, buffer->get_iter_at_offset(7).get_attributes());
    // A line becomes a list, and a symbol is made from what is typed
    for (const char* const after : {"☐ Head", "• Head", "1. Head"}) {
        buffer->set_text("a\n");
        add("Head", format);
        cursor(3);
        CtList{&config, buffer}.list_handler('1' == after[0] ? CtListType::Number : CtString{after}.startsWith(QString::fromUtf8("☐")) ? CtListType::Todo : CtListType::Bullet);
        EXPECT_EQ(std::string{"a\n"} + after, text());
        EXPECT_EQ(format, buffer->get_iter_at_offset(2).get_attributes()) << after;
    }
    buffer->set_text("");
    add("Head", format);
    cursor(0);
    type("* ");
    EXPECT_EQ("• Head", text());
    EXPECT_EQ(format, buffer->begin().get_attributes());
    // Tab over selected lines
    buffer->set_text("");
    add("Head\nmore", format);
    buffer->select_range(buffer->begin(), buffer->end());
    key(Qt::Key_Tab);
    EXPECT_NE("Head\nmore", text());
    for (int line = 0; line < 2; ++line) EXPECT_EQ(format, buffer->get_iter_at_line(line).get_attributes()) << line;
    // before a picture, the alignment of its line
    CtWidgetDesc desc = CtImagePng::make_desc(picture(20, 20));
    for (const char* const alignment : {"center", "left"}) {
        buffer->set_text("");
        desc.setProperty("justification", alignment);
        (void)add_object(desc);
        cursor(0);
        type("x");
        EXPECT_EQ((std::string{"left"} == alignment ? Attributes{} : Attributes{{"justification", alignment}}), buffer->begin().get_attributes());
    }
}

// A page with one format, without tags
TEST_F(TextViewTest, StartOfALineOfPlainText)
{
    buffer->set_text("a\nb");
    cursor(2);
    type("x");
    EXPECT_EQ("a\nxb", text());
    EXPECT_EQ("", tag_names(2));
}

TEST_F(TextViewTest, PasteAtTheStartOfALine)
{
    using Attributes = std::map<std::string, std::string>;
    const Attributes format{{"scale", "h2"}, {"justification", "center"}, {"indent", "2"}};
    const Attributes right{{"justification", "right"}, {"scale", "h1"}, {"weight", "heavy"}};
    struct Case { const char* name; std::vector<std::pair<std::string, Attributes>> pasted; Attributes line; std::vector<Attributes> expected; };
    Attributes rightInLine = format;
    rightInLine["scale"] = "h1";
    rightInLine["weight"] = "heavy";
    for (const Case& test : std::vector<Case>{
            {"plain text", {{"x", {}}}, format, {format}},
            {"its own heading, in the line", {{"x", right}}, format, {rightInLine}},
            {"two formats", {{"x", {}}, {"y", {{"weight", "heavy"}}}}, {{"indent", "1"}}, {{{"indent", "1"}}, {{"indent", "1"}, {"weight", "heavy"}}}},
            {"a line and a part of one", {{"x\ny", {}}}, format, {{}, {}, format}},
            {"a whole line", {{"x\n", right}}, format, {right, right}},
            {"in a plain line", {{"x", right}}, {}, {{{"scale", "h1"}, {"weight", "heavy"}}}}}) {
        SCOPED_TRACE(test.name);
        for (const std::string before : {"", "a\n"}) {
            buffer->set_text(before);
            add("Head", test.line);
            CtNodeContent content;
            for (const auto& [text, attributes] : test.pasted) content.append(CtString{text}, attributes);
            const int start = static_cast<int>(before.size());
            const int end = insertContent(buffer, start, content);
            for (size_t i = 0; i < test.expected.size(); ++i) {
                EXPECT_EQ(test.expected[i], buffer->get_iter_at_offset(start + static_cast<int>(i)).get_attributes()) << i;
            }
            EXPECT_EQ(static_cast<int>(start + test.expected.size()), end);
            EXPECT_EQ(test.line, buffer->get_iter_at_offset(end).get_attributes());
        }
    }
    // An empty line takes the format of what is pasted, and an object the alignment of its line
    buffer->set_text("a\n\nb");
    CtNodeContent content;
    content.append(CtString{"x"}, right);
    (void)insertContent(buffer, 2, content);
    EXPECT_EQ(right, buffer->get_iter_at_offset(2).get_attributes());
    buffer->set_text("");
    add("Head", format);
    CtWidgetDesc desc = CtImagePng::make_desc(picture(20, 20));
    desc.setProperty("justification", "left");
    CtNodeContent object;
    object.append(desc);
    (void)insertContent(buffer, 0, object);
    EXPECT_EQ("center", buildContentFromBuffer(buffer).getElements().at(0).widget.getProperty("justification"));
    EXPECT_EQ(Qt::AlignHCenter, view.document()->firstBlock().blockFormat().alignment());
}

TEST_F(TextViewTest, LongNumbersAreNoList)
{
    for (const std::string number : {"2147483647", "2147483648", "9781234567897", "99999999999999999999999"}) {
        for (const std::string sign : {". ", ") ", "- ", "> "}) {
            const std::string line = number + sign + "Title";
            SCOPED_TRACE(line);
            buffer->set_text(line + "\nend");
            CtList list{&config, buffer};
            EXPECT_FALSE(list.get_paragraph_list_info(buffer->begin()));
            cursor(static_cast<int>(line.size()));
            key(Qt::Key_Return);
            EXPECT_EQ(line + "\n\nend", text());
            cursor(2);
            key(Qt::Key_Space, Qt::ControlModifier);
        }
    }
    buffer->set_text("999999999. a\n1000000000. b");
    cursor(12);
    key(Qt::Key_Return);
    EXPECT_EQ("999999999. a\n1000000000. \n1000000000. b", text());
}

TEST_F(TextViewTest, TabOnLinesThatEndAtTheStartOfTheNextOne)
{
    for (const auto& [start, end, after] : std::vector<std::tuple<int, int, const char*>>{
        {0, 4, "\ta b\nc d\n• e\n• f"}, {0, 8, "\ta b\n\tc d\n• e\n• f"}, {4, 12, "a b\n\tc d\n   ◇ e\n• f"}, {0, 5, "\ta b\n\tc d\n• e\n• f"}})
    {
        buffer->set_text("a b\nc d\n• e\n• f");
        buffer->select_range(buffer->get_iter_at_offset(start), buffer->get_iter_at_offset(end));
        key(Qt::Key_Tab);
        EXPECT_EQ(after, text()) << start << " " << end;
    }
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

// The text looks like an address, and the link goes to another one
TEST_F(TextViewTest, LinksKeepTheirAddress)
{
    const auto f_links = [this]() {
        std::string all;
        for (int offset = 0; offset < buffer->get_char_count(); ++offset) {
            const std::string names = tag_names(offset);
            all += names.empty() ? "-" : names + "|";
        }
        return all;
    };
    for (const char* link : {"webs https://www.example.com/en/page?id=7", "file L3RtcC9h", "fold L3RtcA==", "node 7", "node 7 anchor"}) {
        for (const char* shown : {"https://example.com/very/lo…", "www.example.com"}) {
            for (const char* typed : {" ", "\n", ", ", ") "}) {
                SCOPED_TRACE(std::string{link} + " " + shown + typed);
                buffer->set_text("see ");
                add(shown, {{"link", link}});
                const std::string before = f_links();
                cursor(buffer->get_char_count());
                type(typed);
                EXPECT_EQ(before, f_links().substr(0, before.size()));
            }
        }
    }
    // a part of the word has the link
    buffer->set_text("");
    add("www.");
    add("example", {{"link", "node 7"}});
    cursor(buffer->get_char_count());
    type(".com ");
    EXPECT_EQ("", tag_names(1));
    EXPECT_EQ("link_node 7 ", tag_names(6));
    // the name of a page that has a link already
    buffer->set_text("");
    add("[[a page]]", {{"link", "webs https://a.com"}});
    cursor(buffer->get_char_count());
    type(" ");
    EXPECT_EQ("[[a page]] ", text());
    EXPECT_EQ("link_webs https://a.com ", tag_names(3));
    // a link that is its own text grows with it
    buffer->set_text("");
    type("www.example.com ");
    key(Qt::Key_Backspace);
    type("/page ");
    EXPECT_EQ("link_webs http://www.example.com/page ", tag_names(3));
    EXPECT_EQ("link_webs http://www.example.com/page ", tag_names(18));
}

TEST_F(TextViewTest, HomeAndEnd)
{
    add("  some text  ");
    cursor(5);
    for (const int expected : {0, 2, 0}) { key(Qt::Key_Home); EXPECT_EQ(expected, cursor()); }
    for (const int expected : {13, 11, 13}) { key(Qt::Key_End); EXPECT_EQ(expected, cursor()); }
}

TEST_F(TextViewTest, TripleClickSelectsTheLineOrTheParagraph)
{
    const auto f_triple_click = [this](const QPoint& pos) {
        buffer->place_cursor(buffer->begin());
        QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        QTest::mouseDClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        const CtString word = CtTextIterUtil::get_selected_text(buffer);
        QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        return std::pair<CtString, CtString>{word, CtTextIterUtil::get_selected_text(buffer)};
    };
    add("one\n\nfirst line\nsecond line\n\nlast");
    const QPoint pos = view.get_iter_rect(buffer->get_iter_at_offset(18)).center();
    EXPECT_FALSE(config.tripleClickParagraph);
    EXPECT_EQ("second", f_triple_click(pos).first);
    EXPECT_EQ("second line", f_triple_click(pos).second);
    config.tripleClickParagraph = true;
    EXPECT_EQ("second", f_triple_click(pos).first);
    EXPECT_EQ("first line\nsecond line\n", f_triple_click(pos).second);

    // A long line has many on the screen, and only one is selected, also with a click after its end
    config.tripleClickParagraph = false;
    std::string text;
    for (int i = 0; i < 80; ++i) text += "word" + std::to_string(i) + " ";
    buffer->set_text(text);
    view.setLineWrapMode(QTextEdit::WidgetWidth);
    QApplication::processEvents();
    const int height = view.get_iter_rect(buffer->begin()).height();
    const int top = view.get_iter_rect(buffer->begin()).center().y();
    std::string all;
    for (const int x : {40, view.viewport()->width() - 3}) {
        std::string lines;
        for (int line = 0; line < 3; ++line) lines += f_triple_click({x, top + line * height}).second.raw() + " ";
        EXPECT_EQ(0u, text.find(lines)) << lines;
        EXPECT_LT(lines.size(), text.size());
        if (all.empty()) all = lines;
        EXPECT_EQ(all, lines);
    }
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

TEST_F(TextViewTest, HeadingsOfAPage)
{
    add("intro\n");
    heading(1, "Fruit");
    heading(2, "Apples");
    add("text\n");
    heading(2, "Pears");
    heading(2, " ");
    heading(1, "Fruit");
    add("not a heading\n", {{"scale", "small"}});
    add("Contents\n", {{"scale", "h2"}, {"underline", "none"}});
    heading(2, "Last");
    std::string all;
    for (const CtHeading& h : CtHeadings::of_page(buffer)) all += std::to_string(h.offset) + ":" + h.anchor_name() + "|";
    EXPECT_EQ("6:h1-1 Fruit|12:h2-1 Apples|24:h2-2 Pears|32:h1-2 Fruit|61:h2-4 Last|", all);

    const auto f_find = [&](const std::string& name) {
        const auto found = CtHeadings::find(buffer, name);
        return found ? found->offset : -1;
    };
    EXPECT_EQ(24, f_find("h2-2 Pears"));
    EXPECT_EQ(24, f_find("h2-1 Pears"));      // another one was before it
    EXPECT_EQ(24, f_find("h3-1 Pears"));      // it had another level
    EXPECT_EQ(12, f_find("h2-1 Green apples")); // it had another text
    EXPECT_EQ(6, f_find("h1-1 Fruit"));
    EXPECT_EQ(32, f_find("h1-2 Fruit"));
    EXPECT_EQ(32, f_find("h1-3 Fruit"));      // the closest one
    EXPECT_EQ(24, f_find("h2-2"));            // of a CherryTree table of contents
    for (const char* name : {"h2-9 Plums", "h2-9", "h7-1", "Pears", "", "h0-1 Fruit"}) EXPECT_EQ(-1, f_find(name)) << name;
    // An anchor with that name goes first
    add_object(CtImageAnchor::make_desc("h2-2"));
    EXPECT_EQ(-1, f_find("h2-2"));
    EXPECT_EQ(24, f_find("h2-2 Pears"));
}

TEST_F(TextViewTest, ArrowsOfCherryTreeAreNotDrawn)
{
    view.resize(400, 200);
    add_object(CtImageAnchor::make_desc("h1-1"));
    auto pArrow = dynamic_cast<CtImageAnchor*>(get_anchored_widgets(buffer).front());
    ASSERT_TRUE(pArrow);
    EXPECT_LE(pArrow->get_object_size().width(), 1);
    EXPECT_LE(pArrow->get_object_size().height(), 1);
    add_object(CtImageAnchor::make_desc("mine"));
    auto pAnchor = dynamic_cast<CtImageAnchor*>(get_anchored_widgets(buffer).back());
    ASSERT_TRUE(pAnchor);
    EXPECT_GE(pAnchor->get_object_size().width(), 20);
}

TEST_F(TextViewTest, LatexHelpers)
{
    EXPECT_TRUE(CtImageLatex::isLatexTextSafe(CtImageLatex::LatexTextDefault));
    EXPECT_FALSE(CtImageLatex::isLatexTextSafe("\\input{/etc/passwd}"));
}
