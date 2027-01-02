/*
 * tests_saving_gui.cpp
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

#include "tests_decimals.h"
#include "tests_gui_common.h"
#include "ct_dialogs.h"
#include "ct_image.h"
#include "ct_imports.h"
#include "ct_node_commands.h"
#include "ct_pref_dlg.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include "ct_table_ops.h"
#include "ct_text_commands.h"
#include "ct_timeline_panel.h"
#include "ct_timeline_storage.h"
#include <QCheckBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <sqlite3.h>
#include <thread>
#ifndef _WIN32
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif // !_WIN32

// Saves that fail, and what they must not lose

namespace {

// The rows of a query, in another connection
std::string query(const fs::path& filepath, const char* sql)
{
    sqlite3* pDb{nullptr};
    EXPECT_EQ(SQLITE_OK, sqlite3_open_v2(filepath.string().c_str(), &pDb, SQLITE_OPEN_READWRITE, nullptr));
    std::string rows;
    const auto f_add = [](void* pRows, int num, char** values, char**) {
        for (int i = 0; i < num; ++i) *static_cast<std::string*>(pRows) += std::string{values[i] ? values[i] : "NULL"} + "|";
        return 0;
    };
    EXPECT_EQ(SQLITE_OK, sqlite3_exec(pDb, sql, f_add, &rows, nullptr)) << sqlite3_errmsg(pDb);
    sqlite3_close(pDb);
    return rows;
}

// Another program that uses a database
class DbLock
{
public:
    DbLock(const fs::path& filepath, const char* begin) {
        EXPECT_EQ(SQLITE_OK, sqlite3_open(filepath.string().c_str(), &_pDb));
        EXPECT_EQ(SQLITE_OK, sqlite3_exec(_pDb, begin, nullptr, nullptr, nullptr)) << sqlite3_errmsg(_pDb);
    }
    ~DbLock() {
        (void)sqlite3_exec(_pDb, "ROLLBACK", nullptr, nullptr, nullptr);
        sqlite3_close(_pDb);
    }
private:
    sqlite3* _pDb{nullptr};
};

const char ALL_ROWS[]{"SELECT node_id, name, txt, level FROM node ORDER BY node_id"};

} // namespace

class SavingTest : public GuiTest
{
protected:
    void SetUp() override {
        _backupCopy = _pConfig->backupCopy;
        _timelineEnabled = _pConfig->timelineEnabled;
        _timelineMaxUseDays = _pConfig->timelineMaxUseDays;
        _pConfig->timelineMaxUseDays = 0;
        _folder = _dir.path().toStdString();
        _path = _folder / "saved.ctbx";
        _pWin = open_document(UT::testCtbDocPath);
        _pWin->get_timeline_panel()->clear();
        ASSERT_TRUE(_pWin->file_save_as(_path));
        save_typed("d", "first ");
    }
    void TearDown() override {
        close_window(_pWin);
        _pConfig->backupCopy = _backupCopy;
        _pConfig->timelineEnabled = _timelineEnabled;
        _pConfig->timelineMaxUseDays = _timelineMaxUseDays;
    }
    void reopen(const fs::path filepath) { ASSERT_TRUE(_pWin->file_open(filepath, "", "", true/*is_reload: the changes are lost*/)); }
    CtTreeIter node(const char* name) { return _pWin->get_tree_store().get_node_from_node_name(name); }
    void type(const char* name, const std::string& text) {
        _pWin->get_tree_view().set_cursor_safe(node(name));
        (void)_pWin->curr_buffer()->insert(_pWin->curr_buffer()->begin(), text);
        _pWin->get_command_bridge()->endTextEditSession();
    }
    void save_typed(const char* name, const std::string& text) {
        type(name, text);
        ASSERT_TRUE(_pWin->file_save(false/*need_vacuum*/));
    }
    bool save(CtString& error, const bool need_vacuum = false) { return _pWin->get_ct_storage()->save(need_vacuum, error); }
    bool save_as(const fs::path& filepath, CtString& error) {
        return static_cast<bool>(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(_pWin, filepath, error, CtExporting::NONESAVEAS)});
    }
    bool opens(const fs::path& filepath) {
        CtMainWin* const pOther = new_window();
        const bool ret = pOther->file_open(filepath, "", "");
        close_window(pOther);
        return ret;
    }
    void protect(const char* name) {
        CtString error;
        ASSERT_TRUE(_pWin->get_protected_areas().protect(node(name), "swordfish", error)) << error.raw();
    }
    int num_files() { return std::distance(std::filesystem::directory_iterator{_folder.string()}, std::filesystem::directory_iterator{}); }
    std::string timeline_in_file() { return query(CtTimelineStorage::get_timeline_file_path(_path), "SELECT action_description FROM timeline"); }
    std::string timeline_in_panel() {
        std::string ret;
        for (const CtTimelineEntry& entry : _pWin->get_timeline_panel()->get_all_entries()) ret += entry.actionDescription + "|";
        return ret;
    }

    CtConfig* const _pConfig{CtConfig::GetCtConfig()};
    QTemporaryDir   _dir;
    fs::path        _folder, _path;
    CtMainWin*      _pWin{nullptr};
    bool            _backupCopy{true}, _timelineEnabled{true};
    int             _timelineMaxUseDays{0};
};

// ---- Protections that were removed, in the document that they were in

class RemovedProtectionTest : public SavingTest
{
protected:
    void SetUp() override {
        SavingTest::SetUp();
        _rootId = node("b").get_node_id();
        _numInside = node("b").get_children_node_ids().size();
        ASSERT_GT(_numInside, 0u);
        protect("b");
        ASSERT_TRUE(_pWin->file_save(false));
        ASSERT_TRUE(fs::copy_file(_path, _other));
        CtString error;
        ASSERT_TRUE(_pWin->get_protected_areas().unprotect(_rootId, "swordfish", error)) << error.raw();
    }
    void expect_area_after_a_save() {
        save_typed("d", "more ");
        reopen(_pWin->get_ct_storage()->get_file_path());
        CtString error;
        EXPECT_TRUE(_pWin->get_protected_areas().unlock(_rootId, "swordfish", error)) << error.raw();
        EXPECT_EQ(_numInside, node("b").get_children_node_ids().size());
        EXPECT_FALSE(node("b").get_node_text_buffer()->get_text().empty());
    }
    const fs::path _other{fs::path{_dir.path().toStdString()} / "other.ctbx"};
    int64_t        _rootId{0};
    size_t         _numInside{0u};
};

TEST_F(RemovedProtectionTest, TheSameDocumentWithoutTheChanges)
{
    reopen(_path);
    expect_area_after_a_save();
}

TEST_F(RemovedProtectionTest, AnotherDocument)
{
    reopen(_other);
    expect_area_after_a_save();
}

TEST_F(RemovedProtectionTest, ExportBeforeTheSave)
{
    CtString error;
    ASSERT_TRUE(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(_pWin, _other, error, CtExporting::ALL_TREE)}) << error.raw();
    EXPECT_EQ("1|", query(_path, "SELECT count(*) FROM protected_area"));
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("0|", query(_path, "SELECT count(*) FROM protected_area")) << "the encrypted copy is still in the document";
}

// ---- A file that cannot be written to the end. The parameter: with backup copies

class FailedSaveTest : public SavingTest, public ::testing::WithParamInterface<bool>
{
protected:
    void SetUp() override {
        SavingTest::SetUp();
        _pConfig->backupCopy = GetParam();
    }
};
INSTANTIATE_TEST_SUITE_P(Backups, FailedSaveTest, ::testing::Bool());

TEST_P(FailedSaveTest, NothingIsWritten)
{
    protect("b");
    type("d", "later ");
    type("e", "later ");
    // the row of the page is deleted before the new one is refused
    node("e").pending_edit_db_node_prop();
    const std::string trigger = "CREATE TRIGGER refuse BEFORE INSERT ON node WHEN NEW.node_id=" + std::to_string(node("e").get_node_id()) +
                                " BEGIN SELECT RAISE(ABORT, 'refused'); END";
    (void)query(_path, trigger.c_str());
    _pWin->get_ct_storage()->note_file();
    const std::string before = query(_path, ALL_ROWS);
    CtString error;
    EXPECT_FALSE(save(error));
    EXPECT_NE(std::string::npos, error.raw().find("refused")) << error.raw();
    EXPECT_TRUE(before == query(_path, ALL_ROWS)) << "the file was changed by a save that failed";
    EXPECT_TRUE(opens(_path));

    (void)query(_path, "DROP TRIGGER refuse");
    _pWin->get_ct_storage()->note_file();
    EXPECT_TRUE(save(error)) << error.raw();
    const std::string after = query(_path, ALL_ROWS);
    EXPECT_NE(before, after);
    EXPECT_EQ("1|", query(_path, "SELECT count(*) FROM protected_area"));
    EXPECT_TRUE(opens(_path));
}

#ifndef _WIN32
namespace {

off_t diskFullAt{0}; // sqlite cannot write after this place of a file

ssize_t pwrite_disk_full(int fd, const void* pData, size_t size, off_t offset)
{
    if (diskFullAt > 0 and offset + static_cast<off_t>(size) > diskFullAt) {
        errno = ENOSPC;
        return -1;
    }
    return ::pwrite(fd, pData, size, offset);
}

void set_pwrite(sqlite3_syscall_ptr pFunction)
{
    sqlite3_vfs* const pVfs = sqlite3_vfs_find(nullptr);
    for (const char* name : {"pwrite", "pwrite64"}) (void)pVfs->xSetSystemCall(pVfs, name, pFunction);
}

} // namespace

TEST_P(FailedSaveTest, DiskFull)
{
    _pConfig->timelineEnabled = false;
    const auto on_scope_exit = scope_guard([](void*) { diskFullAt = 0; set_pwrite(nullptr); });
    set_pwrite(reinterpret_cast<sqlite3_syscall_ptr>(pwrite_disk_full));
    const fs::path copy = _folder / "copy.ctbx";
    ASSERT_TRUE(fs::copy_file(_path, copy));
    type("d", "later ");
    type("e", std::string(3000000, 'z')); // more than sqlite keeps in memory
    node("e").pending_edit_db_node_prop();
    const std::string before = query(_path, ALL_ROWS);
    diskFullAt = static_cast<off_t>(fs::file_size(_path)) + 200000;
    CtString error, errorSaveAs;
    EXPECT_FALSE(save(error));
    EXPECT_FALSE(save_as(copy, errorSaveAs));
    diskFullAt = 0;
    for (const CtString& text : {error, errorSaveAs}) EXPECT_NE(std::string::npos, text.raw().find("full")) << text.raw();
    for (const fs::path& filepath : {_path, copy}) {
        SCOPED_TRACE(filepath.string());
        EXPECT_FALSE(fs::exists(filepath.string() + "-journal"));
        EXPECT_TRUE(before == query(filepath, ALL_ROWS)) << "the file was changed by a save that failed";
        EXPECT_EQ("ok|", query(filepath, "PRAGMA quick_check"));
        EXPECT_TRUE(opens(filepath));
    }
    EXPECT_TRUE(save(error)) << error.raw();
    EXPECT_EQ("ok|", query(_path, "PRAGMA quick_check"));
    EXPECT_NE(std::string::npos, query(_path, ALL_ROWS).find("later "));
    EXPECT_TRUE(opens(_path));
}
#endif // !_WIN32

// ---- A vacuum that fails, after the document was written

#ifndef _WIN32
namespace {

off_t diskSpace{0}; // what sqlite can still write

ssize_t pwrite_disk_space(int fd, const void* pData, size_t size, off_t offset)
{
    if (static_cast<off_t>(size) > diskSpace) {
        errno = ENOSPC;
        return -1;
    }
    diskSpace -= static_cast<off_t>(size);
    return ::pwrite(fd, pData, size, offset);
}

} // namespace

TEST_P(FailedSaveTest, VacuumWithTheDiskFull)
{
    _pConfig->timelineEnabled = false;
    save_typed("e", std::string(3000000, 'z'));
    type("d", "later ");
    QString message;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&message]() {
        auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (not pBox) return;
        message += pBox->text();
        pBox->buttons().at(0)->click();
    });
    timer.start(10);
    {
        const auto on_scope_exit = scope_guard([](void*) { set_pwrite(nullptr); CtDialogs::set_no_gui(true); });
        CtDialogs::set_no_gui(false);
        diskSpace = 1000000; // enough for the changes, and not for the whole document
        set_pwrite(reinterpret_cast<sqlite3_syscall_ptr>(pwrite_disk_space));
        EXPECT_TRUE(_pWin->file_save(true/*need_vacuum*/));
    }
    EXPECT_TRUE(message.contains("was saved") and message.contains("full")) << message.toStdString();
    EXPECT_FALSE(_pWin->get_file_save_needed());
    EXPECT_NE(std::string::npos, query(_path, ALL_ROWS).find("later ")) << "the old document was put back";
    EXPECT_FALSE(fs::exists(_path.string() + "-journal"));
    EXPECT_EQ("ok|", query(_path, "PRAGMA quick_check"));
    EXPECT_TRUE(opens(_path));

    type("d", "last ");
    message.clear();
    EXPECT_TRUE(_pWin->file_save(true/*need_vacuum*/));
    EXPECT_NE(std::string::npos, query(_path, ALL_ROWS).find("last "));
}

// ---- A document that cannot be put back in its place. The parameter: with Save As

namespace {

std::string folderToClose; // it cannot be changed any more once sqlite writes this far in a file

ssize_t pwrite_close_folder(int fd, const void* pData, size_t size, off_t offset)
{
    if (offset < 100000) return ::pwrite(fd, pData, size, offset);
    std::filesystem::permissions(folderToClose, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
    errno = EIO;
    return -1;
}

} // namespace

class NotRestoredTest : public SavingTest, public ::testing::WithParamInterface<bool> {};
INSTANTIATE_TEST_SUITE_P(SaveAs, NotRestoredTest, ::testing::Bool());

TEST_P(NotRestoredTest, TheErrorSaysWhereItIs)
{
    if (0 == ::geteuid()) GTEST_SKIP() << "root can write in every folder";
    _pConfig->timelineEnabled = false;
    _pConfig->backupCopy = true;
    fs::path document = _path;
    if (GetParam()) { // the document that is replaced never leaves its place
        document = _folder / "other.ctbx";
        ASSERT_TRUE(fs::copy_file(_path, document));
    }
    const std::string before = query(document, ALL_ROWS);
    type("d", "later ");
    type("e", std::string(3000000, 'z')); // more than sqlite keeps in memory
    CtString error;
    {
        folderToClose = _folder.string();
        const auto on_scope_exit = scope_guard([](void*) {
            set_pwrite(nullptr);
            std::filesystem::permissions(folderToClose, std::filesystem::perms::owner_all);
        });
        set_pwrite(reinterpret_cast<sqlite3_syscall_ptr>(pwrite_close_folder));
        EXPECT_FALSE(GetParam() ? save_as(document, error) : save(error));
    }
    if (GetParam()) {
        EXPECT_TRUE(before == query(document, ALL_ROWS));
        EXPECT_TRUE(opens(document));
        return;
    }
    const std::string start = (_folder / document.filename().string()).string();
    const size_t pos = error.raw().rfind(start);
    ASSERT_NE(std::string::npos, pos) << error.raw();
    const fs::path copy = error.raw().substr(pos);
    EXPECT_NE(document.string(), copy.string());
    ASSERT_TRUE(fs::is_regular_file(copy)) << error.raw();
    EXPECT_TRUE(before == query(copy, ALL_ROWS));
    EXPECT_TRUE(opens(copy));
}
#endif // !_WIN32

// ---- A file that is not there any more

#ifndef _WIN32 // where a file that is open cannot be moved
TEST_P(FailedSaveTest, FileIsMissing)
{
    const fs::path moved = _folder / "moved.ctbx", rescued = _folder / "rescued.ctbx";
    reopen(_path); // the pages are read when they are needed
    _pConfig->backupCopy = GetParam();
    ASSERT_TRUE(fs::move_file(_path, moved));
    for (const bool need_vacuum : {true, false}) { // the first one without changes
        CtString error;
        EXPECT_FALSE(save(error, need_vacuum));
        EXPECT_NE(std::string::npos, error.raw().find("file is missing")) << error.raw();
        EXPECT_FALSE(fs::exists(_path)) << "a new file was made";
        type("d", "later ");
    }
    // back in its place
    ASSERT_TRUE(fs::move_file(moved, _path));
    EXPECT_TRUE(_pWin->file_save(false));
    EXPECT_NE(std::string::npos, query(_path, ALL_ROWS).find("later "));

    // or lost, and saved in another file
    reopen(_path);
    const std::string before = query(_path, "SELECT count(*) FROM node");
    fs::remove(_path);
    type("d", "rescued ");
    CtString error;
    EXPECT_FALSE(save(error));
    EXPECT_TRUE(save_as(rescued, error)) << error.raw();
    EXPECT_EQ(before, query(rescued, "SELECT count(*) FROM node"));
    EXPECT_NE(std::string::npos, query(rescued, ALL_ROWS).find("rescued "));
    EXPECT_FALSE(fs::exists(_path));
}

// ---- Names as long as the file system accepts

TEST_F(SavingTest, LongName)
{
    const fs::path target = _folder / (std::string(235, 'n') + ".ctbx");
    std::ofstream{target.string(), std::ios::binary} << "another document";
    protect("b");
    ASSERT_TRUE(_pWin->file_save(false)); // the pages of the area have no rows in the file
    CtTreeIter inside = node("b").first_child();
    const CtTextBufferPtr pBuffer = inside.get_node_text_buffer();
    inside.set_node_text_buffer(CtTextBufferPtr{}); // a page that cannot be read
    const int numFiles = num_files();
    CtString error;
    EXPECT_FALSE(save_as(target, error));
    EXPECT_TRUE(fs::exists(target)) << "the file that was there is lost";
    EXPECT_EQ("another document", fs::file_get_contents(target.string()));
    EXPECT_EQ(numFiles, num_files());

    inside.set_node_text_buffer(pBuffer);
    ASSERT_TRUE(_pWin->file_save_as(target));
    type("d", "later ");
    EXPECT_TRUE(save(error)) << error.raw();
    EXPECT_NE(std::string::npos, query(target, ALL_ROWS).find("later "));
}
#endif // !_WIN32

// ---- The version of the format

TEST_F(SavingTest, FormatVersion)
{
    EXPECT_EQ("1|", query(_path, "PRAGMA user_version"));
    EXPECT_EQ(1u, CtStorageSqlite::get_format_version(_path));
    EXPECT_EQ(0u, CtStorageSqlite::get_format_version(UT::testCtbDocPath));
    EXPECT_EQ(0u, CtStorageSqlite::get_format_version(_folder / "nothing.ctbx"));
    // One without a number gets it with the next save
    reopen(UT::testCtbDocPath);
    (void)query(_path, "PRAGMA user_version=0");
    EXPECT_EQ(0u, CtStorageSqlite::get_format_version(_path));
    reopen(_path);
    save_typed("d", "second ");
    EXPECT_EQ(1u, CtStorageSqlite::get_format_version(_path));
    EXPECT_TRUE(opens(_path));
}

TEST_F(SavingTest, DocumentOfANewerVersion)
{
    const fs::path newer = _folder / "newer.ctbx";
    ASSERT_TRUE(fs::copy_file(_path, newer));
    (void)query(newer, "PRAGMA user_version=2");
    const std::string bytes = fs::file_get_contents(newer.string());
    const int numFiles = num_files();
    EXPECT_NE(std::string::npos, CtStorageControl::why_not_supported(newer).raw().find("newer version"));
    EXPECT_FALSE(opens(newer));
    // The document that is open stays, with its changes
    type("d", "typed ");
    EXPECT_FALSE(_pWin->file_open(newer, "", ""));
    EXPECT_EQ(_path, _pWin->get_ct_storage()->get_file_path());
    EXPECT_TRUE(_pWin->get_file_save_needed());
    EXPECT_EQ(0u, _pWin->curr_buffer()->get_text().raw().find("typed first "));
    EXPECT_THROW(_pWin->get_ct_storage()->add_nodes_from_storage(newer, CtTreeIter{}), std::runtime_error);
    // No backup has taken its place
    EXPECT_EQ(bytes, fs::file_get_contents(newer.string()));
    EXPECT_EQ(numFiles, num_files());
}

// Another computer has a newer version, and has saved the document that is open here
TEST_F(SavingTest, OpenDocumentIsSavedByANewerVersion)
{
    type("d", "typed ");
    (void)query(_path, "UPDATE node SET name='new name' WHERE name='e'; PRAGMA user_version=2");
    const std::string bytes = fs::file_get_contents(_path.string());
    CtString error;
    EXPECT_FALSE(save(error));
    EXPECT_FALSE(save_as(_path, error));
    EXPECT_NE(std::string::npos, error.raw().find("newer version")) << error.raw();
    EXPECT_FALSE(_pWin->file_open(_path, "", "", true/*is_reload*/));
    EXPECT_EQ(0u, _pWin->curr_buffer()->get_text().raw().find("typed first "));
    EXPECT_EQ(bytes, fs::file_get_contents(_path.string()));
    // What was typed can go into another file
    EXPECT_TRUE(save_as(_folder / "other.ctbx", error)) << error.raw();
    EXPECT_NE(std::string::npos, query(_folder / "other.ctbx", ALL_ROWS).find("typed first "));
}

// ---- A damaged document, opened from its backup. The parameters: the length of the name, whether the backup is good

class DamagedDocumentTest : public SavingTest
{
protected:
    // Opens the document in another window, with yes to the question about the backup
    bool open_from_backup(const fs::path& filepath) {
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, []() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox) return;
            QAbstractButton* const pYes = pBox->button(QMessageBox::Yes);
            (pYes ? pYes : pBox->buttons().at(0))->click();
        });
        timer.start(10);
        CtMainWin* const pOther = new_window();
        CtDialogs::set_no_gui(false);
        const bool ret = pOther->file_open(filepath, "", "");
        CtDialogs::set_no_gui(true);
        close_window(pOther);
        return ret;
    }
    // The files of the folder with this content
    std::vector<std::string> files_with(const std::string& content) {
        std::vector<std::string> ret;
        for (const auto& entry : std::filesystem::directory_iterator{_folder.string()}) {
            if (content == fs::file_get_contents(entry.path().string())) ret.push_back(entry.path().string());
        }
        return ret;
    }
};
class DamagedDocumentNamesTest : public DamagedDocumentTest, public ::testing::WithParamInterface<std::tuple<int, bool>> {};
#ifndef _WIN32
INSTANTIATE_TEST_SUITE_P(NamesAndBackups, DamagedDocumentNamesTest, ::testing::Combine(::testing::Values(30, 240), ::testing::Bool()));
#else // _WIN32: a long name does not fit in a path
INSTANTIATE_TEST_SUITE_P(NamesAndBackups, DamagedDocumentNamesTest, ::testing::Combine(::testing::Values(30), ::testing::Bool()));
#endif // _WIN32

TEST_P(DamagedDocumentNamesTest, DamagedFileIsKept)
{
    const auto [nameLength, isBackupGood] = GetParam();
    const fs::path document = _folder / (std::string(nameLength - 5, 'n') + ".ctbx");
    _pConfig->backupCopy = true;
    ASSERT_TRUE(_pWin->file_save_as(document));
    save_typed("d", "later ");
    reopen(_path); // the backup is in its place once the document is closed
    std::string backup;
    CtStorageControl::get_first_backup_file_or_dir(backup, document.string(), _pConfig);
    ASSERT_TRUE(fs::is_regular_file(backup));
    if (not isBackupGood) std::ofstream{backup, std::ios::binary | std::ios::trunc} << "damaged backup";
    std::ofstream{document.string(), std::ios::binary | std::ios::trunc} << "damaged document";

    EXPECT_EQ(isBackupGood, open_from_backup(document));
    const std::vector<std::string> damaged = files_with("damaged document");
    ASSERT_EQ(1u, damaged.size()) << "the damaged file is lost";
    EXPECT_TRUE(fs::is_regular_file(document));
    // beside the document that came from the backup, or back in its place
    EXPECT_EQ(isBackupGood, "damaged document" != fs::file_get_contents(document.string()));
    if (isBackupGood) { EXPECT_NE(std::string::npos, query(document, ALL_ROWS).find("first ")); }
}

#ifndef _WIN32
TEST_F(DamagedDocumentTest, FolderThatCannotBeWritten)
{
    if (0 == ::geteuid()) GTEST_SKIP() << "root can write in every folder";
    ASSERT_TRUE(fs::is_regular_file(_path));
    reopen(UT::testCtbDocPath);
    std::ofstream{_path.string(), std::ios::binary | std::ios::trunc} << "damaged document";
    const int numFiles = num_files();
    std::filesystem::permissions(_folder.string(), std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
    EXPECT_FALSE(open_from_backup(_path));
    std::filesystem::permissions(_folder.string(), std::filesystem::perms::owner_all);
    EXPECT_EQ(std::vector<std::string>{_path.string()}, files_with("damaged document"));
    EXPECT_EQ(numFiles, num_files());
}
#endif // !_WIN32

// ---- A timeline file that another program uses

class LockedTimelineTest : public SavingTest
{
protected:
    void SetUp() override {
        _pConfig->timelineEnabled = true;
        SavingTest::SetUp();
        _pConfig->timelineEnabled = true;
        _timeline = CtTimelineStorage::get_timeline_file_path(_path);
        save_typed("b", "ocelot");
        ASSERT_NE(std::string::npos, timeline_in_file().find("ocelot"));
    }
    fs::path _timeline;
};

TEST_F(LockedTimelineTest, WrittenWithTheNextSave)
{
    const std::string before = timeline_in_file();
    {
        DbLock lock{_timeline, "BEGIN IMMEDIATE"};
        save_typed("d", "heron");
        EXPECT_EQ(before, timeline_in_file());
    }
    ASSERT_TRUE(_pWin->file_save(true/*need_vacuum*/)); // without a new entry
    EXPECT_NE(std::string::npos, timeline_in_file().find("heron"));
}

TEST_F(LockedTimelineTest, ProtectedTextDoesNotStay)
{
    protect("b");
    {
        DbLock lock{_timeline, "BEGIN IMMEDIATE"};
        ASSERT_TRUE(_pWin->file_save(false));
        EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
    }
    ASSERT_TRUE(_pWin->file_save(true));
    EXPECT_EQ(std::string::npos, timeline_in_file().find("ocelot"));
}

TEST_F(LockedTimelineTest, ProtectedTextDoesNotStayWithTheTimelineOff)
{
    _pConfig->timelineEnabled = false;
    reopen(_path);
    protect("b");
    {
        DbLock lock{_timeline, "BEGIN IMMEDIATE"};
        ASSERT_TRUE(_pWin->file_save(false));
        EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
    }
    ASSERT_TRUE(_pWin->file_save(true));
    EXPECT_EQ(std::string::npos, timeline_in_file().find("ocelot"));
}

TEST_F(LockedTimelineTest, ProtectedTextIsNotShown)
{
    protect("b");
    ASSERT_TRUE(_pWin->file_save(false));
    // as an older version wrote it
    const std::string old = "INSERT INTO timeline(node_id, timestamp, action_description, action_type) VALUES(" +
                            std::to_string(node("b").get_node_id()) + ", 1000, 'ocelot', 'INS')";
    (void)query(_timeline, old.c_str());
    {
        DbLock lock{_timeline, "BEGIN IMMEDIATE"};
        reopen(_path);
        EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
        EXPECT_EQ(std::string::npos, timeline_in_panel().find("ocelot"));
        EXPECT_NE(std::string::npos, timeline_in_panel().find("first"));
    }
    ASSERT_TRUE(_pWin->file_save(true));
    EXPECT_EQ(std::string::npos, timeline_in_file().find("ocelot"));
}

TEST_F(LockedTimelineTest, HistoryIsKeptWhenItCannotBeRead)
{
    {
        DbLock lock{_timeline, "BEGIN EXCLUSIVE"};
        reopen(_path);
        EXPECT_EQ(std::string::npos, timeline_in_panel().find("ocelot"));
        save_typed("d", "heron");
    }
    EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
    save_typed("e", "stork");
    for (const std::string& entries : {timeline_in_file(), timeline_in_panel()}) {
        size_t last{0u};
        for (const char* text : {"stork", "heron", "ocelot", "first"}) { // the newest is the first one
            const size_t pos = entries.find(text);
            EXPECT_NE(std::string::npos, pos) << text;
            EXPECT_GE(pos, last) << text;
            last = pos;
        }
    }
}

// ---- A timeline file that cannot be read or written

class TimelineFileTest : public LockedTimelineTest
{
protected:
    void SetUp() override {
        LockedTimelineTest::SetUp();
        QObject::connect(&_timer, &QTimer::timeout, [this]() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox) return;
            _messages.push_back(pBox->text().toStdString());
            pBox->accept();
        });
        _timer.start(5);
        CtDialogs::set_no_gui(false); // as in the program
    }
    void TearDown() override {
        CtDialogs::set_no_gui(true);
        LockedTimelineTest::TearDown();
    }
    // The texts of the messages that come, each one answered with Ok
    std::vector<std::string> messages(const std::function<void()>& f_action) {
        _messages.clear();
        f_action();
        return _messages;
    }
    // Opens another one, that has a message of its own
    void close_document() {
        CtDialogs::set_no_gui(true);
        ASSERT_TRUE(_pWin->file_open(UT::testCtbDocPath, "", ""));
        CtDialogs::set_no_gui(false);
    }
    // Written some time ago
    void damage(const std::string& content) {
        ASSERT_TRUE(write_over(_timeline, content));
        std::filesystem::last_write_time(_timeline.string(), std::filesystem::file_time_type::clock::now() - std::chrono::hours{1});
    }
    // The names of the damaged files that were kept
    std::vector<std::string> kept() {
        std::vector<std::string> ret;
        for (const auto& entry : std::filesystem::directory_iterator{_folder.string()}) {
            const std::string filepath = entry.path().generic_string();
            if (0u == filepath.find(_timeline.string() + ".damaged")) ret.push_back(filepath);
        }
        return ret;
    }
    std::string text_in_file(const char* name) { return query(_path, (std::string{"SELECT txt FROM node WHERE name='"} + name + "'").c_str()); }
    void set_writable(const fs::path& filepath, const bool on) {
        using std::filesystem::perms;
        std::filesystem::permissions(filepath.string(), on ? perms::owner_read | perms::owner_write : perms::owner_read);
    }
private:
    QTimer                   _timer;
    std::vector<std::string> _messages;
};

class DamagedTimelineTest : public TimelineFileTest, public ::testing::WithParamInterface<const char*>
{
protected:
    std::string damaged() const {
        const std::string whole = fs::file_get_contents(_timeline.string());
        const std::string kind = GetParam();
        if ("text" == kind) return std::string(5000, 'x');
        if ("half" == kind) return whole.substr(0, whole.size() / 2);
        std::string ret = whole;
        std::fill(ret.begin() + 100, ret.end(), 'x');
        return ret;
    }
};
INSTANTIATE_TEST_SUITE_P(Saving, DamagedTimelineTest, ::testing::Values("text", "half", "only the start is right"));

TEST_P(DamagedTimelineTest, IsKeptAndTold)
{
    close_document();
    const std::string content = damaged();
    damage(content);
    const std::vector<std::string> told = messages([this]() { ASSERT_TRUE(_pWin->file_open(_path, "", "")); });
    ASSERT_EQ(1u, kept().size());
    EXPECT_EQ(content, fs::file_get_contents(kept()[0]));
    ASSERT_EQ(1u, told.size());
    EXPECT_NE(std::string::npos, told[0].find(fs::to_show(kept()[0]))) << told[0];

    // the history goes on in a new file, without other messages
    EXPECT_TRUE(messages([this]() {
        save_typed("d", "heron");
        save_typed("d", "stork");
        close_document();
        ASSERT_TRUE(_pWin->file_open(_path, "", ""));
    }).empty());
    for (const std::string& entries : {timeline_in_file(), timeline_in_panel()}) {
        EXPECT_NE(std::string::npos, entries.find("heron"));
        EXPECT_NE(std::string::npos, entries.find("stork"));
    }
    EXPECT_EQ(1u, kept().size());
}

// The window has the whole history, and the new file gets it
TEST_P(DamagedTimelineTest, WhileTheDocumentIsOpen)
{
#ifdef _WIN32
    // The open file is written over there, not replaced. With the same header, sqlite sees no change and goes on with what it has read
    if (std::string{"only the start is right"} == GetParam()) GTEST_SKIP() << "noticed when the document is opened again";
#endif // _WIN32
    damage(damaged());
    const std::vector<std::string> told = messages([this]() { save_typed("d", "heron"); });
    ASSERT_EQ(1u, kept().size());
    ASSERT_EQ(1u, told.size());
    EXPECT_NE(std::string::npos, told[0].find(fs::to_show(kept()[0]))) << told[0];
    EXPECT_NE(std::string::npos, text_in_file("d").find("heron"));
    EXPECT_NE(std::string::npos, timeline_in_file().find("heron"));
    EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
}

TEST_P(DamagedTimelineTest, WithAProtectedArea)
{
    protect("b");
    ASSERT_TRUE(_pWin->file_save(false));
    for (const bool isOn : {true, false}) {
        SCOPED_TRACE(isOn);
        close_document();
        damage(damaged());
        _pConfig->timelineEnabled = isOn;
        const size_t before = kept().size();
        const std::vector<std::string> told = messages([this]() { ASSERT_TRUE(_pWin->file_open(_path, "", "")); });
        EXPECT_EQ(before + 1u, kept().size());
        ASSERT_EQ(1u, told.size());
        EXPECT_NE(std::string::npos, told[0].find("without encryption")) << told[0];
    }
}

// The history of the open document does not go into the damaged file of the one that is overwritten
TEST_P(DamagedTimelineTest, SaveAsOverItsDocument)
{
    const fs::path other = _folder / "other.ctbx";
    ASSERT_TRUE(fs::copy_file(_path, other));
    const std::string content = damaged();
    const fs::path otherTimeline = CtTimelineStorage::get_timeline_file_path(other);
    ASSERT_TRUE(fs::file_set_contents(otherTimeline.string(), content));
    std::filesystem::last_write_time(otherTimeline.string(), std::filesystem::file_time_type::clock::now() - std::chrono::hours{1});
    const std::vector<std::string> told = messages([&]() { ASSERT_TRUE(_pWin->file_save_as(other)); });
    EXPECT_EQ(1u, told.size());
    EXPECT_NE(std::string::npos, query(otherTimeline, "SELECT action_description FROM timeline").find("ocelot"));
    EXPECT_NE(std::string::npos, timeline_in_panel().find("ocelot"));
}

// Nobody would be told
TEST_P(DamagedTimelineTest, StaysWhenThereIsNoWindow)
{
    close_document();
    const std::string content = damaged();
    damage(content);
    CtDialogs::set_no_gui(true);
    ASSERT_TRUE(opens(_path));
    CtDialogs::set_no_gui(false);
    EXPECT_TRUE(kept().empty());
    EXPECT_EQ(content, fs::file_get_contents(_timeline.string()));
    EXPECT_EQ(1u, messages([this]() { ASSERT_TRUE(_pWin->file_open(_path, "", "")); }).size());
}

// Another program may be in the middle of its writing
TEST_F(TimelineFileTest, HalfWrittenByAnotherProgram)
{
    const std::string whole = fs::file_get_contents(_timeline.string());
    close_document();
    ASSERT_TRUE(write_over(_timeline, whole.substr(0, whole.size() / 2)));
    ASSERT_TRUE(_pWin->file_open(_path, "", ""));
    EXPECT_TRUE(kept().empty());
    ASSERT_TRUE(write_over(_timeline, whole));
    save_typed("d", "heron");
    EXPECT_TRUE(kept().empty());
    EXPECT_NE(std::string::npos, timeline_in_file().find("heron"));
    EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
}

TEST_F(TimelineFileTest, LockedIsToldOnceAndNeverMoved)
{
    const std::string content = fs::file_get_contents(_timeline.string());
    for (const char* begin : {"BEGIN IMMEDIATE", "BEGIN EXCLUSIVE"}) {
        SCOPED_TRACE(begin);
        DbLock lock{_timeline, begin};
        std::vector<std::string> told = messages([this]() { reopen(_path); });
        EXPECT_TRUE(told.empty()); // nothing is lost yet
        told = messages([this]() { save_typed("d", "heron"); save_typed("d", "stork"); });
        EXPECT_EQ("BEGIN IMMEDIATE" == std::string{begin} ? 1u : 0u, told.size()) << "once for each document";
        if (not told.empty()) {
            EXPECT_NE(std::string::npos, told[0].find(fs::to_show(_timeline))) << told[0];
        }
        EXPECT_NE(std::string::npos, text_in_file("d").find("stork"));
        EXPECT_EQ(content, fs::file_get_contents(_timeline.string()));
    }
    EXPECT_TRUE(kept().empty());
    save_typed("e", "crane");
    for (const char* text : {"crane", "stork", "heron", "ocelot"}) EXPECT_NE(std::string::npos, timeline_in_file().find(text)) << text;
}

#ifndef _WIN32
TEST_F(TimelineFileTest, NotWritable)
{
    if (0u == ::getuid()) GTEST_SKIP() << "root writes everything";
    set_writable(_timeline, false);
    reopen(_path);
    const std::vector<std::string> told = messages([this]() { save_typed("d", "heron"); save_typed("d", "stork"); });
    ASSERT_EQ(1u, told.size());
    EXPECT_NE(std::string::npos, told[0].find(fs::to_show(_timeline))) << told[0];
    EXPECT_EQ(std::string::npos, told[0].find("without encryption")) << told[0];
    EXPECT_NE(std::string::npos, text_in_file("d").find("stork"));
    EXPECT_FALSE(_pWin->get_file_save_needed());
    set_writable(_timeline, true);
    save_typed("e", "crane");
    for (const char* text : {"crane", "stork", "heron", "ocelot"}) EXPECT_NE(std::string::npos, timeline_in_file().find(text)) << text;
}

// It cannot even be opened when the document is opened
TEST_F(TimelineFileTest, NotReadable)
{
    if (0u == ::getuid()) GTEST_SKIP() << "root reads everything";
    close_document();
    std::filesystem::permissions(_timeline.string(), std::filesystem::perms::none);
    EXPECT_TRUE(messages([this]() { ASSERT_TRUE(_pWin->file_open(_path, "", "")); }).empty());
    EXPECT_EQ(1u, messages([this]() { save_typed("d", "heron"); save_typed("d", "stork"); }).size());
    set_writable(_timeline, true);
    save_typed("e", "crane");
    for (const char* text : {"crane", "stork", "heron", "ocelot"}) EXPECT_NE(std::string::npos, timeline_in_file().find(text)) << text;
}

// A visit of a page is only in the history: it is written when the document is closed
TEST_F(TimelineFileTest, ToldAtTheClose)
{
    if (0u == ::getuid()) GTEST_SKIP() << "root writes everything";
    set_writable(_timeline, false);
    reopen(_path);
    _pWin->get_timeline_panel()->add_visit(node("e"));
    EXPECT_EQ(1u, messages([this]() { EXPECT_TRUE(_pWin->file_save_ask_user()); }).size());
    // a document that is only read has no history
    set_writable(_path, false);
    reopen(_path);
    _pWin->get_timeline_panel()->add_visit(node("b"));
    EXPECT_TRUE(messages([this]() { EXPECT_TRUE(_pWin->file_save_ask_user()); }).empty());
    set_writable(_path, true);
    set_writable(_timeline, true);
}

// The other program has deleted the file
TEST_F(TimelineFileTest, Deleted)
{
    ASSERT_TRUE(fs::remove(_timeline));
    EXPECT_TRUE(messages([this]() { save_typed("d", "heron"); }).empty());
    ASSERT_TRUE(fs::is_regular_file(_timeline));
    EXPECT_NE(std::string::npos, timeline_in_file().find("heron"));
    EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
}
#endif // !_WIN32

class ProtectedTimelineTest : public TimelineFileTest, public ::testing::WithParamInterface<std::tuple<bool, const char*>> {};
INSTANTIATE_TEST_SUITE_P(Saving, ProtectedTimelineTest, ::testing::Combine(::testing::Bool(), ::testing::Values("BEGIN IMMEDIATE", "BEGIN EXCLUSIVE")));

// The user believes that the text is protected
TEST_P(ProtectedTimelineTest, TheUserIsToldThatTheTextIsStillThere)
{
    _pConfig->timelineEnabled = std::get<0>(GetParam());
    reopen(_path);
    {
        DbLock lock{_timeline, std::get<1>(GetParam())};
        // a message that came before says nothing about the text
        EXPECT_EQ(_pConfig->timelineEnabled ? 1u : 0u, messages([this]() { save_typed("d", "heron"); }).size());
        for (const char* name : {"b", "e"}) {
            SCOPED_TRACE(name);
            protect(name);
            const std::vector<std::string> told = messages([this]() {
                ASSERT_TRUE(_pWin->file_save(false));
                save_typed("d", "stork");
            });
            ASSERT_EQ(1u, told.size());
            EXPECT_NE(std::string::npos, told[0].find(fs::to_show(_timeline))) << told[0];
            EXPECT_NE(std::string::npos, told[0].find("without encryption")) << told[0];
        }
    }
    EXPECT_NE(std::string::npos, timeline_in_file().find("ocelot"));
    EXPECT_TRUE(messages([this]() { save_typed("d", "crane"); }).empty());
    EXPECT_EQ(std::string::npos, timeline_in_file().find("ocelot"));
}

// ---- The timeline is switched on while the document is open

TEST_F(LockedTimelineTest, SwitchedOn)
{
    _pConfig->timelineEnabled = false;
    reopen(_path);
    save_typed("d", "not recorded");
    EXPECT_EQ(std::string::npos, timeline_in_panel().find("ocelot"));
    CtPrefDlg dialog{_pWin};
    auto pEnable = dialog.findChild<QCheckBox*>("timeline_enabled");
    ASSERT_TRUE(pEnable);
    pEnable->setChecked(true);
    EXPECT_NE(std::string::npos, timeline_in_panel().find("ocelot"));
    save_typed("d", "heron");
    // again, with everything there already
    pEnable->setChecked(false);
    pEnable->setChecked(true);
    save_typed("d", "stork");
    const std::string entries = timeline_in_panel();
    EXPECT_EQ(entries.find("ocelot"), entries.rfind("ocelot"));
    EXPECT_EQ(entries, timeline_in_file());
    reopen(_path);
    for (const char* text : {"stork", "heron", "ocelot", "first"}) EXPECT_NE(std::string::npos, timeline_in_panel().find(text)) << text;
    EXPECT_EQ(std::string::npos, timeline_in_panel().find("not recorded"));
}

TEST_F(LockedTimelineTest, SwitchedOnWithoutAFile)
{
    _pConfig->timelineEnabled = false;
    ASSERT_TRUE(_pWin->file_save_as(_folder / "other.ctbx"));
    CtMainWin* const pNew = new_window(); // a document that was never saved
    CtPrefDlg dialog{_pWin};
    dialog.findChild<QCheckBox*>("timeline_enabled")->setChecked(true);
    save_typed("d", "heron");
    _path = _folder / "other.ctbx";
    EXPECT_NE(std::string::npos, timeline_in_file().find("heron"));
    close_window(pNew);
}

// ---- A document that is used on two computers: each one counts its own days of use

TEST_F(LockedTimelineTest, EntriesOfAnotherComputer)
{
    const int useDay = _pConfig->timelineUseDay;
    const auto on_scope_exit = scope_guard([&](void*) { _pConfig->timelineUseDay = useDay; });
    ASSERT_TRUE(_pWin->file_open(UT::testCtbDocPath, "", ""));
    const auto f_entry = [&](const char* description, const int daysAgo, const int day) {
        CtTimelineEntry entry;
        entry.nodeId = 1;
        entry.timestamp = std::time(nullptr) - daysAgo * 24 * 60 * 60 - 60;
        entry.useDay = day;
        entry.actionType = "INS";
        entry.actionDescription = description;
        return entry;
    };
    // the newest first
    ASSERT_TRUE(CtTimelineStorage::open(_path)->writeEntries({f_entry("their new one", 0, 5), f_entry("their later one", 29, 4), f_entry("their old one", 31, 3),
                                                              f_entry("my rare one", 60, 80), f_entry("my old one", 90, 60)}));
    _pConfig->timelineUseDay = 100;
    _pConfig->timelineMaxUseDays = 30;
    ASSERT_TRUE(_pWin->file_open(_path, "", ""));
    save_typed("d", "heron");
    for (const std::string& entries : {timeline_in_panel(), timeline_in_file()}) {
        EXPECT_NE(std::string::npos, entries.find("their new one"));
        EXPECT_NE(std::string::npos, entries.find("their later one"));
        EXPECT_EQ(std::string::npos, entries.find("their old one"));
        EXPECT_NE(std::string::npos, entries.find("my rare one")) << "30 days of use, that are more days of the calendar";
        EXPECT_EQ(std::string::npos, entries.find("my old one"));
    }
}

// ---- A change of only the format. The buffer does not mark it as a change: each command has to

class SavedFormatTest : public SavingTest
{
protected:
    void SetUp() override {
        SavingTest::SetUp();
        _pWin->show();
        _pWin->get_tree_view().set_cursor_safe(node("b"));
        _pWin->curr_buffer()->set_text("hello world");
        QApplication::processEvents();
    }
    void select(const int start, const int end) {
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        pBuffer->select_range(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
    }
    // Between two saves, and then read from the file
    void expect_saved(const char* name, const std::function<void()>& f_change) {
        (void)_pWin->file_save(false/*need_vacuum*/); // false when there is nothing to save
        ASSERT_FALSE(_pWin->get_file_save_needed()) << name;
        const CtNodeContent before = buildContentFromBuffer(_pWin->curr_buffer());
        f_change();
        QApplication::processEvents();
        const CtNodeContent after = buildContentFromBuffer(_pWin->curr_buffer());
        EXPECT_NE(before.toXml(), after.toXml()) << name;
        EXPECT_TRUE(_pWin->get_file_save_needed()) << name;
        EXPECT_TRUE(_pWin->file_save(false/*need_vacuum*/)) << name;
        CtMainWin* const pOther = open_document(_path);
        const CtTreeIter saved = pOther->get_tree_store().get_node_from_node_name("b");
        EXPECT_EQ(after.toXml(), buildContentFromBuffer(saved.get_node_text_buffer()).toXml()) << name;
        close_window(pOther);
    }
};

TEST_F(SavedFormatTest, InThePage)
{
    CtActions* const pActions = _pWin->get_ct_actions();
    expect_saved("bold", [&]() { select(0, 5); pActions->apply_tag_bold(); });
    expect_saved("latest", [&]() { select(6, 11); pActions->apply_tags_latest(); });
    expect_saved("remove", [&]() { select(0, 5); pActions->remove_text_formatting(); });
    expect_saved("heading", [&]() { pActions->apply_tag_h1(); });
    expect_saved("centre", [&]() { pActions->apply_tag_justify_center(); });
    expect_saved("indent", [&]() { pActions->apply_tag_indent(); });
    expect_saved("unindent", [&]() { pActions->reduce_tag_indent(); });
    expect_saved("code", [&]() { select(0, 11); pActions->highlight_selection_as_code("Python"); });
    expect_saved("undo", [&]() { pActions->requested_step_back(); });
    expect_saved("redo", [&]() { pActions->requested_step_ahead(); });
}

TEST_F(SavedFormatTest, LinkMadeWhileTyping)
{
    CtTextView& view = _pWin->get_text_view();
    view.get_buffer()->place_cursor(view.get_buffer()->end());
    GuiEventSimulator::simulate_text_typed(&view, " https://example.org");
    expect_saved("link", [&]() { GuiEventSimulator::simulate_char_typed(&view, ' '); });
    EXPECT_NE(std::string::npos, buildContentFromBuffer(view.get_buffer()).toXml().raw().find("link=\"webs https://example.org\""));
}

TEST_F(SavedFormatTest, InACell)
{
    CtCellContent cell;
    cell.textSpans.emplace_back("cell");
    CtWidgetDesc desc = CtTableOps::make_table({{cell, cell}, {cell, cell}}, 60);
    desc.setProperty("ts_creation", "1"); // the file always has it
    (void)insertObject(_pWin->curr_buffer(), _pWin->curr_buffer()->begin(), desc);
    QApplication::processEvents();
    auto* const pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->begin()));
    ASSERT_TRUE(pTable);
    _pWin->activateWindow();
    (void)QTest::qWaitForWindowActive(_pWin);
    CtTextView* const pCell = pTable->get_cell_view(0, 0);
    pCell->setFocus();
    QApplication::processEvents();
    ASSERT_EQ(pCell, &_pWin->active_text_view());
    expect_saved("bold", [&]() {
        pCell->get_buffer()->select_range(pCell->get_buffer()->begin(), pCell->get_buffer()->end());
        _pWin->get_ct_actions()->apply_tag_bold();
    });
}

// ---- Every change is marked for the save, and only the changes

class MarkedChangesTest : public SavingTest
{
protected:
    CtActions* actions() { return _pWin->get_ct_actions(); }
    CtCommandBridge* bridge() { return _pWin->get_command_bridge(); }
    bool is_marked() { return _pWin->get_file_save_needed() and _pWin->windowTitle().startsWith("*"); }
    void show(const CtTreeIter& treeIter) {
        ASSERT_TRUE(treeIter);
        _pWin->get_tree_view().set_cursor_safe(treeIter);
        QApplication::processEvents();
    }
    // As the user: a save does nothing when nothing is marked
    void save_if_marked() { if (is_marked()) { EXPECT_TRUE(_pWin->file_save(false)); } }
    void delete_node(const CtTreeIter& treeIter) { bridge()->pushNodeCommand(actions()->node_delete_build_command(treeIter)); }
    int64_t add(const char* parent, const char* name, const char* text = "") {
        const int64_t nodeId = actions()->node_child_exist_or_create(node(parent), name).get_node_id();
        if (*text) type(name, text);
        return nodeId;
    }
    static std::string children_of(CtMainWin* pWin, const char* parent) {
        std::string ret;
        for (CtTreeIter child = pWin->get_tree_store().get_node_from_node_name(parent).first_child(); child; ++child) ret += child.get_node_name().raw() + " ";
        return ret;
    }
    // From the file, in another window
    std::string children_in_file(const char* parent) {
        CtMainWin* const pOther = open_document(_path);
        const std::string ret = children_of(pOther, parent);
        close_window(pOther);
        return ret;
    }
    std::string text_in_file(const char* name) {
        CtMainWin* const pOther = open_document(_path);
        const CtTreeIter saved = pOther->get_tree_store().get_node_from_node_name(name);
        const std::string ret = saved ? saved.get_node_text_buffer()->get_text().raw() : "no node";
        close_window(pOther);
        return ret;
    }
    // A node with the subnodes A, B, C, D and E
    void add_letters() {
        add("d", "letters", "x");
        for (const char* name : {"A", "B", "C", "D", "E"}) add("letters", name, "x");
        ASSERT_TRUE(_pWin->file_save(false));
        ASSERT_EQ("A B C D E ", children_in_file("letters"));
    }
};

// The steps of the lists of Undo and Redo
TEST_F(MarkedChangesTest, UndoAndRedoWithTheList)
{
    for (const char* text : {"second ", "third "}) {
        type("d", text);
        ASSERT_TRUE(_pWin->file_save(false)); // what is typed next is another step
    }
    ASSERT_FALSE(is_marked());
    bridge()->undo(2);
    EXPECT_TRUE(is_marked());
    save_if_marked();
    EXPECT_EQ(0u, text_in_file("d").find("first "));
    bridge()->redo(1);
    EXPECT_TRUE(is_marked());
    (void)_pWin->curr_buffer()->insert(_pWin->curr_buffer()->begin(), "new ");
    save_if_marked();
    EXPECT_EQ(0u, text_in_file("d").find("new second first "));
}

TEST_F(MarkedChangesTest, UndoOfACellWithTheList)
{
    show(node("d"));
    CtCellContent cell;
    cell.textSpans.emplace_back("cell");
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Other, "Insert table", [&]() {
        (void)insertObject(pBuffer, pBuffer->begin(), CtTableOps::make_table({{cell}}, 60));
    });
    _pWin->show();
    QApplication::processEvents();
    auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pBuffer->begin()));
    ASSERT_TRUE(pTable);
    bridge()->beginWidgetEdit(node("d").get_node_id(), pTable, 0, 0);
    (void)pTable->get_cell_buffer(0, 0)->insert(pTable->get_cell_buffer(0, 0)->begin(), "edited ");
    bridge()->endWidgetEdit();
    ASSERT_TRUE(_pWin->file_save(false));
    ASSERT_FALSE(is_marked());
    bridge()->undo(1);
    ASSERT_EQ("cell", pTable->get_cell_buffer(0, 0)->get_text().raw());
    EXPECT_TRUE(is_marked());
}

// Pages that were made or changed while another one was shown. The parameter says how
class TypedAfterASaveTest : public MarkedChangesTest, public ::testing::WithParamInterface<const char*> {};

TEST_P(TypedAfterASaveTest, IsSaved)
{
    const std::string how = GetParam();
    add("d", "parent", "above ");
    add("parent", "page", "below ");
    show(node("d"));
    ASSERT_TRUE(_pWin->file_save(false));
    const char* name = "page";
    if ("undone deletion" == how) {
        delete_node(node("parent"));
        bridge()->undo(1);
        show(node("d"));
    }
    else if ("duplicate" == how) {
        show(node("parent"));
        actions()->node_subnodes_duplicate();
        CtTreeIter copy = _pWin->curr_tree_iter().first_child();
        ASSERT_TRUE(copy);
        bridge()->pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge()->getDocumentModel().get(), copy.get_node_id(), nodePropsFromIter(copy), [&]() {
            CtNodeProps props = nodePropsFromIter(copy);
            props.name = "copied";
            return props;
        }()));
        name = "copied";
    }
    else if ("import" == how) {
        std::ofstream{(_folder / "imported.txt").string()} << "imported";
        CtPlainTextImport importer;
        const auto pNode = importer.import_file(_folder / "imported.txt");
        ASSERT_TRUE(pNode);
        pNode->node_name = "imported";
        actions()->import_nodes(*pNode, CtTreeIter{});
        name = "imported";
    }
    else {
        const CtTreeIter page = node("page");
        const CtNodeContent before = buildContentFromBuffer(page.get_node_text_buffer());
        CtNodeContent after = before;
        after.insertText(0, "replaced ", {});
        auto compound = std::make_unique<CompoundCommand>("Replace");
        compound->addCommand(std::make_unique<TextEditCommand>(bridge()->getDocumentModel(), page.get_node_id(), before, after, 0, 0));
        bridge()->executeInNodes(std::move(compound));
    }
    ASSERT_NE(node(name).get_node_id(), _pWin->curr_tree_iter().get_node_id());
    EXPECT_TRUE(is_marked());
    ASSERT_TRUE(_pWin->file_save(false));

    show(node(name));
    EXPECT_FALSE(_pWin->get_file_save_needed()) << "only shown";
    (void)_pWin->curr_buffer()->insert(_pWin->curr_buffer()->begin(), "typed ");
    EXPECT_TRUE(is_marked());
    EXPECT_TRUE(_pWin->file_save(false));
    EXPECT_EQ(0u, text_in_file(name).find("typed ")) << text_in_file(name);
}

INSTANTIATE_TEST_SUITE_P(Saving, TypedAfterASaveTest, ::testing::Values("undone deletion", "duplicate", "import", "replace"));

TEST_F(MarkedChangesTest, DeletionUndoAndRedo)
{
    add("d", "parent");
    add("parent", "page", "below ");
    show(node("d"));
    ASSERT_TRUE(_pWin->file_save(false));
    ASSERT_FALSE(is_marked());
    delete_node(node("parent"));
    EXPECT_TRUE(is_marked());
    save_if_marked();
    EXPECT_EQ("no node", text_in_file("page"));
    bridge()->undo(1);
    EXPECT_TRUE(is_marked());
    save_if_marked();
    EXPECT_EQ("below ", text_in_file("page"));
    bridge()->redo(1);
    EXPECT_TRUE(is_marked());
    save_if_marked();
    EXPECT_EQ("no node", text_in_file("page"));
}

// The next node can get the number of the deleted one
TEST_F(MarkedChangesTest, BookmarkOfADeletedNode)
{
    const int64_t nodeId = add("d", "page", "text");
    ASSERT_TRUE(_pWin->get_tree_store().bookmarks_add(nodeId));
    _pWin->update_window_save_needed(CtSaveNeededUpdType::book);
    ASSERT_TRUE(_pWin->file_save(false));
    const auto f_in_file = [&]() { return query(_path, ("SELECT count(*) FROM bookmark WHERE node_id = " + std::to_string(nodeId)).c_str()); };
    ASSERT_EQ("1|", f_in_file());
    delete_node(node("page"));
    type("d", "typed ");
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("0|", f_in_file());
    bridge()->undo(2);
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("1|", f_in_file());
}

// The first page of the branch is empty
TEST_F(MarkedChangesTest, DuplicatedBranch)
{
    add("d", "parent");
    add("parent", "page", "below ");
    show(node("parent"));
    ASSERT_TRUE(_pWin->file_save(false));
    ASSERT_FALSE(is_marked());
    const std::string numPages = query(_path, "SELECT count(*) FROM node");
    actions()->node_subnodes_duplicate();
    EXPECT_TRUE(is_marked());
    save_if_marked();
    EXPECT_NE(numPages, query(_path, "SELECT count(*) FROM node"));
    bridge()->undo(1);
    EXPECT_TRUE(is_marked());
    save_if_marked();
    EXPECT_EQ(numPages, query(_path, "SELECT count(*) FROM node"));
}

// ---- The order of the nodes in the file

TEST_F(MarkedChangesTest, NodeAddedAfterDeletions)
{
    add_letters();
    for (const char* name : {"B", "C"}) delete_node(node(name));
    save_typed("d", "typed ");
    reopen(_path);
    add("letters", "F", "x");
    ASSERT_EQ("A D E F ", children_of(_pWin, "letters"));
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("A D E F ", children_in_file("letters"));
}

TEST_F(MarkedChangesTest, NodeMovedAfterDeletions)
{
    add_letters();
    add("letters", "G", "x");
    for (const char* name : {"B", "C"}) delete_node(node(name));
    ASSERT_TRUE(_pWin->file_save(false));
    reopen(_path);
    show(node("G"));
    actions()->node_up();
    ASSERT_EQ("A D G E ", children_of(_pWin, "letters"));
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("A D G E ", children_in_file("letters"));
}

// A document of CherryTree, with a node that showed the page of another one: it is written with the first save
TEST_F(MarkedChangesTest, SharedNodeInAFileWithOtherNumbers)
{
    ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, _folder / "shared.ctb"));
    (void)query(_folder / "shared.ctb", "UPDATE children SET sequence = sequence * 10");
    reopen(_folder / "shared.ctb");
    const auto f_top = [](CtMainWin* pWin) {
        std::string ret;
        for (CtTreeIter iter = pWin->get_tree_store().get_iter_first(); iter; ++iter) ret += std::to_string(iter.get_node_id()) + " ";
        return ret;
    };
    const std::string before = f_top(_pWin);
    save_typed("d", "typed ");
    CtMainWin* const pOther = open_document(_folder / "shared.ctb");
    EXPECT_EQ(before, f_top(pOther));
    close_window(pOther);
}

TEST_F(MarkedChangesTest, NewNodeUndoneAndRedone)
{
    add_letters();
    add("letters", "F");
    bridge()->undo(1);
    ASSERT_EQ("A B C D E ", children_of(_pWin, "letters"));
    bridge()->redo(1);
    ASSERT_EQ("A B C D E F ", children_of(_pWin, "letters"));
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("A B C D E F ", children_in_file("letters"));
}

TEST_F(MarkedChangesTest, BranchUndoneAndRedone)
{
    add_letters();
    show(node("letters"));
    actions()->node_subnodes_duplicate();
    bridge()->undo(1);
    bridge()->redo(1);
    int64_t copyId{0};
    for (CtTreeIter child = node("d").first_child(); child; ++child) copyId = child.get_node_id();
    ASSERT_NE(node("letters").get_node_id(), copyId);
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("1|2|3|4|5|", query(_path, ("SELECT c.sequence FROM children c JOIN node n ON n.node_id = c.node_id WHERE c.father_id = " +
                                          std::to_string(copyId) + " ORDER BY n.name").c_str()));
}

TEST_F(MarkedChangesTest, DeletedNodeIsBackBetweenTheOthers)
{
    add_letters();
    delete_node(node("B"));
    add("letters", "F");
    bridge()->undo(2);
    ASSERT_EQ("A B C D E ", children_of(_pWin, "letters"));
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("1|2|3|4|5|", query(_path, ("SELECT sequence FROM children WHERE father_id = " + std::to_string(node("letters").get_node_id()) + " ORDER BY node_id").c_str()));
}

// ---- A page that cannot be read is not an empty page

class UnreadablePageTest : public MarkedChangesTest
{
protected:
    void SetUp() override {
        MarkedChangesTest::SetUp();
        add("d", "parent", "above ");
        _pageId = add("parent", "page", "below ");
        show(node("d"));
        ASSERT_TRUE(_pWin->file_save(false));
        reopen(_path);
        show(node("d"));
        ASSERT_FALSE(node("page").get_node_buffer_already_loaded());
        set_readable(false);
    }
    // Without its row, as with a file that has gone away
    void set_readable(const bool readable) {
        const std::string hidden = std::to_string(_pageId + 1000), shown = std::to_string(_pageId);
        (void)query(_path, ("UPDATE node SET node_id = " + (readable ? shown : hidden) + " WHERE node_id = " + (readable ? hidden : shown)).c_str());
        _pWin->get_ct_storage()->note_file();
    }
    int64_t _pageId{0};
};

TEST_F(UnreadablePageTest, IsNotDeleted)
{
    delete_node(node("parent"));
    EXPECT_TRUE(node("page"));
    set_readable(true);
    if (not node("page")) bridge()->undo(1);
    type("d", "typed ");
    EXPECT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("below ", text_in_file("page"));
}

// The page of before stays on the screen
TEST_F(UnreadablePageTest, TypedInThePageOfBefore)
{
    node("d").set_node_read_only(false);
    type("d", "typed ");
    const size_t numSteps = bridge()->getUndoStackDescriptions().size();
    show(node("page"));
    ASSERT_EQ("d", _pWin->curr_tree_iter().get_node_name().raw());
    const std::string before = _pWin->curr_buffer()->get_text().raw();
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
    GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), "Monday");
    ASSERT_EQ("Monday" + before, _pWin->curr_buffer()->get_text().raw());
    bridge()->undo();
    EXPECT_EQ(before, _pWin->curr_buffer()->get_text().raw());
    EXPECT_EQ(numSteps, bridge()->getUndoStackDescriptions().size());
}

TEST_F(UnreadablePageTest, IsNotCopied)
{
    const std::string before = children_of(_pWin, "d");
    show(node("parent"));
    actions()->node_subnodes_duplicate();
    EXPECT_EQ(before, children_of(_pWin, "d")) << "a copy without the text";
    EXPECT_EQ(0, actions()->node_duplicate_cli(_pageId, nullptr));
    EXPECT_EQ("page ", children_of(_pWin, "parent")) << "a copy without the text";
    set_readable(true);
    EXPECT_NE(0, actions()->node_duplicate_cli(_pageId, nullptr));
}

// ---- A document without nodes

class EmptyDocumentTest : public DamagedDocumentTest
{
protected:
    CtCommandBridge* bridge() { return _pWin->get_command_bridge(); }
    CtActions* actions() { return _pWin->get_ct_actions(); }
    bool is_marked(CtMainWin* pWin) { return pWin->get_file_save_needed() and pWin->windowTitle().startsWith("*"); }
    bool is_empty_document(const fs::path& filepath) {
        return "0|" == query(filepath, "SELECT count(*) FROM node") and "0|" == query(filepath, "SELECT count(*) FROM children");
    }
    // Returns the number of steps
    int delete_all() {
        int num{0};
        for (; not _pWin->get_tree_store().empty(); ++num) {
            bridge()->pushNodeCommand(actions()->node_delete_build_command(_pWin->get_tree_store().get_iter_first()));
        }
        QApplication::processEvents();
        return num;
    }
    void empty_the_file() {
        (void)delete_all();
        actions()->file_save();
        ASSERT_TRUE(is_empty_document(_path));
    }
    // Answers the windows: saves, with this path when one is asked for. Gives what was shown
    std::string with_answers(const std::function<void()>& f, const fs::path& filepath = {}) {
        std::string seen;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                QAbstractButton* const pSave = pBox->button(QMessageBox::Save);
                seen += pSave ? "question " : "message ";
                (pSave ? pSave : pBox->buttons().at(0))->click();
            }
            else if (auto pFiles = qobject_cast<QFileDialog*>(pModal)) {
                seen += "file ";
                if (filepath.empty()) { pFiles->reject(); return; }
                pFiles->findChild<QLineEdit*>()->setText(QString::fromStdString(filepath.string()));
                static_cast<QDialog*>(pFiles)->accept();
            }
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f();
        CtDialogs::set_no_gui(true);
        return seen;
    }
    // Chooses this path in the first window for a file, and none in the next one. Gives the messages
    std::string choose(const fs::path& filepath, const std::function<void()>& f) {
        std::string seen;
        bool isChosen{false};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                seen += pBox->text().toStdString() + "\n";
                QAbstractButton* const pYes = pBox->button(QMessageBox::Yes);
                (pYes ? pYes : pBox->buttons().at(0))->click();
            }
            else if (auto pFiles = qobject_cast<QFileDialog*>(pModal)) {
                if (isChosen) { pFiles->reject(); return; }
                isChosen = true;
                pFiles->findChild<QLineEdit*>()->setText(QString::fromStdString(filepath.string()));
                static_cast<QDialog*>(pFiles)->accept();
            }
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f();
        CtDialogs::set_no_gui(true);
        return seen;
    }
    std::string nodes_of(CtMainWin* pWin) {
        std::string ret;
        pWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
            ret += std::to_string(treeIter.get_node_id()) + "<" + std::to_string(treeIter.parent() ? treeIter.parent().get_node_id() : 0) + " " +
                   treeIter.get_node_text_buffer()->get_text().raw() + "\n";
            return false; /* continue */
        });
        return ret;
    }
    std::string nodes_in_file() {
        CtMainWin* const pOther = open_document(_path);
        const std::string ret = nodes_of(pOther);
        close_window(pOther);
        return ret;
    }
};

TEST_F(EmptyDocumentTest, SaveAndOpen)
{
    (void)delete_all();
    EXPECT_TRUE(is_marked(_pWin));
    EXPECT_EQ("", with_answers([this]() { actions()->file_save(); }));
    EXPECT_FALSE(is_marked(_pWin));
    EXPECT_TRUE(is_empty_document(_path));

    reopen(_path);
    EXPECT_EQ(_path, _pWin->get_ct_storage()->get_file_path());
    EXPECT_TRUE(_pWin->get_tree_store().empty());
    EXPECT_FALSE(_pWin->curr_tree_iter());
    EXPECT_FALSE(is_marked(_pWin));
    (void)actions()->node_child_exist_or_create(CtTreeIter{}, "new");
    type("new", "words");
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_EQ("1<0 words\n", nodes_in_file());
}

TEST_F(EmptyDocumentTest, UndoAfterTheSave)
{
    const std::string before = nodes_of(_pWin);
    ASSERT_NE(std::string::npos, before.find("first "));
    const int num = delete_all();
    actions()->file_save();
    ASSERT_FALSE(is_marked(_pWin));
    bridge()->undo(num);
    EXPECT_EQ(before, nodes_of(_pWin));
    EXPECT_TRUE(is_marked(_pWin));
    actions()->file_save();
    EXPECT_EQ(before, nodes_in_file());
    bridge()->redo(num);
    EXPECT_TRUE(is_marked(_pWin));
    actions()->file_save();
    EXPECT_EQ("", nodes_in_file());
}

// With the keys of the user, when no node is selected
TEST_F(EmptyDocumentTest, UndoAndRedoWithoutANode)
{
    (void)delete_all();
    ASSERT_FALSE(_pWin->curr_tree_iter());
    actions()->requested_step_back();
    EXPECT_FALSE(_pWin->get_tree_store().empty());
    EXPECT_TRUE(_pWin->curr_tree_iter());
    actions()->requested_step_ahead();
    EXPECT_TRUE(_pWin->get_tree_store().empty());
    actions()->requested_step_back();
    ASSERT_FALSE(_pWin->get_tree_store().empty());
    EXPECT_TRUE(is_marked(_pWin));
}

TEST_F(EmptyDocumentTest, UndoAfterTheSaveWithAProtectedArea)
{
    protect("d");
    const std::string before = nodes_of(_pWin);
    const int64_t areaId = node("d").get_node_id();
    ASSERT_TRUE(_pWin->file_save(false));
    const int num = delete_all();
    actions()->file_save();
    ASSERT_TRUE(is_empty_document(_path));
    EXPECT_EQ("0|", query(_path, "SELECT count(*) FROM protected_area"));
    bridge()->undo(num);
    actions()->file_save();
    reopen(_path);
    ASSERT_TRUE(_pWin->get_protected_areas().is_locked(areaId));
    CtString error;
    ASSERT_TRUE(_pWin->get_protected_areas().unlock(areaId, "swordfish", error)) << error.raw();
    EXPECT_EQ(before, nodes_of(_pWin));
}

TEST_F(EmptyDocumentTest, SaveAs)
{
    const fs::path other = _folder / "other.ctbx";
    const std::string before = nodes_in_file();
    (void)delete_all();
    EXPECT_EQ("file ", with_answers([this]() { actions()->file_save_as(); }, other));
    EXPECT_EQ(other, _pWin->get_ct_storage()->get_file_path());
    EXPECT_FALSE(is_marked(_pWin));
    ASSERT_TRUE(fs::is_regular_file(other));
    EXPECT_TRUE(is_empty_document(other));
    EXPECT_EQ(before, nodes_in_file()) << "the document of before";
}

// A new document, as it is and after a node that was taken back
TEST_F(EmptyDocumentTest, NewDocument)
{
    const fs::path other = _folder / "other.ctbx", third = _folder / "third.ctbx";
    CtMainWin* pNew = new_window();
    EXPECT_EQ("file ", with_answers([&]() { pNew->get_ct_actions()->file_save_as(); }, other));
    EXPECT_EQ(other, pNew->get_ct_storage()->get_file_path());
    close_window(pNew);

    pNew = new_window();
    (void)pNew->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "new");
    pNew->get_command_bridge()->undo(1);
    ASSERT_TRUE(pNew->get_tree_store().empty());
    pNew->file_autosave_due(); // it has no name to save with
    EXPECT_TRUE(is_marked(pNew));
    bool canClose{false};
    EXPECT_EQ("question file ", with_answers([&]() { canClose = pNew->file_save_ask_user(); }, third));
    EXPECT_TRUE(canClose);
    close_window(pNew);
    for (const fs::path& filepath : {other, third}) {
        ASSERT_TRUE(fs::is_regular_file(filepath));
        EXPECT_TRUE(is_empty_document(filepath));
        EXPECT_TRUE(opens(filepath));
    }
}

TEST_F(EmptyDocumentTest, QuestionWhenTheWindowCloses)
{
    (void)delete_all();
    bool canClose{false};
    EXPECT_EQ("question ", with_answers([&]() { canClose = _pWin->file_save_ask_user(); }));
    EXPECT_TRUE(canClose);
    EXPECT_TRUE(is_empty_document(_path));
}

TEST_F(EmptyDocumentTest, Autosave)
{
    (void)delete_all();
    _pWin->file_autosave_due();
    EXPECT_FALSE(is_marked(_pWin));
    EXPECT_TRUE(is_empty_document(_path));
}

TEST_F(EmptyDocumentTest, Backups)
{
    _pConfig->backupCopy = true;
    std::string backup;
    CtStorageControl::get_first_backup_file_or_dir(backup, _path.string(), _pConfig);
    const std::string before = nodes_of(_pWin);
    empty_the_file();
    reopen(_path); // the backup is in its place once the document is closed
    ASSERT_TRUE(fs::is_regular_file(backup));
    EXPECT_NE(std::string::npos, query(backup, ALL_ROWS).find("first ")) << "the nodes of before the deletion";

    (void)actions()->node_child_exist_or_create(CtTreeIter{}, "new");
    ASSERT_TRUE(_pWin->file_save(false));
    reopen(_path);
    EXPECT_TRUE(is_empty_document(backup)) << "the copy of the empty document";
    reopen(UT::testCtbDocPath); // Windows does not move a file that is open in another window
    std::ofstream{_path.string(), std::ios::binary | std::ios::trunc} << "damaged document";
    EXPECT_TRUE(open_from_backup(_path));
    EXPECT_TRUE(is_empty_document(_path));
}

TEST_F(EmptyDocumentTest, Timeline)
{
    _pConfig->timelineEnabled = true;
    reopen(_path);
    save_typed("b", "ocelot");
    const int num = delete_all();
    actions()->file_save();
    const std::string entries = timeline_in_file();
    EXPECT_NE(std::string::npos, entries.find("ocelot"));
    EXPECT_EQ(entries, timeline_in_panel());
    bridge()->undo(num);
    actions()->file_save();
    EXPECT_EQ(timeline_in_panel(), timeline_in_file());
    bridge()->redo(num);
    actions()->file_save();
    const std::string last = timeline_in_panel();
    reopen(_path);
    EXPECT_TRUE(_pWin->get_tree_store().empty());
    EXPECT_EQ(last, timeline_in_panel());
}

TEST_F(EmptyDocumentTest, CommandLineAndRecentDocuments)
{
    empty_the_file();
    ASSERT_TRUE(_pWin->file_open(UT::testCtbDocPath, "", ""));
    _pWin->open_recent_document(_path.string());
    EXPECT_EQ(_path, _pWin->get_ct_storage()->get_file_path());
    EXPECT_TRUE(_pWin->get_tree_store().empty());
    // the place in it is known now
    ASSERT_TRUE(_pWin->file_open(UT::testCtbDocPath, "", ""));
    _pWin->open_recent_document(_path.string());
    EXPECT_EQ(_path, _pWin->get_ct_storage()->get_file_path());
    ASSERT_TRUE(_pWin->file_open(UT::testCtbDocPath, "", ""));

    const QString folder = QString::fromStdString(_folder.string());
    EXPECT_EQ(0, _app.run_command_line({{"saved.ctbx"}, folder}).status);
    CtMainWin* const pOpened = _app.get_window_by_path(_path.string());
    ASSERT_TRUE(pOpened);
    EXPECT_TRUE(pOpened->get_tree_store().empty());
    EXPECT_FALSE(is_marked(pOpened));
    QApplication::processEvents();
    EXPECT_TRUE(pOpened->close());
    QApplication::processEvents();

    for (const char* option : {"--export_to_txt_dir", "--export_to_html_dir", "--export_to_pdf_dir"}) {
        const CtCliReply reply = _app.run_command_line({{option, "exported", "saved.ctbx"}, folder});
        EXPECT_EQ(0, reply.status) << option << " " << reply.err;
    }
    EXPECT_TRUE(is_empty_document(_path));
}

// Nothing is open then, and the file must not be replaced by an empty one
class NotAnEmptyDocumentTest : public EmptyDocumentTest, public ::testing::WithParamInterface<const char*> {};
INSTANTIATE_TEST_SUITE_P(Saving, NotAnEmptyDocumentTest, ::testing::Values("0 bytes", "half", "no tables", "lost tree", "no node table"));

TEST_P(NotAnEmptyDocumentTest, IsDamaged)
{
    const std::string kind = GetParam();
    const fs::path damaged = _folder / "damaged.ctbx";
    ASSERT_TRUE(fs::copy_file(_path, damaged));
    if ("0 bytes" == kind) std::filesystem::resize_file(damaged.string(), 0);
    else if ("half" == kind) std::filesystem::resize_file(damaged.string(), std::filesystem::file_size(damaged.string()) / 2);
    else if ("no tables" == kind) {
        std::filesystem::resize_file(damaged.string(), 0);
        (void)query(damaged, "CREATE TABLE other (id)");
    }
    else if ("lost tree" == kind) (void)query(damaged, "DELETE FROM children");
    else (void)query(damaged, "DELETE FROM children; DROP TABLE node");
    const std::string content = fs::file_get_contents(damaged.string());

    CtMainWin* const pOther = new_window();
    EXPECT_FALSE(pOther->file_open(damaged, "", ""));
    EXPECT_FALSE(is_marked(pOther));
    pOther->file_autosave_due();
    EXPECT_FALSE(pOther->file_save(true/*need_vacuum*/));
    for (const bool as : {false, true}) {
        EXPECT_EQ("message ", with_answers([&]() { as ? pOther->get_ct_actions()->file_save_as() : pOther->get_ct_actions()->file_save(); }, damaged));
    }
    EXPECT_EQ(content, fs::file_get_contents(damaged.string()));

    // what is made now is a new document
    (void)pOther->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "new");
    EXPECT_EQ("file ", with_answers([&]() { pOther->get_ct_actions()->file_save_as(); }, _folder / "new.ctbx"));
    EXPECT_TRUE(fs::is_regular_file(_folder / "new.ctbx"));
    close_window(pOther);
}

// Another program puts a damaged file in the place of the document that is open
TEST_F(EmptyDocumentTest, DamagedFileInThePlaceOfTheOpenOne)
{
    std::ofstream{_path.string(), std::ios::binary | std::ios::trunc} << "damaged document";
    EXPECT_FALSE(_pWin->file_open(_path, "", "", true/*is_reload*/));
    ASSERT_TRUE(_pWin->get_tree_store().empty());
    _pWin->file_autosave_due();
    EXPECT_FALSE(_pWin->file_save(true/*need_vacuum*/));
    EXPECT_EQ("message ", with_answers([this]() { actions()->file_save_as(); }, _path));
    EXPECT_EQ("damaged document", fs::file_get_contents(_path.string()));
    // a good one after it
    reopen(UT::testCtbDocPath);
    ASSERT_TRUE(_pWin->file_save_as(_folder / "other.ctbx"));
    (void)delete_all();
    actions()->file_save();
    EXPECT_TRUE(is_empty_document(_folder / "other.ctbx"));
}

// A page that has lost its place in the tree does not make the empty document a damaged one
TEST_F(EmptyDocumentTest, PageWithoutAPlace)
{
    (void)query(_path, "INSERT INTO node (node_id, name, txt, syntax) VALUES(5000, 'lost', 'lost', 'plain-text')");
    reopen(_path);
    empty_the_file();
    EXPECT_TRUE(opens(_path));
}

// Pages that cannot be reached from the top of the tree: they are shown, and no new page takes the number of one of them
TEST_F(EmptyDocumentTest, PagesWithoutAPlaceAreShown)
{
    const int64_t bId = node("b").get_node_id(), dId = node("d").get_node_id();
    (void)actions()->node_child_exist_or_create(node("d"), "last");
    type("last", "important text");
    const int64_t lastId = node("last").get_node_id();
    ASSERT_TRUE(_pWin->file_save(false));
    std::map<int64_t, std::string> texts;
    const auto f_texts = [](CtMainWin* pWin) {
        std::map<int64_t, std::string> ret;
        pWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
            const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
            ret[treeIter.get_node_id()] = treeIter.get_node_name().raw() + ": " + (pBuffer ? pBuffer->get_text().raw() : "cannot be read");
            return false; /* continue */
        });
        return ret;
    };
    const std::map<int64_t, std::string> before = f_texts(_pWin);
    const std::string b = std::to_string(bId), d = std::to_string(dId), last = std::to_string(lastId);
    const fs::path good = _folder / "good.ctbx";
    ASSERT_TRUE(fs::copy_file(_path, good));
    for (const std::string& damage : {"DELETE FROM children WHERE node_id=" + last,
                                      "DELETE FROM children WHERE node_id IN (" + b + "," + last + ")",
                                      "UPDATE children SET father_id=99999 WHERE node_id=" + d,
                                      "UPDATE children SET father_id=NULL WHERE node_id=" + d,
                                      "UPDATE children SET father_id=node_id WHERE node_id=" + last,
                                      "UPDATE children SET father_id=" + last + " WHERE node_id=" + d}) {
        SCOPED_TRACE(damage);
        ASSERT_TRUE(write_over(_path, fs::file_get_contents(good.string())));
        (void)query(_path, damage.c_str());
        const fs::path damaged = _folder / "damaged.ctbx";
        ASSERT_TRUE(fs::copy_file(_path, damaged));
        reopen(_path);
        std::map<int64_t, std::string> shown = f_texts(_pWin);
        for (const auto& [nodeId, text] : before) EXPECT_EQ(text, shown[nodeId]) << nodeId;
        (void)actions()->node_child_exist_or_create(CtTreeIter{}, "new");
        EXPECT_EQ(0u, before.count(node("new").get_node_id())) << "the number of a page of the file";
        shown = f_texts(_pWin);
        ASSERT_TRUE(_pWin->file_save(false));
        EXPECT_EQ(shown, f_texts(_pWin));
        const std::string nodes = nodes_of(_pWin);
        EXPECT_EQ(nodes, nodes_in_file());
        EXPECT_EQ("0|", query(_path, "SELECT count(*) FROM node WHERE node_id NOT IN (SELECT node_id FROM children)"));
        // an import of the damaged document
        reopen(good);
        const size_t num = f_texts(_pWin).size();
        _pWin->get_ct_storage()->add_nodes_from_storage(damaged, CtTreeIter{});
        EXPECT_LE(num + before.size(), f_texts(_pWin).size());
        if (HasFailure()) return;
    }
}

// The user is told of it once
TEST_F(EmptyDocumentTest, MessageAboutPagesWithoutAPlace)
{
    (void)query(_path, ("DELETE FROM children WHERE node_id=" + std::to_string(node("d").get_node_id())).c_str());
    const auto f_open = [this]() { EXPECT_TRUE(_pWin->file_open(_path, "", "")); };
    EXPECT_NE(std::string::npos, choose({}, f_open).find("Recovered Nodes"));
    actions()->file_save();
    EXPECT_NE(std::string::npos, choose({}, f_open).find("Recovered Nodes")) << "nothing was changed, and nothing was saved";
    save_typed("d", "more ");
    const std::string nodes = nodes_of(_pWin);
    EXPECT_EQ(nodes, nodes_in_file());
    EXPECT_EQ("", choose({}, f_open));
    EXPECT_TRUE(node("Recovered Nodes"));
}

// The fields that say which objects a page has are wrong, or empty
TEST_F(EmptyDocumentTest, ObjectsThatThePageDoesNotAnnounce)
{
    const auto f_all = [](CtMainWin* pWin) {
        std::map<int64_t, std::string> ret;
        pWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
            for (const PlacedObject& object : objects_of(treeIter)) {
                ret[treeIter.get_node_id()] += std::to_string(object.offset) + ":" + std::to_string(static_cast<int>(object.desc.type)) + " ";
            }
            return false; /* continue */
        });
        return ret;
    };
    const auto before = f_all(_pWin);
    ASSERT_GE(before.size(), 2u);
    for (const char* value : {"0", "NULL", "''"}) {
        SCOPED_TRACE(value);
        (void)query(_path, (std::string{"UPDATE node SET has_codebox="} + value + ", has_table=" + value + ", has_image=" + value).c_str());
        reopen(_path);
        EXPECT_EQ(before, f_all(_pWin));
        for (const auto& [nodeId, objects] : before) {
            _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_node_from_node_id(nodeId));
            (void)_pWin->curr_buffer()->insert(_pWin->curr_buffer()->end(), "x");
        }
        ASSERT_TRUE(_pWin->file_save(false));
        reopen(_path);
        EXPECT_EQ(before, f_all(_pWin));
    }
}

// Widths and heights that no object can have are limited, and the page is shown
TEST_F(EmptyDocumentTest, SizesOutOfRange)
{
    _pWin->setWindowState(Qt::WindowNoState);
    _pWin->resize(963, 630);
    _pWin->show();
    const std::string tables = query(_path, "SELECT count(*) FROM grid");
    ASSERT_NE("0|", tables);
    const fs::path good = _folder / "good.ctbx";
    ASSERT_TRUE(fs::copy_file(_path, good));
    for (const char* number : {"2147483647", "-2147483648", "1999999999", "999999999999"}) {
        SCOPED_TRACE(number);
        ASSERT_TRUE(write_over(_path, fs::file_get_contents(good.string())));
        const std::string n{number};
        (void)query(_path, ("UPDATE grid SET col_min=" + n + ", col_max=" + n + ", txt=replace(txt, '<table ', '<table border_width=\"" + n + "\" row_height_default=\"" + n +
                            "\" cell_border_widths=\"0,0:" + n + "\" row_heights=\"0:" + n + "\" ')").c_str());
        (void)query(_path, ("UPDATE image SET display_width=" + n + ", display_height=" + n).c_str());
        reopen(_path);
        std::vector<int64_t> ids;
        _pWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
            if (not objects_of(treeIter).empty()) ids.push_back(treeIter.get_node_id());
            return false; /* continue */
        });
        ASSERT_FALSE(ids.empty());
        for (const int64_t nodeId : ids) {
            const CtTreeIter treeIter = _pWin->get_tree_store().get_node_from_node_id(nodeId);
            _pWin->get_tree_view().set_cursor_safe(treeIter);
            QApplication::processEvents();
            for (CtAnchoredWidget* const pObject : get_anchored_widgets(_pWin->curr_buffer())) {
                EXPECT_GT(pObject->width(), 0);
                EXPECT_GT(pObject->height(), 0);
                QPixmap page{100, 100};
                pObject->render(&page, QPoint{}, QRegion{0, 0, 100, 100});
            }
            for (const PlacedObject& object : objects_of(treeIter)) {
                if (CtAnchWidgType::ImagePng == object.desc.type) {
                    EXPECT_LE(CtImagePng::display_size_of(object.desc).width(), 100000);
                }
                if (CtAnchWidgType::TableRich != object.desc.type) continue;
                EXPECT_GE(object.desc.getColWidthDefault(), 0);
                EXPECT_LE(object.desc.getColWidthDefault(), 100000);
                const CtTableStyle style = CtTableStyle::fromWidgetDesc(object.desc);
                for (const int value : {style.borderWidth, style.rowMinHeightDefault}) EXPECT_LE(value, 100000);
                for (const auto& [cell, value] : style.cellBorderWidths) EXPECT_LE(value, 100000);
                for (const auto& [row, value] : style.rowMinHeights) EXPECT_LE(value, 100000);
            }
            (void)_pWin->curr_buffer()->insert(_pWin->curr_buffer()->end(), "x");
        }
        ASSERT_TRUE(_pWin->file_save(false));
        EXPECT_EQ(tables, query(_path, "SELECT count(*) FROM grid WHERE col_max BETWEEN 0 AND 100000"));
    }
}

#ifdef __linux__
// There is no room for a save: afterwards the file is not taken for one that another program has changed
TEST_F(EmptyDocumentTest, NextSaveAfterOneWithoutRoom)
{
    std::string lines;
    for (int i = 0; i < 600; ++i) lines += std::string(59, 'x') + "\n";
    save_typed("d", lines);
    const auto previous = std::signal(SIGXFSZ, SIG_IGN);
    rlimit before{};
    getrlimit(RLIMIT_FSIZE, &before);
    CtStorageControl& storage = *_pWin->get_ct_storage();
    const auto size = static_cast<rlim_t>(fs::file_size(_path));
    int numFailed{0};
    for (rlim_t room = 0; room < size + 8192u; room += 16384u) {
        for (const bool isReadBefore : {false, true}) { // sqlite puts its content in order with the next read
            SCOPED_TRACE(std::to_string(room) + (isReadBefore ? " read" : ""));
            type("d", "word ");
            // a difference of less than 2 seconds does not count
            std::filesystem::last_write_time(_path.string(), std::filesystem::last_write_time(_path.string()) - std::chrono::seconds{10});
            storage.note_file();
            const rlimit limit{room, before.rlim_max};
            CtString error;
            setrlimit(RLIMIT_FSIZE, &limit);
            const bool isSaved = save(error);
            const bool isChanged = storage.is_changed_outside();
            setrlimit(RLIMIT_FSIZE, &before);
            if (isSaved) continue;
            ++numFailed;
            EXPECT_FALSE(isChanged);
            EXPECT_EQ(std::string::npos, error.find("corrupt")) << error;
            if (isReadBefore) {
                EXPECT_TRUE(storage.get_storage_entity()->get_nodes_with_images_missing_ocr());
            }
            EXPECT_FALSE(storage.is_changed_outside());
            EXPECT_TRUE(save(error)) << error;
            if (HasFailure()) room = size + 8192u;
        }
    }
    std::signal(SIGXFSZ, previous);
    EXPECT_GT(numFailed, 5);
    // a change of another program is still noticed after it
    (void)query(_path, "UPDATE node SET name='other' WHERE name='d'");
    EXPECT_TRUE(storage.is_changed_outside());
}
#endif

// ---- The end of the session, when there is nobody to answer a question

class EndOfTheSessionTest : public EmptyDocumentTest
{
protected:
    void SetUp() override {
        EmptyDocumentTest::SetUp();
        (void)fs::mkdir_with_parents(fs::get_cherrytree_configdir().string());
        ASSERT_TRUE(rescued().empty());
        _pConfig->reloadDocLast = true;
        // a window as the user has it
        close_window(_pWin);
        _pWin = _app.create_window();
        reopen(_path);
    }
    void TearDown() override {
        // Windows does not delete files that are open
        while (not _app.get_windows().empty()) close_window(_app.get_windows().back());
        _pWin = _app.create_window();
        for (const fs::path& filepath : rescued()) {
            fs::remove(filepath);
            fs::remove(CtTimelineStorage::get_timeline_file_path(filepath));
        }
        _pConfig->autosaveOn = true;
        _pConfig->reloadDocLast = _reloadDocLast;
        _pConfig->rememberRecentDocs = _rememberRecentDocs;
        _pConfig->rescuedDocs.clear();
        _pConfig->rescuedUntold.clear();
        EmptyDocumentTest::TearDown();
    }
    std::vector<fs::path> rescued() {
        std::vector<fs::path> ret;
        for (const auto& entry : std::filesystem::directory_iterator{fs::get_cherrytree_configdir().string()}) {
            const std::string name = entry.path().filename().string();
            if (std::string::npos != name.find("_rescued_") and str::endswith(name, ".ctbx")) ret.push_back(entry.path().generic_string());
        }
        return ret;
    }
    static std::string text_of(const fs::path& filepath) { return query(filepath, "SELECT txt FROM node WHERE name='d'"); }
    // Nothing is asked, and the changes are in one new file, which opens at the next start
    void expect_rescued(const std::string& text, const size_t num = 1u) {
        EXPECT_EQ("", with_answers([this]() { _app.save_unsaved(); }));
        const std::vector<fs::path> files = rescued();
        ASSERT_EQ(num, files.size());
        const fs::path& last = _pConfig->recentDocsFilepaths.front();
        EXPECT_NE(std::string::npos, last.string().find("_rescued_")) << last.string();
        EXPECT_NE(std::string::npos, text_of(last).find(text)) << text_of(last);
        EXPECT_TRUE(opens(last));
    }
    // The next start of the program, with what the config file says. Returns the text of its message
    std::string next_start(const std::vector<std::string>& filepaths = {}, const bool hasDocument = true) {
        while (not _app.get_windows().empty()) close_window(_app.get_windows().back());
        (void)_pConfig->write_to_file(_folder.string() + "/start.cfg");
        const CtConfig config{_folder.string() + "/start.cfg"};
        _pConfig->recentDocsFilepaths.clear();
        for (const fs::path& filepath : config.recentDocsFilepaths) _pConfig->recentDocsFilepaths.push_back(filepath);
        _pConfig->rescuedDocs = config.rescuedDocs;
        _pConfig->rescuedUntold = config.rescuedUntold;
        QString text;
        int numMessages{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox) return;
            EXPECT_TRUE(_app.active_window() and hasDocument == not _app.active_window()->get_ct_storage()->get_file_path().empty()) << "the start is not stopped";
            text += pBox->text();
            ++numMessages;
            pBox->buttons().at(0)->click();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        _app.open(filepaths);
        EXPECT_TRUE(text.isEmpty()) << "the program starts first";
        QTest::qWait(100);
        CtDialogs::set_no_gui(true);
        timer.stop();
        EXPECT_LE(numMessages, 1);
        _pWin = _app.active_window();
        EXPECT_TRUE(_pWin and hasDocument == not _pWin->get_ct_storage()->get_file_path().empty());
        return text.toStdString();
    }
    static bool names(const std::string& text, const fs::path& filepath) { return std::string::npos != (text + "\n").find(fs::to_show(filepath) + "\n"); }
    // A window with a document that has no file
    CtMainWin* new_document(const std::string& text) {
        CtMainWin* const pWin = _app.create_window();
        (void)pWin->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "d");
        (void)pWin->curr_buffer()->insert(pWin->curr_buffer()->begin(), text);
        return pWin;
    }
    // The user works with two documents, and the session ends. Returns the copies, first the one of the document without a file
    std::pair<fs::path, fs::path> two_rescued() {
        _pConfig->autosaveOn = false;
        type("d", "typed ");
        (void)new_document("never saved");
        EXPECT_EQ("", with_answers([this]() { _app.save_unsaved(); }));
        const std::vector<fs::path> files = rescued();
        if (2u != files.size()) {
            ADD_FAILURE() << files.size();
            return {};
        }
        return std::string::npos != text_of(files[0]).find("never saved") ? std::pair{files[0], files[1]} : std::pair{files[1], files[0]};
    }
    // The program goes on, because the user has stopped the end of the session
    void expect_that_it_goes_on(const std::string& text) {
        type("d", text);
        EXPECT_TRUE(_pWin->file_save(false));
        EXPECT_NE(std::string::npos, text_of(_path).find(text)) << text_of(_path);
    }
    const bool _reloadDocLast{_pConfig->reloadDocLast}, _rememberRecentDocs{_pConfig->rememberRecentDocs};
};

TEST_F(EndOfTheSessionTest, DocumentWithAFile)
{
    type("d", "typed ");
    EXPECT_EQ("", with_answers([this]() { _app.save_unsaved(); }));
    EXPECT_NE(std::string::npos, text_of(_path).find("typed "));
    EXPECT_FALSE(_pWin->get_file_save_needed());
    EXPECT_TRUE(rescued().empty());
    expect_that_it_goes_on("later ");
}

TEST_F(EndOfTheSessionTest, DocumentWithoutAFile)
{
    CtMainWin* const pOther = _app.create_window();
    (void)pOther->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "d");
    (void)pOther->curr_buffer()->insert(pOther->curr_buffer()->begin(), "never saved");
    expect_rescued("never saved");
    expect_rescued("never saved"); // the same changes once
    // the system closes the windows after that
    EXPECT_EQ("", with_answers([this, pOther]() {
        EXPECT_TRUE(pOther->close());
        EXPECT_TRUE(_pWin->close());
    }));
    EXPECT_NE(std::string::npos, _pConfig->recentDocsFilepaths.front().string().find("_rescued_")) << _pConfig->recentDocsFilepaths.front().string();
}

TEST_F(EndOfTheSessionTest, ChangedAfterIt)
{
    _pConfig->autosaveOn = false;
    const std::string before = query(_path, ALL_ROWS);
    type("d", "typed ");
    expect_rescued("typed ");
    EXPECT_EQ(before, query(_path, ALL_ROWS)) << "the user saves this document by hand";
    EXPECT_TRUE(is_marked(_pWin));
    type("d", "later ");
    _pWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
    expect_rescued("later ", 2u);
    _pWin->user_activity();
    EXPECT_EQ("question ", with_answers([this]() { EXPECT_TRUE(_pWin->file_save_ask_user()); }));
    EXPECT_NE(std::string::npos, text_of(_path).find("later typed "));
    expect_that_it_goes_on("last ");
}

TEST_F(EndOfTheSessionTest, FileOfAnotherProgram)
{
    type("d", "typed ");
    (void)query(_path, "UPDATE node SET txt='<?xml version=\"1.0\"?><node><rich_text>theirs</rich_text></node>' WHERE name='d'");
    const std::string theirs = query(_path, ALL_ROWS);
    expect_rescued("typed ");
    EXPECT_EQ(theirs, query(_path, ALL_ROWS));
}

TEST_F(EndOfTheSessionTest, FileIsMissing)
{
    type("d", "typed ");
    fs::remove(_path);
    expect_rescued("typed ");
}

TEST_F(EndOfTheSessionTest, FailedSave)
{
    (void)query(_path, "CREATE TRIGGER refuse BEFORE UPDATE ON node BEGIN SELECT RAISE(ABORT, 'refused'); END");
    reopen(_path);
    type("d", "typed ");
    expect_rescued("typed ");
}

// No plain text of it in the new file
TEST_F(EndOfTheSessionTest, ProtectedArea)
{
    _pConfig->autosaveOn = false;
    protect("d");
    type("d", "secret ");
    EXPECT_EQ("", with_answers([this]() { _app.save_unsaved(); }));
    ASSERT_EQ(1u, rescued().size());
    const fs::path filepath = rescued()[0];
    EXPECT_EQ(std::string::npos, fs::file_get_contents(filepath.string()).find("secret "));
    reopen(filepath);
    CtString error;
    ASSERT_TRUE(_pWin->get_protected_areas().unlock(node("d").get_node_id(), "swordfish", error)) << error.raw();
    EXPECT_NE(std::string::npos, node("d").get_node_text_buffer()->get_text().raw().find("secret "));
}

#ifndef _WIN32
// The folder of the preferences can be open to the other users of the computer, and the document not
TEST_F(EndOfTheSessionTest, OnlyTheUserCanReadTheRescuedCopy)
{
    const mode_t oldMask = umask(022);
    const auto on_scope_exit = scope_guard([oldMask](void*) { (void)umask(oldMask); });
    _pConfig->autosaveOn = false;
    _pConfig->timelineEnabled = true;
    type("d", "typed ");
    expect_rescued("typed ");
    const fs::path filepath = rescued().at(0);
    for (const fs::path& file : {filepath, CtTimelineStorage::get_timeline_file_path(filepath)}) {
        struct stat info{};
        ASSERT_EQ(0, stat(file.string().c_str(), &info)) << file.string();
        EXPECT_EQ(0600u, info.st_mode & 0777u) << file.string();
    }
}
#endif // !_WIN32

TEST_F(EndOfTheSessionTest, NothingToSave)
{
    const std::string before = query(_path, ALL_ROWS);
    EXPECT_EQ("", with_answers([this]() { _app.save_unsaved(); }));
    EXPECT_TRUE(rescued().empty());
    EXPECT_EQ(before, query(_path, ALL_ROWS));
}

// Each start that opens the new file tells what it is, with the paths of both files
TEST_F(EndOfTheSessionTest, TheNextStartTellsOfTheRescuedCopy)
{
    EXPECT_EQ("", next_start()) << "the document itself";
    ASSERT_TRUE(_path == _pWin->get_ct_storage()->get_file_path());

    _pConfig->autosaveOn = false;
    type("d", "typed ");
    expect_rescued("typed ");
    const fs::path copy = rescued().at(0);
    for (const char* const start : {"first", "second"}) {
        SCOPED_TRACE(start);
        const std::string text = next_start();
        EXPECT_TRUE(copy == _pWin->get_ct_storage()->get_file_path());
        EXPECT_NE(std::string::npos, text.find(fs::to_show(copy))) << text;
        EXPECT_NE(std::string::npos, text.find(fs::to_show(_path))) << text;
        if (HasFailure()) return;
    }
    // A copy of the copy: the original is still the document of the user
    type("d", "more ");
    expect_rescued("more ", 2u);
    const fs::path second = _pConfig->recentDocsFilepaths.front();
    const std::string text = next_start();
    EXPECT_TRUE(second == _pWin->get_ct_storage()->get_file_path());
    EXPECT_NE(std::string::npos, text.find(fs::to_show(second))) << text;
    EXPECT_NE(std::string::npos, text.find(fs::to_show(_path) + "\n")) << text;
    EXPECT_EQ(std::string::npos, text.find(fs::to_show(copy) + "\n")) << text;
    // The user gives it a name
    ASSERT_TRUE(_pWin->file_save_as(_folder / "named.ctbx"));
    EXPECT_EQ("", next_start());
    // The user chooses the file
    EXPECT_EQ("", next_start({second.string()}));
}

// A document that had no file has no original. What the user has to do is in the message
TEST_F(EndOfTheSessionTest, TheNextStartTellsOfADocumentThatHadNoFile)
{
    close_window(_pWin);
    _pWin = new_document("never saved");
    expect_rescued("never saved");
    const fs::path copy = rescued().at(0);
    for (const char* const start : {"first", "second"}) {
        SCOPED_TRACE(start);
        const std::string text = next_start();
        EXPECT_TRUE(copy == _pWin->get_ct_storage()->get_file_path());
        EXPECT_TRUE(names(text, copy)) << text;
        EXPECT_NE(std::string::npos, text.find("never been saved")) << text;
        EXPECT_NE(std::string::npos, text.find("Save As")) << text;
        EXPECT_EQ(std::string::npos, text.find("original")) << text;
        if (HasFailure()) return;
    }
    // A copy of the copy: it is still a document that was never saved
    _pConfig->autosaveOn = false;
    type("d", "more ");
    expect_rescued("more ", 2u);
    const fs::path second = _pConfig->recentDocsFilepaths.front();
    const std::string text = next_start();
    EXPECT_TRUE(names(text, second)) << text;
    EXPECT_FALSE(names(text, copy)) << text;
    EXPECT_NE(std::string::npos, text.find("never been saved")) << text;
    ASSERT_TRUE(_pWin->file_save_as(_folder / "named.ctbx"));
    EXPECT_EQ("", next_start());
}

// Only one of the documents opens: the message names also the copies of the others, one time
TEST_F(EndOfTheSessionTest, TheNextStartNamesTheOtherCopies)
{
    const auto [neverSaved, copy] = two_rescued();
    ASSERT_FALSE(copy.empty());
    const bool isNeverSavedOpened = neverSaved == _pConfig->recentDocsFilepaths.front();
    const fs::path opened = isNeverSavedOpened ? neverSaved : copy, other = isNeverSavedOpened ? copy : neverSaved;
    std::string text = next_start();
    EXPECT_TRUE(opened == _pWin->get_ct_storage()->get_file_path());
    EXPECT_TRUE(names(text, opened)) << text;
    EXPECT_TRUE(names(text, other)) << text;
    EXPECT_EQ(not isNeverSavedOpened, names(text, _path)) << text;
    text = next_start();
    EXPECT_TRUE(names(text, opened)) << text;
    EXPECT_FALSE(names(text, other)) << text;
    // The user opens the other one: from now on it is the last document
    EXPECT_EQ("", next_start({other.string()}));
    text = next_start();
    EXPECT_TRUE(names(text, other)) << text;
    EXPECT_FALSE(names(text, opened)) << text;
}

TEST_F(EndOfTheSessionTest, TheCopiesAreNamedWhenNoDocumentOpens)
{
    for (const bool remember : {true, false}) {
        SCOPED_TRACE(remember);
        _pConfig->reloadDocLast = false;
        _pConfig->rememberRecentDocs = remember;
        const auto [neverSaved, copy] = two_rescued();
        ASSERT_FALSE(copy.empty());
        const std::string text = next_start({}, false/*hasDocument*/);
        EXPECT_TRUE(names(text, neverSaved)) << text;
        EXPECT_TRUE(names(text, copy)) << text;
        EXPECT_EQ("", next_start({}, false/*hasDocument*/));
        fs::remove(neverSaved);
        fs::remove(copy);
        reopen(_path);
    }
}

// The user starts the program with another document
TEST_F(EndOfTheSessionTest, TheCopiesAreNamedWhenTheUserChoosesAnotherDocument)
{
    const auto [neverSaved, copy] = two_rescued();
    ASSERT_FALSE(copy.empty());
    const std::string text = next_start({_path.string()});
    EXPECT_TRUE(_path == _pWin->get_ct_storage()->get_file_path());
    EXPECT_TRUE(names(text, neverSaved)) << text;
    EXPECT_TRUE(names(text, copy)) << text;
    EXPECT_EQ("", next_start({_path.string()}));
}

// The user has deleted a copy, or he has stopped the end of the session and saved his document
TEST_F(EndOfTheSessionTest, CopiesThatAreNotNeededAreNotNamed)
{
    const auto [neverSaved, copy] = two_rescued();
    ASSERT_FALSE(copy.empty());
    _pWin->user_activity();
    EXPECT_TRUE(_pWin->file_save(false));
    fs::remove(neverSaved);
    EXPECT_EQ("", next_start({_path.string()}));
}

// ---- One file with several paths

#ifndef _WIN32 // where a link needs special rights
class SeveralPathsTest : public EmptyDocumentTest
{
protected:
    void SetUp() override {
        EmptyDocumentTest::SetUp();
        _pConfig->timelineEnabled = false;
        // the pages are more than sqlite keeps in memory, and are read when they are needed
        save_typed("e", std::string(3000000, 'z'));
        save_typed("b", std::string(3000000, 'y'));
        reopen(_path);
        _number = query(_path, "SELECT count(*) FROM node");
        _otherFolder = _links.path().toStdString() + "/folder";
        std::filesystem::create_directory_symlink(_folder.string(), _otherFolder.string());
        _link = fs::path{_links.path().toStdString()} / "link.ctbx";
        std::filesystem::create_symlink(_path.string(), _link.string());
    }
    void expect_whole(const fs::path& filepath) {
        ASSERT_GT(fs::file_size(filepath), 6000000u);
        EXPECT_EQ(_number, query(filepath, "SELECT count(*) FROM node"));
        EXPECT_NE(std::string::npos, query(filepath, "SELECT substr(txt, 1, 300) FROM node").find("zzz"));
        EXPECT_TRUE(opens(filepath));
    }
    QTemporaryDir _links;
    fs::path      _otherFolder, _link;
    std::string   _number;
};

TEST_F(SeveralPathsTest, SaveAsOverTheOpenDocument)
{
    for (const fs::path& other : {_otherFolder / "saved.ctbx", _link}) {
        SCOPED_TRACE(other.string());
        const std::string seen = choose(other, [this]() { actions()->file_save_as(); });
        EXPECT_NE(std::string::npos, seen.find("in use cannot be overwritten")) << seen;
        expect_whole(_path);
    }
    // the exports have the same function below them
    CtString error;
    const fs::path other = _otherFolder / "saved.ctbx";
    EXPECT_FALSE(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(_pWin, other, error, CtExporting::ALL_TREE)});
    EXPECT_FALSE(error.empty());
    expect_whole(_path);
    type("d", "later ");
    ASSERT_TRUE(_pWin->file_save(false));
    EXPECT_TRUE(save_as(_folder / "other.ctbx", error)) << error.raw();
    expect_whole(_folder / "other.ctbx");
}

TEST_F(SeveralPathsTest, SaveAsOverTheDocumentOfAnotherWindow)
{
    const fs::path document = _folder / "other.ctbx";
    ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, document));
    CtMainWin* const pOther = open_document(document);
    const std::string before = query(document, ALL_ROWS);
    const std::string seen = choose(document, [this]() { actions()->file_save_as(); });
    EXPECT_NE(std::string::npos, seen.find("in use cannot be overwritten")) << seen;
    EXPECT_EQ(before, query(document, ALL_ROWS));
    close_window(pOther);
}

TEST_F(SeveralPathsTest, SaveAsOverALink)
{
    const fs::path real = _folder / "real.ctbx";
    ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, real));
    fs::remove(_link);
    std::filesystem::create_symlink(real.string(), _link.string());
    ASSERT_TRUE(_pWin->file_save_as(_link));
    EXPECT_TRUE(std::filesystem::is_symlink(_link.string()));
    expect_whole(real);
    save_typed("d", "later ");
    EXPECT_NE(std::string::npos, query(real, "SELECT txt FROM node WHERE name='d'").find("later "));
}

// The link stays, and the changes go into the real file. The second round: a link to a link
TEST_F(SeveralPathsTest, FailedSaveOfALink)
{
    const fs::path second = fs::path{_links.path().toStdString()} / "second.ctbx";
    std::filesystem::create_symlink(_link.string(), second.string());
    for (const fs::path& link : {_link, second}) {
        SCOPED_TRACE(link.string());
        (void)query(_path, "CREATE TRIGGER refuse BEFORE INSERT ON node BEGIN SELECT RAISE(ABORT, 'refused'); END");
        reopen(link);
        type("d", "refused ");
        node("d").pending_edit_db_node_prop();
        EXPECT_FALSE(_pWin->file_save(false));
        EXPECT_TRUE(std::filesystem::is_symlink(link.string())) << "the link is gone";
        (void)query(_path, "DROP TRIGGER refuse");
        reopen(link);
        const std::string text = "saved in " + link.filename().string();
        save_typed("d", text);
        EXPECT_NE(std::string::npos, query(_path, "SELECT txt FROM node WHERE name='d'").find(text));
    }
}

// The same document through another path is shown in its window
TEST_F(SeveralPathsTest, WindowOfTheDocument)
{
    EXPECT_EQ(_pWin, _app.get_window_by_path((_otherFolder / "saved.ctbx").string()));
    EXPECT_EQ(_pWin, _app.get_window_by_path(_link.string()));
    EXPECT_EQ(_pWin, _app.get_window_by_path(_path.string()));
    EXPECT_FALSE(_app.get_window_by_path((_folder / "none.ctbx").string()));
    EXPECT_FALSE(_app.get_window_by_path(UT::testCtbDocPath));
}

// ---- The file was replaced by one that is not a document. The connection to the old one is the only way to the pages

class ReplacedFileTest : public EmptyDocumentTest, public ::testing::WithParamInterface<const char*>
{
protected:
    void replace() {
        const std::string kind = GetParam();
        const fs::path other = _folder / "replacement";
        if ("half" == kind) {
            ASSERT_TRUE(fs::copy_file(_path, other));
            std::filesystem::resize_file(other.string(), std::filesystem::file_size(other.string()) / 2);
        }
        else {
            std::ofstream{other.string(), std::ios::binary} << ("empty" == kind ? "" : "damaged document");
        }
        std::filesystem::rename(other.string(), _path.string());
    }
};
INSTANTIATE_TEST_SUITE_P(Saving, ReplacedFileTest, ::testing::Values("empty", "damaged", "half"));

TEST_P(ReplacedFileTest, ThePagesCanStillBeSaved)
{
    const std::string pages = query(_path, "SELECT count(*), sum(length(txt)) FROM node WHERE name != 'd'");
    reopen(_path); // no page is in memory
    type("d", "mine ");
    replace();
    const std::string replacement = fs::file_get_contents(_path.string());
    EXPECT_FALSE(_pWin->file_save(false));
    CtString error;
    EXPECT_FALSE(save(error));
    EXPECT_EQ(replacement, fs::file_get_contents(_path.string()));
    EXPECT_FALSE(_pWin->get_ct_storage()->try_reopen(error)); // when a page could not be read
    const fs::path rescued = _folder / "rescued.ctbx";
    ASSERT_TRUE(save_as(rescued, error)) << error.raw();
    EXPECT_NE(std::string::npos, query(rescued, ALL_ROWS).find("mine "));
    EXPECT_EQ(pages, query(rescued, "SELECT count(*), sum(length(txt)) FROM node WHERE name != 'd'"));
    // or in its place, when the user wants it
    std::string seen;
    EXPECT_EQ("question ", seen = with_answers([this]() { EXPECT_TRUE(_pWin->file_save(false)); })) << seen;
    EXPECT_FALSE(_pWin->get_file_save_needed());
    EXPECT_EQ(pages, query(_path, "SELECT count(*), sum(length(txt)) FROM node WHERE name != 'd'"));
    EXPECT_TRUE(opens(_path));
}

// ---- Errors while a document is read

namespace {

int readsBeforeTheError{-1}; // then one read fails. Less than 0: none
int numReads{0};

ssize_t pread_error(int fd, void* pData, size_t size, off_t offset)
{
    ++numReads;
    if (0 == readsBeforeTheError--) {
        errno = EIO;
        return -1;
    }
    return ::pread(fd, pData, size, offset);
}

void set_pread(sqlite3_syscall_ptr pFunction)
{
    sqlite3_vfs* const pVfs = sqlite3_vfs_find(nullptr);
    for (const char* name : {"pread", "pread64"}) (void)pVfs->xSetSystemCall(pVfs, name, pFunction);
}

} // namespace

// What is read is complete, or it is an error
TEST_F(EmptyDocumentTest, ReadErrors)
{
    _pConfig->timelineEnabled = false;
    (void)_pWin->get_ct_actions()->node_child_exist_or_create(node("d"), "below");
    CtDrawingCanvas canvas;
    canvas.width = canvas.height = 100;
    CtDrawingStroke stroke;
    stroke.points = {{1.5, 2.5}, {3.5, 4.5}};
    canvas.strokes = {stroke, stroke};
    CtTreeIter drawn = node("b");
    drawn.set_drawing_canvases({canvas});
    drawn.pending_edit_db_node_buff();
    _pWin->get_command_bridge()->getDocumentModel()->getNodeById(drawn.get_node_id())->getDrawingCanvasesMut() = {canvas};
    protect("sh");
    type("d", "more ");
    ASSERT_TRUE(_pWin->file_save(false));

    // The nodes, or a page that says that it cannot be read
    const auto f_all = [](CtMainWin* pWin) {
        std::vector<std::string> ret;
        pWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
            std::string page = std::to_string(treeIter.get_node_id()) + "<" + std::to_string(treeIter.parent() ? treeIter.parent().get_node_id() : 0) + " ";
            page += pWin->get_protected_areas().is_locked(treeIter.get_node_id()) ? "locked " : "";
            for (const CtDrawingCanvas& each : treeIter.get_drawing_canvases()) page += "canvas" + std::to_string(each.strokes.size()) + " ";
            const CtTextBufferPtr pBuffer = pWin->get_ct_storage()->get_delayed_text_buffer(treeIter.get_node_id());
            ret.push_back(page);
            ret.push_back(pBuffer ? buildContentFromBuffer(pBuffer).toXml().raw() : "error");
            return false; /* continue */
        });
        return ret;
    };
    const auto on_scope_exit = scope_guard([](void*) { readsBeforeTheError = -1; set_pread(nullptr); });
    set_pread(reinterpret_cast<sqlite3_syscall_ptr>(pread_error));
    std::vector<std::string> expected;
    {
        CtMainWin* const pOther = open_document(_path);
        numReads = 0;
        expected = f_all(pOther);
        close_window(pOther);
    }
    ASSERT_GE(expected.size(), 18u);
    numReads = 0;
    {
        CtMainWin* const pOther = open_document(_path);
        (void)f_all(pOther);
        close_window(pOther);
    }
    const int num = numReads;
    ASSERT_GT(num, 10);
    int numNotOpened{0}, numPages{0};
    for (int i = 0; i < num; ++i) {
        SCOPED_TRACE("read " + std::to_string(i));
        CtMainWin* const pOther = new_window();
        readsBeforeTheError = i;
        if (pOther->file_open(_path, "", "")) {
            const std::vector<std::string> read = f_all(pOther);
            readsBeforeTheError = -1;
            EXPECT_EQ(expected.size(), read.size());
            for (size_t n = 0; n < std::min(expected.size(), read.size()); ++n) {
                if ("error" == read[n]) ++numPages;
                else EXPECT_EQ(expected[n], read[n]);
            }
        }
        else {
            readsBeforeTheError = -1;
            ++numNotOpened;
        }
        close_window(pOther);
        if (::testing::Test::HasFailure()) break;
    }
    EXPECT_GT(numNotOpened, 0);
    EXPECT_GT(numPages, 0);
    EXPECT_TRUE(opens(_path));
}

// Another program has the document for itself for a moment, or for longer
TEST_F(EmptyDocumentTest, OpenedWhileAnotherProgramWrites)
{
    _pConfig->backupCopy = true;
    save_typed("d", "second ");
    reopen(UT::testCtbDocPath); // the backup is in its place
    std::string backup;
    CtStorageControl::get_first_backup_file_or_dir(backup, _path.string(), _pConfig);
    ASSERT_TRUE(fs::is_regular_file(backup));
    const int numFiles = num_files();
    CtMainWin* const pOther = new_window();
    {
        DbLock lock{_path, "BEGIN EXCLUSIVE"};
        // one message, and no question about the backup
        EXPECT_EQ("message ", with_answers([&]() { EXPECT_FALSE(pOther->file_open(_path, "", "")); }));
        EXPECT_EQ(numFiles, num_files());
    }
    auto pLock = std::make_unique<DbLock>(_path, "BEGIN EXCLUSIVE");
    std::thread otherProgram{[&pLock]() {
        std::this_thread::sleep_for(std::chrono::milliseconds{300});
        pLock.reset();
    }};
    EXPECT_EQ("", with_answers([&]() { EXPECT_TRUE(pOther->file_open(_path, "", "")); }));
    otherProgram.join();
    EXPECT_NE(std::string::npos, nodes_of(pOther).find("second "));
    close_window(pOther);
}

#ifndef _WIN32
namespace {

// For each end of a write in a document: whether another program could write in it at that moment
std::vector<bool> s_isOpenToOthers;

int on_commit(void* pDb)
{
    const char* const filepath = sqlite3_db_filename(static_cast<sqlite3*>(pDb), "main");
    if (not str::endswith(filepath, ".ctbx")) return 0;
    const pid_t child = fork();
    if (0 == child) {
        // the lock of sqlite for the one that writes
        struct flock lock{};
        lock.l_type = F_WRLCK;
        lock.l_whence = SEEK_SET;
        lock.l_start = 0x40000000 + 1;
        lock.l_len = 1;
        const int file = open(filepath, O_RDWR);
        _exit(file >= 0 and 0 == fcntl(file, F_GETLK, &lock) and F_UNLCK != lock.l_type ? 0 : 1);
    }
    int status{-1};
    (void)waitpid(child, &status, 0);
    s_isOpenToOthers.push_back(0 != status);
    return 0;
}

int watch_commits(sqlite3* pDb, char**, const struct sqlite3_api_routines*)
{
    (void)sqlite3_commit_hook(pDb, on_commit, pDb);
    return SQLITE_OK;
}

} // namespace

// Once the save has looked that no other program has changed the file, none can do it until the end
TEST_F(EmptyDocumentTest, NoOtherProgramWritesInTheMiddleOfASave)
{
    _pConfig->backupCopy = true; // the save opens the file again after the copy
    type("d", "second ");
    s_isOpenToOthers.clear();
    const auto f_watch = reinterpret_cast<void (*)()>(watch_commits);
    ASSERT_EQ(SQLITE_OK, sqlite3_auto_extension(f_watch));
    _pWin->get_ct_actions()->file_save();
    (void)sqlite3_cancel_auto_extension(f_watch);
    EXPECT_EQ(std::vector<bool>{false}, s_isOpenToOthers);
    EXPECT_NE(std::string::npos, query(_path, "SELECT txt FROM node WHERE name='d'").find("second "));
}
#endif // !_WIN32

// The document that is open is loaded again only when the other program has ended its writing
TEST_F(EmptyDocumentTest, LoadedAgainAfterTheOtherProgram)
{
    reopen(_path);
    const std::string before = nodes_of(_pWin);
    {
        DbLock lock{_path, "BEGIN EXCLUSIVE"};
        std::filesystem::last_write_time(_path.string(), std::filesystem::file_time_type::clock::now() + std::chrono::seconds{10});
        EXPECT_EQ("", with_answers([this]() { _pWin->mod_time_check(); }));
        EXPECT_EQ(before, nodes_of(_pWin));
        EXPECT_EQ(_path, _pWin->get_ct_storage()->get_file_path());
    }
    (void)query(_path, "UPDATE node SET name='theirs' WHERE name='e'");
    std::filesystem::last_write_time(_path.string(), std::filesystem::file_time_type::clock::now() + std::chrono::seconds{20});
    EXPECT_EQ("", with_answers([this]() { _pWin->mod_time_check(); }));
    EXPECT_TRUE(node("theirs"));
}

// The user is told where the damaged file is
TEST_F(EmptyDocumentTest, WhereTheDamagedFileIs)
{
    _pConfig->backupCopy = true;
    save_typed("d", "second ");
    reopen(UT::testCtbDocPath);
    std::ofstream{_path.string(), std::ios::binary | std::ios::trunc} << "damaged document";
    CtMainWin* const pOther = new_window();
    const std::string seen = choose(_path, [&]() { EXPECT_TRUE(pOther->file_open(_path, "", "")); });
    const std::vector<std::string> damaged = files_with("damaged document");
    ASSERT_EQ(1u, damaged.size());
    EXPECT_NE(std::string::npos, seen.find(damaged.front())) << seen;
    close_window(pOther);
}
#endif // !_WIN32

// ---- Characters that XML does not have

class ControlCharactersTest : public EmptyDocumentTest
{
protected:
    const std::string FF{"\x0C"};
    int64_t add_image_at(const int64_t nodeId, const int offset) {
        const std::string sql = "INSERT INTO image (node_id, offset, justification, anchor, png) VALUES(" + std::to_string(nodeId) + "," +
                                std::to_string(offset) + ",'left','here',NULL); UPDATE node SET has_image=1 WHERE node_id=" + std::to_string(nodeId);
        (void)query(_path, sql.c_str());
        return nodeId;
    }
    void write_page(const int64_t nodeId, const std::string& text) {
        const std::string sql = "DELETE FROM image WHERE node_id=" + std::to_string(nodeId) + "; UPDATE node SET syntax='custom-colors', has_image=0, has_table=0, "
            "has_codebox=0, txt='<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<node><rich_text>" + text + "</rich_text></node>\n' WHERE node_id=" + std::to_string(nodeId);
        (void)query(_path, sql.c_str());
    }
    std::string page(const int64_t nodeId) {
        const CtTextBufferPtr pBuffer = _pWin->get_tree_store().get_node_from_node_id(nodeId).get_node_text_buffer();
        return pBuffer ? buildContentFromBuffer(pBuffer).getText().raw() : "error";
    }
    const std::string OBJECT{"\xEF\xBF\xBC"};
};

// A page that an older version has written. As the character itself, and as CherryTree writes it
TEST_F(ControlCharactersTest, PageOfAnOlderVersion)
{
    const int64_t id = node("c").get_node_id();
    for (const std::string& character : {FF, std::string{"\x1B"}, std::string{"\x01"}, std::string{"&#xC;"}, std::string{"&#12;"}, std::string{"\xEF\xBF\xBF"}}) {
        SCOPED_TRACE(character);
        write_page(id, "one" + character + "two" + character + "three");
        (void)add_image_at(id, 13); // at the end
        reopen(_path);
        EXPECT_EQ("one two three" + OBJECT, page(id));
        write_page(id, "one" + character + "two" + character + "three");
        (void)add_image_at(id, 7);
        reopen(_path);
        EXPECT_EQ("one two" + OBJECT + " three", page(id));
    }
}

// Or one that has already lost its characters
TEST_F(ControlCharactersTest, ObjectAfterTheEnd)
{
    const int64_t id = node("c").get_node_id();
    write_page(id, "one two");
    (void)add_image_at(id, 9);
    (void)add_image_at(id, 3000);
    reopen(_path);
    EXPECT_EQ("one two" + OBJECT + OBJECT, page(id));
}

TEST_F(ControlCharactersTest, TextFile)
{
    const fs::path file = _folder / "text file";
    std::ofstream{file.string(), std::ios::binary} << "one\x0Ctwo\x1Bthree";
    reopen(_path);
    ASSERT_TRUE(_pWin->file_insert_plain_text(file));
    const int64_t id = _pWin->curr_tree_iter().get_node_id();
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->end());
    actions()->object_insert(CtImageAnchor::make_desc("here"), "Insert anchor");
    ASSERT_TRUE(_pWin->file_save(false));
    reopen(_path);
    EXPECT_EQ("one two three" + OBJECT, page(id));
}

// In the cells of a table and in the texts of a drawing
TEST_F(ControlCharactersTest, TablesAndDrawings)
{
    CtTreeIter iter = node("c");
    const int64_t id = iter.get_node_id();
    _pWin->get_tree_view().set_cursor_safe(iter);
    CtWidgetDesc table = CtTableOps::make_table({{CtCellContent{}, CtCellContent{}}, {CtCellContent{}, CtCellContent{}}}, 60);
    table.richTableData[0][0].textSpans = {CtTextSpan{"a\x0B" "b"}};
    table.richTableData[1][1].textSpans = {CtTextSpan{"last"}};
    CtNodeContent content;
    content.append("before");
    content.append(table);
    const CtTextBufferPtr pBuffer = _pWin->get_new_text_buffer();
    buildBufferFromContent(content, pBuffer);
    iter.set_node_text_buffer(pBuffer);
    const auto f_expect_table = [&]() {
        const std::vector<PlacedObject> objects = objects_of(_pWin->get_tree_store().get_node_from_node_id(id));
        ASSERT_EQ(1u, objects.size());
        ASSERT_EQ(2u, objects[0].desc.richTableData.size());
        ASSERT_EQ(2u, objects[0].desc.richTableData[0].size());
        EXPECT_EQ("a b", objects[0].desc.richTableData[0][0].getPlainText().raw());
        EXPECT_EQ("last", objects[0].desc.richTableData[1][1].getPlainText().raw());
    };
    CtString error;
    ASSERT_TRUE(save(error)) << error.raw();
    reopen(_path);
    f_expect_table();
    // as an older version wrote it
    (void)query(_path, "UPDATE grid SET txt=replace(txt, 'a b', 'a' || char(11) || 'b')");
    EXPECT_NE(std::string::npos, query(_path, "SELECT txt FROM grid").find("a\x0B" "b"));
    reopen(_path);
    f_expect_table();
}

// The parameter: where the character is
class ControlCharactersInAnAreaTest : public ControlCharactersTest, public ::testing::WithParamInterface<const char*> {};
INSTANTIATE_TEST_SUITE_P(Saving, ControlCharactersInAnAreaTest, ::testing::Values("name", "text", "cell", "drawing", "code box", "tags"));

TEST_P(ControlCharactersInAnAreaTest, TheAreaOpensAgain)
{
    const std::string where = GetParam();
    const int64_t id = node("e").get_node_id();
    if ("code box" == where) {
        const std::string sql = "INSERT INTO codebox (node_id, offset, justification, txt, syntax, width, height, is_width_pix) VALUES(" + std::to_string(id) +
                                ",0,'left','a' || char(12) || 'b','c',300,200,1); UPDATE node SET has_codebox=1 WHERE node_id=" + std::to_string(id);
        (void)query(_path, sql.c_str());
        reopen(_path);
    }
    CtTreeIter iter = _pWin->get_tree_store().get_node_from_node_id(id);
    _pWin->get_tree_view().set_cursor_safe(iter);
    if ("name" == where or "tags" == where) {
        const CtNodeProps oldProps = nodePropsFromIter(iter);
        CtNodeProps newProps = oldProps;
        ("name" == where ? newProps.name : newProps.tags) = "a\x0B" "b";
        bridge()->pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge()->getDocumentModel().get(), id, oldProps, newProps));
    }
    else if ("text" == where) _pWin->curr_buffer()->insert(_pWin->curr_buffer()->begin(), "a\x0B" "b");
    else if ("cell" == where) {
        CtWidgetDesc table = CtTableOps::make_table({{CtCellContent{}}}, 60);
        table.richTableData[0][0].textSpans = {CtTextSpan{"a\x0B" "b"}};
        actions()->object_insert(table, "Insert table");
    }
    else if ("drawing" == where) {
        CtDrawingCanvas canvas;
        canvas.name = "a\x0B" "b";
        CtDrawingStroke stroke;
        stroke.type = CtDrawingElementType::Text;
        stroke.textContent = "a\x0B" "b";
        stroke.points = {{1, 2}};
        canvas.strokes = {stroke};
        iter.set_drawing_canvases({canvas});
        bridge()->getDocumentModel()->getNodeById(id)->getDrawingCanvasesMut() = {canvas};
    }
    protect("d");
    const std::string text = page(id);
    CtString error;
    CtProtectedAreas& areas = _pWin->get_protected_areas();
    ASSERT_TRUE(areas.protect(iter, "swordfish", error)) << error.raw();
    ASSERT_TRUE(_pWin->file_save(false));
    ASSERT_TRUE(areas.lock(id, error)) << error.raw();
    ASSERT_TRUE(areas.unlock(id, "swordfish", error)) << error.raw();
    reopen(_path);
    ASSERT_TRUE(areas.unlock(id, "swordfish", error)) << error.raw();
    EXPECT_EQ(str::replace(text, "\x0B", " "), page(id));
    iter = _pWin->get_tree_store().get_node_from_node_id(id);
    if ("drawing" == where) {
        ASSERT_EQ(1u, iter.get_drawing_canvases().size());
        EXPECT_EQ("a b", iter.get_drawing_canvases()[0].name);
        EXPECT_EQ("a b", iter.get_drawing_canvases()[0].strokes.at(0).textContent);
    }
}

// The encrypted text of an area that an older version has locked
TEST_F(ControlCharactersTest, AreaOfAnOlderVersion)
{
    CtTreeIter iter = node("d");
    _pWin->get_tree_view().set_cursor_safe(iter);
    _pWin->curr_buffer()->set_text("one@two");
    std::string xml = CtProtectedAreaSerial::subtree_to_xml(_pWin, iter);
    const size_t pos = xml.find("one@two");
    ASSERT_NE(std::string::npos, pos);
    xml[pos + 3] = '\x0B';
    ASSERT_TRUE(CtProtectedAreaSerial::subtree_from_xml(_pWin, xml, iter));
    EXPECT_EQ("one two", page(iter.get_node_id()));
}

// ---- Numbers, in a language that writes decimals with a comma

#ifndef _WIN32
class DecimalCommaTest : public EmptyDocumentTest
{
protected:
    void SetUp() override {
        EmptyDocumentTest::SetUp();
        if (not UT::set_decimal_comma()) GTEST_SKIP() << "there is no such language here";
    }
    void TearDown() override {
        UT::set_decimal_point();
        EmptyDocumentTest::TearDown();
    }
};

TEST_F(DecimalCommaTest, DrawingInAnArea)
{
    CtTreeIter iter = node("d");
    const int64_t id = iter.get_node_id();
    iter.set_drawing_canvases({UT::drawing_with_decimals()});
    bridge()->getDocumentModel()->getNodeById(id)->getDrawingCanvasesMut() = {UT::drawing_with_decimals()};
    protect("d");
    CtString error;
    CtProtectedAreas& areas = _pWin->get_protected_areas();
    ASSERT_TRUE(areas.lock(id, error)) << error.raw();
    ASSERT_TRUE(areas.unlock(id, "swordfish", error)) << error.raw();
    const auto f_expect = [&]() {
        const std::vector<CtDrawingCanvas> canvases = _pWin->get_tree_store().get_node_from_node_id(id).get_drawing_canvases();
        ASSERT_EQ(1u, canvases.size());
        UT::expect_same_drawing(UT::drawing_with_decimals(), canvases[0]);
    };
    f_expect();
    // and in another language
    ASSERT_TRUE(_pWin->file_save(false));
    UT::set_decimal_point();
    reopen(_path);
    ASSERT_TRUE(areas.unlock(id, "swordfish", error)) << error.raw();
    f_expect();
}
#endif // !_WIN32
