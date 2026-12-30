/*
 * tests_main_win_gui.cpp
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
#include "ct_dialogs.h"
#include "ct_storage_control.h"
#include "tests_gui_common.h"
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <filesystem>

// A window with a document of its own
class MainWinTest : public GuiTest
{
protected:
    void SetUp() override {
        GuiTest::SetUp();
        _path = fs::path{_dir.path().toStdString()} / "document.ctbx";
        ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, _path));
        _pWin = open_shown(_path);
        ASSERT_TRUE(_pWin->file_save_as(fs::path{_dir.path().toStdString()} / "saved.ctbx"));
        _path = _pWin->get_ct_storage()->get_file_path();
    }
    void TearDown() override {
        if (_pWin) close_window(_pWin);
        GuiTest::TearDown();
    }
    CtTreeIter node(const char* name) { return _pWin->get_tree_store().get_node_from_node_name(name); }
    std::string text(const char* name) { return node(name).get_node_text_buffer()->get_text().raw(); }
    static void type_in(CtMainWin* pWin, const char* name, const char* text) {
        pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_name(name));
        (void)pWin->curr_buffer()->insert(pWin->curr_buffer()->begin(), text);
    }
    // Clicks a button of each message that comes, and gives how many there were
    int with_answer(const QMessageBox::StandardButton button, const std::function<void()>& f_action) {
        int numMessages{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox or not pBox->button(button)) return;
            ++numMessages;
            pBox->button(button)->click();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f_action();
        CtDialogs::set_no_gui(true);
        return numMessages;
    }

    QTemporaryDir _dir;
    fs::path      _path;
    QPointer<CtMainWin> _pWin;
};

// ---- The file of the document, changed by another program

class ChangedOutsideTest : public MainWinTest
{
protected:
    // Another window writes in the file, a number of seconds after now
    void change_outside(const char* text, const int seconds) {
        CtMainWin* const pOther = open_document(_path);
        type_in(pOther, "e", text);
        EXPECT_TRUE(pOther->file_save(false));
        close_window(pOther);
        std::filesystem::last_write_time(_path.string(), std::filesystem::file_time_type::clock::now() + std::chrono::seconds{seconds});
    }
    int check(const QMessageBox::StandardButton button) { return with_answer(button, [this]() { _pWin->mod_time_check(); }); }
    std::string text_in_file(const char* name) {
        CtMainWin* const pOther = open_document(_path);
        const std::string ret = pOther->get_tree_store().get_node_from_node_name(name).get_node_text_buffer()->get_text().raw();
        close_window(pOther);
        return ret;
    }
};

TEST_F(ChangedOutsideTest, WithoutChangesHere)
{
    EXPECT_EQ(0, check(QMessageBox::Cancel));
    change_outside("theirs ", 10);
    EXPECT_EQ(0, check(QMessageBox::Cancel));
    EXPECT_EQ(0u, text("e").find("theirs "));
    EXPECT_FALSE(_pWin->get_file_save_needed());
}

TEST_F(ChangedOutsideTest, WithChangesHere)
{
    type_in(_pWin, "d", "mine ");
    EXPECT_FALSE(text("e").empty()); // a page is read from the file when it is needed
    change_outside("theirs ", 10);
    // nothing now: the question comes again only when the file changes again
    EXPECT_EQ(1, check(QMessageBox::Cancel));
    EXPECT_EQ(0, check(QMessageBox::Cancel));
    EXPECT_EQ(0u, text("d").find("mine "));
    EXPECT_NE(0u, text("e").find("theirs "));
    EXPECT_TRUE(_pWin->get_file_save_needed());
    change_outside("again ", 20);
    EXPECT_EQ(1, check(QMessageBox::Discard)); // loads the file
    EXPECT_EQ(0u, text("e").find("again theirs "));
    EXPECT_NE(0u, text("d").find("mine "));
    EXPECT_FALSE(_pWin->get_file_save_needed());
    EXPECT_EQ(0, check(QMessageBox::Cancel));

    type_in(_pWin, "d", "mine ");
    change_outside("third ", 30);
    EXPECT_EQ(1, check(QMessageBox::Save));
    EXPECT_FALSE(_pWin->get_file_save_needed());
    EXPECT_EQ(0u, text_in_file("d").find("mine "));
    EXPECT_EQ(0, check(QMessageBox::Cancel));
}

// ---- Closing

TEST_F(MainWinTest, ClosingAsksToSave)
{
    type_in(_pWin, "d", "mine ");
    EXPECT_EQ(1, with_answer(QMessageBox::Cancel, [this]() { EXPECT_FALSE(_pWin->close()); }));
    EXPECT_TRUE(_pWin->isVisible());
    EXPECT_TRUE(_pWin->get_file_save_needed());
    EXPECT_EQ(1, with_answer(QMessageBox::Save, [this]() { EXPECT_TRUE(_pWin->close()); }));
    EXPECT_TRUE(QTest::qWaitFor([this]() { return not _pWin; }, 2000));
    _pWin = open_shown(_path);
    EXPECT_EQ(0u, text("d").find("mine "));
    EXPECT_EQ(0, with_answer(QMessageBox::Cancel, [this]() { EXPECT_TRUE(_pWin->close()); })) << "nothing to save";
    EXPECT_TRUE(QTest::qWaitFor([this]() { return not _pWin; }, 2000));
}

TEST_F(MainWinTest, ClosingWithoutSaving)
{
    type_in(_pWin, "d", "mine ");
    EXPECT_EQ(1, with_answer(QMessageBox::Discard, [this]() { EXPECT_TRUE(_pWin->close()); }));
    EXPECT_TRUE(QTest::qWaitFor([this]() { return not _pWin; }, 2000));
    _pWin = open_shown(_path);
    EXPECT_NE(0u, text("d").find("mine "));
}

// ---- Nodes that are dragged in the tree

TEST_F(MainWinTest, DroppedNodes)
{
    using Place = CtTreeView::DropPlace;
    const auto f_drop = [this](const char* moved, const char* target, const Place place, const bool shift = false) {
        _pWin->get_tree_view().signal_node_dropped().emit(node(moved), node(target), place, shift);
    };
    // The nodes of the first level, and the ones below "x"
    CtActions* const pActions = _pWin->get_ct_actions();
    const CtTreeIter top = pActions->node_child_exist_or_create(CtTreeIter{}, "x");
    for (const char* name : {"x1", "x2", "x3"}) (void)pActions->node_child_exist_or_create(top, name);
    const auto f_below = [this](const char* name) {
        std::string ret;
        for (CtTreeIter child = node(name).first_child(); child; ++child) ret += child.get_node_name().raw() + " ";
        return ret;
    };
    EXPECT_EQ("x1 x2 x3 ", f_below("x"));
    f_drop("x3", "x1", Place::Before);
    EXPECT_EQ("x3 x1 x2 ", f_below("x"));
    f_drop("x3", "x1", Place::After);
    EXPECT_EQ("x1 x3 x2 ", f_below("x"));
    f_drop("x1", "x2", Place::Before);
    EXPECT_EQ("x3 x1 x2 ", f_below("x"));
    f_drop("x3", "x2", Place::Into);
    EXPECT_EQ("x1 x2 ", f_below("x"));
    EXPECT_EQ("x3 ", f_below("x2"));
    // not into itself, nor below itself
    f_drop("x", "x3", Place::Into);
    f_drop("x", "x2", Place::After);
    EXPECT_FALSE(node("x").parent());
    // with Shift the page that is shown stays
    _pWin->get_tree_view().set_cursor_safe(node("e"));
    f_drop("x3", "x1", Place::Before, true/*shift*/);
    EXPECT_EQ("e", _pWin->curr_tree_iter().get_node_name().raw());
    for (int i = 0; i < 5; ++i) pActions->requested_step_back();
    EXPECT_EQ("x1 x2 x3 ", f_below("x"));
}
