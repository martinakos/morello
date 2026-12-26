/*
 * tests_find_gui.cpp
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

#include "ct_actions.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_node_commands.h"
#include "tests_gui_common.h"
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>

// Four nodes: "one", with "two" and "three" below it, and "four"
class FindGuiTest : public GuiTest
{
protected:
    void SetUp() override {
        GuiTest::SetUp();
        pWin = new_window();
        pWin->show();
        pActions = pWin->get_ct_actions();
        ids[0] = add_node("one", "cat in one, Cat again", 0);
        ids[1] = add_node("two", "nothing here", ids[0]);
        ids[2] = add_node("three", "a cat and a dog", ids[0]);
        ids[3] = add_node("four cats", "the last cat", 0);
        select(ids[0]);
        options() = {};
        options().iterative_dialog = false;
        pActions->find_state().type = CtFindState::Type::MultipleNodes;
    }
    void TearDown() override {
        close_window(pWin);
        GuiTest::TearDown();
    }
    int64_t add_node(const char* name, const char* text, const int64_t parentId) {
        CtNodeProps props;
        props.name = name;
        CtNodeContent content;
        content.insertText(0, text, {});
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        const int64_t id = pWin->get_tree_store().node_id_get();
        bridge.pushNodeCommand(std::make_unique<AddNodeCommand>(bridge.getDocumentModel().get(), id, parentId, -1, props, content));
        return id;
    }
    CtTreeIter node(const int64_t id) { return pWin->get_tree_store().get_node_from_node_id(id); }
    void select(const int64_t id) {
        pWin->get_tree_view().set_cursor_safe(node(id));
        pWin->get_text_view().setFocus();
        pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
        QApplication::processEvents();
    }
    CtSearchOptions& options() { return pActions->find_options(); }
    // The node, the selected text and its place
    std::string where() {
        const CtTextBufferPtr pBuffer = pWin->active_text_view().get_buffer();
        CtTextIter start, end;
        (void)pBuffer->get_selection_bounds(start, end);
        return ct_format("{} {}-{}", pWin->curr_tree_iter().get_node_name(), start.get_offset(), end.get_offset());
    }
    std::string text(const int64_t id) { return node(id).get_node_text_buffer()->get_text().raw(); }

    CtMainWin* pWin{nullptr};
    CtActions* pActions{nullptr};
    int64_t ids[4];
};

TEST_F(FindGuiTest, NextAndPrevious)
{
    options().str_find = "cat";
    options().all_firstsel_firstall = 1;
    pActions->find_start();
    EXPECT_EQ("one 0-3", where());
    pActions->find_step(false);
    EXPECT_EQ("one 12-15", where());
    pActions->find_step(false);
    EXPECT_EQ("three 2-5", where());
    pActions->find_step(false);
    EXPECT_EQ("four cats 9-12", where());
    pActions->find_step(false); // the name
    EXPECT_EQ(CtFindMatch::Kind::NameAndTags, pActions->find_state().last->kind);
    pActions->find_step(false); // nothing more
    EXPECT_EQ("four cats 9-12", where());
    pActions->find_step(true);
    EXPECT_EQ(CtFindMatch::Kind::Text, pActions->find_state().last->kind);
    pActions->find_step(true);
    EXPECT_EQ("three 2-5", where());
    pActions->find_step(true);
    EXPECT_EQ("one 12-15", where());

    // From where the user puts the cursor
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->get_iter_at_offset(5));
    pActions->find_step(false);
    EXPECT_EQ("one 12-15", where());
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->get_iter_at_offset(5));
    pActions->find_step(true);
    EXPECT_EQ("one 0-3", where());
}

TEST_F(FindGuiTest, OnlyThisNode)
{
    pActions->find_state().type = CtFindState::Type::SingleNode;
    options().str_find = "cat";
    options().all_firstsel_firstall = 2;
    options().direction_fw = false;
    pActions->find_start();
    EXPECT_EQ("one 12-15", where());
    pActions->find_step(false); // in the direction of the search, that is backwards
    EXPECT_EQ("one 0-3", where());
    pActions->find_step(false);
    EXPECT_EQ("one 0-3", where());
    pActions->find_step(true);
    EXPECT_EQ("one 12-15", where());
}

TEST_F(FindGuiTest, OnlySomeNodes)
{
    options().str_find = "cat";
    options().only_sel_n_subnodes = true;
    pActions->find_start();
    ASSERT_TRUE(pActions->find_state().pMatchesDialog);
    EXPECT_EQ(3u, pActions->find_state().matches.size());

    // One node is left out
    CtTreeIter iter = node(ids[2]);
    iter.set_node_is_excluded_from_search(true);
    pActions->find_start();
    EXPECT_EQ(2u, pActions->find_state().matches.size());
    EXPECT_TRUE(pActions->find_state().skippedExcluded);
    options().override_exclusions = true;
    pActions->find_start();
    EXPECT_EQ(3u, pActions->find_state().matches.size());
    EXPECT_FALSE(pActions->find_state().skippedExcluded);

    // By time
    options().ts_mod_before = {node(ids[0]).get_node_modification_time() - 1000, true};
    pActions->find_start();
    EXPECT_TRUE(pActions->find_state().matches.empty());
}

TEST_F(FindGuiTest, ListOfMatches)
{
    select(ids[1]);
    options().str_find = "cat";
    pActions->find_start();
    QDialog* pDialog = pActions->find_state().pMatchesDialog;
    ASSERT_TRUE(pDialog);
    auto pView = pDialog->findChild<QAbstractItemView*>();
    ASSERT_TRUE(pView);
    ASSERT_EQ(5, pView->model()->rowCount());
    EXPECT_EQ("three", pView->model()->index(2, 0).data().toString());
    EXPECT_EQ("a cat and a dog", pView->model()->index(2, 2).data().toString());
    EXPECT_EQ("one  /  three", pView->model()->index(2, 0).data(Qt::ToolTipRole).toString());
    pView->setCurrentIndex(pView->model()->index(2, 0));
    EXPECT_EQ("three 2-5", where());
    // It opens again in the same line
    pDialog->close();
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    ASSERT_FALSE(pActions->find_state().pMatchesDialog);
    select(ids[0]);
    pActions->find_allmatchesdialog_restore();
    pView = pActions->find_state().pMatchesDialog->findChild<QAbstractItemView*>();
    EXPECT_EQ(2, pView->currentIndex().row());
}

TEST_F(FindGuiTest, InTheCellsOfATable)
{
    const auto f_cell = [](const char* cellText) { CtCellContent content; content.textSpans.emplace_back(CtString{cellText}); return content; };
    CtTableRich* pTable = insert_rich_table(pWin, {{f_cell("no"), f_cell("a cat")}, {f_cell("cat"), f_cell("no")}}, 60, 4);
    ASSERT_TRUE(pTable);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    options().str_find = "cat";
    options().str_replace = "horse";
    options().all_firstsel_firstall = 1;
    pActions->find_start();
    EXPECT_EQ("one 0-3", where());
    pActions->find_step(false);
    EXPECT_EQ("one 2-5", where());
    EXPECT_EQ(pTable->get_cell_view(0, 1), &pWin->active_text_view());
    pActions->find_step(false);
    EXPECT_EQ(pTable->get_cell_view(1, 0), &pWin->active_text_view());

    // The one that is shown is replaced, and then the next one
    pActions->find_state().replace = true;
    pActions->replace_step();
    EXPECT_STREQ("horse", pTable->get_cell_buffer(1, 0)->get_text().c_str());
    EXPECT_EQ("one 0-5", where());
    pActions->replace_step();
    EXPECT_EQ("one 13-18", where());
    EXPECT_EQ(&pWin->get_text_view(), &pWin->active_text_view());
    EXPECT_STREQ("a cat", pTable->get_cell_buffer(0, 1)->get_text().c_str());
    pActions->requested_step_back();
    pActions->requested_step_back();
    pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pWin->curr_buffer()->get_iter_at_offset(4)));
    ASSERT_TRUE(pTable);
    EXPECT_STREQ("cat", pTable->get_cell_buffer(1, 0)->get_text().c_str());
    // From a cell to the text that is before the table
    pTable->set_current_row_column(0, 1);
    pTable->grab_focus();
    pTable->curr_cell_text_view().get_buffer()->place_cursor(pTable->curr_cell_text_view().get_buffer()->begin());
    QApplication::processEvents();
    pActions->find_step(true);
    EXPECT_EQ("one 0-3", where());
}

TEST_F(FindGuiTest, ReplaceOneByOne)
{
    pActions->find_state().replace = true;
    options().str_find = "cat";
    options().str_replace = "catcat";
    options().all_firstsel_firstall = 1;
    // The selected text is the first one to be replaced
    pWin->curr_buffer()->select_range(pWin->curr_buffer()->get_iter_at_offset(0), pWin->curr_buffer()->get_iter_at_offset(3));
    pActions->find_start();
    EXPECT_EQ("catcat in one, Cat again", text(ids[0]));
    EXPECT_EQ("one 0-6", where());
    pActions->replace_again();
    EXPECT_EQ("catcat in one, catcat again", text(ids[0]));
    pActions->replace_again();
    EXPECT_EQ("a catcat and a dog", text(ids[2]));
    // Skips one
    options().str_find = "a";
    options().str_replace = "";
    pActions->find_step(false);
    EXPECT_EQ("three 9-10", where());
    pActions->find_step(false);
    EXPECT_EQ("three 13-14", where());
    pActions->replace_step();
    EXPECT_EQ("a catcat and  dog", text(ids[2]));
    pActions->requested_step_back();
    pActions->requested_step_back();
    EXPECT_EQ("a cat and a dog", text(ids[2]));
}

TEST_F(FindGuiTest, ReplaceAllIsOneStep)
{
    pActions->find_state().replace = true;
    options().str_find = "cat";
    options().str_replace = "horse";
    pWin->update_window_save_not_needed();
    pWin->text_undo_point(pWin->get_text_view());
    pActions->find_start();
    EXPECT_EQ("horse in one, horse again", text(ids[0]));
    EXPECT_EQ("a horse and a dog", text(ids[2]));
    EXPECT_EQ("the last horse", text(ids[3]));
    EXPECT_STREQ("four horses", node(ids[3]).get_node_name().c_str());
    EXPECT_TRUE(pWin->get_file_save_needed());
    ASSERT_EQ(5u, pActions->find_state().matches.size());
    EXPECT_EQ(14, pActions->find_state().matches[1].start);

    pActions->requested_step_back();
    EXPECT_EQ("cat in one, Cat again", text(ids[0]));
    EXPECT_EQ("a cat and a dog", text(ids[2]));
    EXPECT_EQ("the last cat", text(ids[3]));
    EXPECT_STREQ("four cats", node(ids[3]).get_node_name().c_str());
    pActions->requested_step_ahead();
    EXPECT_EQ("a horse and a dog", text(ids[2]));
    EXPECT_STREQ("four horses", node(ids[3]).get_node_name().c_str());

    // The keyboard goes on working in the page
    pWin->get_text_view().setFocus();
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    QTest::keyClicks(&pWin->get_text_view(), "xy");
    pWin->text_undo_point(pWin->get_text_view());
    EXPECT_EQ("xyhorse in one, horse again", text(ids[0]));
    pActions->requested_step_back();
    EXPECT_EQ("horse in one, horse again", text(ids[0]));
}

TEST_F(FindGuiTest, ReplaceAllIsInTheFile)
{
    const fs::path path = fs::path{std::string{QDir::tempPath().toUtf8()}} / "find_replace.ctbx";
    ASSERT_TRUE(pWin->file_save_as(path));
    select(ids[1]); // a window without user does not select a node by itself
    pActions->find_state().replace = true;
    options().str_find = "cat";
    options().str_replace = "horse";
    pActions->find_start();
    ASSERT_TRUE(pWin->file_save(false));
    {
        CtMainWin* pOther = new_window();
        ASSERT_TRUE(pOther->file_open(path, "", ""));
        EXPECT_STREQ("a horse and a dog", pOther->get_tree_store().get_node_from_node_id(ids[2]).get_node_text_buffer()->get_text().c_str());
        close_window(pOther);
    }
    // And undone, in pages that are not on the screen
    pActions->requested_step_back();
    ASSERT_TRUE(pWin->file_save(false));
    CtMainWin* pOther = new_window();
    ASSERT_TRUE(pOther->file_open(path, "", ""));
    EXPECT_STREQ("a cat and a dog", pOther->get_tree_store().get_node_from_node_id(ids[2]).get_node_text_buffer()->get_text().c_str());
    EXPECT_STREQ("the last cat", pOther->get_tree_store().get_node_from_node_id(ids[3]).get_node_text_buffer()->get_text().c_str());
    close_window(pOther);
    QFile::remove(QString{path.string().c_str()});
}

TEST_F(FindGuiTest, ReadOnlyNodesStay)
{
    CtTreeIter iter = node(ids[2]);
    iter.set_node_read_only(true);
    pActions->find_state().replace = true;
    options().str_find = "cat";
    options().str_replace = "horse";
    pActions->find_start();
    EXPECT_EQ("a cat and a dog", text(ids[2]));
    EXPECT_EQ("the last horse", text(ids[3]));
    EXPECT_TRUE(pActions->find_state().skippedReadOnly);
    EXPECT_EQ(4u, pActions->find_state().matches.size());
}

TEST_F(FindGuiTest, SearchDialog)
{
    pWin->curr_buffer()->select_range(pWin->curr_buffer()->get_iter_at_offset(12), pWin->curr_buffer()->get_iter_at_offset(15));
    pActions->find_in_multiple_nodes_act();
    QDialog* pDialog = pActions->find_state().pSearchDialog;
    ASSERT_TRUE(pDialog);
    auto pSearch = pDialog->findChild<QComboBox*>("search_for");
    EXPECT_EQ("Cat", pSearch->currentText()); // the selected text
    QPushButton* pOk = pDialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    pSearch->setEditText("");
    EXPECT_FALSE(pOk->isEnabled());
    pSearch->setEditText("^(a|the)");
    pDialog->findChild<QCheckBox*>("reg_exp")->setChecked(true);
    pOk->click();
    QApplication::processEvents();
    EXPECT_EQ(2u, pActions->find_state().matches.size());
    EXPECT_STREQ("^(a|the)", pWin->get_ct_config()->latestSearches.front().c_str());

    // One node, and the window for the next ones
    select(ids[0]);
    options().iterative_dialog = true;
    options().all_firstsel_firstall = 1;
    options().reg_exp = false;
    pActions->replace_in_selected_node();
    pDialog = pActions->find_state().pSearchDialog;
    pDialog->findChild<QComboBox*>("search_for")->setEditText("cat");
    pDialog->findChild<QComboBox*>("replace_with")->setEditText("dog");
    pDialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    QApplication::processEvents();
    EXPECT_EQ("dog in one, Cat again", text(ids[0]));
    QDialog* pIterated = pActions->find_state().pIteratedDialog;
    ASSERT_TRUE(pIterated);
    pIterated->findChild<QPushButton*>("replace")->click();
    EXPECT_EQ("dog in one, dog again", text(ids[0]));
    pIterated->findChild<QPushButton*>("undo")->click();
    EXPECT_EQ("dog in one, Cat again", text(ids[0]));
}
