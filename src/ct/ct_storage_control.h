/*
 * ct_storage_control.h
 *
 * Copyright 2009-2025 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2025 Evgenii Gurianov <https://github.com/txe>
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

#pragma once

#include "ct_storage_sqlite.h"
#include "ct_timeline_storage.h"
#include "ct_treestore.h"
#include "ct_types.h"
#include <future>
#include <memory>
#include <set>
#include <string>
#include <thread>

class CtMainWin;
class QFile;

// The open document: what has to be written, saving with a backup, and the timeline file beside it
class CtStorageControl
{
public:
    // The copy of the document before the first change by an AI agent, beside the backups
    static constexpr const char* AGENT_BACKUP_EXTENSION{".agent-backup"};
    static CtStorageControl* create_dummy_storage(CtMainWin* pCtMainWin);
    static CtStorageControl* load_from(CtMainWin* pCtMainWin,
                                       const fs::path& file_path,
                                       CtString& error);
    // A file that is there is replaced when the new one is complete, and stays as it was after an error. The open
    // document can only be replaced by the whole document (NONESAVEAS)
    static CtStorageControl* save_as(CtMainWin* pCtMainWin,
                                     const fs::path& file_path,
                                     CtString& error,
                                     const CtExporting export_type,
                                     const int start_offset = 0,
                                     const int end_offset = -1);
    // Moves the file, with the journal of a program that did not end its writing
    static bool move_document(const fs::path& from, const fs::path& to);
    // Why the program does not open this file, or empty when it does
    static CtString why_not_supported(const fs::path& file_path);
    static bool document_integrity_check_pass(CtMainWin* pCtMainWin,
                                              const fs::path& file_path,
                                              CtString& error);
    static void get_first_backup_file_or_dir(std::string& out_first_backup_file_or_dir,
                                             const std::string& file_or_dir_path,
                                             const CtConfig* pCtConfig);
    // The backups that this program has made of this document, and its copy for the AI agents, in both folders of the preferences.
    // The ones of the last save are there too
    std::vector<fs::path> get_backup_files();
    // The document as it is in its file can be opened, and has the new protected areas
    bool are_new_areas_in_file() const;
    // For a copy in the same folder. With only the start of the name, because a file system limits its length
    static fs::path get_temporary_path(const fs::path& file_path);

    static std::list<std::pair<CtTreeIter, CtStorageNodeState>> get_sorted_by_level_nodes_to_write(
        CtTreeStore* pCtTreeStore,
        const std::unordered_map<int64_t, CtStorageNodeState>& nodes_to_write_dict);

    ~CtStorageControl();
    CtStorageControl(const CtStorageControl&) = delete;
    CtStorageControl& operator=(const CtStorageControl&) = delete;

    // Also true, with an error, when the document was saved and only the vacuum failed
    bool save(const bool need_vacuum, CtString& error);
    bool try_reopen(CtString& error);
    CtTextBufferPtr get_delayed_text_buffer(const int64_t node_id) const;
    const fs::path& get_file_path() const { return _file_path; }
    fs::path get_file_name() const { return _file_path.empty() ? "" : _file_path.filename(); }
    fs::path get_file_dir() const { return _file_path.empty() ? "" : _file_path.parent_path(); }

    // The file is there, and it is not the one that this program has read or written. In the middle of a write the file
    // has to stay open in pFile: when a program closes a file, Linux and macOS take away all its locks of this file, also the ones of sqlite
    bool is_changed_outside(QFile* pFile = nullptr) const;
    // The file as it is now is the one of this document
    void note_file();
    // What Morello does by itself goes into the file at once, without the changes of the user, or else with the next save
    void write_ocr(const int64_t node_id, const std::string& content, const std::string& ocr_text, const std::string& ocr_boxes, const bool in_table);
    // False when entries wait for the next time, because the timeline file could not be read or written
    bool write_timeline();
    // The timeline was switched on in the preferences: its entries in the file go in the panel
    void timeline_switched_on();
    // What the user has to know about the timeline file, or empty. Once for each document and session
    CtString take_timeline_message();
    // False when all the changes were undone: a save would write what the file already has. True if in doubt
    bool has_real_changes() const;
    const CtStorageSyncPending* get_storage_sync_pending() const { return &_syncPending; }
    CtStorageSqlite*            get_storage_entity() const { return _storage.get(); }
    // Nodes of an older version that showed the page of another one, and now have their own
    size_t                      get_num_separated_shared_nodes() const { return _numSeparated; }
    // Nodes of a damaged file that had no place in the tree
    size_t                      get_num_recovered_nodes() const { return _numRecovered; }

    void pending_edit_db_node_prop(const int64_t node_id);
    void pending_edit_db_node_buff(const int64_t node_id);
    void pending_edit_db_node_hier(const int64_t node_id);
    void pending_new_db_node(const int64_t node_id);
    void pending_rm_db_nodes(const std::vector<int64_t>& node_ids);
    void pending_edit_db_bookmarks();
    void pending_edit_db_timeline();
    void pending_hide_timeline_nodes(const std::vector<int64_t>& node_ids, const int64_t area_id);
    // Replaces in the timeline file the entries on nodes inside password protected areas
    // and on the given nodes. Also with the timeline off, when the document has a file
    // from when it was on. False when the file could not be read or written.
    bool hide_protected_content_in_timeline_file(const std::unordered_map<int64_t, int64_t>& area_by_node = {});

    // The protected nodes of another document
    std::vector<CtString> get_protected_node_names(const fs::path& path) const;
    // Adds the nodes of another document below this one, without the content of its protected areas.
    // Throws when it is not possible
    void add_nodes_from_storage(const fs::path& path, const CtTreeIter& parent_iter);

private:
    explicit CtStorageControl(CtMainWin* pCtMainWin);

    CtMainWin* const                   _pCtMainWin;
    CtConfig* const                    _pCtConfig;
    fs::path                           _file_path;
    // What the file was when this program read or wrote it
    struct NotedFile {
        fs::FileState state;
        std::string   counter; // sqlite changes it with each write
    };
    mutable NotedFile                  _noted;
    mutable bool                       _isWriteUnfinished{false}; // one of this program failed, and sqlite still has to put the old content back
    void _finish_failed_write() const;
    static NotedFile _look_at(const fs::path& file_path, QFile* pFile = nullptr);
    std::unique_ptr<CtStorageSqlite>   _storage;
    std::unique_ptr<CtTimelineStorage> _timelineStorage;
    CtStorageSyncPending               _syncPending;
    size_t                             _numSeparated{0u};
    size_t                             _numRecovered{0u};
    bool                               _savedOnce{false};
    bool                               _isTimelineRead{false};

    // Puts the entries of the timeline file in the panel, below the ones that are there
    bool _read_timeline();
    // Replaces the entries of the timeline file, and starts a new file when it is damaged
    bool _write_timeline_entries(const std::vector<CtTimelineEntry>& entries);
    // Gives a damaged timeline file another name. False when it stays where it is
    bool _put_damaged_timeline_aside();
    enum class TimelineProblem {
        None,
        File,    // the entries are not in the file
        OldText  // the file still has text of nodes that are protected now
    };
    void _note_timeline_problem(const TimelineProblem problem);
    TimelineProblem _timelineProblem{TimelineProblem::None};
    CtString        _timelineMessage;
    // The files that the user knows about, and the ones with old text, in all windows
    static std::set<std::string> _toldTimelineFiles, _toldTimelineTexts;

    // Checks and moves the copies made before each save
    struct BackupJob { std::string file_path; std::string main_backup; std::shared_ptr<std::promise<void>> pReached{}; };
    ThreadSafeDEQueue<std::shared_ptr<BackupJob>, 1000> _backupQueue;
    std::unique_ptr<std::thread> _pBackupThread;
    void _backup_thread();
    bool _backup_job(const BackupJob& job);
};
