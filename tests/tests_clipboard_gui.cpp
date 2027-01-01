/*
 * tests_clipboard_gui.cpp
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

#include "ct_actions.h"
#include "ct_buffer_converter.h"
#include "ct_clipboard.h"
#include "ct_command_bridge.h"
#include "ct_image.h"
#include "ct_node_commands.h"
#include "tests_gui_common.h"
#include <QClipboard>
#include <QMimeData>
#include <QTemporaryDir>
#include <QUrl>
#include <memory>

class ClipboardTest : public GuiTest
{
protected:
    void SetUp() override {
        GuiTest::SetUp();
        pWin = new_window();
        pWin->show();
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        for (const int64_t id : {1, 2}) {
            CtNodeProps props;
            props.name = "page";
            bridge.pushNodeCommand(std::make_unique<AddNodeCommand>(bridge.getDocumentModel().get(), id, 0, -1, props, CtNodeContent{}));
        }
        show(1);
    }
    void TearDown() override {
        close_window(pWin);
        GuiTest::TearDown();
    }
    void show(const int64_t id) {
        pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_id(id));
        pWin->get_text_view().setFocus();
        QApplication::processEvents();
    }
    CtTextBufferPtr buffer() { return pWin->curr_buffer(); }
    std::string text() { return buffer()->get_text().raw(); }
    void set_text(const CtString& value) {
        buffer()->set_text(value);
        pWin->text_undo_point(pWin->get_text_view());
    }
    void select(const int start, const int end) { buffer()->select_range(buffer()->get_iter_at_offset(start), buffer()->get_iter_at_offset(end)); }
    // Everything on the page, except the identifiers of the objects
    std::string content() {
        const CtNodeContent page = buildContentFromBuffer(buffer());
        std::string all;
        for (const auto& element : page.getElements()) {
            if (element.isTextSpan()) {
                all += element.textSpan.text.raw();
                for (const auto& [name, value] : element.textSpan.attributes) all += " " + name + "=" + value;
            }
            else {
                const CtWidgetDesc& desc = element.widget;
                all += "<" + std::to_string(static_cast<int>(desc.type)) + " " + std::to_string(desc.contentData.size());
                for (const auto& row : desc.richTableData) for (const auto& cell : row) {
                    all += "[";
                    for (const auto& span : cell.textSpans) all += span.text.raw();
                    all += std::to_string(cell.embeddedWidgets.size()) + "]";
                }
                all += ">";
            }
            all += "|";
        }
        return all;
    }
    CtMainWin* pWin{nullptr};
};

TEST_F(ClipboardTest, WholePageToAnotherPage)
{
    CtActions& actions = *pWin->get_ct_actions();
    set_text("bold é😀 link\nplain\n");
    const auto f_mark = [this](const int start, const int end, const char* property, const char* value) {
        buffer()->apply_tag_by_name(buffer()->get_tag_table()->name_exist_or_create(property, value), buffer()->get_iter_at_offset(start), buffer()->get_iter_at_offset(end));
    };
    f_mark(0, 8, CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY);
    f_mark(5, 8, CtConst::TAG_FOREGROUND, "#ff0000");
    f_mark(9, 13, CtConst::TAG_LINK, "webs https://example.org");
    buffer()->place_cursor(buffer()->end());
    QImage image{8, 6, QImage::Format_ARGB32};
    image.fill(Qt::green);
    QMimeData mime;
    mime.setImageData(image);
    CtClipboard{pWin}.paste_mime(pWin->get_text_view(), &mime);
    CtCellContent cell;
    cell.textSpans.emplace_back(CtString{"cell 😀"});
    insert_rich_table(pWin, {{cell, cell}, {cell, CtCellContent{}}}, 60, buffer()->get_char_count());
    const std::string whole = content();
    EXPECT_NE(std::string::npos, whole.find("cell 😀")) << whole;

    select(0, buffer()->get_char_count());
    actions.copy_rich_text();
    show(2);
    actions.paste_rich_text();
    EXPECT_EQ(whole, content());
    actions.requested_step_back();
    EXPECT_EQ("", text());
    actions.requested_step_ahead();
    EXPECT_EQ(whole, content());

    // Only the text
    set_text("");
    actions.paste_as_plain_text();
    EXPECT_NE(std::string::npos, text().find("bold é😀 link\nplain"));
    EXPECT_EQ(std::string::npos, content().find("weight"));

    // Cut is one step
    show(1);
    select(0, buffer()->get_char_count());
    const size_t steps = pWin->get_command_bridge()->getUndoStackDescriptions().size();
    actions.cut_rich_text();
    EXPECT_EQ("", text());
    EXPECT_EQ(steps + 1u, pWin->get_command_bridge()->getUndoStackDescriptions().size());
    actions.requested_step_back();
    EXPECT_EQ(whole, content());
}

TEST_F(ClipboardTest, ShortTextWithAnAccent)
{
    set_text("caf\xC3\xA9");
    select(0, 4);
    pWin->get_ct_actions()->copy_rich_text();
    pWin->get_ct_actions()->paste_rich_text();
    EXPECT_EQ("caf\xC3\xA9", text());
}

// What is pasted inside a formatted text takes that format, and keeps its own
TEST_F(ClipboardTest, PasteInsideFormattedText)
{
    set_text("abcd xy");
    const auto f_mark = [this](const int start, const int end, const char* property, const char* value) {
        buffer()->apply_tag_by_name(buffer()->get_tag_table()->name_exist_or_create(property, value), buffer()->get_iter_at_offset(start), buffer()->get_iter_at_offset(end));
    };
    f_mark(0, 4, CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY);
    f_mark(0, 4, CtConst::TAG_FOREGROUND, "#ff0000");
    f_mark(5, 7, CtConst::TAG_FOREGROUND, "#0000ff");
    select(5, 7);
    pWin->get_ct_actions()->copy_rich_text();
    const auto f_attributes = [this](const int offset) { return buffer()->get_iter_at_offset(offset).get_attributes(); };
    buffer()->place_cursor(buffer()->get_iter_at_offset(2));
    pWin->get_ct_actions()->paste_rich_text();
    EXPECT_EQ("abxycd xy", text());
    EXPECT_EQ(CtConst::TAG_PROP_VAL_HEAVY, f_attributes(2)[CtConst::TAG_WEIGHT]);
    EXPECT_EQ("#0000ff", f_attributes(2)[CtConst::TAG_FOREGROUND]);
    // At the end of the formatted text it keeps only its own
    buffer()->place_cursor(buffer()->get_iter_at_offset(6));
    pWin->get_ct_actions()->paste_rich_text();
    EXPECT_EQ("abxycdxy xy", text());
    EXPECT_EQ(0u, f_attributes(6).count(CtConst::TAG_WEIGHT));
}

TEST_F(ClipboardTest, OtherKindsOfContent)
{
    CtClipboard clipboard{pWin};
    // An address in a text becomes a link
    QMimeData mime;
    mime.setText("see https://example.org/a?b=1 now\r\nsecond");
    clipboard.paste_mime(pWin->get_text_view(), &mime);
    EXPECT_EQ("see https://example.org/a?b=1 now\nsecond", text());
    EXPECT_NE(std::string::npos, content().find("https://example.org/a?b=1 link=webs https://example.org/a?b=1|")) << content();

    // A file is attached
    set_text("");
    const QTemporaryDir tmpDir;
    const std::string path = tmpDir.filePath("some file.txt").toStdString();
    ASSERT_TRUE(fs::file_set_contents(path, "x"));
    QMimeData files;
    files.setUrls({QUrl::fromLocalFile(QString::fromStdString(path))});
    clipboard.paste_mime(pWin->get_text_view(), &files);
    ASSERT_EQ(1u, objects_of(pWin->curr_tree_iter()).size());
    EXPECT_EQ(CtAnchWidgType::ImageEmbFile, objects_of(pWin->curr_tree_iter())[0].desc.type);
    // A folder
    set_text("");
    files.setUrls({QUrl::fromLocalFile(tmpDir.path())});
    clipboard.paste_mime(pWin->get_text_view(), &files);
    EXPECT_NE(std::string::npos, content().find("link=fold ")) << content();

    // An HTML table is a table
    set_text("");
    QMimeData html;
    html.setHtml("<p>before</p><table><tr><th>a</th><th>b</th></tr><tr><td>c</td><td><b>d</b></td></tr></table>");
    clipboard.paste_mime(pWin->get_text_view(), &html);
    EXPECT_NE(std::string::npos, content().find("[a0][b0][c0][d0]")) << content();
}

// Other programs get the pixels of the picture, and the web pages also the size that it has here
TEST_F(ClipboardTest, PictureShownSmaller)
{
    struct Case { QSize shown; QSize copied; std::string attributes; };
    for (const Case& testCase : {Case{{60, 40}, {60, 40}, ""},
                                 Case{{45, 30}, {60, 40}, " width=\"45\" height=\"30\""},
                                 Case{{30, 20}, {60, 40}, " width=\"30\" height=\"20\""},
                                 Case{{15, 10}, {30, 20}, " width=\"15\" height=\"10\""},
                                 Case{{120, 80}, {60, 40}, " width=\"120\" height=\"80\""}}) {
        SCOPED_TRACE(testCase.shown.width());
        set_text("a");
        QImage image{60, 40, QImage::Format_ARGB32};
        image.fill(Qt::red);
        CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(image));
        desc.setProperty("display_width", std::to_string(testCase.shown.width()));
        desc.setProperty("display_height", std::to_string(testCase.shown.height()));
        (void)insertObject(buffer(), buffer()->end(), desc);

        CtClipboard clipboard{pWin};
        const std::unique_ptr<QMimeData> pPicture{clipboard.selection_to_mime(buffer(), buffer()->get_iter_at_offset(1), buffer()->end())};
        EXPECT_EQ(testCase.copied, qvariant_cast<QImage>(pPicture->imageData()).size());

        const std::unique_ptr<QMimeData> pAll{clipboard.selection_to_mime(buffer(), buffer()->begin(), buffer()->end())};
        const QString html = pAll->html();
        const QString start = "base64,";
        const qsizetype from = html.indexOf(start) + start.size();
        const qsizetype to = html.indexOf('"', from);
        ASSERT_GT(from, start.size());
        EXPECT_EQ(testCase.copied, QImage::fromData(QByteArray::fromBase64(html.mid(from, to - from).toLatin1())).size());
        EXPECT_EQ("\"" + testCase.attributes + " />", html.mid(to, static_cast<qsizetype>(testCase.attributes.size()) + 4).toStdString());
    }
}

TEST_F(ClipboardTest, RowsAndCase)
{
    CtActions& actions = *pWin->get_ct_actions();
    const auto f_check = [&](const std::function<void()>& func, const char* before, const char* after) {
        ASSERT_EQ(before, text());
        func();
        EXPECT_EQ(after, text());
        actions.requested_step_back();
        EXPECT_EQ(before, text());
        actions.requested_step_ahead();
        EXPECT_EQ(after, text());
    };
    set_text("one\ntwo é😀\nthree");
    buffer()->place_cursor(buffer()->get_iter_at_offset(5));
    f_check([&]() { actions.text_row_up(); }, "one\ntwo é😀\nthree", "two é😀\none\nthree");
    buffer()->place_cursor(buffer()->get_iter_at_offset(1));
    f_check([&]() { actions.text_row_down(); }, "two é😀\none\nthree", "one\ntwo é😀\nthree");
    set_text("one\ntwo é😀\nthree");
    buffer()->place_cursor(buffer()->get_iter_at_offset(5));
    f_check([&]() { actions.text_row_selection_duplicate(); }, "one\ntwo é😀\nthree", "one\ntwo é😀\ntwo é😀\nthree");
    set_text("one\ntwo é😀\nthree");
    buffer()->place_cursor(buffer()->get_iter_at_offset(5));
    f_check([&]() { actions.text_row_delete(); }, "one\ntwo é😀\nthree", "one\nthree");
    set_text("one two é😀 ß");
    select(4, 13);
    f_check([&]() { actions.text_selection_upper_case(); }, "one two é😀 ß", "one TWO É😀 SS");
    set_text("One TWO");
    select(0, 7);
}

// Shift+Down selects lines up to the start of the next one, which is not selected
TEST_F(ClipboardTest, RowsUpToTheStartOfTheNextOne)
{
    CtActions& actions = *pWin->get_ct_actions();
    const std::string before = "one\ntwo\nthree\nfour";
    const auto f_check = [&](const int start, const int end, const std::function<void()>& func, const std::string& after) {
        SCOPED_TRACE(after);
        set_text(before);
        select(start, end);
        func();
        EXPECT_EQ(after, text());
        actions.requested_step_back();
        EXPECT_EQ(before, text());
        actions.requested_step_ahead();
        EXPECT_EQ(after, text());
    };
    f_check(0, 8, [&]() { actions.text_row_delete(); }, "three\nfour");
    f_check(0, 7, [&]() { actions.text_row_delete(); }, "three\nfour");
    f_check(0, 9, [&]() { actions.text_row_delete(); }, "four");
    f_check(0, 4, [&]() { actions.text_row_delete(); }, "two\nthree\nfour");
    f_check(3, 4, [&]() { actions.text_row_delete(); }, "two\nthree\nfour"); // only the line end
    f_check(1, 1, [&]() { actions.text_row_delete(); }, "two\nthree\nfour");
    f_check(0, 8, [&]() { actions.text_row_cut(); }, "three\nfour");
    EXPECT_EQ("one\ntwo\n", QGuiApplication::clipboard()->text().toStdString());
    f_check(0, 8, [&]() { actions.text_row_down(); }, "three\none\ntwo\nfour");
    f_check(4, 14, [&]() { actions.text_row_up(); }, "two\nthree\none\nfour");
    select(0, 8);
    actions.text_row_copy();
    EXPECT_EQ("two\nthree\n", QGuiApplication::clipboard()->text().toStdString());

    // an empty row
    set_text("one\n\nthree");
    select(4, 5);
    actions.text_row_delete();
    EXPECT_EQ("one\nthree", text());

    // the formats of a line
    for (const auto& [name, func] : std::vector<std::pair<std::string, std::function<void()>>>{
        {"scale", [&]() { actions.set_text_scale("h1"); }}, {"justification", [&]() { actions.apply_tag_justify_center(); }}, {"indent", [&]() { actions.apply_tag_indent(); }}})
    {
        set_text(before);
        select(0, 8);
        func();
        EXPECT_EQ(1u, buffer()->get_iter_at_offset(0).get_attributes().count(name)) << name;
        EXPECT_EQ(1u, buffer()->get_iter_at_offset(4).get_attributes().count(name)) << name;
        EXPECT_EQ(0u, buffer()->get_iter_at_offset(8).get_attributes().count(name)) << name;
    }
}
