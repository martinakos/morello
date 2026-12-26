/*
 * tests_links_gui.cpp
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

#include "ct_dialogs.h"
#include "ct_node_commands.h"
#include "tests_gui_common.h"
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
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
    const std::vector<std::string> linkEntries{"Edit Link...", "Cut Link", "Copy Link", "Dismiss Link", "Delete Link"};
    const std::vector<std::string> onText = cell_menu(15);
    ASSERT_FALSE(onText.empty());
    for (const std::string& entry : linkEntries) EXPECT_FALSE(vec::exists(onText, entry)) << entry;
    std::vector<std::string> expected = linkEntries; // the ones of the link, and then the ones of the cell
    expected.insert(expected.end(), onText.begin(), onText.end());
    EXPECT_EQ(expected, cell_menu(2));

    struct Case { const char* entry; std::string after; };
    for (const Case& testCase : {Case{"Dismiss Link", "https://a.com one |"}, Case{"Delete Link", " one |"}, Case{"Cut Link", " one |"}}) {
        SCOPED_TRACE(testCase.entry);
        const size_t stepsBefore = steps();
        (void)cell_menu(2, testCase.entry);
        new_step();
        EXPECT_EQ(testCase.after, page());
        EXPECT_EQ(testCase.after, model());
        EXPECT_EQ(stepsBefore + 1, steps());
        undo();
        EXPECT_EQ(before, page());
    }
}
