/*
 * tests_code_and_spelling.cpp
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
#include "ct_clipboard.h"
#include "ct_code_colours.h"
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_node_commands.h"
#include "ct_spell.h"
#include "tests_gui_common.h"
#include <QMenu>
#include <QMimeData>

class CodeAndSpellingTest : public GuiTest
{
protected:
    void SetUp() override {
        GuiTest::SetUp();
        pWin = new_window();
        pWin->show();
        CtNodeProps props;
        props.name = "code";
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        bridge.pushNodeCommand(std::make_unique<AddNodeCommand>(bridge.getDocumentModel().get(), 1, 0, -1, props, CtNodeContent{}));
        pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_id(1));
        pWin->get_text_view().setFocus();
        pBuffer = pWin->curr_buffer();
    }
    void TearDown() override {
        CtConfig::GetCtConfig()->enableSpellCheck = false;
        CtConfig::GetCtConfig()->set_dark(false);
        pBuffer.reset();
        close_window(pWin);
        GuiTest::TearDown();
    }
    // Text and attributes, one line for each run
    static std::string runs(const CtTextBufferPtr& pBuffer) {
        std::string all;
        pBuffer->for_each_run(0, -1, [&all](int, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
            all += pAnchor ? std::string{"<object>"} : text.raw();
            for (const auto& [name, value] : attributes) all += " " + name + "=" + value;
            all += "|";
        });
        return all;
    }
    static std::string attribute_at(const CtTextBufferPtr& pBuffer, const char* text, const char* name) {
        const auto attributes = pBuffer->get_iter_at_offset(static_cast<int>(pBuffer->get_slice(pBuffer->begin(), pBuffer->end()).find(text))).get_attributes();
        const auto it = attributes.find(name);
        return it == attributes.end() ? "" : it->second;
    }
    void paste_html(const char* html) {
        QMimeData mime;
        mime.setHtml(html);
        mime.setText("only the text");
        CtClipboard{pWin}.paste_mime(pWin->active_text_view(), &mime);
        QApplication::processEvents();
    }
    CtMainWin* pWin{nullptr};
    CtTextBufferPtr pBuffer;
};

TEST_F(CodeAndSpellingTest, HighlightAsCode)
{
    CtActions& actions = *pWin->get_ct_actions();
    const CtString code{"title\n# 😀 a comment\ndef f(x):\n    return \"é\" + 12 😀\nend"};
    pBuffer->set_text(code);
    const int start = static_cast<int>(code.find("#"));
    const int end = static_cast<int>(code.find("\nend"));
    pBuffer->select_range(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
    pWin->text_undo_point(pWin->get_text_view());
    const std::string before = runs(pBuffer);
    const size_t steps = pWin->get_command_bridge()->getUndoStackDescriptions().size();

    actions.highlight_selection_as_code("Python");
    const std::string after = runs(pBuffer);
    EXPECT_STREQ(code.c_str(), pBuffer->get_text().c_str());
    EXPECT_EQ("monospace", attribute_at(pBuffer, "def", CtConst::TAG_FAMILY));
    EXPECT_EQ("", attribute_at(pBuffer, "title", CtConst::TAG_FAMILY));
    EXPECT_EQ("", attribute_at(pBuffer, "end", CtConst::TAG_FAMILY));
    const std::string comment = attribute_at(pBuffer, "a comment", CtConst::TAG_FOREGROUND);
    const std::string keyword = attribute_at(pBuffer, "def", CtConst::TAG_FOREGROUND) + attribute_at(pBuffer, "def", CtConst::TAG_WEIGHT);
    const std::string text = attribute_at(pBuffer, "é", CtConst::TAG_FOREGROUND);
    const std::string number = attribute_at(pBuffer, "12", CtConst::TAG_FOREGROUND);
    EXPECT_FALSE(comment.empty());
    EXPECT_FALSE(keyword.empty());
    EXPECT_FALSE(text.empty());
    EXPECT_FALSE(number.empty());
    EXPECT_NE(comment, text);
    EXPECT_NE(text, number);
    EXPECT_EQ("", attribute_at(pBuffer, "f(", CtConst::TAG_WEIGHT));

    // One step for the undo
    EXPECT_EQ(steps + 1u, pWin->get_command_bridge()->getUndoStackDescriptions().size());
    actions.requested_step_back();
    EXPECT_EQ(before, runs(pBuffer));
    actions.requested_step_ahead();
    EXPECT_EQ(after, runs(pBuffer));

    // Another language, and the first one again
    pBuffer->select_range(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
    actions.highlight_selection_as_code("C++");
    EXPECT_NE(after, runs(pBuffer));
    actions.highlight_selection_as_code("Python");
    EXPECT_EQ(after, runs(pBuffer));

    // Remove formatting takes the colours away
    pBuffer->select_range(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
    actions.remove_text_formatting();
    EXPECT_EQ(before, runs(pBuffer));
}

TEST_F(CodeAndSpellingTest, HighlightAsCodeInACell)
{
    CtActions& actions = *pWin->get_ct_actions();
    pBuffer->set_text("x");
    CtCellContent cell;
    cell.textSpans.emplace_back(CtString{"int a = 1; // one"});
    CtTableRich* pTable = insert_rich_table(pWin, {{cell, cell}}, 60, 1);
    ASSERT_TRUE(pTable);
    CtTableStyle style;
    style.cellBgColors[{0u, 1u}] = "#101010";
    set_table_style(pTable, style);
    std::string colours[2];
    // the colours of a document are for a light page, also when a dark one is shown
    CtConfig::GetCtConfig()->set_dark(true);
    for (size_t col = 0; col < 2; ++col) {
        pTable->set_current_row_column(0, col);
        pTable->grab_focus();
        QApplication::processEvents();
        const CtTextBufferPtr pCell = pTable->get_cell_buffer(0, col);
        pCell->select_range(pCell->begin(), pCell->end());
        actions.highlight_selection_as_code("C++");
        colours[col] = attribute_at(pCell, "one", CtConst::TAG_FOREGROUND);
        EXPECT_FALSE(colours[col].empty());
        EXPECT_EQ("monospace", attribute_at(pCell, "a =", CtConst::TAG_FAMILY));
    }
    EXPECT_NE(colours[0], colours[1]); // light and dark
    EXPECT_GE(CtRgbUtil::get_contrast_ratio(CtColor{colours[0]}, CtColor{"#ffffff"}), 2.5);
    EXPECT_GE(CtRgbUtil::get_contrast_ratio(CtColor{colours[1]}, CtColor{"#101010"}), 2.5);
    pWin->get_text_view().setFocus();
    actions.requested_step_back();
    pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pBuffer->get_iter_at_offset(1)));
    EXPECT_EQ("int a = 1; // one|", runs(pTable->get_cell_buffer(0, 1)));
    EXPECT_NE("int a = 1; // one|", runs(pTable->get_cell_buffer(0, 0)));
}

TEST_F(CodeAndSpellingTest, ManyLanguages)
{
    EXPECT_GT(CtCodeColours::languages().size(), 200u);
    const CtString code{"/* a */ if (x == \"text\") { return 5; } # b\n-- c\nSELECT 'é😀' FROM t;\n<b class=\"x\">y</b>\n"};
    for (const char* name : {"C++", "Python", "Bash", "SQL", "Java", "JavaScript", "Rust", "Go", "HTML", "XML", "JSON", "YAML", "Lua", "Perl", "CMake"}) {
        const std::vector<CtCodeColours::Part> parts = CtCodeColours::colour(code, name, false);
        EXPECT_FALSE(parts.empty()) << name;
        int last{0};
        for (const CtCodeColours::Part& part : parts) {
            EXPECT_GE(part.start, last) << name;
            EXPECT_GT(part.end, part.start) << name;
            last = part.end;
        }
        EXPECT_LE(last, static_cast<int>(code.length())) << name;
    }
    EXPECT_TRUE(CtCodeColours::colour(code, "no such language", false).empty());
}

TEST_F(CodeAndSpellingTest, PastedCodeKeepsColoursAndMonospace)
{
    const char* const vscode =
        "<html><body><!--StartFragment--><div style=\"color: #cccccc;background-color: #1f1f1f;font-family: 'Droid Sans Mono', 'monospace', monospace;"
        "font-weight: normal;font-size: 14px;line-height: 19px;white-space: pre;\"><div><span style=\"color: #0000ff;\">int</span><span style=\"color: #001080;\"> a;</span></div>"
        "<div><span style=\"color: #0000ff;\">    return</span></div></div><!--EndFragment--></body></html>";
    paste_html(vscode);
    EXPECT_EQ("monospace", attribute_at(pBuffer, "int", CtConst::TAG_FAMILY)) << runs(pBuffer);
    EXPECT_EQ("monospace", attribute_at(pBuffer, "return", CtConst::TAG_FAMILY));
    EXPECT_EQ("#0000ff", attribute_at(pBuffer, "int", CtConst::TAG_FOREGROUND));
    EXPECT_NE(CtString::npos, pBuffer->get_text().find("int a;\n    return"));

    pBuffer->set_text("");
    paste_html("<p style=\"font-family: Consolas, serif\">mono</p><p style=\"font-family: 'Times New Roman', serif\">text</p><pre>pre</pre>");
    EXPECT_EQ("monospace", attribute_at(pBuffer, "mono", CtConst::TAG_FAMILY));
    EXPECT_EQ("", attribute_at(pBuffer, "text", CtConst::TAG_FAMILY));
    EXPECT_EQ("monospace", attribute_at(pBuffer, "pre", CtConst::TAG_FAMILY));

    // In a cell
    pBuffer->set_text("x");
    CtTableRich* pTable = insert_rich_table(pWin, {{CtCellContent{}}}, 60, 1);
    pTable->grab_focus();
    QApplication::processEvents();
    paste_html(vscode);
    const CtTextBufferPtr pCell = pTable->get_cell_buffer(0, 0);
    EXPECT_EQ("monospace", attribute_at(pCell, "int", CtConst::TAG_FAMILY)) << runs(pCell);
    EXPECT_EQ("#0000ff", attribute_at(pCell, "int", CtConst::TAG_FOREGROUND));
}

TEST_F(CodeAndSpellingTest, SpellingUnderlinesWords)
{
    CtConfig* pCtConfig = CtConfig::GetCtConfig();
    CtActions& actions = *pWin->get_ct_actions();
    ASSERT_FALSE(CtSpell::languages().empty());
    pCtConfig->spellCheckLang = "en_GB";
    pBuffer->set_text("colour wrongg don’t doesn't http://wrongg.org badd2 a_wrongg 😀 wrongg linkk monoo\nsecondd line");
    const auto f_mark = [this](const char* text, const char* property, const char* value) {
        const int start = static_cast<int>(pBuffer->get_text().find(text));
        pBuffer->apply_tag_by_name(pBuffer->get_tag_table()->name_exist_or_create(property, value),
                                   pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(start + static_cast<int>(strlen(text))));
    };
    f_mark("linkk", CtConst::TAG_LINK, "webs http://x.org");
    f_mark("monoo", CtConst::TAG_FAMILY, "monospace");
    pBuffer->place_cursor(pBuffer->begin());
    pWin->text_undo_point(pWin->get_text_view());
    pWin->update_window_save_not_needed();
    pBuffer->set_modified(false);
    const size_t steps = pWin->get_command_bridge()->getUndoStackDescriptions().size();

    EXPECT_FALSE(pWin->get_text_view().get_spell());
    actions.toggle_ena_dis_spellcheck();
    QApplication::processEvents();
    CtSpellHighlighter* pSpell = pWin->get_text_view().get_spell();
    ASSERT_TRUE(pSpell);
    const auto f_words = [&](const int line) {
        const QTextBlock block = pBuffer->document()->findBlockByNumber(line);
        QStringList words;
        for (const auto& [start, end] : pSpell->misspelled_in(block)) words.push_back(block.text().mid(start, end - start));
        return words.join(" ").toStdString();
    };
    EXPECT_EQ("wrongg wrongg", f_words(0));
    EXPECT_EQ("secondd", f_words(1));
    EXPECT_EQ(2, pBuffer->document()->firstBlock().layout()->formats().size());
    // Nothing to undo and nothing to save
    EXPECT_FALSE(pWin->get_file_save_needed());
    EXPECT_EQ(steps, pWin->get_command_bridge()->getUndoStackDescriptions().size());

    // The word that is being written is not underlined until the cursor goes away
    pBuffer->place_cursor(pBuffer->end());
    QTest::keyClicks(&pWin->get_text_view(), " thirdd");
    QApplication::processEvents();
    EXPECT_EQ(1, pBuffer->document()->lastBlock().layout()->formats().size());
    pBuffer->place_cursor(pBuffer->begin());
    QApplication::processEvents();
    EXPECT_EQ(2, pBuffer->document()->lastBlock().layout()->formats().size());

    // Suggestions
    const std::vector<CtString> suggestions = CtSpell::get().suggestions("secondd");
    EXPECT_NE(suggestions.end(), std::find(suggestions.begin(), suggestions.end(), CtString{"second"}));
    const auto word = pSpell->misspelled_at(static_cast<int>(pBuffer->get_text().find("secondd")) + 2);
    ASSERT_TRUE(word);
    EXPECT_EQ(7, word->second - word->first);
    EXPECT_FALSE(pSpell->misspelled_at(1));
    CtSpell::get().ignore("wrongg");
    EXPECT_EQ("", f_words(0));

    actions.toggle_ena_dis_spellcheck();
    EXPECT_FALSE(pWin->get_text_view().get_spell());
    EXPECT_TRUE(pBuffer->document()->lastBlock().layout()->formats().isEmpty());
}

TEST_F(CodeAndSpellingTest, SpellingFromTheContextMenu)
{
    CtConfig::GetCtConfig()->spellCheckLang = "en_GB";
    pBuffer->set_text("a secondd line");
    pWin->text_undo_point(pWin->get_text_view());
    pWin->get_ct_actions()->toggle_ena_dis_spellcheck();
    pBuffer->place_cursor(pBuffer->get_iter_at_offset(4));
    pWin->text_context_menu(pWin->get_text_view(), QPoint{10, 10});
    QMenu* pMenu = dynamic_cast<QMenu*>(QApplication::activePopupWidget());
    ASSERT_TRUE(pMenu);
    QAction* pSecond{nullptr};
    for (QAction* pAction : pMenu->actions()) if ("second" == pAction->text()) pSecond = pAction;
    ASSERT_TRUE(pSecond);
    pSecond->trigger();
    pMenu->close();
    EXPECT_STREQ("a second line", pBuffer->get_text().c_str());
    pWin->get_ct_actions()->requested_step_back();
    EXPECT_STREQ("a secondd line", pBuffer->get_text().c_str());
}

TEST_F(CodeAndSpellingTest, EveryDictionaryCanBeRead)
{
    for (const CtSpell::Language& language : CtSpell::languages()) EXPECT_TRUE(CtSpell::get().set_language(language.code)) << language.code;
    ASSERT_TRUE(CtSpell::get().set_language("cs_CZ")); // ISO 8859-2
    EXPECT_TRUE(CtSpell::get().is_correct(QString::fromUtf8("příliš")));
    EXPECT_FALSE(CtSpell::get().is_correct(QString::fromUtf8("příliššš")));
    ASSERT_TRUE(CtSpell::get().set_language("ru_RU")); // KOI8-R
    EXPECT_TRUE(CtSpell::get().is_correct(QString::fromUtf8("дом")));
    EXPECT_FALSE(CtSpell::get().set_language("xx_XX"));
    EXPECT_TRUE(CtSpell::get().set_language(""));
}
