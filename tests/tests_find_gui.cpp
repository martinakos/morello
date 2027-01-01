/*
 * tests_find_gui.cpp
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
#include "ct_command_bridge.h"
#include "ct_dialog_widgets.h"
#include "ct_dialogs.h"
#include "ct_node_commands.h"
#include "ct_protected_area.h"
#include "tests_gui_common.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QTreeView>
#include <QPointer>
#include <utility>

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
    // ---- The window
    template<class Widget> Widget* part(const char* name) { return pActions->find_state().pDialog->findChild<Widget*>(name); }
    QTreeView* list() { return part<QTreeView>("matches"); }
    size_t num_matches() { return pActions->find_state().matches.size(); }
    std::string count() { return part<QLabel>("count")->text().toStdString(); }
    // Of a node of the list, or of one of its matches
    QModelIndex row(const int inNode, const int inMatch = -1) {
        const QModelIndex index = list()->model()->index(inNode, 0);
        return inMatch < 0 ? index : list()->model()->index(inMatch, 0, index);
    }
    void tick(const QModelIndex& index, const bool on) { EXPECT_TRUE(list()->model()->setData(index, on ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole)); }
    void write(const char* field, const char* text) {
        part<QComboBox>(field)->lineEdit()->selectAll();
        QTest::keyClicks(part<QComboBox>(field), text); // the field itself never has the focus
    }
    void press_enter(const char* field) { QTest::keyClick(part<QComboBox>(field), Qt::Key_Return); }
    // With the options of the window
    void search_and_replace(const char* text, const char* with) {
        pActions->replace_in_multiple_nodes();
        write("search_for", text);
        press_enter("search_for");
        write("replace_with", with);
        part<QPushButton>("replace_button")->click();
        QApplication::processEvents();
    }
    // Answers the next message, and keeps what it says
    void answer(const QMessageBox::StandardButton button) {
        message.clear();
        CtDialogs::set_no_gui(false);
        QTimer::singleShot(0, pWin, [this, button]() {
            CtDialogs::set_no_gui(true);
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox) return;
            message = pBox->text().toStdString();
            pBox->button(button)->click();
        });
    }

    std::string message;
    CtMainWin* pWin{nullptr};
    CtActions* pActions{nullptr};
    int64_t ids[4];
};

TEST_F(FindGuiTest, OnlyThisNode)
{
    pActions->find_in_selected_node();
    EXPECT_EQ(2, part<CtChoiceBar>("scope")->get_chosen());
    write("search_for", "cat");
    press_enter("search_for");
    EXPECT_EQ(2u, num_matches());
    // and the other ones, with a click
    part<CtChoiceBar>("scope")->get_button(1)->click();
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 3u == num_matches(); }, 2000));
    part<CtChoiceBar>("scope")->get_button(0)->click();
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 5u == num_matches(); }, 2000));
}

TEST_F(FindGuiTest, OnlySomeNodes)
{
    options().str_find = "cat";
    options().only_sel_n_subnodes = true;
    pActions->find_start();
    ASSERT_TRUE(pActions->find_state().pDialog);
    EXPECT_EQ(3u, num_matches());

    // One node is left out
    CtTreeIter iter = node(ids[2]);
    iter.set_node_is_excluded_from_search(true);
    pActions->find_start();
    EXPECT_EQ(2u, num_matches());
    EXPECT_TRUE(pActions->find_state().skippedExcluded);
    options().override_exclusions = true;
    pActions->find_start();
    EXPECT_EQ(3u, num_matches());
    EXPECT_FALSE(pActions->find_state().skippedExcluded);

    // By time
    options().ts_mod_before = {node(ids[0]).get_node_modification_time() - 1000, true};
    pActions->find_start();
    EXPECT_EQ(0u, num_matches());
    EXPECT_NE(std::string::npos, count().find("'cat'")) << count();
}

TEST_F(FindGuiTest, ListOfMatches)
{
    select(ids[1]);
    options().str_find = "cat";
    pActions->find_start();
    ASSERT_TRUE(list());
    const QAbstractItemModel& model = *list()->model();
    ASSERT_EQ(3, model.rowCount()); // the nodes
    EXPECT_EQ("one", row(0).data().toString());
    EXPECT_EQ(2, model.rowCount(row(0)));
    EXPECT_EQ("one  /  three", row(1).data(Qt::ToolTipRole).toString());
    EXPECT_EQ("a cat and a dog", row(1, 0).data().toString());
    EXPECT_EQ("four cats", row(2, 0).data().toString()); // the name is first
    EXPECT_EQ("the last cat", row(2, 1).data().toString());
    EXPECT_TRUE(list()->isExpanded(row(2)));
    EXPECT_FALSE(row(1, 0).data(Qt::CheckStateRole).isValid()); // only to replace
    EXPECT_EQ("two 0-0", where()); // the page moves with a click in the list
    list()->setCurrentIndex(row(1, 0));
    EXPECT_EQ("three 2-5", where());
    list()->setCurrentIndex(row(2)); // a node by itself is not a match
    EXPECT_EQ("three 2-5", where());
    list()->grab(); // it is painted

    // It opens again with the same matches
    pActions->find_state().pDialog->close();
    EXPECT_FALSE(pActions->find_state().pDialog->isVisible());
    select(ids[0]);
    pActions->find_allmatchesdialog_restore();
    EXPECT_TRUE(pActions->find_state().pDialog->isVisible());
    EXPECT_EQ(3, list()->model()->rowCount());
    EXPECT_EQ("cat", part<QComboBox>("search_for")->currentText());
}

TEST_F(FindGuiTest, InTheCellsOfATable)
{
    const auto f_cell = [](const char* cellText) { CtCellContent content; content.textSpans.emplace_back(CtString{cellText}); return content; };
    CtTableRich* pTable = insert_rich_table(pWin, {{f_cell("no"), f_cell("a cat")}, {f_cell("cat"), f_cell("no")}}, 60, 4);
    ASSERT_TRUE(pTable);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    pActions->replace_in_selected_node();
    write("search_for", "cat");
    press_enter("search_for");
    ASSERT_EQ(4, list()->model()->rowCount(row(0)));
    list()->setCurrentIndex(row(0, 1));
    EXPECT_EQ("one 2-5", where());
    EXPECT_EQ(pTable->get_cell_view(0, 1), &pWin->active_text_view());
    list()->setCurrentIndex(row(0, 2));
    EXPECT_EQ(pTable->get_cell_view(1, 0), &pWin->active_text_view());

    // One cell, and the text after the table
    tick(row(0, 0), false);
    tick(row(0, 1), false);
    write("replace_with", "horse");
    part<QPushButton>("replace_button")->click();
    pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pWin->curr_buffer()->get_iter_at_offset(4)));
    ASSERT_TRUE(pTable);
    EXPECT_STREQ("a cat", pTable->get_cell_buffer(0, 1)->get_text().c_str());
    EXPECT_STREQ("horse", pTable->get_cell_buffer(1, 0)->get_text().c_str());
    EXPECT_EQ(0u, text(ids[0]).find("cat "));
    EXPECT_NE(std::string::npos, text(ids[0]).find("horse again"));
    pActions->requested_step_back();
    pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pWin->curr_buffer()->get_iter_at_offset(4)));
    ASSERT_TRUE(pTable);
    EXPECT_STREQ("cat", pTable->get_cell_buffer(1, 0)->get_text().c_str());
    EXPECT_NE(std::string::npos, text(ids[0]).find("Cat again"));
}

TEST_F(FindGuiTest, ReplaceTheOnesWithATick)
{
    pActions->find_in_multiple_nodes_act();
    EXPECT_FALSE(part<QPushButton>("replace_button")->isVisible());
    EXPECT_FALSE(part<QCheckBox>("select_all")->isVisible());
    write("search_for", "cat");
    press_enter("search_for");
    ASSERT_EQ(5u, num_matches());
    // The same list, now with ticks
    part<CtToggleButton>("replace_mode")->click();
    auto pReplace = part<QPushButton>("replace_button");
    EXPECT_TRUE(pReplace->isVisible());
    EXPECT_EQ("Replace 5 Matches", pReplace->text());
    write("replace_with", "catcat");
    EXPECT_EQ("Replace 5 Matches", pReplace->text());
    list()->grab();
    // None, and all of them again
    auto pAll = part<QCheckBox>("select_all");
    ASSERT_TRUE(pAll->isVisible());
    EXPECT_EQ(Qt::Checked, pAll->checkState());
    pAll->click();
    EXPECT_EQ(Qt::Unchecked, pAll->checkState());
    EXPECT_EQ(Qt::Unchecked, row(0).data(Qt::CheckStateRole).toInt());
    EXPECT_EQ(Qt::Unchecked, row(2, 1).data(Qt::CheckStateRole).toInt());
    EXPECT_FALSE(pReplace->isEnabled());
    pAll->click();
    EXPECT_EQ(Qt::Checked, row(0, 1).data(Qt::CheckStateRole).toInt());
    EXPECT_EQ("Replace 5 Matches", pReplace->text());
    // Without a whole node, and without one match of another one
    tick(row(1), false);
    EXPECT_EQ(Qt::Unchecked, row(1, 0).data(Qt::CheckStateRole).toInt());
    tick(row(0, 1), false);
    EXPECT_EQ(Qt::PartiallyChecked, row(0).data(Qt::CheckStateRole).toInt());
    EXPECT_EQ("Replace 3 Matches", pReplace->text());
    EXPECT_EQ(Qt::PartiallyChecked, pAll->checkState());
    // Enter in the new text neither replaces nor puts the ticks back
    press_enter("replace_with");
    EXPECT_EQ("Replace 3 Matches", pReplace->text());
    EXPECT_EQ("cat in one, Cat again", text(ids[0]));
    pReplace->click();
    EXPECT_EQ("catcat in one, Cat again", text(ids[0]));
    EXPECT_EQ("a cat and a dog", text(ids[2]));
    EXPECT_EQ("the last catcat", text(ids[3]));
    EXPECT_STREQ("four catcats", node(ids[3]).get_node_name().c_str());
    // What there is now, and nothing of it is replaced by mistake
    EXPECT_NE(std::string::npos, count().find("3")) << count();
    EXPECT_FALSE(pReplace->isEnabled());
    EXPECT_EQ("catcat", pWin->get_ct_config()->latestReplaces.front().raw());
    // One undo
    pActions->requested_step_back();
    EXPECT_EQ("cat in one, Cat again", text(ids[0]));
    EXPECT_EQ("the last cat", text(ids[3]));
    EXPECT_STREQ("four cats", node(ids[3]).get_node_name().c_str());
}

TEST_F(FindGuiTest, ReplaceWithNothingAsksFirst)
{
    pActions->replace_in_multiple_nodes();
    write("search_for", "cat ");
    press_enter("search_for");
    ASSERT_EQ(3u, num_matches());
    answer(QMessageBox::No);
    part<QPushButton>("replace_button")->click();
    EXPECT_FALSE(message.empty());
    EXPECT_EQ("a cat and a dog", text(ids[2]));
    answer(QMessageBox::Yes);
    part<QPushButton>("replace_button")->click();
    EXPECT_EQ("a and a dog", text(ids[2]));
}

// The user went on writing after the search
TEST_F(FindGuiTest, ReplaceInAPageThatChanged)
{
    pActions->replace_in_multiple_nodes();
    write("search_for", "cat");
    press_enter("search_for");
    write("replace_with", "horse");
    pWin->curr_buffer()->insert(pWin->curr_buffer()->begin(), "my ");
    pWin->text_undo_point(pWin->get_text_view());
    answer(QMessageBox::Ok);
    part<QPushButton>("replace_button")->click();
    EXPECT_FALSE(message.empty());
    EXPECT_EQ("my cat in one, Cat again", text(ids[0]));
    EXPECT_EQ("the last cat", text(ids[3]));
    // The list is new, and now it can
    EXPECT_EQ("Replace 5 Matches", part<QPushButton>("replace_button")->text());
    part<QPushButton>("replace_button")->click();
    EXPECT_EQ("my horse in one, horse again", text(ids[0]));
    EXPECT_EQ("the last horse", text(ids[3]));
}

TEST_F(FindGuiTest, ReplaceAllIsOneStep)
{
    pWin->update_window_save_not_needed();
    pWin->text_undo_point(pWin->get_text_view());
    search_and_replace("cat", "horse");
    EXPECT_EQ("horse in one, horse again", text(ids[0]));
    EXPECT_EQ("a horse and a dog", text(ids[2]));
    EXPECT_EQ("the last horse", text(ids[3]));
    EXPECT_STREQ("four horses", node(ids[3]).get_node_name().c_str());
    EXPECT_TRUE(pWin->get_file_save_needed());
    EXPECT_EQ(0u, num_matches()); // no cat is left
    EXPECT_NE(std::string::npos, count().find("5")) << count();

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
    search_and_replace("cat", "horse");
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
    pActions->replace_in_multiple_nodes();
    write("search_for", "cat");
    press_enter("search_for");
    EXPECT_FALSE(row(1, 0).data(Qt::CheckStateRole).isValid());
    EXPECT_FALSE(list()->model()->setData(row(1), Qt::Checked, Qt::CheckStateRole));
    EXPECT_EQ("Replace 4 Matches", part<QPushButton>("replace_button")->text());
    write("replace_with", "horse");
    part<QPushButton>("replace_button")->click();
    EXPECT_EQ("a cat and a dog", text(ids[2]));
    EXPECT_EQ("the last horse", text(ids[3]));
    EXPECT_EQ(1u, num_matches());
}

TEST_F(FindGuiTest, SearchDialog)
{
    pWin->curr_buffer()->select_range(pWin->curr_buffer()->get_iter_at_offset(12), pWin->curr_buffer()->get_iter_at_offset(15));
    pActions->find_in_multiple_nodes_act();
    QDialog* pDialog = pActions->find_state().pDialog;
    ASSERT_TRUE(pDialog);
    EXPECT_EQ("Cat", part<QComboBox>("search_for")->currentText()); // the selected text
    EXPECT_EQ(0u, num_matches()); // nothing until it is asked for
    auto pSearch = part<QPushButton>("search_button");
    part<QComboBox>("search_for")->setEditText("");
    EXPECT_FALSE(pSearch->isEnabled());
    write("search_for", "^(a|the)");
    part<CtToggleButton>("reg_exp")->click();
    EXPECT_FALSE(part<CtToggleButton>("whole_word")->isEnabled());
    pSearch->click();
    EXPECT_EQ(2u, num_matches());
    EXPECT_STREQ("^(a|the)", pWin->get_ct_config()->latestSearches.front().c_str());

    // The match on the screen is selected in the page, and it is not a new text to search
    list()->setCurrentIndex(row(0, 0));
    EXPECT_EQ("three 0-1", where());
    pActions->replace_in_multiple_nodes();
    EXPECT_EQ("^(a|the)", part<QComboBox>("search_for")->currentText());
    EXPECT_TRUE(part<CtToggleButton>("replace_mode")->isChecked());
    EXPECT_EQ(2u, num_matches());
    EXPECT_EQ("Replace 2 Matches", part<QPushButton>("replace_button")->text());

    // Another text: the list is not of it until Enter
    write("search_for", "dog");
    EXPECT_FALSE(list()->isEnabled());
    EXPECT_FALSE(part<QPushButton>("replace_button")->isEnabled());
    press_enter("search_for");
    EXPECT_TRUE(list()->isEnabled());
    EXPECT_EQ(1u, num_matches());

    // Closed and opened again: the matches are there for the same text, and not for another one
    pDialog->close();
    pActions->find_in_multiple_nodes_act();
    EXPECT_TRUE(list()->isEnabled());
    EXPECT_EQ(1, list()->model()->rowCount());
    pDialog->close();
    pActions->find_in_multiple_nodes_act("cat");
    EXPECT_EQ(0, list()->model()->rowCount());
    EXPECT_EQ("", count());
}

// To see more of the matches
TEST_F(FindGuiTest, SearchDialogCanBeMaximized)
{
    pActions->find_in_multiple_nodes_act("cat");
    QDialog* pDialog = pActions->find_state().pDialog;
    ASSERT_TRUE(pDialog);
    EXPECT_TRUE(pDialog->windowFlags().testFlag(Qt::WindowMaximizeButtonHint));
    EXPECT_EQ(pWin->windowHandle(), pDialog->windowHandle()->transientParent()); // it stays in front of it
    const QSize before = pDialog->size();
    const int listHeight = list()->height();
    pDialog->showMaximized();
    EXPECT_TRUE(QTest::qWaitFor([&]() { return list()->height() > listHeight and pDialog->width() > before.width(); }, 2000));

    // Closed and opened again: it is still maximized, and it has its normal size to go back to
    pDialog->close();
    pActions->find_in_multiple_nodes_act("cat");
    EXPECT_TRUE(pDialog->isMaximized());
    pDialog->showNormal();
    EXPECT_TRUE(QTest::qWaitFor([&]() { return pDialog->size() == before; }, 2000));

    pDialog->showMinimized();
    pActions->find_in_multiple_nodes_act("cat");
    EXPECT_FALSE(pDialog->isMinimized());
    EXPECT_TRUE(pDialog->isVisible());
}

TEST_F(FindGuiTest, Filters)
{
    pActions->find_in_multiple_nodes_act();
    auto pButton = part<CtToggleButton>("filters_button");
    auto pFilters = part<QWidget>("filters");
    EXPECT_FALSE(pFilters->isVisible());
    pButton->click();
    EXPECT_TRUE(pFilters->isVisible());
    write("search_for", "cat");
    press_enter("search_for");
    EXPECT_EQ(5u, num_matches());
    part<QCheckBox>("node_names")->click(); // it searches again by itself
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 4u == num_matches(); }, 2000));
    EXPECT_EQ("Filters (1)", pButton->text());
    part<QComboBox>("created")->setCurrentIndex(2); // before now
    EXPECT_EQ("Filters (2)", pButton->text());
    EXPECT_TRUE(options().ts_cre_before.on or QTest::qWaitFor([this]() { return options().ts_cre_before.on; }, 2000));
    EXPECT_FALSE(options().ts_cre_after.on);

    // The next time they are in sight
    pActions->find_state().pDialog->close();
    pActions->find_in_multiple_nodes_act();
    EXPECT_TRUE(pFilters->isVisible());
    EXPECT_FALSE(part<QCheckBox>("node_names")->isChecked());
    // Nowhere to look in
    for (const char* name : {"node_content", "canvases", "image_texts"}) part<QCheckBox>(name)->setChecked(false);
    EXPECT_FALSE(part<QPushButton>("search_button")->isEnabled());
}

// The keys that open the window work inside of it too
TEST_F(FindGuiTest, KeysInTheWindow)
{
    pActions->find_in_multiple_nodes_act();
    QDialog* const pDialog = pActions->find_state().pDialog;
    ASSERT_TRUE(QTest::qWaitFor([pDialog]() { return pDialog->isActiveWindow(); }, 2000));
    auto pField = part<QComboBox>("search_for");
    EXPECT_EQ(pField, QApplication::focusWidget());
    write("search_for", "cat");
    QTest::keyClick(pField, Qt::Key_H, Qt::ControlModifier | Qt::ShiftModifier);
    EXPECT_TRUE(part<CtToggleButton>("replace_mode")->isChecked());
    EXPECT_EQ("cat", pField->currentText());
    QTest::keyClick(pField, Qt::Key_F, Qt::ControlModifier);
    EXPECT_FALSE(part<CtToggleButton>("replace_mode")->isChecked());
    EXPECT_EQ(2, part<CtChoiceBar>("scope")->get_chosen());
    QTest::keyClick(pField, Qt::Key_Escape);
    EXPECT_FALSE(pDialog->isVisible());
}

// ---- A long search handles the events of the window. Here all of them do, without waiting

// The list shows the matches of before until the new ones are there
TEST_F(FindGuiTest, ListDuringALongSearch)
{
    options().str_find = "cat";
    pActions->find_start();
    const size_t before = num_matches();
    ASSERT_EQ(5u, before);
    list()->expandAll();
    pActions->find_state().busyAfter = 0;
    int numSeen{0};
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        ++numSeen;
        EXPECT_EQ(before, num_matches());
        EXPECT_EQ(3, list()->model()->rowCount());
        EXPECT_FALSE(row(2, 0).data().toString().isEmpty());
        EXPECT_FALSE(list()->grab().isNull());
    });
    timer.start(0);
    options().str_find = "last";
    pActions->find_start();
    timer.stop();
    EXPECT_GT(numSeen, 0);
    EXPECT_EQ(1u, num_matches());
    EXPECT_EQ(1, list()->model()->rowCount());
    EXPECT_FALSE(pActions->find_state().isRunning);
}

TEST_F(FindGuiTest, NodeDeletedDuringASearch)
{
    pActions->find_state().busyAfter = 0;
    options().str_find = "cat";
    QTimer::singleShot(0, pWin, [this]() { pWin->get_command_bridge()->pushNodeCommand(pActions->node_delete_build_command(node(ids[3]))); });
    pActions->find_start();
    EXPECT_EQ(3u, num_matches());
}

TEST_F(FindGuiTest, WindowClosedDuringASearch)
{
    QPointer<CtMainWin> pOther = open_shown(UT::testCtbDocPath);
    CtActions* const pOtherActions = pOther->get_ct_actions();
    CtFindState& state = pOtherActions->find_state();
    pOtherActions->find_options() = {};
    pOtherActions->find_options().str_find = "a";
    state.type = CtFindState::Type::MultipleNodes;
    state.busyAfter = 0;
    pOtherActions->find_start();
    const QPointer<QDialog> pDialog = state.pDialog;
    ASSERT_TRUE(pDialog);
    ASSERT_GT(state.matches.size(), 0u);
    pDialog->close();
    pOther->update_window_save_not_needed();
    bool wasClosed{false};
    QTimer::singleShot(0, pOther, [&]() { wasClosed = pOther->close(); });
    pOtherActions->find_start();
    EXPECT_TRUE(wasClosed);
    ASSERT_TRUE(pOther) << "deleted under its search";
    EXPECT_FALSE(pDialog->isVisible());
    EXPECT_EQ(0u, state.matches.size());
    EXPECT_TRUE(QTest::qWaitFor([&pOther]() { return not pOther; }, 2000)) << "it stays in memory";
}

TEST_F(FindGuiTest, AnotherDocument)
{
    options().str_find = "cat";
    pActions->find_start();
    ASSERT_EQ(5u, num_matches());
    pWin->update_window_save_not_needed();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, "b", ""));
    EXPECT_EQ(0u, num_matches());
    EXPECT_EQ(0, list()->model()->rowCount());
    EXPECT_EQ("", count());
    pActions->find_allmatchesdialog_restore(); // there is none
    EXPECT_EQ(0, list()->model()->rowCount());
    // and in the middle of a search
    options().str_find = "a";
    pActions->find_start();
    ASSERT_GT(num_matches(), 0u);
    pActions->find_state().busyAfter = 0;
    bool wasOpened{false};
    pWin->update_window_save_not_needed();
    QTimer::singleShot(0, pWin, [&]() { wasOpened = pWin->file_open(UT::testCtbDocPath, "b", ""); });
    pActions->find_start();
    EXPECT_TRUE(wasOpened);
    EXPECT_EQ(0u, num_matches());
    EXPECT_EQ(0, list()->model()->rowCount());
    EXPECT_TRUE(part<QComboBox>("search_for")->isEnabled());
    pActions->find_start();
    EXPECT_GT(num_matches(), 0u);
}

// One of the pages is in an area that is locked afterwards: the step of the replacement is gone
TEST_F(FindGuiTest, UndoAfterAReplacementInAnAreaThatIsLocked)
{
    CtTextBufferPtr pBuffer = pWin->curr_buffer();
    pBuffer->place_cursor(pBuffer->end());
    GuiEventSimulator::simulate_text_typed(&pWin->get_text_view(), " and dogs ");
    ASSERT_EQ("cat in one, Cat again and dogs ", text(ids[0]));
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtString error;
    ASSERT_TRUE(areas.protect(node(ids[3]), "swordfish", error)) << error.raw();
    search_and_replace("cat", "elephant");
    const std::string replaced = "elephant in one, elephant again and dogs ";
    ASSERT_EQ(replaced, text(ids[0]));
    ASSERT_TRUE(areas.lock(ids[3], error)) << error.raw();
    // Only the part of the page in the area is gone from the step
    CtCommandBridge& bridge = *pWin->get_command_bridge();
    const auto f_expect = [&](const std::string& expected) {
        EXPECT_EQ(expected, text(ids[0]));
        EXPECT_EQ(expected, bridge.getDocumentModel()->getNodeById(ids[0])->getContent().getText().raw());
        EXPECT_EQ("", text(ids[3]));
    };
    bridge.undo();
    f_expect("cat in one, Cat again and dogs ");
    bridge.undo();
    f_expect("cat in one, Cat again and ");
    bridge.redo();
    bridge.redo();
    f_expect(replaced);
}

TEST_F(FindGuiTest, ReplaceSeveralWords)
{
    int& words = pWin->get_ct_config()->multipleWordsSearchType;
    const int before = std::exchange(words, 1/*all of them*/);
    search_and_replace("dog cat", "X");
    EXPECT_EQ(1u, num_matches());
    EXPECT_EQ("a cat and a dog", text(ids[2]));
    EXPECT_FALSE(part<QPushButton>("replace_button")->isEnabled());
    EXPECT_FALSE(row(0, 0).data(Qt::CheckStateRole).isValid());
    EXPECT_NE(std::string::npos, count().find("All Words")) << count();
    EXPECT_EQ(0u, pActions->find_replace({0u}, "X"));
    EXPECT_EQ("a cat and a dog", text(ids[2]));

    part<CtChoiceBar>("words")->get_button(2/*any of them*/)->click();
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 6u == num_matches(); }, 2000)) << num_matches();
    EXPECT_TRUE(part<QPushButton>("replace_button")->isEnabled());
    part<QPushButton>("replace_button")->click();
    EXPECT_EQ("a X and a X", text(ids[2]));
    EXPECT_EQ("X in one, X again", text(ids[0]));
    words = before;
}
