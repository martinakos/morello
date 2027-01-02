/*
 * ct_storage_control.cc
 *
 * Copyright 2009-2026 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2026 Evgenii Gurianov <https://github.com/txe>
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 * Changed for CherryTree DocModel and Morello in 2026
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

#include "ct_storage_control.h"
#include "ct_buffer_converter.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_node_commands.h"
#include "ct_protected_area.h"
#include "ct_timeline_panel.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cstdlib>
#include <tuple>
#include <utility>

/*static*/fs::path CtStorageControl::get_temporary_path(const fs::path& file_path)
{
    const std::string path = file_path.string(), name = file_path.filename().string();
    return path.substr(0, path.size() - name.size()) + QString::fromStdString(name).left(40).toStdString() +
           std::to_string(ct_monotonic_usec()) + file_path.extension();
}

// Puts a document back in the place of one that could not be written. When it cannot, the error says where the document is
static void restore_document(const fs::path& saved_file, const fs::path& file_path, CtString& error)
{
    // sqlite would put the content that this file is the journal of into the document
    fs::path journal = file_path;
    journal += "-journal";
    fs::remove(journal);
    if (not fs::move_file(saved_file, file_path)) {
        error += CtString{"\n\n"} + str::format(_("The file as it was before is now in %s"), fs::to_show(saved_file));
    }
}

/*static*/bool CtStorageControl::move_document(const fs::path& from, const fs::path& to)
{
    if (not fs::move_file(from, to)) return false;
    const std::string journal = from.string() + "-journal";
    if (fs::is_regular_file(journal)) (void)fs::move_file(journal, to.string() + "-journal");
    return true;
}

/*static*/CtStorageControl::NotedFile CtStorageControl::_look_at(const fs::path& file_path, QFile* pFile/*= nullptr*/)
{
    NotedFile ret;
    ret.state = fs::file_state(file_path);
    QFile own_file;
    QFile& file = pFile ? *pFile : own_file;
    file.setFileName(QString::fromStdString(file_path.string()));
    if (file.open(QIODevice::ReadOnly) and file.seek(24)) ret.counter = file.read(4).toStdString();
    return ret;
}

/*static*/std::set<std::string> CtStorageControl::_toldTimelineFiles, CtStorageControl::_toldTimelineTexts;

static CtString old_text_in_timeline_file()
{
    return _("This file can still have old text of your protected nodes, without encryption. You can delete the file when you do not need its history.");
}

static CtString changed_outside_text(const fs::path& file_path)
{
    return str::format(_("Another program has changed the file %s."), fs::to_show(file_path));
}

/*static*/CtStorageControl* CtStorageControl::create_dummy_storage(CtMainWin* pCtMainWin)
{
    return new CtStorageControl{pCtMainWin};
}

/*static*/CtString CtStorageControl::why_not_supported(const fs::path& file_path)
{
    const CtString how = _("Open it in cherrytree-docmodel, choose File > Save As, and save it as SQLite, Not Protected (.ctbx).");
    const CtString start = file_path.filename().string() + "\n\n";
    if (fs::is_directory(file_path)) {
        return start + _("Morello does not open documents that are a folder with files.") + "\n" + how;
    }
    if (CtDocEncrypt::True == fs::get_doc_encrypt_from_file_ext(file_path)) {
        return start + _("Morello does not open encrypted documents. It has password protected areas.") + "\n" + how;
    }
    switch (fs::get_doc_type_from_file_ext(file_path)) {
        case CtDocType::SQLite:
            if (CtStorageSqlite::get_format_version(file_path) <= CtStorageSqlite::FORMAT_VERSION) return "";
            return start + _("This document needs a newer version of Morello. Install the newest version to open it.");
        case CtDocType::XML: return start + _("Morello does not open XML documents.") + "\n" + how;
        default: return start + _("This is not a document of Morello.");
    }
}

/*static*/CtStorageControl* CtStorageControl::load_from(CtMainWin* pCtMainWin,
                                                        const fs::path& file_path,
                                                        CtString& error)
{
    try {
        const CtString reason = why_not_supported(file_path);
        if (not reason.empty()) throw std::runtime_error(reason);
        if (not fs::is_regular_file(file_path)) throw std::runtime_error("no file");

        auto pStorage = std::make_unique<CtStorageSqlite>(pCtMainWin);
        if (not pStorage->populate_treestore(file_path, error)) throw std::runtime_error(error);

        auto doc = std::unique_ptr<CtStorageControl>{new CtStorageControl{pCtMainWin}};
        doc->_file_path = file_path;
        doc->_storage = std::move(pStorage);
        doc->note_file();

        // They are written the next time the document is saved, whatever it is saved for
        const std::vector<int64_t> separated = doc->_storage->get_separated_shared_nodes();
        for (const int64_t node_id : separated) doc->pending_new_db_node(node_id);
        doc->_numSeparated = separated.size();
        const CtStorageSqlite::RecoveredNodes& recovered = doc->_storage->get_recovered_nodes();
        if (recovered.num > 0u) doc->pending_new_db_node(recovered.parent_id);
        for (const int64_t node_id : recovered.child_ids) doc->pending_edit_db_node_hier(node_id);
        doc->_numRecovered = recovered.num;

        // when it is not possible now, the next save tries it again
        if (not doc->hide_protected_content_in_timeline_file()) {
            for (const int64_t area_id : pCtMainWin->get_protected_areas().area_ids()) doc->_syncPending.timeline_nodes_to_hide[area_id] = area_id;
        }
        if (doc->_pCtConfig->timelineEnabled) (void)doc->_read_timeline();
        return doc.release();
    }
    catch (std::exception& e) {
        ctlog::error(e.what());
        error = e.what();
        return nullptr;
    }
}

/*static*/bool CtStorageControl::document_integrity_check_pass(CtMainWin* pCtMainWin, const fs::path& file_path, CtString& error)
{
    CtStorageSqlite storage{pCtMainWin};
    storage.set_is_dry_run();
    return storage.populate_treestore(file_path, error);
}

static std::string name_of_first_backup(const std::string& file_path)
{
    return CtConst::CHAR_DOT + fs::path_get_basename(file_path) + CtConst::CHAR_TILDE;
}

// Each document has its own folder in the one of the preferences
static std::string custom_backup_dir(const std::string& file_path, const CtConfig* pCtConfig)
{
    std::string hash_dir = file_path;
    for (const char* separator : {"\\", "/", ":", "?"}) hash_dir = str::replace(hash_dir, separator, "_");
    return fs::build_filename(pCtConfig->customBackupDir, hash_dir);
}

std::vector<fs::path> CtStorageControl::get_backup_files()
{
    // the last copy may still be on its way to its place
    const auto pReached = std::make_shared<std::promise<void>>();
    if (_backupQueue.push_back(std::make_shared<BackupJob>(BackupJob{"", "", pReached}))) pReached->get_future().wait();

    const std::string file_path = _file_path.string();
    std::vector<std::string> folders{fs::path_get_dirname(file_path)};
    // also when it is switched off now
    if (not _pCtConfig->customBackupDir.empty()) folders.push_back(custom_backup_dir(file_path, _pCtConfig));
    std::vector<fs::path> ret;
    const auto f_add = [&ret](const std::string& path) {
        if (const QFileInfo info{QString::fromStdString(path)}; info.isFile() and not info.isSymLink()) ret.push_back(path);
    };
    for (const std::string& folder : folders) {
        const std::string first = fs::build_filename(folder, name_of_first_backup(file_path));
        // the most that the preferences allow
        for (size_t i = 0; i < 100u; ++i) f_add(first + std::string(i, '~'));
        f_add(first.substr(0, first.size() - 1u) + AGENT_BACKUP_EXTENSION);
    }
    return ret;
}

bool CtStorageControl::are_new_areas_in_file() const
{
    CtStorageSqlite storage{_pCtMainWin};
    storage.set_is_dry_run();
    CtString error;
    try {
        if (not storage.populate_treestore(_file_path, error)) throw std::runtime_error(error);
        const CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
        return areas.are_new_areas_in(storage.read_protected_areas()) and false == CtStorageSqlite::has_plain_nodes(_file_path, areas.get_new_saved_areas().nodes);
    }
    catch (const std::exception& e) {
        ctlog::warn("{}: {}", __FUNCTION__, e.what());
        return false;
    }
}

/*static*/void CtStorageControl::get_first_backup_file_or_dir(std::string& out_first_backup_file_or_dir,
                                                              const std::string& file_or_dir_path,
                                                              const CtConfig* pCtConfig)
{
    // backups with tildas can either be in the same directory where the db is or in a custom backup dir
    // main_backup is always in the same directory of the main db
    std::string backup_dirname;
    if (pCtConfig->customBackupDirOn and not pCtConfig->customBackupDir.empty()) {
        // backup path in custom dir: /custom_dir/full_file_path/filename.ext~
        backup_dirname = custom_backup_dir(file_or_dir_path, pCtConfig);
        if (not fs::mkdir_with_parents(backup_dirname)) {
            ctlog::error("failed to create backup directory: {}", backup_dirname);
            backup_dirname.clear();
        }
    }
    if (backup_dirname.empty()) backup_dirname = fs::path_get_dirname(file_or_dir_path);
    out_first_backup_file_or_dir =
        fs::build_filename(backup_dirname, name_of_first_backup(file_or_dir_path));
}

/*static*/CtStorageControl* CtStorageControl::save_as(CtMainWin* pCtMainWin,
                                                      const fs::path& file_path_given,
                                                      CtString& error,
                                                      const CtExporting export_type,
                                                      const int start_offset/*= 0*/,
                                                      const int end_offset/*= -1*/)
{
    const auto on_scope_exit = scope_guard([&](void*) { pCtMainWin->status_pop(); });
    pCtMainWin->status_push(_("Writing to Disk..."));

    // a link stays a link
    const fs::path file_path = fs::canonical(file_path_given);
    CtStorageControl* const pCurrent = pCtMainWin->get_ct_storage();
    const bool is_over_itself = pCurrent and fs::is_same_file(file_path, pCurrent->get_file_path());
    if (is_over_itself and CtExporting::NONESAVEAS != export_type) {
        error = _("The file/folder in use cannot be overwritten!\nPlease use a different name or location.");
        return nullptr;
    }

    if (fs::is_regular_file(file_path) and CtStorageSqlite::is_in_use(file_path)) {
        error = CtStorageSqlite::in_use_text(file_path);
        return nullptr;
    }
    // A newer version of the program has written it meanwhile
    if (is_over_itself) {
        error = why_not_supported(file_path);
        if (not error.empty()) return nullptr;
    }

    // Written beside, and then put in its place: until then a file that is there stays, and this document can be read from it
    const fs::path new_file = get_temporary_path(file_path);
    fs::path replaced_file;
    try {
        auto storage = std::make_unique<CtStorageSqlite>(pCtMainWin);
        // will save all data because it's the first time
        if (not storage->save_treestore(new_file, CtStorageSyncPending{}, error, export_type, start_offset, end_offset)) {
            if (str::startswith(error, "sqlite3_open")) error = str::format(_("You Have No Write Access to %s"), file_path.parent_path().string());
            throw std::runtime_error(error);
        }

        auto doc = std::unique_ptr<CtStorageControl>{new CtStorageControl{pCtMainWin}};
        if (fs::is_regular_file(file_path)) {
            fs::copy_permissions(file_path, new_file);
            // what another program has written goes to the backups
            if (is_over_itself and doc->_pCtConfig->backupCopy and doc->_pCtConfig->backupNum > 0) {
                CtString problem;
                replaced_file = get_temporary_path(file_path);
                if (not document_integrity_check_pass(pCtMainWin, file_path, problem) or not fs::copy_file(file_path, replaced_file)) {
                    ctlog::warn("{} no backup of {}: {}", __FUNCTION__, file_path.string(), problem);
                    replaced_file.clear();
                }
            }
        }
#ifdef _WIN32
        // an open file cannot be replaced
        if (is_over_itself and pCurrent->_storage) pCurrent->_storage->close_connect();
#endif
        if (not storage->move_to(file_path)) {
#ifdef _WIN32
            if (is_over_itself and pCurrent->_storage) pCurrent->_storage->reopen_connect();
#endif
            throw std::runtime_error(str::format(_("You Have No Write Access to %s"), file_path.parent_path().string()));
        }
        doc->_file_path = file_path;
        doc->_storage = std::move(storage);
        doc->_savedOnce = true;
        doc->note_file();
        if (not replaced_file.empty()) doc->_backupQueue.push_back(std::make_shared<BackupJob>(BackupJob{file_path.string(), replaced_file.string()}));

        const bool whole_document = CtExporting::NONESAVEAS == export_type or CtExporting::ALL_TREE == export_type;
        if (doc->_pCtConfig->timelineEnabled) {
            // also when there are none: the file may be there, from a document overwritten
            doc->_isTimelineRead = doc->_write_timeline_entries(whole_document ? pCtMainWin->get_timeline_panel()->get_all_entries() : std::vector<CtTimelineEntry>{});
            if (not doc->_isTimelineRead) doc->_note_timeline_problem(TimelineProblem::File);
        }
        return doc.release();
    }
    catch (std::exception& e) {
        error = e.what();
        for (const fs::path& unused : {new_file, replaced_file}) {
            if (not unused.empty() and fs::is_regular_file(unused)) fs::remove(unused);
        }
        ctlog::error("{}", CtMiscUtil::error_for_log(error));
        return nullptr;
    }
}

/*static*/std::list<std::pair<CtTreeIter, CtStorageNodeState>> CtStorageControl::get_sorted_by_level_nodes_to_write(
    CtTreeStore* pCtTreeStore,
    const std::unordered_map<int64_t, CtStorageNodeState>& nodes_to_write_dict)
{
    std::list<std::pair<CtTreeIter, CtStorageNodeState>> ret_list;
    for (const auto& [node_id, node_state] : nodes_to_write_dict) {
        const CtTreeIter treeIter = pCtTreeStore->get_node_from_node_id(node_id);
        if (treeIter) ret_list.emplace_back(treeIter, node_state);
    }
    // from the root to the leaves
    ret_list.sort([](const auto& a, const auto& b) { return a.first.get_depth() < b.first.get_depth(); });
    return ret_list;
}

bool CtStorageControl::try_reopen(CtString& error)
{
    try {
        if (not _storage) throw std::runtime_error("storage not initialized");
        if (is_changed_outside()) throw std::runtime_error(changed_outside_text(_file_path));
        _storage->try_reopen();
        return true;
    }
    catch (std::exception& e) {
        ctlog::error(e.what());
        error = e.what();
        return false;
    }
}

bool CtStorageControl::save(const bool need_vacuum, CtString& error)
{
    _pCtMainWin->status_push(_("Writing to Disk..."));

    // backup system
    // before writing make a main backup as file.ext!
    // then write changes into the original. If it's OK, then put the main backup to backup rotate
    // if it's not, copy file.ext! back;

    const fs::path main_backup = get_temporary_path(_file_path);
    // the first save of a document always has one
    const bool need_main_backup = (_pCtConfig->backupCopy and _pCtConfig->backupNum > 0) or not _savedOnce;
    bool has_main_backup{false};
    bool is_testing{false}, is_connected{false};
    bool is_writing{false}; // before it, nothing in the file is from here, and nothing has to be put back
    QFile looked_at; // stays open until the end of the write

    const auto on_scope_exit = scope_guard([this](void*) { _pCtMainWin->status_pop(); });

    try {
        if (_file_path.empty() or not _storage) throw std::runtime_error("storage not initialized");

        if (is_changed_outside()) throw std::runtime_error(changed_outside_text(_file_path));
        // sqlite could lose connection
        is_testing = true;
        _storage->test_connection();
        is_connected = true;
        note_file(); // the test writes

        if (need_main_backup) {
            _storage->close_connect(); // temporary, because of sqlite keeping the file
            if (not fs::copy_file(_file_path, main_backup)) {
                throw std::runtime_error(str::format(_("You Have No Write Access to %s"), _file_path.parent_path().string()));
            }
            has_main_backup = true;
            _storage->reopen_connect();
        }
        _storage->begin_write();
        if (is_changed_outside(&looked_at)) {
            _storage->cancel_write();
            throw std::runtime_error(changed_outside_text(_file_path));
        }
        is_writing = true;
        // write the timeline to its separate storage if available
        bool is_timeline_hidden = write_timeline();
        // the panel has only entries without the text of these nodes, but its entries are not always the ones of the file
        if (is_timeline_hidden and not (_timelineStorage and _isTimelineRead) and not _syncPending.timeline_nodes_to_hide.empty()) {
            is_timeline_hidden = hide_protected_content_in_timeline_file(_syncPending.timeline_nodes_to_hide);
        }
        if (not is_timeline_hidden and not _syncPending.timeline_nodes_to_hide.empty()) _note_timeline_problem(TimelineProblem::OldText);
        if (not _storage->save_treestore(_file_path, _syncPending, error, CtExporting::NONESAVE)) {
            throw std::runtime_error(error);
        }
        // The document is in the file from here on: nothing may put the old one back
        if (need_vacuum) {
            try {
                _storage->vacuum();
            }
            catch (std::exception& e) {
                ctlog::error(e.what());
                error = CtString{_("The document was saved, but the file could not be made smaller.")} + "\n\n" + e.what();
            }
        }
        if (has_main_backup) {
            _backupQueue.push_back(std::make_shared<BackupJob>(BackupJob{_file_path.string(), main_backup.string()}));
        }
        _savedOnce = true;
        note_file();
        _pCtMainWin->get_protected_areas().note_saved();
        CtStorageSyncPending still_pending;
        still_pending.fix_db_tables = false;
        // what could not go into the timeline file waits for the next time
        still_pending.timeline_to_write = _syncPending.timeline_to_write;
        if (not is_timeline_hidden) still_pending.timeline_nodes_to_hide = std::move(_syncPending.timeline_nodes_to_hide);
        _syncPending = std::move(still_pending);
        return true;
    }
    catch (std::exception& e) {
        error = e.what();
        // recover from backup
        try {
            // without the file, the connection is the only way to the pages that are not in memory
            if (_storage and is_connected) {
                _storage->close_connect();
                looked_at.close(); // Windows does not replace an open file
                if (has_main_backup and fs::is_regular_file(main_backup)) {
                    if (is_writing) restore_document(main_backup, _file_path, error);
                    else fs::remove(main_backup);
                }
                _storage->reopen_connect();
                if (is_writing) note_file();
            }
            else if (is_testing) {
                _finish_failed_write();
            }
        }
        catch (std::exception& e2) { ctlog::error(e2.what()); }

        ctlog::error("{}", CtMiscUtil::error_for_log(error));
        return false;
    }
}

CtTextBufferPtr CtStorageControl::get_delayed_text_buffer(const int64_t node_id) const
{
    if (not _storage) {
        ctlog::error("!! {} storage is not initialized", __FUNCTION__);
        return CtTextBufferPtr{};
    }
    return _storage->get_delayed_text_buffer(node_id);
}

CtStorageControl::CtStorageControl(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
 , _pCtConfig{pCtMainWin->get_ct_config()}
 , _pBackupThread{std::make_unique<std::thread>([this]() { _backup_thread(); })}
{
}

CtStorageControl::~CtStorageControl()
{
    // the copies that wait are put in their place first
    _backupQueue.push_back(nullptr);
    _pBackupThread->join();
}

void CtStorageControl::_backup_thread()
{
    while (const std::shared_ptr<BackupJob> pJob = _backupQueue.pop_front()) {
        if (pJob->pReached) {
            pJob->pReached->set_value();
            continue;
        }
        CtString error;
        if (not document_integrity_check_pass(_pCtMainWin, pJob->main_backup, error)) {
            ctlog::error("{} {}", __FUNCTION__, error);
            _pCtMainWin->error_msg_from_thread(_("Failed integrity check of the saved document. Try File-->Save As"));
        }
        else if (not _backup_job(*pJob)) {
            _pCtMainWin->error_msg_from_thread(str::format(_("You Have No Write Access to %s"), fs::path{pJob->file_path}.parent_path().string()));
        }
    }
}

bool CtStorageControl::_backup_job(const BackupJob& job)
{
    std::string first_backup_file;
    get_first_backup_file_or_dir(first_backup_file, job.file_path, _pCtConfig);
    // each backup gets one tilda more, from the oldest one
    for (int i = _pCtConfig->backupNum - 2; i >= 0; --i) {
        const std::string tilda_filepath = first_backup_file + std::string(static_cast<size_t>(i), '~');
        if (fs::is_regular_file(tilda_filepath) and not fs::move_file(tilda_filepath, tilda_filepath + "~")) return false;
    }
    return fs::move_file(job.main_backup, first_backup_file);
}

void CtStorageControl::pending_edit_db_node_prop(const int64_t node_id)
{
    CtStorageNodeState& node_state = _syncPending.nodes_to_write_dict.try_emplace(node_id, CtStorageNodeState{true/*is_update_of_existing*/}).first->second;
    node_state.prop = true;
}

void CtStorageControl::pending_edit_db_node_buff(const int64_t node_id)
{
    CtStorageNodeState& node_state = _syncPending.nodes_to_write_dict.try_emplace(node_id, CtStorageNodeState{true/*is_update_of_existing*/}).first->second;
    node_state.buff = true;
}

void CtStorageControl::pending_edit_db_node_hier(const int64_t node_id)
{
    CtStorageNodeState& node_state = _syncPending.nodes_to_write_dict.try_emplace(node_id, CtStorageNodeState{true/*is_update_of_existing*/}).first->second;
    node_state.hier = true;
}

void CtStorageControl::pending_new_db_node(const int64_t node_id)
{
    // If this node was previously scheduled for removal (e.g. undo of a delete,
    // or redo of an add), cancel that removal — the node is alive again.
    _syncPending.nodes_to_rm_set.erase(node_id);
    CtStorageNodeState node_state;
    node_state.is_update_of_existing = false;
    node_state.prop = true;
    node_state.buff = true;
    node_state.hier = true;
    _syncPending.nodes_to_write_dict[node_id] = node_state;
}

void CtStorageControl::pending_rm_db_nodes(const std::vector<int64_t>& node_ids)
{
    for (const int64_t node_id : node_ids) {
        if (0 != _syncPending.nodes_to_write_dict.count(node_id)) {
            // no need to write changes to a node that got to be removed
            _syncPending.nodes_to_write_dict.erase(node_id);
        }
        _syncPending.nodes_to_rm_set.insert(node_id);
    }
}

void CtStorageControl::pending_edit_db_bookmarks()
{
    _syncPending.bookmarks_to_write = true;
}

void CtStorageControl::pending_edit_db_timeline()
{
    _syncPending.timeline_to_write = true;
}

void CtStorageControl::pending_hide_timeline_nodes(const std::vector<int64_t>& node_ids, const int64_t area_id)
{
    for (const int64_t node_id : node_ids) _syncPending.timeline_nodes_to_hide[node_id] = area_id;
    _toldTimelineTexts.erase(_file_path.string());
}

bool CtStorageControl::hide_protected_content_in_timeline_file(const std::unordered_map<int64_t, int64_t>& area_by_node)
{
    const CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    if (not areas.has_any() and area_by_node.empty()) return true;

    std::unique_ptr<CtTimelineStorage> pOpenedHere;
    CtTimelineStorage* pTimelineStorage = _timelineStorage.get();
    if (not pTimelineStorage) {
        if (not fs::is_regular_file(CtTimelineStorage::get_timeline_file_path(_file_path))) return true;
        pOpenedHere = CtTimelineStorage::open(_file_path);
        pTimelineStorage = pOpenedHere.get();
    }
    bool is_read{false};
    std::vector<CtTimelineEntry> entries = pTimelineStorage->readEntries(&is_read);
    if (is_read) {
        if (not areas.hide_timeline_content(entries, area_by_node) or pTimelineStorage->writeEntries(entries)) return true;
        _note_timeline_problem(TimelineProblem::OldText);
    }
    if (not pTimelineStorage->is_damaged()) return false;
    pOpenedHere.reset();
    return _put_damaged_timeline_aside();
}

bool CtStorageControl::is_changed_outside(QFile* pFile/*= nullptr*/) const
{
    if (0 == _noted.state.mtimeMs or not fs::is_regular_file(_file_path)) return false;
    if (_isWriteUnfinished) _finish_failed_write();
    if (_isWriteUnfinished) return false; // it is not in order yet, and another program would have put it in order first
    const NotedFile now = _look_at(_file_path, pFile);
    if (now.counter.empty() or _noted.counter.empty()) return now.state != _noted.state;
    // some drives give the time in steps of 2 seconds, once the system reads it from them again
    return now.counter != _noted.counter or now.state.size != _noted.state.size or std::abs(now.state.mtimeMs - _noted.state.mtimeMs) > 2000;
}

void CtStorageControl::note_file()
{
    _noted = _look_at(_file_path);
    _isWriteUnfinished = false;
}

// A write of this program failed just after the file was compared. It has the old content, with another time
void CtStorageControl::_finish_failed_write() const
{
    _storage->finish_failed_write();
    const std::string journal = _file_path.string() + "-journal";
    _isWriteUnfinished = fs::is_regular_file(journal) and fs::file_size(journal) > 0;
    const NotedFile now = _look_at(_file_path);
    if (now.counter == _noted.counter and now.state.size == _noted.state.size) _noted = now;
}

void CtStorageControl::write_ocr(const int64_t node_id, const std::string& content, const std::string& ocr_text, const std::string& ocr_boxes, const bool in_table)
{
    if (not _storage) return; // not in a file yet: everything is written the first time
    // a file of an older version has no place for it, and gets one only when the user saves
    const bool hasPlace = _storage->get_nodes_with_images_missing_ocr().has_value();
    if (hasPlace and not is_changed_outside() and 0u == _pCtMainWin->get_protected_areas().node_ids_owned_by_areas().count(node_id)) {
        try {
            const bool written = _storage->write_ocr(node_id, content, ocr_text, ocr_boxes);
            note_file();
            if (written and not in_table) return; // a table is written with its page
        }
        catch (const std::exception& e) {
            ctlog::warn("{} node {}: {}", __FUNCTION__, node_id, e.what());
            _finish_failed_write();
        }
    }
    pending_edit_db_node_buff(node_id);
    if (hasPlace) _pCtMainWin->background_save_needed();
}

bool CtStorageControl::write_timeline()
{
    if (not _syncPending.timeline_to_write or not _storage or (not _timelineStorage and not _pCtConfig->timelineEnabled)) return true;
    // The panel does not have the entries of a file that could not be read, and they would be lost
    const auto f_write = [this]() { return _write_timeline_entries(_pCtMainWin->get_timeline_panel()->get_all_entries()); };
    bool is_written = (_isTimelineRead or _read_timeline()) and f_write();
    // the new file may have entries of another computer
    if (not is_written and _timelineStorage and _timelineStorage->is_replaced()) is_written = _read_timeline() and f_write();
    if (is_written) {
        _syncPending.timeline_to_write = false;
        _timelineProblem = TimelineProblem::None;
        return true;
    }
    _note_timeline_problem(TimelineProblem::File);
    return false;
}

bool CtStorageControl::_write_timeline_entries(const std::vector<CtTimelineEntry>& entries)
{
    if (_timelineStorage and _timelineStorage->writeEntries(entries)) return true;
    if (_timelineStorage and _timelineStorage->is_replaced()) return false;
    // It may have been opened when it could only be read
    if (not _timelineStorage or not _timelineStorage->is_damaged()) {
        _timelineStorage = CtTimelineStorage::open(_file_path);
        if (_timelineStorage->writeEntries(entries)) return true;
    }
    if (not _timelineStorage->is_damaged() or not _put_damaged_timeline_aside()) return false;
    _timelineStorage = CtTimelineStorage::open(_file_path);
    return _timelineStorage->writeEntries(entries);
}

bool CtStorageControl::_put_damaged_timeline_aside()
{
    if (CtDialogs::get_no_gui()) return false; // nobody would be told
    const fs::path timeline_file = CtTimelineStorage::get_timeline_file_path(_file_path);
    // Another program may be in the middle of writing it, e.g. one that keeps two folders the same. The next time is soon enough
    const int64_t age = QDateTime::currentMSecsSinceEpoch() - fs::file_state(timeline_file).mtimeMs;
    if (age >= 0 and age < 5000) return false;
    const fs::path aside = timeline_file.string() + ".damaged_" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz").toStdString();
    _timelineStorage.reset(); // an open file cannot be moved on Windows
    if (not move_document(timeline_file, aside)) {
        ctlog::error("{} -> {}", timeline_file.string(), aside.string());
        return false;
    }
    if (_isTimelineRead) pending_edit_db_timeline(); // all of it goes in the new file
    _timelineProblem = TimelineProblem::None;
    _timelineMessage = str::format(_("The timeline file of this document is damaged. It is now in %s, and the timeline goes on in a new file."), fs::to_show(aside));
    if (_pCtMainWin->get_protected_areas().has_any() or not _syncPending.timeline_nodes_to_hide.empty()) {
        _timelineMessage += CtString{"\n\n"} + old_text_in_timeline_file();
    }
    return true;
}

void CtStorageControl::_note_timeline_problem(const TimelineProblem problem)
{
    // a document that is only read has no history to lose
    if (not QFileInfo{QString::fromStdString(_file_path.string())}.isWritable()) return;
    _timelineProblem = std::max(_timelineProblem, problem);
}

CtString CtStorageControl::take_timeline_message()
{
    if (CtDialogs::get_no_gui()) return {}; // it waits for somebody who reads it
    CtString message = std::exchange(_timelineMessage, CtString{});
    const TimelineProblem problem = std::exchange(_timelineProblem, TimelineProblem::None);
    const bool is_old_text = TimelineProblem::OldText == problem;
    if (TimelineProblem::None == problem or not (is_old_text ? _toldTimelineTexts : _toldTimelineFiles).insert(_file_path.string()).second) return message;
    _toldTimelineFiles.insert(_file_path.string());
    if (not message.empty()) message += "\n\n";
    message += str::format(_("The timeline file %s could not be read or written. The document itself is not affected. Morello tries it again at each save, and until then the new entries of the timeline are not in the file."),
                           fs::to_show(CtTimelineStorage::get_timeline_file_path(_file_path)));
    if (is_old_text) message += CtString{"\n\n"} + old_text_in_timeline_file();
    return message;
}

void CtStorageControl::timeline_switched_on()
{
    if (_storage and not _isTimelineRead) (void)_read_timeline();
}

bool CtStorageControl::_read_timeline()
{
    _timelineStorage = CtTimelineStorage::open(_file_path);
    std::vector<CtTimelineEntry> entries = _timelineStorage->readEntries(&_isTimelineRead);
    if (not _isTimelineRead and _timelineStorage->is_damaged() and _put_damaged_timeline_aside()) {
        _timelineStorage = CtTimelineStorage::open(_file_path);
        entries = _timelineStorage->readEntries(&_isTimelineRead);
    }
    if (not _isTimelineRead) return false;
    // Not in the panel either, when the file could not be changed
    if (_pCtMainWin->get_protected_areas().hide_timeline_content(entries, _syncPending.timeline_nodes_to_hide)) pending_edit_db_timeline();
    if (entries.empty()) return true;
    CtTimelinePanel* const pPanel = _pCtMainWin->get_timeline_panel();
    const std::vector<CtTimelineEntry> newer = pPanel->get_all_entries();
    // The panel has entries of the file already when another program has replaced it
    const auto f_key = [](const CtTimelineEntry& entry) { return std::make_tuple(entry.nodeId, entry.timestamp, entry.actionType, entry.actionDescription); };
    std::set<std::tuple<int64_t, int64_t, std::string, std::string>> known;
    for (const CtTimelineEntry& entry : newer) known.insert(f_key(entry));
    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const CtTimelineEntry& entry) { return 0u != known.count(f_key(entry)); }), entries.end());
    entries.insert(entries.begin(), newer.begin(), newer.end());
    pPanel->load_entries(entries);
    return true;
}

bool CtStorageControl::has_real_changes() const
{
    if (not _storage or _syncPending.nodes_to_write_dict.empty() or not _syncPending.nodes_to_rm_set.empty() or _syncPending.bookmarks_to_write) return true;
    for (const auto& [nodeId, state] : _syncPending.nodes_to_write_dict) {
        if (not state.is_update_of_existing or state.prop or state.hier) return true;
    }
    for (const auto& nodeState : _syncPending.nodes_to_write_dict) {
        const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeState.first);
        if (not treeIter or not _storage->is_page_as_in_file(treeIter)) return true;
    }
    return false;
}

std::vector<CtString> CtStorageControl::get_protected_node_names(const fs::path& path) const
{
    return CtStorageSqlite{_pCtMainWin}.read_protected_node_names(path);
}

// The same page with the links to the new numbers of the nodes. A link to a node that is not there goes away, and
// its text stays: otherwise it could lead to another node of this document
static CtNodeContent with_new_node_ids(const CtNodeContent& content, const std::map<int64_t, int64_t>& newIds)
{
    const auto f_change = [&newIds](std::map<std::string, std::string>& attributes) {
        const auto it = attributes.find(CtConst::TAG_LINK);
        if (attributes.end() == it or it->second.empty()) return;
        it->second = CtStrUtil::link_with_new_node_id(it->second, newIds);
        if (it->second.empty()) attributes.erase(it);
    };
    CtNodeContent ret;
    for (const CtContentElement& element : content.getElements()) {
        if (element.isTextSpan()) {
            auto attributes = element.textSpan.attributes;
            f_change(attributes);
            ret.append(element.textSpan.text, attributes);
            continue;
        }
        CtWidgetDesc object = element.widget;
        f_change(object.properties);
        for (auto& row : object.richTableData) {
            for (CtCellContent& cell : row) {
                for (CtTextSpan& span : cell.textSpans) f_change(span.attributes);
                for (CtWidgetDesc& inCell : cell.embeddedWidgets) f_change(inCell.properties);
            }
        }
        ret.append(object);
    }
    return ret;
}

void CtStorageControl::add_nodes_from_storage(const fs::path& path, const CtTreeIter& parent_iter)
{
    const CtString reason = why_not_supported(path);
    if (not reason.empty()) throw std::runtime_error(reason);
    if (not fs::is_regular_file(path)) throw std::runtime_error(ct_format("{} not a file", path.string()));

    // The tree changes only when everything could be read
    std::vector<CtStorageSqlite::ReadNode> nodes = CtStorageSqlite{_pCtMainWin}.read_nodes(path);
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    CtDocumentModel* const pModel = bridge.getDocumentModel().get();
    // One step for the undo
    auto compound = std::make_unique<CompoundCommand>("Import " + path.filename().string());
    compound->setDescriptionOfAPart("Import");
    int64_t nextNodeId = treeStore.node_id_get();
    // All of them before the first page, which can have links to the last one
    std::map<int64_t, int64_t> newIds;
    const std::function<void(const std::vector<CtStorageSqlite::ReadNode>&)> f_number = [&](const std::vector<CtStorageSqlite::ReadNode>& siblings) {
        for (const CtStorageSqlite::ReadNode& node : siblings) {
            newIds[node.data.nodeId] = nextNodeId++;
            f_number(node.children);
        }
    };
    f_number(nodes);
    std::function<void(std::vector<CtStorageSqlite::ReadNode>&, int64_t, int)> f_add;
    f_add = [&](std::vector<CtStorageSqlite::ReadNode>& siblings, const int64_t parentId, int position) {
        for (CtStorageSqlite::ReadNode& node : siblings) {
            const int64_t nodeId = newIds.at(node.data.nodeId);
            compound->addCommand(std::make_unique<AddNodeCommand>(pModel, nodeId, parentId, position++, static_cast<const CtNodeProps&>(node.data),
                                                                  with_new_node_ids(buildContentFromBuffer(node.data.pTextBuffer), newIds), node.data.drawingCanvases));
            node.data.pTextBuffer.reset();
            f_add(node.children, nodeId, 0);
        }
    };
    int position{0};
    for (CtTreeIter child = parent_iter ? parent_iter.first_child() : treeStore.get_iter_first(); child; ++child) ++position;
    f_add(nodes, parent_iter ? parent_iter.get_node_id() : 0, position);
    if (not compound->isEmpty()) bridge.pushNodeCommand(std::move(compound));
}
