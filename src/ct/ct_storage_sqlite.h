/*
 * ct_storage_sqlite.h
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

#include "ct_document_model.h"
#include "ct_filesystem.h"
#include "ct_protected_area.h"
#include "ct_text_buffer.h"
#include "ct_treestore.h"
#include "ct_types.h"
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <sqlite3.h>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class CtMainWin;

// The document file. Pages, objects and tables of older versions are converted when they are read:
// see "One kind of page and one kind of table" in ct_table_style.h
class CtStorageSqlite
{
public:
    explicit CtStorageSqlite(CtMainWin* pCtMainWin) : _pCtMainWin{pCtMainWin} {}
    ~CtStorageSqlite();
    CtStorageSqlite(const CtStorageSqlite&) = delete;
    CtStorageSqlite& operator=(const CtStorageSqlite&) = delete;

    // The version of the format, in the user_version of sqlite. It goes up when a document can have something that
    // the versions of the program before it would lose or could not save. Such a program does not open the document
    static constexpr uint32_t FORMAT_VERSION{1u};
    // 0 when the file has none: it is from before the number, or from another program
    static uint32_t get_format_version(const fs::path& file_path);

    // Reads the file without changing anything in the program. Also in another thread
    void set_is_dry_run() { _isDryRun = true; }

    void close_connect();
    void reopen_connect();
    void test_connection();
    void try_reopen();
    // The error for a file that another program has for itself
    static std::string in_use_text(const fs::path& file_path);
    static bool is_in_use(const fs::path& file_path);
    // From here on no other program writes, until save_treestore() or cancel_write(). Throws when one is writing
    void begin_write();
    void cancel_write();
    // After an error of the disk, sqlite puts the old content back the next time that it reads. This reads
    void finish_failed_write();
    // Puts the file of this document in the place of another one
    bool move_to(const fs::path& file_path);

    bool populate_treestore(const fs::path& file_path, CtString& error);
    // When it fails, a file that was there stays as it was
    bool save_treestore(const fs::path& file_path,
                        const CtStorageSyncPending& syncPending,
                        CtString& error,
                        const CtExporting export_type,
                        const int start_offset = 0,
                        const int end_offset = -1);
    void vacuum();
    // The names of the nodes of a file that are protected with a password
    std::vector<CtString> read_protected_node_names(const fs::path& path);
    // The nodes of a file with their pages, to import them. The content of the protected areas is missing.
    // Throws when one cannot be read
    struct ReadNode { CtNodeData data; std::vector<ReadNode> children; };
    std::vector<ReadNode> read_nodes(const fs::path& path);

    CtTextBufferPtr get_delayed_text_buffer(const int64_t node_id) const;
    // Whether the file already has the text, the objects and the drawings that the page has now. False if in doubt
    bool is_page_as_in_file(const CtTreeIter& tree_iter) const;
    // PNG images without OCR data, or nullopt when the file cannot tell
    std::optional<std::vector<int64_t>> get_nodes_with_images_missing_ocr() const;
    std::vector<int64_t> get_nodes_with_images_in_tables_missing_ocr() const;

    // Only the OCR data of the picture, in the page as it is in the file. False if it is not there
    bool write_ocr(const int64_t node_id, const std::string& content, const std::string& ocr_text, const std::string& ocr_boxes);

    // The nodes that showed the text of another one. Each has now its own copy, not yet in the file
    std::vector<int64_t> get_separated_shared_nodes() const;

    // The nodes of a damaged file that had no place in the tree. They are below a new node at its end, not yet in the file
    struct RecoveredNodes {
        int64_t              parent_id{0}; // the new node
        std::vector<int64_t> child_ids;    // right below it, each one with the nodes that it had
        size_t               num{0u};      // all of them
    };
    const RecoveredNodes& get_recovered_nodes() const { return _recovered; }

    // The encrypted blobs of the password protected areas. The table is created
    // on demand so that documents written by older versions gain it silently.
    // Records whose node is gone, or whose node no longer carries the protected
    // bit, are left over from a removed protection: they are skipped and their
    // ids reported through pStaleIdsOut so the caller can delete the rows.
    std::vector<CtProtectedAreaRecord> read_protected_areas(std::vector<int64_t>* pStaleIdsOut = nullptr) const;
    // Whether a file has one of these nodes (their number, and when they were created) without encryption.
    // It only reads the file. nullopt when that is not possible
    static std::optional<bool> has_plain_nodes(const fs::path& file_path, const std::map<int64_t, int64_t>& nodes);
    void write_protected_area(const CtProtectedAreaRecord& record);
    void remove_protected_area(const int64_t nodeId);

    static const std::string ERR_SQLITE_PREPV2;
    static const std::string ERR_SQLITE_STEP;

private:
    // Throws when the file is not there, unless it has to be created
    void _open_db(const fs::path& path, const bool create = false);
    void _close_db();
    void _renew_connection(const std::runtime_error& missing, const std::function<void()>& f_test);
    // Empty when the file is fine
    std::string _database_problems() const;

    CtNodeData _node_from_db(const int64_t node_id, const int64_t master_id, const int64_t sequence) const;
    // Throws when the text cannot be read
    CtNodeContent _content_from_db(const int64_t node_id) const;
    CtTextBufferPtr _buffer_from_db(const int64_t node_id) const;
    void _images_from_db(const int64_t node_id, std::vector<CtWidgetDesc>& objects) const;
    void _codeboxes_from_db(const int64_t node_id, std::vector<CtWidgetDesc>& objects) const;
    void _tables_from_db(const int64_t node_id, std::vector<CtWidgetDesc>& objects) const;
    std::vector<CtDrawingCanvas> _drawing_canvases_from_db(const int64_t node_id) const;
    struct ChildRow { int64_t node_id; int64_t master_id; int64_t sequence; };
    std::list<ChildRow> _get_children_from_db(const int64_t father_id) const;
    // By father, the nodes that cannot be reached from the top of the tree. The father is 0 for the highest ones
    std::map<int64_t, std::vector<ChildRow>> _get_lost_nodes(const std::unordered_set<int64_t>& seen_ids) const;
    // The node for them
    CtNodeData _new_node_for_the_lost() const;

    void _create_all_tables_in_db();
    // The highest number of a node in the protected areas, 0 when the file does not have it
    int64_t _read_protected_max_id() const;
    void _write_protected_max_id(const int64_t max_id);
    void _write_bookmarks_to_db(const std::list<int64_t>& bookmarks);
    void _write_node_to_db(const CtTreeIter& tree_iter,
                           const int64_t sequence,
                           const int64_t node_father_id,
                           CtStorageNodeState node_state,
                           const int start_offset,
                           const int end_offset,
                           const bool isProtectedRoot);
    void _write_object_to_db(const int64_t node_id, const int64_t offset, const CtWidgetDesc& desc);
    void _write_drawing_canvases_to_db(const int64_t node_id, const std::vector<CtDrawingCanvas>& canvases);
    void _remove_db_node_with_children(const int64_t node_id);

    // Adds the columns that a file of an older version does not have
    void _fix_db_tables();
    void _write_format_version();
    std::unordered_set<std::string> _get_table_field_names(const std::string& table_name) const;

    void _exec_no_callback(const char* sqlCmd) const;
    void _exec_bind_int64(const char* sqlCmd, const int64_t bind_int64);

    CtMainWin* const _pCtMainWin;
    sqlite3*         _pDb{nullptr};
    fs::path         _file_path;
    bool             _isDryRun{false};
    // Until the first save, the text of these nodes is the one of another node in the file
    std::unordered_map<int64_t, int64_t> _sharedMasters;
    RecoveredNodes   _recovered;
    mutable std::unordered_map<std::string, std::unordered_set<std::string>> _drawingFields;
};
