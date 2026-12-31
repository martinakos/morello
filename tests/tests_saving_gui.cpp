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

#include "tests_gui_common.h"
#include "ct_dialogs.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include "ct_timeline_panel.h"
#include "ct_timeline_storage.h"
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <filesystem>
#include <fstream>
#include <sqlite3.h>
#ifndef _WIN32
#include <cerrno>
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
    const std::string before = query(_path, ALL_ROWS);
    CtString error;
    EXPECT_FALSE(save(error));
    EXPECT_NE(std::string::npos, error.raw().find("refused")) << error.raw();
    EXPECT_TRUE(before == query(_path, ALL_ROWS)) << "the file was changed by a save that failed";
    EXPECT_TRUE(opens(_path));

    (void)query(_path, "DROP TRIGGER refuse");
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
    if (GetParam()) {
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
