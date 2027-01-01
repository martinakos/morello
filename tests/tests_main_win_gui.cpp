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
#include "ct_menu.h"
#include "ct_dialogs.h"
#include "ct_storage_control.h"
#include "tests_gui_common.h"
#include "ct_clipboard.h"
#include "ct_image.h"
#include "ct_table_ops.h"
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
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
            _lastMessage = pBox->text().toStdString();
            pBox->button(button)->click();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f_action();
        CtDialogs::set_no_gui(true);
        return numMessages;
    }

    std::string   _lastMessage;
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
    // std::filesystem gives only whole seconds on Windows
    const QDateTime written = QFileInfo{QString::fromStdString(_path.string())}.lastModified();
    const auto f_set = [&](const int msecs) {
        QFile file{QString::fromStdString(_path.string())};
        ASSERT_TRUE(file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly));
        ASSERT_TRUE(file.setFileTime(written.addMSecs(msecs), QFileDevice::FileModificationTime));
    };
    f_set(-1500);
    EXPECT_FALSE(_pWin->get_ct_storage()->is_changed_outside());
    f_set(10000);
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
    CtActions* actions() { return _pWin->get_ct_actions(); }
    // The start of the page
    void show(const char* name) {
        _pWin->get_tree_view().set_cursor_safe(node(name));
        _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
    }
    void cut() {
        show("e");
        actions()->curr_file_anchor = attached();
        actions()->embfile_cut();
        ASSERT_FALSE(attached());
    }
    void paste(const char* name) {
        show(name);
        CtClipboard{_pWin}.paste(_pWin->get_text_view());
    }
    void rename(const char* name) {
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (not pDialog) return;
            pDialog->findChild<QLineEdit*>()->setText(name);
            pDialog->accept();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        actions()->curr_file_anchor = attached();
        actions()->embfile_rename();
        CtDialogs::set_no_gui(true);
        ASSERT_EQ(name, attached()->get_file_name().string());
    }
    // The other program writes the file, and Morello looks at it
    void write_file(const std::string& content) {
        const auto before = std::filesystem::last_write_time(_copy);
        std::ofstream{_copy} << content;
        std::filesystem::last_write_time(_copy, before + std::chrono::seconds{5});
    }
    void change_file(const std::string& content) {
        write_file(content);
        QTest::qWait(CHECK);
    }
    // Closes the document, with this answer to the question about the file. The first question is about the other programs
    bool with_question(const QMessageBox::StandardButton button) {
        int num{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox) return;
            if (QAbstractButton* const pSave = pBox->button(QMessageBox::Save)) return pSave->click();
            if (1 == num++) {
                _lastMessage = pBox->text().toStdString();
                pBox->button(button)->click();
            }
            else pBox->button(QMessageBox::Yes)->click();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        _lastMessage.clear();
        const bool ret = _pWin->file_save_ask_user();
        CtDialogs::set_no_gui(true);
        return ret;
    }
    static constexpr int CHECK{1300}; // two rounds of the timer of the files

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
        std::ofstream file{_copy, std::ios::binary};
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

TEST_F(AttachedFileTest, MovedToAnotherPage)
{
    cut();
    paste("b");
    change_file("second");
    EXPECT_EQ("second", in_page());
    // and back again, with undo: the paste, the change and the cut
    for (int i = 0; i < 3; ++i) actions()->requested_step_back();
    show("e");
    ASSERT_EQ("first", in_page());
    change_file("third");
    EXPECT_EQ("third", in_page());
    EXPECT_EQ("e", _pWin->curr_tree_iter().get_node_name());
}

TEST_F(AttachedFileTest, MovedToACellAndItsPageDeleted)
{
    cut();
    show("b");
    (void)insert_rich_table(_pWin, {{CtCellContent{}, CtCellContent{}}}, 100, 0);
    auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->begin()));
    ASSERT_TRUE(pTable);
    pTable->set_current_row_column(0, 1);
    pTable->grab_focus();
    CtClipboard{_pWin}.paste(pTable->curr_cell_text_view());
    _pWin->get_command_bridge()->endTextEditSession();
    const int64_t nodeId = node("e").get_node_id();
    _pWin->get_command_bridge()->pushNodeCommand(actions()->node_delete_build_command(node("e")));
    ASSERT_FALSE(_pWin->get_tree_store().get_node_from_node_id(nodeId));
    show("d");
    change_file("second");
    show("b");
    const std::vector<PlacedObject> objects = objects_of(_pWin->curr_tree_iter());
    ASSERT_FALSE(objects.empty());
    const auto& embedded = objects.front().desc.richTableData.at(0).at(1).embeddedWidgets;
    ASSERT_EQ(1u, embedded.size());
    EXPECT_EQ("second", CtBase64::decode(embedded[0].getContent()));
}

TEST_F(AttachedFileTest, ClosedAfterItWasMoved)
{
    cut();
    paste("b");
    write_file("second");
    EXPECT_EQ(1, with_answer(QMessageBox::Save, [this]() { EXPECT_TRUE(_pWin->file_save_ask_user()); }));
    show("b");
    EXPECT_EQ("second", in_page());
}

TEST_F(AttachedFileTest, UndoOfTheNewName)
{
    rename("table.txt");
    actions()->requested_step_back();
    ASSERT_EQ("sheet.txt", attached()->get_file_name().string());
    change_file("second");
    EXPECT_EQ("second", in_page());
    actions()->requested_step_back();
    actions()->requested_step_ahead();
    change_file("third");
    EXPECT_EQ("third", in_page());
}

// A file that was attached twice, in the same second
TEST_F(AttachedFileTest, NotAnotherFile)
{
    show("b");
    actions()->object_insert(CtImageEmbFile::make_desc("sheet.txt", "other", 1), "Insert attached file");
    cut();
    int numMessages = with_answer(QMessageBox::Ok, [this]() { change_file("second"); });
    EXPECT_EQ(1, numMessages);
    show("b");
    EXPECT_EQ("other", in_page());
}

// The user is told once, and can still take the file or undo the deletion
TEST_F(AttachedFileTest, Deleted)
{
    actions()->curr_file_anchor = attached();
    actions()->embfile_delete();
    ASSERT_FALSE(attached());
    EXPECT_EQ(1, with_answer(QMessageBox::Ok, [this]() { change_file("second"); QTest::qWait(CHECK); }));
    EXPECT_NE(std::string::npos, _lastMessage.find(fs::to_show(_copy))) << _lastMessage;
    EXPECT_EQ("second", fs::file_get_contents(_copy));
    // the question at the close
    EXPECT_FALSE(with_question(QMessageBox::No));
    EXPECT_NE(std::string::npos, _lastMessage.find(fs::to_show(_copy))) << _lastMessage;
    EXPECT_TRUE(with_question(QMessageBox::Yes));
    actions()->requested_step_back();
    QTest::qWait(CHECK);
    EXPECT_EQ("second", in_page());
}

// The nodes of another document have the same numbers
TEST_F(AttachedFileTest, OpenedInAnotherDocument)
{
    const fs::path other = _path.parent_path() / "other.ctbx";
    ASSERT_TRUE(fs::copy_file(_path, other));
    ASSERT_TRUE(_pWin->file_save(false));
    // yes, the other programs are closed
    const auto f_open = [this](const fs::path& path, const char* name) {
        (void)with_answer(QMessageBox::Yes, [&]() { ASSERT_TRUE(_pWin->file_open(path, name, "")); });
    };
    f_open(other, "b");
    show("b");
    EXPECT_EQ(0, with_answer(QMessageBox::Ok, [this]() { change_file("second"); }));
    EXPECT_EQ("b", _pWin->curr_tree_iter().get_node_name());
    // the first one again, and under another name
    f_open(_path, "e");
    QTest::qWait(CHECK);
    show("e");
    EXPECT_EQ("second", in_page());
    (void)with_answer(QMessageBox::Yes, [this]() { ASSERT_TRUE(_pWin->file_save_as(_path.parent_path() / "again.ctbx")); });
    change_file("third");
    show("e");
    EXPECT_EQ("third", in_page());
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

// ---- Commands from the command line, while windows are open

class CommandLineTest : public MainWinTest, public ::testing::WithParamInterface<std::vector<const char*>>
{
protected:
    void SetUp() override {
        MainWinTest::SetUp();
        const fs::path folder = _path.parent_path();
        ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, folder / "other.ctbx"));
        ASSERT_TRUE(fs::file_set_contents((folder / "damaged.ctbx").string(), "this is not a document"));
        ASSERT_TRUE(fs::file_set_contents((folder / "old.ctd").string(), "<cherrytree/>"));
        QStringList args;
        for (const char* arg : GetParam()) args << arg;
        _request = {args, QString::fromStdString(folder.string())};
        CtDialogs::set_no_gui(false); // as in the program
    }
    void TearDown() override {
        CtDialogs::set_no_gui(true);
        MainWinTest::TearDown();
    }
    // Answers each question and message with Cancel or Ok, and gives their number
    static int num_messages(const std::function<void()>& f_action) {
        int ret{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox) return;
            ++ret;
            pBox->reject();
        });
        timer.start(10);
        f_action();
        return ret;
    }
    CtCliRequest _request;
};

TEST_P(CommandLineTest, TheOpenWindowStillAsks)
{
    EXPECT_EQ(0, num_messages([this]() { (void)_app.run_command_line(_request); })) << "nobody may be there to answer it";
    EXPECT_EQ(1u, _app.get_windows().size());
    EXPECT_FALSE(CtDialogs::get_no_gui());
    type_in(_pWin, "d", "mine ");
    EXPECT_EQ(1, num_messages([this]() { EXPECT_FALSE(_pWin->close()); }));
#ifndef _WIN32
    if (0u == ::getuid()) return; // root writes everything
#endif // !_WIN32
    std::filesystem::permissions(_path.string(), std::filesystem::perms::owner_read);
    EXPECT_EQ(1, num_messages([this]() { EXPECT_FALSE(_pWin->file_save(false)); })) << "a save that fails without a message";
}

// The command arrives while the open window waits for an answer
TEST_P(CommandLineTest, DuringAQuestion)
{
    type_in(_pWin, "d", "mine ");
    bool isRun{false};
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (not pBox) return;
        if (not isRun) {
            isRun = true;
            (void)_app.run_command_line(_request);
            EXPECT_EQ(pBox, QApplication::activeModalWidget());
        }
        else pBox->button(QMessageBox::Save)->click();
    });
    timer.start(10);
    EXPECT_TRUE(_pWin->file_save_ask_user());
    timer.stop();
    EXPECT_TRUE(isRun);
    EXPECT_FALSE(_pWin->get_file_save_needed());
    EXPECT_FALSE(CtDialogs::get_no_gui());
}

INSTANTIATE_TEST_SUITE_P(Commands, CommandLineTest, ::testing::Values(
    std::vector<const char*>{"-x", "out", "other.ctbx"},
    std::vector<const char*>{"-t", "out", "other.ctbx"},
    std::vector<const char*>{"-p", "out", "other.ctbx"},
    std::vector<const char*>{"-t", "out", "missing.ctbx", "damaged.ctbx", "old.ctd"},
    std::vector<const char*>{"-t", "out", "other.ctbx", "damaged.ctbx"},
    std::vector<const char*>{"-t", "other.ctbx/folder", "other.ctbx"}, // it cannot be written there
    std::vector<const char*>{"-x", "other.ctbx/folder", "other.ctbx"},
    std::vector<const char*>{"-p", "other.ctbx/folder", "other.ctbx"},
    std::vector<const char*>{"-i", "1", "--duplicate", "other.ctbx"},
    std::vector<const char*>{"-i", "999999", "--duplicate", "other.ctbx"},
    std::vector<const char*>{"-i", "1", "--duplicate", "damaged.ctbx"}));

// ---- The zoom of the page: what the user looks at stays where it is

class ZoomTest : public MainWinTest
{
protected:
    void SetUp() override {
        MainWinTest::SetUp();
        _rtFont = config()->rtFont;
        _rtResetFontSize = config()->rtResetFontSize;
        config()->rtFont = "Sans 12";
        config()->rtResetFontSize = 12;
        _pWin->update_theme();
        _pWin->setWindowState(Qt::WindowNoState);
        _pWin->resize(900, 700);
        _pWin->show();
        _pWin->get_tree_view().set_cursor_safe(node("d"));
        // lines of all heights, a long table, a picture, and text again
        CtNodeContent content;
        const auto f_lines = [&content](const char* name, const int num) {
            for (int i = 0; i < num; ++i) {
                const CtString line = std::string{name} + std::to_string(i) + (0 == i % 7 ? " and it goes on with many more words, so that it needs several lines of the page, and other ones after each change of the zoom" : "");
                content.append(line, 0 == i % 10 ? std::map<std::string, std::string>{{"scale", "h1"}} : std::map<std::string, std::string>{});
                content.append("\n");
            }
        };
        f_lines("first", 60);
        std::vector<std::vector<CtCellContent>> cells;
        for (int i = 0; i < 40; ++i) {
            cells.emplace_back(2u);
            for (int line = 0; line < 1 + i % 4; ++line) cells.back()[0].textSpans.emplace_back(CtString{"cell" + std::to_string(i) + "_" + std::to_string(line) + "\n"});
        }
        content.append(CtTableOps::make_table(cells, 200));
        content.append("\n");
        f_lines("middle", 30);
        QImage image{300, 400, QImage::Format_RGB32};
        image.fill(Qt::red);
        content.append(CtImagePng::make_desc(CtPixbuf::create(image)));
        content.append("\n");
        f_lines("last", 60);
        _pWin->curr_buffer()->erase(_pWin->curr_buffer()->begin(), _pWin->curr_buffer()->end());
        (void)insertContent(_pWin->curr_buffer(), 0, content);
        _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
        QApplication::processEvents();
        view().finish_layout();
        QApplication::processEvents();
    }
    void TearDown() override {
        config()->rtFont = _rtFont;
        config()->rtResetFontSize = _rtResetFontSize;
        MainWinTest::TearDown();
    }
    CtConfig* config() { return CtConfig::GetCtConfig(); }
    CtTextView& view() { return _pWin->get_text_view(); }
    QScrollBar* bar() { return view().verticalScrollBar(); }
    void wheel(const QPoint& at, const int delta) {
        // as from the system: to the widget that is there, such as a cell
        QWidget* const pChild = view().viewport()->childAt(at);
        const QPoint global = view().viewport()->mapToGlobal(at);
        // and to the one around it when it does nothing with the event, such as the border of a table
        for (QWidget* pTarget = pChild ? pChild : view().viewport(); pTarget; pTarget = pTarget->parentWidget()) {
            QWheelEvent event{QPointF{pTarget->mapFromGlobal(global)}, QPointF{global}, QPoint{}, QPoint{0, delta}, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false};
            QApplication::sendEvent(pTarget, &event);
            if (event.isAccepted() or pTarget == view().viewport()) break;
        }
        QApplication::processEvents();
    }
    // A line of the page, or of a cell, and where a point of it is in the view: its middle, or the one that was chosen.
    // The line can be as high as a table
    struct Line {
        QPointer<CtTextView> pView;
        int offset{0};
        double part{0.5};
        int y(const CtTextView& page) const {
            const QRect rect = pView->get_iter_rect(pView->get_buffer()->get_iter_at_offset(offset));
            return pView->viewport()->mapTo(page.viewport(), QPoint{rect.x(), rect.y() + static_cast<int>(rect.height() * part)}).y();
        }
    };
    Line line_at(const QPoint& at) {
        CtTextView* pView = &view();
        for (QWidget* pWidget = view().viewport()->childAt(at); pWidget and pWidget != view().viewport(); pWidget = pWidget->parentWidget()) {
            if (auto pCell = qobject_cast<CtTextView*>(pWidget)) { pView = pCell; break; }
        }
        const QPoint inView = pView->viewport()->mapFrom(view().viewport(), at);
        const CtTextIter iter = pView->get_iter_at(inView);
        const QRect rect = pView->get_iter_rect(iter);
        return Line{pView, iter.get_offset(), rect.height() > 0 ? std::clamp(static_cast<double>(inView.y() - rect.y()) / rect.height(), 0., 1.) : 0.5};
    }
    CtString _rtFont;
    int      _rtResetFontSize{0};
};

// The line below the pointer, in the text, in a table and beside a picture
TEST_F(ZoomTest, LineBelowThePointerStays)
{
    const int height = view().viewport()->height();
    for (const double part : {0.1, 0.3, 0.45, 0.6, 0.7, 0.9}) {
        for (const int y : {30, height / 2, height - 30}) {
            SCOPED_TRACE(std::to_string(part) + " at " + std::to_string(y));
            _pWin->zoom_text(std::nullopt);
            QApplication::processEvents();
            bar()->setValue(static_cast<int>(bar()->maximum() * part));
            QApplication::processEvents();
            const QPoint at{60, y};
            const Line line = line_at(at);
            const int before = line.y(view());
            for (const int delta : {120, -120}) {
                for (int i = 0; i < 8; ++i) {
                    wheel(at, delta);
                    // a larger line is not in the same place with all its height
                    EXPECT_NEAR(before, line.y(view()), 12) << delta << " " << i;
                }
            }
            if (HasFailure()) return;
        }
    }
}

// The pointer is on the border between two rows of a table, and not on a text
TEST_F(ZoomTest, BorderOfARowStays)
{
    bar()->setValue(static_cast<int>(bar()->maximum() * 0.5));
    QApplication::processEvents();
    const auto f_cell = [this](const QPoint& at) -> CtTextView* {
        for (QWidget* pWidget = view().viewport()->childAt(at); pWidget and pWidget != view().viewport(); pWidget = pWidget->parentWidget()) {
            if (auto pCell = qobject_cast<CtTextView*>(pWidget)) return pCell;
        }
        return nullptr;
    };
    QPoint at{60, 30};
    while (at.y() < 400 and (not view().viewport()->childAt(at) or f_cell(at) or not f_cell(at + QPoint{0, 1}))) ++at.ry();
    CtTextView* const pCell = f_cell(at + QPoint{0, 1});
    ASSERT_TRUE(pCell and not f_cell(at));
    const auto f_top = [&]() { return pCell->mapTo(view().viewport(), QPoint{0, 0}).y(); };
    const int before = f_top();
    for (const int delta : {120, -120}) {
        const double factor = _pWin->get_rt_zoom_scale_factor();
        for (int i = 0; i < 8; ++i) {
            wheel(at, delta);
            EXPECT_NEAR(before, f_top(), 12) << delta << " " << i;
        }
        EXPECT_NE(factor, _pWin->get_rt_zoom_scale_factor());
    }
}

// The pointer is at the last row of a table, and at the end of the line below it, which is as high as the table
TEST_F(ZoomTest, EndOfATableStays)
{
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    CtTextIter ofTable = pBuffer->begin();
    for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
        const CtTextIter iter = pBuffer->get_iter_at_child_anchor(pAnchor);
        if (dynamic_cast<CtTableRich*>(get_anchored_widget(iter))) ofTable = iter;
    }
    const auto f_end = [&]() { return view().get_object_host()->anchor_rect(ofTable).bottom() + 1; };
    const int middle = view().viewport()->height() / 2;
    for (const int below : {-4, -1, 0, 1, 2, 3, 4, 6}) {
        SCOPED_TRACE(below);
        _pWin->zoom_text(std::nullopt);
        QApplication::processEvents();
        bar()->setValue(bar()->value() + static_cast<int>(f_end()) - middle);
        QApplication::processEvents();
        ASSERT_NEAR(middle, f_end(), 1);
        const QPoint at{60, middle + below};
        const Line line = line_at(at);
        const int before = line.y(view());
        for (const int delta : {120, -120}) {
            for (int i = 0; i < 8; ++i) {
                wheel(at, delta);
                EXPECT_NEAR(before, line.y(view()), 12) << delta << " " << i;
                EXPECT_NEAR(middle, f_end(), 20) << delta << " " << i;
            }
        }
    }
}

// The page of a window that was never scrolled stays at its start
TEST_F(ZoomTest, StartOfThePageStays)
{
    bar()->setValue(0);
    for (const int delta : {120, 120, 120, -120, -120, -120, -120}) {
        wheel({60, view().viewport()->height() / 2}, delta);
        EXPECT_EQ(0, bar()->value());
    }
}

// The keys keep the line of the cursor, or the first one when the cursor is not shown
TEST_F(ZoomTest, KeysKeepTheLineOfTheCursor)
{
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    const int offset = static_cast<int>(pBuffer->get_text().find("last20"));
    pBuffer->place_cursor(pBuffer->get_iter_at_offset(offset));
    view().scroll_to(pBuffer->get_iter_at_offset(offset), 0.4);
    QApplication::processEvents();
    const auto f_zoom = [&](const Line& line, const char* what) {
        SCOPED_TRACE(what);
        const int before = line.y(view());
        for (const int key : {Qt::Key_Plus, Qt::Key_Plus, Qt::Key_Plus, Qt::Key_Plus, Qt::Key_Minus, Qt::Key_Minus, Qt::Key_Minus, Qt::Key_Minus, Qt::Key_Minus, Qt::Key_0}) {
            QTest::keyClick(&view(), static_cast<Qt::Key>(key), Qt::ControlModifier);
            QApplication::processEvents();
            EXPECT_NEAR(before, line.y(view()), 12) << key;
        }
    };
    view().setFocus();
    f_zoom(Line{&view(), offset}, "cursor");
    EXPECT_EQ(offset, pBuffer->property_cursor_position());
    bar()->setValue(bar()->maximum() / 3);
    QApplication::processEvents();
    f_zoom(line_at({40, 3}), "first line");
}

// Another window with another document keeps its place too
TEST_F(ZoomTest, TheOtherWindowStays)
{
    CtMainWin* const pOther = open_shown(UT::testCtbDocPath);
    pOther->get_tree_view().set_cursor_safe(pOther->get_tree_store().get_node_from_node_name("d"));
    std::string lines;
    for (int i = 0; i < 300; ++i) lines += "line" + std::to_string(i) + "\n";
    pOther->curr_buffer()->set_text(lines);
    QApplication::processEvents();
    CtTextView& other = pOther->get_text_view();
    other.finish_layout();
    other.verticalScrollBar()->setValue(other.verticalScrollBar()->maximum() / 2);
    QApplication::processEvents();
    const Line line{&other, other.get_iter_at({5, 5}).get_offset()};
    const int before = line.y(other);
    for (int i = 0; i < 6; ++i) wheel({60, 200}, 120);
    EXPECT_NEAR(before, line.y(other), 12);
    close_window(pOther);
}

// A size from the list
TEST_F(ZoomTest, SizeOfTheListKeepsThePlace)
{
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    const int offset = static_cast<int>(pBuffer->get_text().find("last20"));
    pBuffer->place_cursor(pBuffer->get_iter_at_offset(offset));
    for (const int percent : {200, 50, 300, 25, 100}) {
        view().scroll_to(pBuffer->get_iter_at_offset(offset), 0.4);
        QApplication::processEvents();
        const Line line{&view(), offset};
        const int before = line.y(view());
        _pWin->zoom_text_to(percent);
        QApplication::processEvents();
        EXPECT_NEAR(before, line.y(view()), 30) << percent;
    }
}

// The round corner of the page stays where it is, and the text goes below it
TEST_F(ZoomTest, CornerOfThePage)
{
    for (const Qt::LayoutDirection direction : {Qt::LeftToRight, Qt::RightToLeft}) {
        _pWin->setLayoutDirection(direction);
        QApplication::processEvents();
        const bool isMirrored = Qt::RightToLeft == direction;
        QWidget* const pFrame = view().parentWidget();
        EXPECT_EQ(pFrame->height(), view().geometry().bottom() + 1);
        EXPECT_EQ(isMirrored ? 0 : pFrame->width(), isMirrored ? view().geometry().left() : view().geometry().right() + 1);
        // as far from the tree as from the tool strip, and from the border of the window when the tree is not shown
        // (Qt itself moves the parts of a mirrored splitter a little)
        if (not isMirrored) for (const bool withTree : {false, true}) {
            _pWin->get_ct_menu().find_action("toggle_show_tree")->pAction->trigger();
            QApplication::processEvents();
            const QWidget* const pTree = _pWin->get_tree_view().parentWidget();
            ASSERT_EQ(withTree, pTree->isVisible());
            const int ofTree = withTree ? pTree->mapTo(_pWin, QPoint{pTree->width(), 0}).x() : 0;
            EXPECT_EQ(view().y(), view().mapTo(_pWin, QPoint{0, 0}).x() - ofTree) << withTree;
        }
        for (const double part : {0.0, 0.3, 0.31, 0.2, 1.0}) {
            SCOPED_TRACE(std::to_string(direction) + " " + std::to_string(part));
            bar()->setValue(static_cast<int>(bar()->maximum() * part));
            QApplication::processEvents();
            const QImage image = pFrame->grab().toImage();
            const qreal ratio = image.devicePixelRatio();
            // from the corner of the page to its middle
            const auto f_pixel = [&](const int x, const int y) {
                const QPoint corner = isMirrored ? view().geometry().topRight() + QPoint{-x, y} : view().geometry().topLeft() + QPoint{x, y};
                return image.pixelColor((QPointF{corner} * ratio).toPoint());
            };
            const QColor page = view().palette().color(QPalette::Base);
            EXPECT_NE(page, f_pixel(0, 0));
            EXPECT_EQ(page, f_pixel(3, 12));
            EXPECT_NE(page, f_pixel(-1, 30));
            EXPECT_NE(page, f_pixel(30, -1));
        }
    }
    _pWin->setLayoutDirection(Qt::LeftToRight);
    // without it the page has all the place
    config()->pageBorder = false;
    _pWin->update_theme();
    QApplication::processEvents();
    EXPECT_EQ(view().parentWidget()->rect(), view().geometry());
    bar()->setValue(0);
    EXPECT_EQ(view().palette().color(QPalette::Base), view().parentWidget()->grab().toImage().pixelColor(0, 0));
    config()->pageBorder = true;
    _pWin->update_theme();
    QApplication::processEvents();
    EXPECT_GT(view().y(), 0);
}

// A page that is as long as a book: each step of the wheel has to be quick
TEST_F(ZoomTest, LongPage)
{
    std::string lines;
    for (int i = 0; i < 5000; ++i) lines += "line " + std::to_string(i) + " with some more words in it\n";
    _pWin->curr_buffer()->set_text(lines);
    QApplication::processEvents();
    view().finish_layout();
    bar()->setValue(bar()->maximum() / 2);
    QApplication::processEvents();
    const Line line = line_at({60, 300});
    const int before = line.y(view());
    QElapsedTimer timer;
    timer.start();
    for (const int delta : {120, 120, 120, -120, -120, -120}) wheel({60, 300}, delta);
    EXPECT_LT(timer.elapsed() / 6, 1000); // 60 ms on a computer of 2026
    EXPECT_NEAR(before, line.y(view()), 12);
}
