/*
 * tests_links_gui.cpp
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

#include "ct_dialogs.h"
#include "ct_list.h"
#include "ct_node_commands.h"
#include "tests_gui_common.h"
#include <QContextMenuEvent>
#include <QDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QTimer>
#include <memory>

namespace {

// "one <webs https://a.com:text> two|" where | is the end of a cell
std::string describe(const CtNodeContent& content)
{
    std::string all;
    for (const auto& element : content.getElements()) {
        if (element.isWidget()) {
            for (const auto& row : element.widget.richTableData) {
                for (const auto& cell : row) all += describe(content_from_cell(cell)) + "|";
            }
            continue;
        }
        const std::string link = element.textSpan.getAttribute(CtConst::TAG_LINK);
        all += link.empty() ? element.textSpan.text.raw() : "<" + link + ":" + element.textSpan.text.raw() + ">";
    }
    return all;
}

} // namespace

class LinksGuiTest : public GuiTest
{
protected:
    void SetUp() override {
        GuiTest::SetUp();
        _pWin = new_window();
        _pWin->show();
        _pBridge = _pWin->get_command_bridge();
        _pActions = _pWin->get_ct_actions();
        for (const auto& [id, name] : {std::pair{1, "page"}, std::pair{2, "Other"}}) {
            CtNodeProps props;
            props.name = name;
            _pBridge->pushNodeCommand(std::make_unique<AddNodeCommand>(_pBridge->getDocumentModel().get(), id, 0, -1, props, CtNodeContent{}));
        }
        _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_node_from_node_id(1));
        _pWin->get_text_view().setFocus();
        QApplication::processEvents();
    }
    void TearDown() override {
        CtDialogs::set_no_gui(true);
        close_window(_pWin);
        GuiTest::TearDown();
    }
    void type(const char* text) { GuiEventSimulator::simulate_text_typed(&_pWin->active_text_view(), text); }
    std::string page() { return describe(buildContentFromBuffer(_pWin->curr_buffer())); }
    std::string model() { return describe(_pBridge->getDocumentModel()->getNodeById(1)->getContent()); }
    size_t steps() { return _pBridge->getUndoStackDescriptions().size(); }
    void undo() { _pActions->requested_step_back(); QApplication::processEvents(); }
    void redo() { _pActions->requested_step_ahead(); QApplication::processEvents(); }
    void new_step() { _pWin->text_undo_point(_pWin->active_text_view()); }

    CtTableRich* edit_new_table() {
        _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Other, "Insert table", [this]() {
            _pTable = insert_rich_table(_pWin, {{CtCellContent{}}}, 300, 0);
        });
        _pTable->set_current_row_column(0, 0);
        _pTable->grab_focus();
        QApplication::processEvents();
        return _pTable;
    }
    // The entries of the menu of the right button, on a character of the cell. Runs the one with this text
    std::vector<std::string> cell_menu(const int offset, const char* entry = nullptr) {
        CtTextView* const pView = _pTable->get_cell_view(0, 0);
        const QPoint pos = pView->viewport()->mapTo(_pTable, pView->get_iter_rect(pView->get_buffer()->get_iter_at_offset(offset)).center() + QPoint{3, 0});
        const QPoint globalPos = _pTable->mapToGlobal(pos);
        QTest::mouseMove(_pTable, pos);
        QMouseEvent press{QEvent::MouseButtonPress, QPointF{pos}, QPointF{globalPos}, Qt::RightButton, Qt::RightButton, Qt::NoModifier};
        QApplication::sendEvent(_pTable, &press);
        QContextMenuEvent event{QContextMenuEvent::Mouse, pos, globalPos};
        QApplication::sendEvent(_pTable, &event);
        std::vector<std::string> entries;
        auto pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (not pMenu) return entries;
        QAction* pChosen{nullptr};
        for (QAction* pAction : pMenu->actions()) {
            if (pAction->isSeparator()) continue;
            entries.push_back(pAction->text().remove('&').toStdString());
            if (entry and entries.back() == entry) pChosen = pAction;
        }
        pMenu->close();
        if (pChosen) pChosen->trigger();
        QApplication::processEvents();
        return entries;
    }
    CtMainWin*       _pWin{nullptr};
    CtCommandBridge* _pBridge{nullptr};
    CtActions*       _pActions{nullptr};
    CtTableRich*     _pTable{nullptr};
};

// A link that was made while typing stays when only the text after it is undone
TEST_F(LinksGuiTest, UndoOfTextAfterATypedLink)
{
    struct Case { const char* typed; std::string link; };
    for (const Case& testCase : {Case{"https://a.com ",  "<webs https://a.com:https://a.com> "},
                                 Case{"https://a.com\n", "<webs https://a.com:https://a.com>\n"},
                                 Case{"a (www.a.com) ",  "a (<webs http://www.a.com:www.a.com>) "},
                                 Case{"[[Other]] ",      "<node 2:Other> "}}) {
        for (const bool inCell : {false, true}) {
            SCOPED_TRACE(std::string{testCase.typed} + (inCell ? " in a cell" : ""));
            _pWin->curr_buffer()->set_text("");
            _pWin->get_text_view().setFocus();
            _pWin->view_got_focus(_pWin->get_text_view()); // no event comes while the window is not active
            if (inCell) { ASSERT_TRUE(edit_new_table()); }
            new_step();
            const std::string end = inCell ? "|" : "";
            const size_t before = steps();
            type(testCase.typed);
            new_step();
            EXPECT_EQ(testCase.link + end, page());
            type("one two ");
            new_step();
            const std::string all = testCase.link + "one two " + end;
            EXPECT_EQ(all, page());
            EXPECT_EQ(all, model());
            const size_t complete = steps();

            while (page() != testCase.link + end and steps() > before) {
                undo();
                EXPECT_EQ(0u, page().find(testCase.link)) << page();
                EXPECT_EQ(page(), model());
            }
            EXPECT_EQ(testCase.link + end, page());
            undo(); // the link is a step of its own
            EXPECT_EQ(std::string::npos, page().find('<')) << page();
            EXPECT_GT(steps(), before);
            while (steps() > before) undo();
            EXPECT_EQ(end, page());

            while (_pBridge->canRedo()) {
                redo();
                EXPECT_EQ(page(), model());
            }
            EXPECT_EQ(all, page());
            EXPECT_EQ(complete, steps());
        }
    }
}

TEST_F(LinksGuiTest, TextBeforeAndInsideATypedLink)
{
    type("x https://a.com ");
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
    type("abc");
    EXPECT_EQ("abcx <webs https://a.com:https://a.com> ", page());
    EXPECT_EQ(page(), model());
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(9));
    type("Q");
    EXPECT_EQ("abcx <webs https://a.com:httpQs://a.com> ", page());
    EXPECT_EQ(page(), model());
}

TEST_F(LinksGuiTest, CursorAfterATypedLink)
{
    type("[[Other]] ");
    EXPECT_EQ(6, _pWin->curr_buffer()->property_cursor_position());
    undo();
    redo();
    EXPECT_EQ(6, _pWin->curr_buffer()->property_cursor_position());
}

// The cell still has the focus after an undo, and what is typed then can be undone alone
TEST_F(LinksGuiTest, TypingInACellAfterUndo)
{
    ASSERT_TRUE(edit_new_table());
    type("one two");
    new_step();
    undo();
    ASSERT_EQ("one |", page());
    EXPECT_EQ(_pTable->get_cell_view(0, 0), &_pWin->active_text_view());
    type("new");
    new_step();
    EXPECT_EQ("one new|", page());
    EXPECT_EQ("one new|", model());
    undo();
    EXPECT_EQ("one |", page());
    redo();
    EXPECT_EQ("one new|", page());
    type("er");
    undo();
    EXPECT_EQ("one new|", page());
}

// A command on another node, as an agent or "replace all" does, while the cursor is in a cell
TEST_F(LinksGuiTest, TypingInACellAfterACommandOnANode)
{
    const auto pModel = _pBridge->getDocumentModel();
    const auto f_add_node = [&]() {
        _pBridge->pushNodeCommand(std::make_unique<AddNodeCommand>(pModel.get(), 3, 0, -1, CtNodeProps{}, CtNodeContent{}));
    };
    const auto f_in_nodes = [&]() {
        auto pCommand = std::make_unique<CompoundCommand>("Replace all");
        CtNodeProps before, after;
        before.name = "Other";
        after.name = "Changed";
        pCommand->addCommand(std::make_unique<EditNodePropertiesCommand>(pModel.get(), 2, before, after));
        pCommand->setNodeId(2);
        _pBridge->executeInNodes(std::move(pCommand));
    };
    for (const std::function<void()>& f_command : {std::function<void()>{f_add_node}, std::function<void()>{f_in_nodes}}) {
        _pWin->curr_buffer()->set_text("");
        ASSERT_TRUE(edit_new_table());
        type("one ");
        new_step();
        const size_t before = steps();
        f_command();
        QApplication::processEvents();
        ASSERT_EQ(before + 1, steps());
        EXPECT_EQ(_pTable->get_cell_view(0, 0), &_pWin->active_text_view());
        type("new");
        new_step();
        EXPECT_EQ("one new|", page());
        EXPECT_EQ("one new|", model());
        EXPECT_EQ(before + 2, steps());
        undo();
        EXPECT_EQ("one |", page());
        EXPECT_EQ("one |", model());
        EXPECT_EQ(before + 1, steps()); // the command stays
        redo();
        EXPECT_EQ("one new|", page());
    }
}

TEST_F(LinksGuiTest, MenuOfALinkInACell)
{
    ASSERT_TRUE(edit_new_table());
    type("https://a.com one ");
    new_step();
    const std::string before = "<webs https://a.com:https://a.com> one |";
    ASSERT_EQ(before, page());
    CtDialogs::set_no_gui(false);
    const std::vector<std::string> linkEntries{"Edit Link...", "Copy Link", "Dismiss Link"};
    const std::vector<std::string> onText = cell_menu(15);
    ASSERT_FALSE(onText.empty());
    for (const std::string& entry : linkEntries) EXPECT_FALSE(vec::exists(onText, entry)) << entry;
    std::vector<std::string> expected = linkEntries; // the ones of the link, and then the ones of the cell
    expected.insert(expected.end(), onText.begin(), onText.end());
    EXPECT_EQ(expected, cell_menu(2));

    const size_t stepsBefore = steps();
    (void)cell_menu(2, "Dismiss Link");
    new_step();
    EXPECT_EQ("https://a.com one |", page());
    EXPECT_EQ("https://a.com one |", model());
    EXPECT_EQ(stepsBefore + 1, steps());
    undo();
    EXPECT_EQ(before, page());
}

// The window shows the address of the link, also when its text looks like another one
TEST_F(LinksGuiTest, WindowOfALinkWithAnotherAddress)
{
    const std::string shown = "www.example.com", address = "https://www.example.com/en/page?id=7";
    CtDialogs::set_no_gui(false);
    std::string typeAndAddress;
    const auto f_edit = [&]() {
        typeAndAddress = "no window";
        QTimer::singleShot(100, [&]() {
            auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (not pDialog) return;
            QLineEdit* const pWebsite = pDialog->findChild<QLineEdit*>("link_website");
            typeAndAddress = pWebsite->isVisible() ? "website " + pWebsite->text().toStdString() : "other";
            pDialog->accept();
        });
        _pActions->apply_tag_link();
        QApplication::processEvents();
    };
    const auto f_set_page = [&](const std::string& link) {
        _pWin->curr_buffer()->set_text("");
        _pWin->curr_buffer()->insert_with_attributes(_pWin->curr_buffer()->begin(), shown, {{"link", link}});
        new_step();
    };
    const auto f_select = [&](const int start, const int end) {
        _pWin->curr_buffer()->select_range(_pWin->curr_buffer()->get_iter_at_offset(start), _pWin->curr_buffer()->get_iter_at_offset(end));
    };
    for (const std::string& link : {"webs " + address, std::string{"node 2"}}) {
        for (const bool isSelected : {false, true}) {
            SCOPED_TRACE(link + (isSelected ? " selected" : ""));
            f_set_page(link);
            f_select(isSelected ? 0 : 3, isSelected ? 15 : 3);
            f_edit();
            EXPECT_EQ("node 2" == link ? "other" : "website " + address, typeAndAddress);
            EXPECT_EQ("<" + link + ":" + shown + ">", page());
        }
    }
    // a new link still takes the text as its address
    _pWin->curr_buffer()->set_text("");
    _pWin->curr_buffer()->insert(_pWin->curr_buffer()->begin(), "https://a.com");
    new_step();
    f_select(0, 13);
    f_edit();
    EXPECT_EQ("website https://a.com", typeAndAddress);
    EXPECT_EQ("<webs https://a.com:https://a.com>", page());
}

// A table of contents, with links to headings that have no anchor
class ContentsTest : public LinksGuiTest
{
protected:
    void SetUp() override {
        LinksGuiTest::SetUp();
        CtNodeProps props;
        props.name = "Child";
        _pBridge->pushNodeCommand(std::make_unique<AddNodeCommand>(_pBridge->getDocumentModel().get(), 3, 1, -1, props, CtNodeContent{}));
        write(3, {{"Inside", "h3"}, {"", ""}});
        write(1, {{"", ""}, {"Fruit", "h1"}, {"text", ""}, {"Pears", "h2"}, {"", ""}});
        go(1);
        cursor(0);
    }
    CtTextBufferPtr buffer(const int64_t id) { return _pWin->get_tree_store().get_node_from_node_id(id).get_node_text_buffer(); }
    void go(const int64_t id) {
        _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_node_from_node_id(id));
        QApplication::processEvents();
    }
    // Lines with their heading
    void write(const int64_t id, const std::vector<std::pair<std::string, std::string>>& lines) {
        go(id);
        _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Other, "write", [&]() {
            const CtTextBufferPtr pBuffer = buffer(id);
            pBuffer->set_text("");
            for (size_t i = 0; i < lines.size(); ++i) {
                if (i > 0) pBuffer->insert(pBuffer->end(), "\n");
                if (lines[i].second.empty()) pBuffer->insert(pBuffer->end(), lines[i].first);
                else pBuffer->insert_with_attributes(pBuffer->end(), lines[i].first, {{"scale", lines[i].second}});
            }
        });
    }
    void cursor(const int offset) { _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(offset)); }
    void contents(const CtExporting type = CtExporting::CURRENT_NODE) {
        _pActions->toc_insert(type);
        QApplication::processEvents();
    }
    std::string line_at_cursor() {
        CtTextIter start = _pWin->curr_buffer()->get_insert()->get_iter();
        start.set_line_offset(0);
        CtTextIter end = start;
        if (not end.ends_line()) (void)end.forward_to_line_end();
        return _pWin->curr_buffer()->get_text(start, end).raw();
    }
};

TEST_F(ContentsTest, OfThisNode)
{
    contents();
    const std::string expected{"Table of Contents\n• <node 1 h1-1 Fruit:Fruit>\n   • <node 1 h2-1 Pears:Pears>\nFruit\ntext\nPears\n"};
    EXPECT_EQ(expected, page());
    EXPECT_EQ(expected, model());
    const auto attributes = _pWin->curr_buffer()->get_iter_at_line(2).get_attributes();
    EXPECT_EQ("none", attributes.at(CtConst::TAG_UNDERLINE));
    CtTextIter link = _pWin->curr_buffer()->get_iter_at_line(2);
    (void)link.forward_to_line_end();
    (void)link.backward_char();
    EXPECT_EQ("none", link.get_attributes().at(CtConst::TAG_UNDERLINE));
    EXPECT_EQ(CtTheme::entry(CtThemeColour::LinkWeb).light, link.get_attributes().at(CtConst::TAG_FOREGROUND));
    EXPECT_EQ(1, CtList(CtConfig::GetCtConfig(), _pWin->curr_buffer()).get_paragraph_list_info(link).level);
    EXPECT_TRUE(get_anchored_widgets(_pWin->curr_buffer()).empty());
    undo();
    EXPECT_EQ("\nFruit\ntext\nPears\n", page());
    redo();
    EXPECT_EQ(expected, page());

    // The links work, also after other headings change the numbers
    _pActions->current_node_scroll_to_anchor("h2-1 Pears");
    EXPECT_EQ("Pears", line_at_cursor());
    EXPECT_GT(_pWin->curr_buffer()->get_insert()->get_iter().get_line(), 3);
}

TEST_F(ContentsTest, PressedAgainInTheListReplacesIt)
{
    contents();
    CtTextIter end = _pWin->curr_buffer()->end();
    _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Other, "more", [&]() {
        _pWin->curr_buffer()->insert_with_attributes(end, "Plums", {{"scale", "h2"}});
    });
    const std::string expected{"Table of Contents\n• <node 1 h1-1 Fruit:Fruit>\n   • <node 1 h2-1 Pears:Pears>\n   • <node 1 h2-2 Plums:Plums>\nFruit\ntext\nPears\nPlums"};
    for (const int line : {0, 2, 3, 1}) {
        cursor(_pWin->curr_buffer()->get_iter_at_line(line).get_offset() + 1);
        contents();
        EXPECT_EQ(expected, page()) << line;
        EXPECT_EQ(expected, model());
    }
    // The same list again is not a step
    undo();
    EXPECT_EQ("Table of Contents\n• <node 1 h1-1 Fruit:Fruit>\n   • <node 1 h2-1 Pears:Pears>\nFruit\ntext\nPears\nPlums", page());
}

TEST_F(ContentsTest, OfTheSubnodesAndOfTheTree)
{
    contents(CtExporting::CURRENT_NODE_AND_SUBNODES);
    EXPECT_EQ("Table of Contents\n• <node 1 h1-1 Fruit:Fruit>\n   • <node 1 h2-1 Pears:Pears>\n• <node 3:Child>\n   • <node 3 h3-1 Inside:Inside>\nFruit\ntext\nPears\n", page());
    go(2);
    contents(CtExporting::ALL_TREE);
    EXPECT_EQ("Table of Contents\n• <node 1:page>\n   • <node 1 h1-1 Fruit:Fruit>\n      • <node 1 h2-1 Pears:Pears>\n   • <node 3:Child>\n      • <node 3 h3-1 Inside:Inside>\n• <node 2:Other>", page());
}

// A level that the page does not have takes no room
TEST_F(ContentsTest, LevelsThatAreNotUsed)
{
    write(1, {{"", ""}, {"A", "h1"}, {"B", "h2"}, {"C", "h5"}, {"D", "h6"}, {"E", "h2"}});
    cursor(0);
    contents();
    std::string indents;
    for (int line = 1; line <= 5; ++line) {
        CtTextIter iter = _pWin->curr_buffer()->get_iter_at_line(line);
        while (' ' == iter.get_char()) (void)iter.forward_char();
        indents += std::to_string(iter.get_line_offset()) + " ";
    }
    EXPECT_EQ("0 3 6 9 3 ", indents);
}

TEST_F(ContentsTest, InTheMiddleOfALineAndWithoutHeadings)
{
    cursor(9); // te|xt
    contents();
    EXPECT_EQ("\nFruit\nte\nTable of Contents\n• <node 1 h1-1 Fruit:Fruit>\n   • <node 1 h2-1 Pears:Pears>\nxt\nPears\n", page());
    go(2);
    contents();
    EXPECT_EQ("", page());
}

// CherryTree puts arrows beside the headings
TEST_F(ContentsTest, TakesAwayTheArrows)
{
    const auto f_arrows = [&](const int64_t id) { return get_objects(buffer(id), 0, buffer(id)->get_char_count()).size(); };
    for (const int64_t id : {3, 1}) {
        go(id);
        _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Other, "arrows", [&]() {
            CtWidgetDesc arrow = CtImageAnchor::make_desc("h1-1");
            (void)insertObject(buffer(id), buffer(id)->get_iter_at_line(1), arrow);
            (void)insertObject(buffer(id), buffer(id)->end(), CtImageAnchor::make_desc("mine"));
        });
    }
    EXPECT_EQ(2u, f_arrows(1));
    cursor(0);
    contents();
    EXPECT_EQ(1u, f_arrows(1)); // the anchor of the user
    EXPECT_EQ(2u, f_arrows(3)); // not in the list
    cursor(1);
    contents(CtExporting::CURRENT_NODE_AND_SUBNODES);
    EXPECT_EQ(1u, f_arrows(3));
    EXPECT_EQ(1, _pWin->curr_tree_iter().get_node_id());
}
