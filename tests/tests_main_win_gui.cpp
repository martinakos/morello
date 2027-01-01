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
#include "ct_clipboard.h"
#include "ct_image.h"
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <chrono>
#include <QTimer>
#include <filesystem>
#include <fstream>
#include <sqlite3.h>
#include <thread>
#ifndef _WIN32
#include <unistd.h>
#endif // !_WIN32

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
            if (not pBox) return;
            if (not pBox->button(button)) {
                if (QAbstractButton* const pYes = pBox->button(QMessageBox::Yes)) pYes->click(); // another question before it
                return;
            }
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
        set_time(seconds);
    }
    void set_time(const int seconds) {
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

// The document as the window shows it, and nothing of the other version
TEST_F(ChangedOutsideTest, MyChangesAreTheWholeDocument)
{
    CtConfig* const pConfig = CtConfig::GetCtConfig();
    const auto on_scope_exit = scope_guard([pConfig, before = pConfig->backupCopy](void*) { pConfig->backupCopy = before; });
    pConfig->backupCopy = true;
    type_in(_pWin, "d", "mine ");
    (void)_pWin->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "Mine");
    type_in(_pWin, "Mine", "new here ");
    CtMainWin* const pOther = open_document(_path);
    CtActions* const pActions = pOther->get_ct_actions();
    pOther->get_command_bridge()->pushNodeCommand(pActions->node_delete_build_command(pOther->get_tree_store().get_node_from_node_name("d")));
    (void)pActions->node_child_exist_or_create(CtTreeIter{}, "Recipes"); // it has the same number as "Mine"
    type_in(pOther, "Recipes", "new there ");
    ASSERT_TRUE(pOther->file_save(false));
    close_window(pOther);
    set_time(10);

    EXPECT_EQ(1, check(QMessageBox::Save));
    EXPECT_FALSE(_pWin->get_file_save_needed());
    const auto f_names = [](CtMainWin* pWin) {
        std::string ret;
        pWin->get_tree_store().foreach([&ret](CtTreeIter& treeIter) { ret += treeIter.get_node_name().raw() + "|"; return false; });
        return ret;
    };
    const std::string names = f_names(_pWin);
    EXPECT_NE(std::string::npos, names.find("|d|"));
    EXPECT_NE(std::string::npos, names.find("Mine|"));
    CtMainWin* const pSaved = open_document(_path);
    EXPECT_EQ(names, f_names(pSaved));
    close_window(pSaved);
    EXPECT_EQ(0u, text_in_file("d").find("mine "));
    EXPECT_EQ(0u, text_in_file("Mine").find("new here "));
    EXPECT_EQ(0, check(QMessageBox::Cancel));

    // and the other version is the newest backup
    std::string backup;
    CtStorageControl::get_first_backup_file_or_dir(backup, _path.string(), pConfig);
    ASSERT_TRUE(QTest::qWaitFor([&backup]() { return fs::is_regular_file(backup); }, 5000));
    const fs::path copy = fs::path{_dir.path().toStdString()} / "copy.ctbx";
    ASSERT_TRUE(fs::copy_file(backup, copy));
    CtMainWin* const pBackup = open_document(copy);
    EXPECT_NE(std::string::npos, f_names(pBackup).find("Recipes|"));
    close_window(pBackup);
}

// The save does not wait for the check of the time
TEST_F(ChangedOutsideTest, SaveAsksBefore)
{
    type_in(_pWin, "d", "mine ");
    change_outside("theirs ", 0);
    EXPECT_EQ(1, with_answer(QMessageBox::Cancel, [this]() { EXPECT_FALSE(_pWin->file_save(false)); }));
    EXPECT_NE(0u, text_in_file("d").find("mine "));
    EXPECT_EQ(0u, text_in_file("e").find("theirs "));
    EXPECT_TRUE(_pWin->get_file_save_needed());
    // nobody is there to answer the autosave
    EXPECT_EQ(0, with_answer(QMessageBox::Save, [this]() { _pWin->file_autosave_due(); }));
    EXPECT_NE(0u, text_in_file("d").find("mine "));
    // and it asks each time that the user saves
    EXPECT_EQ(1, with_answer(QMessageBox::Save, [this]() { EXPECT_TRUE(_pWin->file_save(false)); }));
    EXPECT_EQ(0u, text_in_file("d").find("mine "));
    EXPECT_FALSE(_pWin->get_file_save_needed());
    type_in(_pWin, "d", "more ");
    EXPECT_EQ(0, with_answer(QMessageBox::Cancel, [this]() { EXPECT_TRUE(_pWin->file_save(false)); }));
}

TEST_F(ChangedOutsideTest, AutosaveAfterCancel)
{
    type_in(_pWin, "d", "mine ");
    change_outside("theirs ", 10);
    EXPECT_EQ(1, check(QMessageBox::Cancel));
    _pWin->file_autosave_due();
    EXPECT_NE(0u, text_in_file("d").find("mine "));
    EXPECT_TRUE(_pWin->get_file_save_needed());
}

// An old copy that was put back, or the file of a computer with a clock that is late
TEST_F(ChangedOutsideTest, OlderFile)
{
    type_in(_pWin, "d", "mine ");
    change_outside("theirs ", -3600);
    EXPECT_EQ(1, check(QMessageBox::Cancel));
    EXPECT_EQ(0, check(QMessageBox::Cancel));
}

// A drive that keeps the time in steps of 2 seconds shows another one later
TEST_F(ChangedOutsideTest, RoundedTime)
{
    const auto written = std::filesystem::last_write_time(_path.string());
    std::filesystem::last_write_time(_path.string(), written - std::chrono::milliseconds{1500});
    EXPECT_FALSE(_pWin->get_ct_storage()->is_changed_outside());
    std::filesystem::last_write_time(_path.string(), written + std::chrono::seconds{10});
    EXPECT_TRUE(_pWin->get_ct_storage()->is_changed_outside());
}

// The other program is in the middle of its writing when the user saves
TEST_F(ChangedOutsideTest, SaveDuringTheChange)
{
    type_in(_pWin, "d", "mine ");
    sqlite3* pDb{nullptr};
    ASSERT_EQ(SQLITE_OK, sqlite3_open(_path.string().c_str(), &pDb));
    ASSERT_EQ(SQLITE_OK, sqlite3_exec(pDb, "BEGIN IMMEDIATE; UPDATE node SET name='theirs' WHERE name='e'", nullptr, nullptr, nullptr));
    EXPECT_FALSE(_pWin->file_save(false));
    ASSERT_EQ(SQLITE_OK, sqlite3_exec(pDb, "COMMIT", nullptr, nullptr, nullptr));
    sqlite3_close(pDb);
    EXPECT_EQ(0, check(QMessageBox::Cancel)); // it may still write
    QTest::qWait(1100);
    EXPECT_EQ(1, check(QMessageBox::Cancel));
    CtMainWin* const pSaved = open_document(_path);
    EXPECT_TRUE(pSaved->get_tree_store().get_node_from_node_name("theirs"));
    close_window(pSaved);
}

// ---- Attached files that another program changes

class AttachedFileTest : public MainWinTest
{
protected:
    void SetUp() override {
        MainWinTest::SetUp();
        _pWin->get_tree_view().set_cursor_safe(node("e"));
        _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
        CtActions* const pActions = _pWin->get_ct_actions();
        pActions->object_insert(CtImageEmbFile::make_desc("sheet.txt", "first", 1), "Insert attached file");
        pActions->curr_file_anchor = attached();
        ASSERT_TRUE(attached());
        pActions->embfile_open();
        _copy = _pWin->get_ct_tmp()->getHiddenFilePath(std::to_string(node("e").get_node_id()) + "-1-" +
                                                       std::to_string(QCoreApplication::applicationPid()) + "-sheet.txt").string();
        ASSERT_TRUE(fs::is_regular_file(_copy));
    }
    CtImageEmbFile* attached() { return dynamic_cast<CtImageEmbFile*>(get_anchored_widget(_pWin->curr_buffer()->begin())); }
    std::string in_page() { return attached() ? attached()->get_raw_blob() : "no attached file"; }

    std::string _copy;
};

// The second part comes in the same second as the first one
TEST_F(AttachedFileTest, WrittenTwiceInOneSecond)
{
    using namespace std::chrono;
    const auto second = time_point_cast<seconds>(std::filesystem::last_write_time(_copy)) + seconds{1};
    QTest::qWait(1100);
    std::ofstream{_copy} << "half";
    std::filesystem::last_write_time(_copy, second + milliseconds{100});
    QTest::qWait(1300);
    std::ofstream{_copy} << "half and the rest";
    std::filesystem::last_write_time(_copy, second + milliseconds{600});
    QTest::qWait(1300);
    EXPECT_EQ("half and the rest", in_page());
}

TEST_F(AttachedFileTest, TakenWhenItIsComplete)
{
    std::string whole;
    {
        std::ofstream file{_copy};
        for (int i = 0; i < 20; ++i) {
            const std::string part = "part " + std::to_string(i) + "\n";
            whole += part;
            file << part << std::flush;
            QTest::qWait(100);
            ASSERT_EQ("first", in_page());
        }
    }
    QTest::qWait(1700);
    EXPECT_EQ(whole, in_page());
}

// Closing does not take a half of it either
TEST_F(AttachedFileTest, ClosedWhileItIsWritten)
{
    std::ofstream{_copy} << "half";
    std::thread otherProgram{[this]() {
        std::this_thread::sleep_for(std::chrono::milliseconds{300});
        std::ofstream{_copy, std::ios::app} << " and the rest";
    }};
    EXPECT_EQ(1, with_answer(QMessageBox::Save, [this]() { EXPECT_TRUE(_pWin->file_save_ask_user()); }));
    otherProgram.join();
    EXPECT_EQ("half and the rest", in_page());
}

#ifndef _WIN32
// The user is told, and the program goes on
TEST_F(AttachedFileTest, FileThatCannotBeRead)
{
    const std::string file = (fs::path{_dir.path().toStdString()} / "closed.txt").string();
    std::ofstream{file} << "text";
    std::filesystem::permissions(file, std::filesystem::perms::none);
    if (0u == ::getuid()) GTEST_SKIP() << "root reads everything";
    CtActions* const pActions = _pWin->get_ct_actions();
    EXPECT_EQ(1, with_answer(QMessageBox::Ok, [&]() { EXPECT_NO_THROW(EXPECT_FALSE(pActions->embfile_desc_from_path(file))); }));
    EXPECT_EQ(1, with_answer(QMessageBox::Ok, [&]() { EXPECT_NO_THROW(EXPECT_FALSE(pActions->embfile_desc_from_path(file + " is gone"))); }));
    // also when it is dropped or pasted
    const std::string before = _pWin->curr_buffer()->get_text().raw();
    QMimeData mimeData;
    mimeData.setUrls({QUrl::fromLocalFile(QString::fromStdString(file))});
    EXPECT_EQ(1, with_answer(QMessageBox::Ok, [&]() {
        EXPECT_NO_THROW(CtClipboard{_pWin}.paste_mime(_pWin->get_text_view(), &mimeData));
    }));
    EXPECT_EQ(before, _pWin->curr_buffer()->get_text().raw());
}
#endif // !_WIN32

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
