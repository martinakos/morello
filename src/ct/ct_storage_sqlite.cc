/*
 * ct_storage_sqlite.cc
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

#include "ct_storage_sqlite.h"
#include "ct_buffer_converter.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_image.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_storage_control.h"
#include "ct_table_ops.h"
#include "ct_table_style.h"
#include "ct_xml_helper.h"
#include <QFile>
#include <QtEndian>
#include <chrono>
#include <functional>
#include <thread>
#include <utility>

static const char TABLE_NODE_CREATE[]{"CREATE TABLE node ("
"node_id INTEGER UNIQUE,"
"name TEXT,"
"txt TEXT,"
"syntax TEXT,"
"tags TEXT,"
"is_ro INTEGER,"        /* is_ro is bitfield [ custom_icon_id | is_readonly ] */
"is_richtxt INTEGER,"   /* is_richtxt is bitfield [ strike | underline | italic | foreground_rgb24 | foreground_set | is_bold | is_rich ] */
"has_codebox INTEGER,"
"has_table INTEGER,"
"has_image INTEGER,"
"level INTEGER,"        /* level is bitfield [ ... | line_wrap | exclude_child_from_search | exclude_me_from_search ] */
"ts_creation INTEGER,"
"ts_lastsave INTEGER"
")"
};
static const char TABLE_NODE_INSERT[]{"INSERT INTO node VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)"};
static const char TABLE_NODE_DELETE[]{"DELETE FROM node WHERE node_id=?"};

static const char TABLE_CODEBOX_CREATE[]{"CREATE TABLE codebox ("
"node_id INTEGER,"
"offset INTEGER,"
"justification TEXT,"
"txt TEXT,"
"syntax TEXT,"
"width INTEGER,"
"height INTEGER,"
"is_width_pix INTEGER,"
"do_highl_bra INTEGER,"
"do_show_linenum INTEGER,"
"ts_creation INTEGER,"
"ts_lastsave INTEGER,"
"auto_resize_h INTEGER,"   /* -1 or NULL: follow the preferences */
"auto_resize_w INTEGER"
")"
};
static const char TABLE_CODEBOX_DELETE[]{"DELETE FROM codebox WHERE node_id=?"};

static const char TABLE_TABLE_CREATE[]{"CREATE TABLE grid ("
"node_id INTEGER,"
"offset INTEGER,"
"justification TEXT,"
"txt TEXT,"
"col_min INTEGER,"
"col_max INTEGER,"
"ts_creation INTEGER,"
"ts_lastsave INTEGER"
")"
};
static const char TABLE_TABLE_INSERT[]{"INSERT INTO grid VALUES(?,?,?,?,?,?,?,?)"};
static const char TABLE_TABLE_DELETE[]{"DELETE FROM grid WHERE node_id=?"};

static const char TABLE_IMAGE_CREATE[]{"CREATE TABLE image ("
"node_id INTEGER,"
"offset INTEGER,"
"justification TEXT,"
"anchor TEXT,"
"png BLOB,"
"filename TEXT,"
"link TEXT,"
"time INTEGER,"
"display_width INTEGER,"
"display_height INTEGER,"
"ts_creation INTEGER,"
"ts_lastsave INTEGER,"
"ocr_text TEXT,"
"ocr_boxes TEXT"
")"
};
static const char TABLE_IMAGE_INSERT[]{"INSERT INTO image VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)"};
static const char TABLE_IMAGE_DELETE[]{"DELETE FROM image WHERE node_id=?"};

static const char TABLE_CHILDREN_CREATE[]{"CREATE TABLE children ("
"node_id INTEGER UNIQUE,"
"father_id INTEGER,"
"sequence INTEGER,"
"master_id INTEGER"
")"
};
static const char TABLE_CHILDREN_INSERT[]{"INSERT INTO children (node_id, father_id, sequence, master_id) VALUES(?,?,?,?)"};
static const char TABLE_CHILDREN_DELETE[]{"DELETE FROM children WHERE node_id=?"};

static const char TABLE_BOOKMARK_CREATE[]{"CREATE TABLE bookmark ("
"node_id INTEGER UNIQUE,"
"sequence INTEGER"
")"
};
static const char TABLE_BOOKMARK_INSERT[]{"INSERT INTO bookmark VALUES(?,?)"};
static const char TABLE_BOOKMARK_DELETE[]{"DELETE FROM bookmark"};

static const char TABLE_DRAWING_CANVAS_CREATE[]{"CREATE TABLE IF NOT EXISTS drawing_canvas ("
"node_id INTEGER,"
"canvas_index INTEGER,"
"x REAL, y REAL, width REAL, height REAL,"
"corner_radius REAL DEFAULT 8.0,"
"name TEXT DEFAULT '',"
"bg_color TEXT DEFAULT '#ffffff',"
"bg_opacity REAL DEFAULT 0.15,"
"show_border_inactive INTEGER DEFAULT 0,"
"ts_creation INTEGER DEFAULT 0,"
"ts_lastsave INTEGER DEFAULT 0,"
"PRIMARY KEY (node_id, canvas_index)"
")"
};
static const char TABLE_DRAWING_CANVAS_DELETE[]{"DELETE FROM drawing_canvas WHERE node_id=?"};

static const char TABLE_PROTECTED_AREA_CREATE[]{"CREATE TABLE IF NOT EXISTS protected_area ("
"node_id INTEGER UNIQUE,"
"version INTEGER,"
"kdf_salt BLOB,"
"kdf_iters INTEGER,"
"iv BLOB,"
"mac BLOB,"
"payload BLOB,"
"ts_lastsave INTEGER"
")"
};

static const char TABLE_PROTECTED_AREA_INSERT[]{"INSERT OR REPLACE INTO protected_area VALUES(?,?,?,?,?,?,?,?)"};

static const char TABLE_PROTECTED_AREA_DELETE[]{"DELETE FROM protected_area WHERE node_id=?"};

// The highest number that a node in the protected areas has had. The numbers are encrypted with their nodes,
// and a new node must not get one of them. Not a column of protected_area, because the programs that
// do not know it write all the columns of that table
static const char TABLE_PROTECTED_MAX_ID_CREATE[]{"CREATE TABLE IF NOT EXISTS protected_max_id (node_id INTEGER)"};
static const char TABLE_PROTECTED_MAX_ID_INSERT[]{"INSERT INTO protected_max_id VALUES(?)"};
static const char TABLE_PROTECTED_MAX_ID_DELETE[]{"DELETE FROM protected_max_id"};
static const char TABLE_PROTECTED_MAX_ID_DROP[]{"DROP TABLE IF EXISTS protected_max_id"};

static const char TABLE_DRAWING_STROKE_CREATE[]{"CREATE TABLE IF NOT EXISTS drawing_stroke ("
"node_id INTEGER,"
"canvas_index INTEGER,"
"stroke_index INTEGER,"
"color TEXT, width REAL, opacity REAL DEFAULT 1.0,"
"points TEXT,"
"element_type INTEGER DEFAULT 0,"
"filled INTEGER DEFAULT 0,"
"text_content TEXT DEFAULT '',"
"font_family TEXT DEFAULT 'Sans',"
"font_size REAL DEFAULT 14.0,"
"line_style INTEGER DEFAULT 0,"
"rotation REAL DEFAULT 0.0,"
"arrow_head INTEGER DEFAULT 0,"
"arrow_style INTEGER DEFAULT 0,"
"fill_color TEXT DEFAULT '#ffffff',"
"font_tf_a REAL DEFAULT 1.0,"
"font_tf_b REAL DEFAULT 0.0,"
"font_tf_c REAL DEFAULT 0.0,"
"font_tf_d REAL DEFAULT 1.0,"
"PRIMARY KEY (node_id, canvas_index, stroke_index)"
")"
};
static const char TABLE_DRAWING_STROKE_DELETE[]{"DELETE FROM drawing_stroke WHERE node_id=?"};

/*static*/const std::string CtStorageSqlite::ERR_SQLITE_PREPV2{"!! sqlite3_prepare_v2: "};
/*static*/const std::string CtStorageSqlite::ERR_SQLITE_STEP{"!! sqlite3_step: "};

namespace {

class Sqlite3StmtAuto
{
public:
    Sqlite3StmtAuto(sqlite3* pDb, const char* sql) { if (SQLITE_OK != sqlite3_prepare_v2(pDb, sql, -1, &_pStmt, nullptr)) _pStmt = nullptr; }
    ~Sqlite3StmtAuto() { sqlite3_finalize(_pStmt); }
    Sqlite3StmtAuto(const Sqlite3StmtAuto&) = delete;
    Sqlite3StmtAuto& operator=(const Sqlite3StmtAuto&) = delete;

    operator sqlite3_stmt*() { return _pStmt; }
    bool is_bad() const { return not _pStmt; }
    // The file has no such table or column, because of its version. Throws when the file cannot be read
    bool is_unknown(sqlite3* pDb) const {
        if (_pStmt) return false;
        if (SQLITE_ERROR == sqlite3_errcode(pDb)) return true;
        throw std::runtime_error(CtStorageSqlite::ERR_SQLITE_PREPV2 + sqlite3_errmsg(pDb));
    }
    // The next row, or false after the last one. Throws when it cannot be read: it must not look like a row that is not there
    bool row() {
        const int result = sqlite3_step(_pStmt);
        if (SQLITE_ROW == result) return true;
        if (SQLITE_DONE == result) return false;
        throw std::runtime_error(CtStorageSqlite::ERR_SQLITE_STEP + sqlite3_errmsg(sqlite3_db_handle(_pStmt)));
    }

    std::string text(const int iCol) const {
        const char* pStr = reinterpret_cast<const char*>(sqlite3_column_text(_pStmt, iCol));
        return pStr ? std::string{pStr, static_cast<size_t>(sqlite3_column_bytes(_pStmt, iCol))} : std::string{};
    }
    std::string blob(const int iCol) const {
        const void* pBlob = sqlite3_column_blob(_pStmt, iCol);
        const int numBytes = sqlite3_column_bytes(_pStmt, iCol);
        return pBlob and numBytes > 0 ? std::string{static_cast<const char*>(pBlob), static_cast<size_t>(numBytes)} : std::string{};
    }
    // Also 0 when the file has fewer columns
    int64_t integer(const int iCol) const { return sqlite3_column_int64(_pStmt, iCol); }
    bool is_null(const int iCol) const { return SQLITE_NULL == sqlite3_column_type(_pStmt, iCol); }

    void bind(const int idx, const int64_t value) { sqlite3_bind_int64(_pStmt, idx, value); }
    void bind(const int idx, const std::string& value) { sqlite3_bind_text(_pStmt, idx, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT); }
    void bind_double(const int idx, const double value) { sqlite3_bind_double(_pStmt, idx, value); }
    void bind_blob(const int idx, const std::string& value) { sqlite3_bind_blob(_pStmt, idx, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT); }

    void run(sqlite3* pDb) { if (SQLITE_DONE != sqlite3_step(_pStmt)) throw std::runtime_error(CtStorageSqlite::ERR_SQLITE_STEP + sqlite3_errmsg(pDb)); }
private:
    sqlite3_stmt* _pStmt{nullptr};
};

} // namespace

#define CHECKED_STMT(stmt, sql) \
    Sqlite3StmtAuto stmt{_pDb, sql}; \
    if (stmt.is_bad()) throw std::runtime_error(ERR_SQLITE_PREPV2 + sqlite3_errmsg(_pDb))

std::string CtStorageSqlite::_database_problems() const
{
    Sqlite3StmtAuto stmt{_pDb, "PRAGMA quick_check"};
    std::string report;
    int result{sqlite3_errcode(_pDb)};
    while (not stmt.is_bad() and SQLITE_ROW == (result = sqlite3_step(stmt))) {
        const std::string info = stmt.text(0);
        if ("ok" == info and report.empty()) return "";
        report += ": " + info + "\n";
    }
    if (SQLITE_BUSY == result or SQLITE_LOCKED == result) return in_use_text(_file_path);
    // the disk, and not what is in the file
    for (const int code : {SQLITE_IOERR, SQLITE_FULL, SQLITE_CANTOPEN, SQLITE_READONLY}) {
        if (code == (result & 0xff)) return str::format(_("The file %s could not be read or written: %s"), fs::to_show(_file_path), sqlite3_errmsg(_pDb));
    }
    ctlog::error("\n=== Database problems report ===\n{}", report.empty() ? std::string{sqlite3_errmsg(_pDb)} : report);
    return str::format(_("The database file %s is corrupt, see log for more details."), _file_path.string());
}

/*static*/uint32_t CtStorageSqlite::get_format_version(const fs::path& file_path)
{
    // From the header, without sqlite: also when another program is writing the file
    static const QByteArray MAGIC{"SQLite format 3", 16}; // with the 0 at its end
    static constexpr qsizetype OFFSET{60};
    QFile file{QString::fromStdString(file_path.string())};
    if (not file.open(QIODevice::ReadOnly)) return 0u;
    const QByteArray header = file.read(OFFSET + 4);
    if (header.size() < OFFSET + 4 or not header.startsWith(MAGIC)) return 0u;
    return qFromBigEndian<quint32>(header.constData() + OFFSET);
}

/*static*/std::string CtStorageSqlite::in_use_text(const fs::path& file_path)
{
    return str::format(_("The file %s is in use by another program. Please try again."), fs::to_show(file_path));
}

/*static*/bool CtStorageSqlite::is_in_use(const fs::path& file_path)
{
    sqlite3* pDb{nullptr};
    const bool ret = SQLITE_OK == sqlite3_open_v2(file_path.c_str(), &pDb, SQLITE_OPEN_READONLY, nullptr) and
                     SQLITE_BUSY == sqlite3_exec(pDb, "SELECT count(*) FROM sqlite_master", nullptr, nullptr, nullptr);
    sqlite3_close(pDb);
    return ret;
}

CtStorageSqlite::~CtStorageSqlite()
{
    _close_db();
}

void CtStorageSqlite::close_connect()
{
    _close_db();
}

void CtStorageSqlite::reopen_connect()
{
    _open_db(_file_path);
}

void CtStorageSqlite::test_connection()
{
    if (_file_path.empty()) return;

    const auto f_missing = [this]() {
        return std::runtime_error(str::format(_("%s write failed - file is missing. Reattach USB drive or shared resource."), _file_path.string()));
    };
    // The connection stays: with it the pages that are not in memory yet can still be read, to save them in another file
    if (not fs::exists(_file_path)) throw f_missing();

    auto test_readwrite = [&]() {
        try {
            // all of it or nothing, as in a save
            begin_write();
            _exec_no_callback("CREATE TABLE IF NOT EXISTS test_table (id)");
            _exec_no_callback("DROP TABLE IF EXISTS test_table");
            _exec_no_callback("COMMIT");
            return true;
        }
        catch (std::exception& e) {
            ctlog::debug("{} {}", __FUNCTION__, e.what());
            cancel_write();
            return false;
        }
    };

    if (_pDb and test_readwrite()) return;

    _renew_connection(f_missing(), [&]() {
        if (not test_readwrite()) {
            throw std::runtime_error(str::format(_("%s write failed - is file blocked by a sync program?"), _file_path.string()));
        }
    });
}

void CtStorageSqlite::try_reopen()
{
    _renew_connection(std::runtime_error(str::format(_("%s reopen failed - file is missing. Reattach USB drive or shared resource."), _file_path.string())), {});
}

// The old connection stays when the file is not good: the pages that are not in memory may be only there
void CtStorageSqlite::_renew_connection(const std::runtime_error& missing, const std::function<void()>& f_test)
{
    std::this_thread::sleep_for(std::chrono::milliseconds{500}); // a sync program such as Dropbox may block the file
    sqlite3* const pOld = std::exchange(_pDb, nullptr);
    _drawingFields.clear();
    try {
        try {
            _open_db(_file_path);
        }
        catch (std::exception& e) {
            ctlog::debug("{} {}", __FUNCTION__, e.what());
            throw missing;
        }
        const std::string problems = _database_problems();
        if (not problems.empty()) throw std::runtime_error(problems);
        if (f_test) f_test();
    }
    catch (...) {
        _close_db();
        _pDb = pOld;
        throw;
    }
    sqlite3_close(pOld);
}

void CtStorageSqlite::begin_write()
{
    _exec_no_callback("BEGIN IMMEDIATE");
}

void CtStorageSqlite::finish_failed_write()
{
    if (_pDb) (void)sqlite3_exec(_pDb, "SELECT count(*) FROM sqlite_master", nullptr, nullptr, nullptr);
}

void CtStorageSqlite::cancel_write()
{
    (void)sqlite3_exec(_pDb, "ROLLBACK", nullptr, nullptr, nullptr);
}

bool CtStorageSqlite::move_to(const fs::path& file_path)
{
    _close_db();
    if (not fs::move_file(_file_path, file_path)) return false;
    // sqlite would put its content into the new document
    fs::path journal = file_path;
    journal += "-journal";
    if (fs::exists(journal)) fs::remove(journal);
    _file_path = file_path;
    _open_db(file_path);
    return true;
}

bool CtStorageSqlite::populate_treestore(const fs::path& file_path, CtString& error)
{
    _close_db();
    try {
        _file_path = file_path;
        _open_db(file_path);
        _exec_no_callback("BEGIN"); // no other program writes while the tree is read
        const std::string problems = _database_problems();
        if (not problems.empty()) throw std::runtime_error(problems);

        {
            CHECKED_STMT(stmt, "SELECT node_id FROM bookmark ORDER BY sequence ASC");
            while (stmt.row()) {
                if (not _isDryRun) _pCtMainWin->get_tree_store().bookmarks_add(stmt.integer(0));
            }
        }

        std::unordered_set<int64_t> seen_ids;
        std::function<void(int64_t, const CtTreeIter&)> f_children_from_db;
        f_children_from_db = [&](const int64_t father_id, const CtTreeIter& parent_iter) {
            for (const auto& [node_id, master_id, sequence] : _get_children_from_db(father_id)) {
                if (not seen_ids.insert(node_id).second) throw std::runtime_error("node " + std::to_string(node_id) + " is twice in the tree");
                CtTreeIter new_iter;
                // The number of the file, also when there are gaps: only the nodes with another number are written
                const CtNodeData nodeData = _node_from_db(node_id, master_id, sequence);
                if (not _isDryRun) {
                    if (master_id > 0) _sharedMasters[node_id] = master_id;
                    new_iter = _pCtMainWin->get_tree_store().append_node(nodeData, parent_iter);
                }
                f_children_from_db(node_id, new_iter);
            }
        };
        f_children_from_db(0, CtTreeIter{});
        if (seen_ids.empty()) {
            // An empty document has no pages either. With pages it has lost its tree, and a save would lose them
            CHECKED_STMT(stmt, "SELECT count(*) FROM node");
            if (not stmt.row() or stmt.integer(0) > 0) {
                ctlog::error("{}: {} pages, and no tree", file_path.string(), stmt.integer(0));
                throw std::runtime_error(str::format(_("The database file %s is corrupt, see log for more details."), file_path.string()));
            }
        }
        else if (not _isDryRun) {
            _recovered = RecoveredNodes{};
            const auto lost = _get_lost_nodes(seen_ids);
            if (not lost.empty()) {
                const CtNodeData newNode = _new_node_for_the_lost();
                _recovered.parent_id = newNode.nodeId;
                std::function<void(int64_t, const CtTreeIter&)> f_add_lost;
                f_add_lost = [&](const int64_t father_id, const CtTreeIter& parent_iter) {
                    const auto it = lost.find(father_id);
                    if (lost.end() == it) return;
                    int64_t sequence{0};
                    for (const auto& [node_id, master_id, sequence_in_file] : it->second) {
                        ctlog::warn("node {} has no place in the tree", node_id);
                        sequence = 0 == father_id ? sequence + 1 : sequence_in_file;
                        if (master_id > 0) _sharedMasters[node_id] = master_id;
                        if (0 == father_id) _recovered.child_ids.push_back(node_id);
                        ++_recovered.num;
                        f_add_lost(node_id, _pCtMainWin->get_tree_store().append_node(_node_from_db(node_id, master_id, sequence), parent_iter));
                    }
                };
                f_add_lost(0, _pCtMainWin->get_tree_store().append_node(newNode));
            }
        }

        // the encrypted areas: every one of them starts locked. Not during a dry
        // run: the integrity check re-parses the saved file and must not touch
        // the live areas, which hold the derived keys of what is unlocked.
        if (not _isDryRun) {
            std::vector<int64_t> staleAreaIds;
            auto areaRecords = read_protected_areas(&staleAreaIds);
            _pCtMainWin->get_protected_areas().load_records(std::move(areaRecords), staleAreaIds, _read_protected_max_id());
        }
        _exec_no_callback("COMMIT");
        // the file stays open: the text of a page is read when the page is needed
        return true;
    }
    catch (std::exception& e) {
        _close_db();
        error = e.what();
        return false;
    }
}

std::vector<int64_t> CtStorageSqlite::get_separated_shared_nodes() const
{
    std::vector<int64_t> ids;
    for (const auto& [node_id, master_id] : _sharedMasters) ids.push_back(node_id);
    return ids;
}

bool CtStorageSqlite::save_treestore(const fs::path& file_path,
                                     const CtStorageSyncPending& syncPending,
                                     CtString& error,
                                     const CtExporting export_type,
                                     const int start_offset/*= 0*/,
                                     const int end_offset/*= -1*/)
{
    try {
        const bool whole_document = CtExporting::NONESAVE == export_type or
                                    CtExporting::NONESAVEAS == export_type or
                                    CtExporting::ALL_TREE == export_type;
        CtTreeStore& ct_tree_store = _pCtMainWin->get_tree_store();
        CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
        // The encrypted areas: all the ones of the exported nodes in a new file, otherwise the ones that changed.
        // Before anything is written, because it throws when one cannot be encrypted
        std::vector<const CtProtectedAreaRecord*> areaRecords;
        if (whole_document) areaRecords = areas.records_for_save(CtExporting::NONESAVE != export_type);
        else if (CtExporting::CURRENT_NODE_AND_SUBNODES == export_type) areaRecords = areas.records_for_save(true/*all*/, _pCtMainWin->curr_tree_iter());

        // it's the first time (or an export), a new file will be created
        const bool is_new_file = not _pDb;
        if (is_new_file) {
            _open_db(file_path, true/*create*/);
            _file_path = file_path;
        }
        // everything is written, or nothing
        if (sqlite3_get_autocommit(_pDb)) begin_write();
        if (is_new_file) {
            _create_all_tables_in_db();
            if (whole_document) _write_bookmarks_to_db(ct_tree_store.bookmarks_get());

            CtStorageNodeState node_state;
            node_state.prop = true;
            node_state.buff = true;
            node_state.hier = true;

            // What is exported without the root of its area, or without the subnodes of the root, is not encrypted
            std::set<int64_t> encryptedRootIds;
            for (const CtProtectedAreaRecord* const pRecord : areaRecords) encryptedRootIds.insert(pRecord->nodeId);

            std::function<void(const CtTreeIter&, int64_t, int64_t)> f_save_node;
            f_save_node = [&](const CtTreeIter& tree_iter, const int64_t sequence, const int64_t father_id) {
                const bool is_encrypted = 0u != encryptedRootIds.count(tree_iter.get_node_id());
                _write_node_to_db(tree_iter, sequence, father_id, node_state, start_offset, end_offset, is_encrypted);
                if (CtExporting::CURRENT_NODE == export_type or CtExporting::SELECTED_TEXT == export_type) return;
                if (is_encrypted) return; // the descendants live in the blob, not in rows
                int64_t child_sequence{0};
                for (CtTreeIter child = tree_iter.first_child(); child; ++child) f_save_node(child, ++child_sequence, tree_iter.get_node_id());
            };
            if (whole_document) {
                int64_t sequence{0};
                for (CtTreeIter tree_iter = ct_tree_store.get_iter_first(); tree_iter; ++tree_iter) f_save_node(tree_iter, ++sequence, 0);
            }
            else {
                f_save_node(_pCtMainWin->curr_tree_iter(), 0, 0);
            }
        }
        // or need just update some info
        else {
            // The text of the nodes that were shared is still the one of another node in the file,
            // which may be written before them
            for (const auto& [node_id, master_id] : _sharedMasters) {
                const CtTreeIter tree_iter = ct_tree_store.get_node_from_node_id(node_id);
                if (tree_iter) (void)tree_iter.get_node_text_buffer();
            }
            if (syncPending.fix_db_tables) _fix_db_tables();
            if (syncPending.bookmarks_to_write) _write_bookmarks_to_db(ct_tree_store.bookmarks_get());
            // the descendants of a protected root live in the blob, not in rows
            const std::set<int64_t> protectedNodeIds = areas.node_ids_owned_by_areas();
            std::vector<int64_t> onlyInBlob;
            for (const auto& [tree_iter, node_state] : CtStorageControl::get_sorted_by_level_nodes_to_write(&ct_tree_store, syncPending.nodes_to_write_dict)) {
                if (0u != protectedNodeIds.count(tree_iter.get_node_id())) {
                    onlyInBlob.push_back(tree_iter.get_node_id());
                    continue;
                }
                const CtTreeIter parent_iter = tree_iter.parent();
                _write_node_to_db(tree_iter, tree_iter.get_node_sequence(), parent_iter ? parent_iter.get_node_id() : 0, node_state, 0, -1,
                                  areas.is_protected_root(tree_iter.get_node_id()));
            }
            for (const int64_t node_id : syncPending.nodes_to_rm_set) _remove_db_node_with_children(node_id);
            // They may have rows from before they were protected. After the writes, that take out the nodes that left the area
            for (const int64_t node_id : onlyInBlob) _remove_db_node_with_children(node_id);
            for (const int64_t removedNodeId : areas.area_ids_to_remove()) remove_protected_area(removedNodeId);
            // Pages that had no place in the tree: with them the empty document would look like one that has lost its tree
            if (ct_tree_store.empty()) _exec_no_callback("DELETE FROM node");
        }
        for (const CtProtectedAreaRecord* const pRecord : areaRecords) write_protected_area(*pRecord);
        const bool has_areas = is_new_file ? not areaRecords.empty() : areas.has_any();
        _write_protected_max_id(has_areas ? areas.max_node_id() : 0);
        _write_format_version();
        _exec_no_callback("COMMIT");
        if (not is_new_file) _sharedMasters.clear();
        return true;
    }
    catch (std::exception& e) {
        error = e.what();
        if (_pDb) {
            cancel_write();
            finish_failed_write();
        }
        return false;
    }
}

void CtStorageSqlite::_write_format_version()
{
    {
        CHECKED_STMT(stmt, "PRAGMA user_version");
        if (stmt.row() and stmt.integer(0) == static_cast<int64_t>(FORMAT_VERSION)) return;
    }
    _exec_no_callback(("PRAGMA user_version=" + std::to_string(FORMAT_VERSION)).c_str());
}

void CtStorageSqlite::vacuum()
{
    ctlog::debug("VACUUM");
    try {
        _exec_no_callback("VACUUM");
        _exec_no_callback("REINDEX");
    }
    catch (const std::exception&) {
        finish_failed_write();
        throw;
    }
}

void CtStorageSqlite::_open_db(const fs::path& path, const bool create/*= false*/)
{
    if (_pDb) return;
    if (SQLITE_OK != sqlite3_open_v2(path.c_str(), &_pDb, SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0), nullptr)) {
        const std::string error = sqlite3_errmsg(_pDb);
        sqlite3_close(_pDb); // even after error, _pDb is initialized
        _pDb = nullptr;
        throw std::runtime_error("sqlite3_open: " + error);
    }
    // another program may have the file for a moment
    sqlite3_busy_timeout(_pDb, 1500);
    // overwrite what is deleted, so that the text of a node that gets protected does not
    // stay in the file; some sqlite builds have this on by default and others do not
    if (SQLITE_OK != sqlite3_exec(_pDb, "PRAGMA secure_delete=ON", nullptr, nullptr, nullptr)) {
        ctlog::warn("CtStorageSqlite: secure_delete not set: {}", sqlite3_errmsg(_pDb));
    }
}

void CtStorageSqlite::_close_db()
{
    // _file_path stays, to open the file again
    if (_pDb) sqlite3_close(_pDb);
    _pDb = nullptr;
    _drawingFields.clear();
}

CtNodeData CtStorageSqlite::_node_from_db(const int64_t node_id, const int64_t master_id, const int64_t sequence) const
{
    // a file of an older version does not have the times
    const bool has_times = not Sqlite3StmtAuto{_pDb, "SELECT ts_creation, ts_lastsave FROM node"}.is_unknown(_pDb);
    CHECKED_STMT(stmt, has_times ? "SELECT name, tags, is_ro, is_richtxt, level, ts_creation, ts_lastsave FROM node WHERE node_id=?"
                                 : "SELECT name, tags, is_ro, is_richtxt, level, 0, 0 FROM node WHERE node_id=?");
    const int64_t row_id = master_id > 0 ? master_id : node_id;
    stmt.bind(1, row_id);
    if (not stmt.row()) {
        throw std::runtime_error("CtDocSqliteStorage: missing node properties for id " + std::to_string(row_id));
    }

    CtNodeData nodeData;
    nodeData.nodeId = node_id;
    nodeData.sequence = sequence;
    nodeData.name = stmt.text(0);
    nodeData.tags = stmt.text(1);
    const int64_t readonly_n_custom_icon_id = stmt.integer(2);
    nodeData.isReadOnly = readonly_n_custom_icon_id & 0x01;
    nodeData.customIconId = static_cast<uint32_t>(readonly_n_custom_icon_id >> 1);
    const int64_t looks = stmt.integer(3);
    nodeData.isBold = looks >> 1 & 0x01;
    nodeData.isItalic = looks >> 27 & 0x01;
    nodeData.isUnderline = looks >> 28 & 0x01;
    nodeData.isStrikethrough = looks >> 29 & 0x01;
    if (looks >> 2 & 0x01) {
        char foregroundRgb24[8];
        CtRgbUtil::set_rgb24str_from_rgb24int(static_cast<uint32_t>(looks >> 3 & 0xffffff), foregroundRgb24);
        nodeData.foregroundRgb24 = foregroundRgb24;
    }
    const int64_t level = stmt.integer(4);
    nodeData.excludeMeFromSearch = level & 0x01;
    nodeData.excludeChildrenFromSearch = level & 0x02;
    nodeData.lineWrap = level & 0x04;
    nodeData.hideMeFromAgent = level & 0x10;
    nodeData.hideChildrenFromAgent = level & 0x20;
    nodeData.tsCreation = stmt.integer(5);
    nodeData.tsLastSave = stmt.integer(6);
    nodeData.drawingCanvases = _drawing_canvases_from_db(row_id);
    return nodeData;
}

CtTextBufferPtr CtStorageSqlite::get_delayed_text_buffer(const int64_t node_id) const
{
    const auto it = _sharedMasters.find(node_id);
    return _buffer_from_db(it != _sharedMasters.end() ? it->second : node_id);
}

bool CtStorageSqlite::is_page_as_in_file(const CtTreeIter& tree_iter) const
{
    const int64_t node_id = tree_iter.get_node_id();
    if (not tree_iter.get_node_buffer_already_loaded() or _pCtMainWin->get_protected_areas().is_protected_root(node_id)) return false;
    const auto f_canvases = [](std::vector<CtDrawingCanvas> canvases) {
        for (CtDrawingCanvas& canvas : canvases) canvas.tsLastSave = 0;
        CtXmlDocument doc;
        CtXmlHelper::drawing_canvases_to_xml(doc.create_root_node("node"), canvases);
        return doc.write_to_string();
    };
    // The date of the last change of an object, and its OCR data, are not changes of the user
    const auto f_object = [](CtWidgetDesc desc) {
        for (const char* name : {"ts_lastsave", "ocr_text", "ocr_boxes"}) desc.properties.erase(name);
        if (CtAnchWidgType::TableRich == desc.type) CtTableOps::make_regular(desc);
        // the file has the texts of a cell in more pieces, and an empty one for an empty cell
        for (auto& row : desc.richTableData) {
            for (CtCellContent& cell : row) {
                std::vector<CtTextSpan> spans;
                for (CtTextSpan& span : cell.textSpans) {
                    if (span.text.empty()) continue;
                    if (not spans.empty() and spans.back().attributes == span.attributes) spans.back().text += span.text;
                    else spans.push_back(std::move(span));
                }
                cell.textSpans = std::move(spans);
                for (CtWidgetDesc& object : cell.embeddedWidgets) {
                    for (const char* name : {"ts_lastsave", "ocr_text", "ocr_boxes"}) object.properties.erase(name);
                }
            }
        }
        return desc;
    };
    try {
        const CtTextBufferPtr pInFile = CtTextBuffer::create();
        buildBufferFromContent(_content_from_db(node_id), pInFile);
        const CtNodeContent contentInFile = buildContentFromBuffer(pInFile);
        const CtNodeContent contentNow = buildContentFromBuffer(tree_iter.get_node_text_buffer());
        const bool same = std::equal(contentInFile.getElements().begin(), contentInFile.getElements().end(),
                                     contentNow.getElements().begin(), contentNow.getElements().end(),
                                     [&f_object](const CtContentElement& a, const CtContentElement& b) {
            if (a.isTextSpan() != b.isTextSpan()) return false;
            return a.isTextSpan() ? a.textSpan == b.textSpan : isSameObject(f_object(a.widget), f_object(b.widget));
        });
        return same and f_canvases(_drawing_canvases_from_db(node_id)) == f_canvases(_pCtMainWin->get_node_drawing_canvases(tree_iter));
    }
    catch (const std::exception& e) { // it is not in the file, for example
        ctlog::debug("{} node {}: {}", __FUNCTION__, node_id, e.what());
        return false;
    }
}

CtTextBufferPtr CtStorageSqlite::_buffer_from_db(const int64_t node_id) const
{
    try {
        const CtTextBufferPtr pTextBuffer = _pCtMainWin->get_new_text_buffer();
        buildBufferFromContent(_content_from_db(node_id), pTextBuffer);
        pTextBuffer->set_modified(false);
        return pTextBuffer;
    }
    catch (std::exception& e) {
        ctlog::error("node {}: {}", node_id, e.what());
        return CtTextBufferPtr{};
    }
}

CtNodeContent CtStorageSqlite::_content_from_db(const int64_t node_id) const
{
    if (not _pDb) throw std::runtime_error("the file is not open");
    CHECKED_STMT(stmt, "SELECT txt, syntax, has_codebox, has_table, has_image FROM node WHERE node_id=?");
    stmt.bind(1, node_id);
    if (not stmt.row()) throw std::runtime_error("missing node");

    const std::string text = stmt.text(0);
    const std::string syntax = stmt.text(1);
    CtNodeContent content;
    if (CtConst::RICH_TEXT_ID != syntax) {
        const CtString plain = str::sanitize_for_editor(text);
        std::map<std::string, std::string> attributes;
        if (CtConst::PLAIN_TEXT_ID != syntax) attributes[CtConst::TAG_FAMILY] = CtConst::TAG_PROP_VAL_MONOSPACE;
        if (not plain.empty()) content.insertText(0, plain, attributes);
        return content;
    }
    CtXmlParser parser;
    // A page without any text can be only the XML declaration, which has no root element
    const size_t declEnd = str::startswith(text, "<?xml") ? text.find("?>") : std::string::npos;
    const bool no_text = std::string::npos == text.find_first_not_of(" \t\r\n", std::string::npos == declEnd ? 0 : declEnd + 2);
    if (not no_text) {
        if (not CtXmlHelper::safe_parse_memory(parser, text)) throw std::runtime_error("xml read");
        content = CtNodeContent::fromXmlElement(parser.get_document()->get_root_node());
    }

    std::vector<CtWidgetDesc> objects;
    // also the objects that the page does not announce
    const auto f_is_table = [this](const char* sql) { return not Sqlite3StmtAuto{_pDb, sql}.is_unknown(_pDb); };
    if (stmt.integer(2) or f_is_table("SELECT node_id FROM codebox")) _codeboxes_from_db(node_id, objects);
    if (stmt.integer(3) or f_is_table("SELECT node_id FROM grid")) _tables_from_db(node_id, objects);
    if (stmt.integer(4) or f_is_table("SELECT node_id FROM image")) _images_from_db(node_id, objects);
    std::stable_sort(objects.begin(), objects.end(), [](const CtWidgetDesc& a, const CtWidgetDesc& b) { return a.getCharOffset() < b.getCharOffset(); });
    for (const CtWidgetDesc& desc : objects) {
        // one with a place after the end of the text goes to its end
        content.insertWidget(std::clamp(content.fromFileOffset(CtFileOffset{desc.getCharOffset()}), 0, static_cast<int>(content.length())), desc);
    }
    convertOldObjects(content);
    return content;
}

static CtWidgetDesc _new_object(const Sqlite3StmtAuto& stmt, const int64_t ts_creation, const int64_t ts_lastsave)
{
    CtWidgetDesc desc;
    desc.setProperty("char_offset", std::to_string(stmt.integer(1)));
    const std::string justification = stmt.text(2);
    desc.setProperty(CtConst::TAG_JUSTIFICATION, justification.empty() ? CtConst::TAG_PROP_VAL_LEFT : justification);
    desc.setProperty("ts_creation", std::to_string(ts_creation));
    desc.setProperty("ts_lastsave", std::to_string(ts_lastsave));
    return desc;
}

void CtStorageSqlite::_images_from_db(const int64_t node_id, std::vector<CtWidgetDesc>& objects) const
{
    // the last columns are not in files of older versions
    CHECKED_STMT(stmt, "SELECT * FROM image WHERE node_id=? ORDER BY offset ASC");
    stmt.bind(1, node_id);
    while (stmt.row()) {
        CtWidgetDesc desc = _new_object(stmt, stmt.integer(10), stmt.integer(11));
        const std::string anchorName = stmt.text(3);
        const std::string fileName = stmt.text(5);
        const std::string link = stmt.text(6);
        if (not anchorName.empty()) {
            desc.type = CtAnchWidgType::ImageAnchor;
            desc.setProperty("anchor", anchorName);
            if (0 != CtStrUtil::is_header_anchor_name(anchorName) and std::string::npos != link.find("state:coll")) {
                desc.setProperty("state", "coll");
            }
        }
        else if (CtConst::HORIZ_LINE_FILENAME == fileName) {
            desc.type = CtAnchWidgType::HorizLine;
            desc.setProperty("filename", fileName);
        }
        else if (CtImageLatex::LatexSpecialFilename == fileName) {
            desc.type = CtAnchWidgType::ImageLatex;
            desc.setProperty("filename", fileName);
            desc.contentData = stmt.blob(4);
        }
        else if (not fileName.empty()) {
            desc.type = CtAnchWidgType::ImageEmbFile;
            desc.setProperty("filename", CtImageEmbFile::sanitize_filename(fileName).string());
            desc.setProperty("time", std::to_string(stmt.integer(7)));
            desc.contentData = CtBase64::encode(stmt.blob(4));
        }
        else {
            desc.type = CtAnchWidgType::ImagePng;
            desc.setProperty("link", link);
            desc.contentData = CtBase64::encode(stmt.blob(4));
            if (stmt.integer(8) > 0 and stmt.integer(9) > 0) {
                desc.setProperty("display_width", std::to_string(stmt.integer(8)));
                desc.setProperty("display_height", std::to_string(stmt.integer(9)));
            }
            const std::string ocrText = stmt.text(12);
            if (not ocrText.empty()) desc.setProperty("ocr_text", ocrText);
            const std::string ocrBoxes = stmt.text(13);
            if (not ocrBoxes.empty()) desc.setProperty("ocr_boxes", ocrBoxes);
        }
        objects.push_back(std::move(desc));
    }
}

void CtStorageSqlite::_codeboxes_from_db(const int64_t node_id, std::vector<CtWidgetDesc>& objects) const
{
    CHECKED_STMT(stmt, "SELECT * FROM codebox WHERE node_id=? ORDER BY offset ASC");
    stmt.bind(1, node_id);
    while (stmt.row()) {
        CtWidgetDesc desc = _new_object(stmt, stmt.integer(10), stmt.integer(11));
        desc.type = CtAnchWidgType::CodeBox;
        desc.contentData = stmt.text(3);
        desc.setProperty("frame_width", std::to_string(stmt.integer(5)));
        desc.setProperty("width_in_pixels", stmt.integer(7) ? "1" : "0");
        objects.push_back(std::move(desc));
    }
}

void CtStorageSqlite::_tables_from_db(const int64_t node_id, std::vector<CtWidgetDesc>& objects) const
{
    CHECKED_STMT(stmt, "SELECT * FROM grid WHERE node_id=? ORDER BY offset ASC");
    stmt.bind(1, node_id);
    while (stmt.row()) {
        const CtWidgetDesc base = _new_object(stmt, stmt.integer(6), stmt.integer(7));
        std::string xml = stmt.text(3);
        const size_t declEnd = xml.find("?>");
        if (str::startswith(xml, "<?xml") and std::string::npos != declEnd) xml.erase(0, declEnd + 2);
        CtWidgetDesc desc = CtWidgetDesc::fromXml(xml);
        if (CtAnchWidgType::None == desc.type or (not desc.hasTableData() and not desc.hasRichTableData())) {
            // Its place must stay taken, or all the objects after it would move
            ctlog::error("!! table xml read");
            desc = CtWidgetDesc{CtAnchWidgType::TableHeavy};
            desc.tableData = {{CtString{xml}}};
        }
        for (const auto& [name, value] : base.properties) desc.setProperty(name, value);
        const std::string width = std::to_string(stmt.integer(5));
        desc.setProperty("col_min", width);
        desc.setProperty("col_max", width);
        objects.push_back(std::move(desc));
    }
}

void CtStorageSqlite::_create_all_tables_in_db()
{
    _exec_no_callback(TABLE_NODE_CREATE);
    _exec_no_callback(TABLE_CODEBOX_CREATE);
    _exec_no_callback(TABLE_TABLE_CREATE);
    _exec_no_callback(TABLE_IMAGE_CREATE);
    _exec_no_callback(TABLE_CHILDREN_CREATE);
    _exec_no_callback(TABLE_BOOKMARK_CREATE);
    _exec_no_callback(TABLE_DRAWING_CANVAS_CREATE);
    _exec_no_callback(TABLE_DRAWING_STROKE_CREATE);
    _exec_no_callback(TABLE_PROTECTED_AREA_CREATE);
}

std::optional<std::vector<int64_t>> CtStorageSqlite::get_nodes_with_images_missing_ocr() const
{
    if (not _pDb) return std::nullopt;
    // PNG images are the rows with neither a filename (latex, embedded file,
    // horizontal line) nor an anchor; scanned ones always have ocr_boxes
    Sqlite3StmtAuto stmt{_pDb, "SELECT DISTINCT node_id FROM image"
                               " WHERE IFNULL(filename,'')='' AND IFNULL(anchor,'')='' AND IFNULL(ocr_boxes,'')=''"};
    if (stmt.is_bad()) {
        return std::nullopt;
    }
    std::vector<int64_t> nodeIds;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        nodeIds.push_back(sqlite3_column_int64(stmt, 0));
    }
    return nodeIds;
}

std::vector<int64_t> CtStorageSqlite::get_nodes_with_images_in_tables_missing_ocr() const
{
    std::vector<int64_t> nodeIds;
    if (not _pDb) return nodeIds;
    Sqlite3StmtAuto stmt{_pDb, "SELECT node_id, txt FROM grid WHERE INSTR(txt, '<encoded_png')>0"};
    if (stmt.is_bad()) return nodeIds;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const std::string xml = stmt.text(1);
        for (size_t pos = xml.find("<encoded_png"); std::string::npos != pos; pos = xml.find("<encoded_png", pos + 1u)) {
            const std::string tag = xml.substr(pos, xml.find('>', pos) - pos);
            const auto f_has = [&tag](const char* attribute) { return std::string::npos != tag.find(attribute); };
            // as in get_nodes_with_images_missing_ocr()
            if (f_has(" filename=") or f_has(" anchor=") or f_has(" ocr_boxes=")) continue;
            nodeIds.push_back(stmt.integer(0));
            break;
        }
    }
    return nodeIds;
}

bool CtStorageSqlite::write_ocr(const int64_t node_id, const std::string& content, const std::string& ocr_text, const std::string& ocr_boxes)
{
    CHECKED_STMT(stmt, "UPDATE image SET ocr_text=?, ocr_boxes=? WHERE node_id=? AND png=? AND IFNULL(filename,'')='' AND IFNULL(anchor,'')=''");
    const std::string blob = CtBase64::decode(content);
    stmt.bind(1, ocr_text);
    stmt.bind(2, ocr_boxes);
    stmt.bind(3, node_id);
    stmt.bind_blob(4, blob);
    stmt.run(_pDb);
    return sqlite3_changes(_pDb) > 0;
}

std::vector<CtProtectedAreaRecord> CtStorageSqlite::read_protected_areas(std::vector<int64_t>* pStaleIdsOut/*= nullptr*/) const
{
    std::vector<CtProtectedAreaRecord> records;
    Sqlite3StmtAuto checkStmt{_pDb, "SELECT name FROM sqlite_master WHERE type='table' AND name='protected_area'"};
    if (checkStmt.is_unknown(_pDb) or not checkStmt.row()) {
        return records; // documents written before this feature simply have no areas
    }
    // the left join lets a missing node row be told apart from a present one
    CHECKED_STMT(stmt, "SELECT p.node_id, p.version, p.kdf_salt, p.kdf_iters, p.iv, p.mac, p.payload, p.ts_lastsave,"
                       " n.node_id IS NOT NULL, IFNULL(n.level,0)"
                       " FROM protected_area p LEFT JOIN node n ON n.node_id = p.node_id");
    // without its record, a locked area would look like an empty page
    while (stmt.row()) {
        CtProtectedAreaRecord record;
        record.nodeId = sqlite3_column_int64(stmt, 0);
        record.envelope.version = sqlite3_column_int(stmt, 1);
        record.envelope.kdfSalt = stmt.blob(2);
        const int64_t kdfIterations = sqlite3_column_int64(stmt, 3);
        record.envelope.kdfIterations = kdfIterations < 0 or kdfIterations > CtCrypto::MAX_KDF_ITERATIONS ? 0u : static_cast<unsigned>(kdfIterations);
        record.envelope.iv = stmt.blob(4);
        record.envelope.mac = stmt.blob(5);
        record.envelope.payload = stmt.blob(6);
        record.tsLastSave = sqlite3_column_int64(stmt, 7);

        const bool nodeExists = 0 != sqlite3_column_int(stmt, 8);
        const bool nodeIsMarked = 0 != (sqlite3_column_int64(stmt, 9) & 0x08);
        if (not nodeExists or not nodeIsMarked) {
            ctlog::warn("protected areas: dropping the stale blob of node {}", record.nodeId);
            if (pStaleIdsOut) pStaleIdsOut->push_back(record.nodeId);
            continue;
        }
        records.push_back(std::move(record));
    }
    return records;
}

/*static*/std::optional<bool> CtStorageSqlite::has_plain_nodes(const fs::path& file_path, const std::map<int64_t, int64_t>& nodes)
{
    sqlite3* pDb{nullptr};
    const auto on_scope_exit = scope_guard([&pDb](void*) { sqlite3_close(pDb); });
    if (SQLITE_OK != sqlite3_open_v2(file_path.c_str(), &pDb, SQLITE_OPEN_READONLY, nullptr)) return std::nullopt;
    sqlite3_busy_timeout(pDb, 1500);
    try {
        std::set<int64_t> encrypted;
        {
            Sqlite3StmtAuto stmt{pDb, "SELECT p.node_id FROM protected_area p JOIN node n ON n.node_id = p.node_id WHERE n.level & 8"};
            while (not stmt.is_unknown(pDb) and stmt.row()) encrypted.insert(stmt.integer(0));
        }
        const bool hasTime = not Sqlite3StmtAuto{pDb, "SELECT ts_creation FROM node"}.is_unknown(pDb);
        Sqlite3StmtAuto stmt{pDb, hasTime ? "SELECT node_id, ts_creation FROM node" : "SELECT node_id, 0 FROM node"};
        if (stmt.is_bad()) return std::nullopt;
        while (stmt.row()) {
            const auto it = nodes.find(stmt.integer(0));
            if (nodes.end() == it or 0u != encrypted.count(it->first)) continue;
            // a deleted node can have had the same number
            if (0 == it->second or 0 == stmt.integer(1) or stmt.integer(1) == it->second) return true;
        }
        return false;
    }
    catch (const std::exception& e) {
        ctlog::warn("{} {}: {}", __FUNCTION__, file_path.string(), e.what());
        return std::nullopt;
    }
}

void CtStorageSqlite::write_protected_area(const CtProtectedAreaRecord& record)
{
    _exec_no_callback(TABLE_PROTECTED_AREA_CREATE);
    Sqlite3StmtAuto stmt{_pDb, TABLE_PROTECTED_AREA_INSERT};
    if (stmt.is_bad()) throw std::runtime_error(ERR_SQLITE_PREPV2 + sqlite3_errmsg(_pDb));

    sqlite3_bind_int64(stmt, 1, record.nodeId);
    sqlite3_bind_int(stmt, 2, record.envelope.version);
    sqlite3_bind_blob(stmt, 3, record.envelope.kdfSalt.data(), static_cast<int>(record.envelope.kdfSalt.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, static_cast<int64_t>(record.envelope.kdfIterations));
    sqlite3_bind_blob(stmt, 5, record.envelope.iv.data(), static_cast<int>(record.envelope.iv.size()), SQLITE_TRANSIENT);
    sqlite3_bind_blob(stmt, 6, record.envelope.mac.data(), static_cast<int>(record.envelope.mac.size()), SQLITE_TRANSIENT);
    sqlite3_bind_blob(stmt, 7, record.envelope.payload.data(), static_cast<int>(record.envelope.payload.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 8, record.tsLastSave);
    if (sqlite3_step(stmt) != SQLITE_DONE) throw std::runtime_error(ERR_SQLITE_STEP + sqlite3_errmsg(_pDb));
}

void CtStorageSqlite::remove_protected_area(const int64_t nodeId)
{
    _exec_no_callback(TABLE_PROTECTED_AREA_CREATE);
    _exec_bind_int64(TABLE_PROTECTED_AREA_DELETE, nodeId);
}

int64_t CtStorageSqlite::_read_protected_max_id() const
{
    Sqlite3StmtAuto stmt{_pDb, "SELECT MAX(node_id) FROM protected_max_id"};
    // a file of an older version does not have the table
    return not stmt.is_unknown(_pDb) and stmt.row() ? stmt.integer(0) : 0;
}

void CtStorageSqlite::_write_protected_max_id(const int64_t max_id)
{
    if (_read_protected_max_id() == max_id) return;
    if (0 == max_id) return _exec_no_callback(TABLE_PROTECTED_MAX_ID_DROP);
    _exec_no_callback(TABLE_PROTECTED_MAX_ID_CREATE);
    _exec_no_callback(TABLE_PROTECTED_MAX_ID_DELETE);
    _exec_bind_int64(TABLE_PROTECTED_MAX_ID_INSERT, max_id);
}

void CtStorageSqlite::_write_bookmarks_to_db(const std::list<int64_t>& bookmarks)
{
    _exec_no_callback(TABLE_BOOKMARK_DELETE);

    Sqlite3StmtAuto stmt{_pDb, TABLE_BOOKMARK_INSERT};
    if (stmt.is_bad())
        throw std::runtime_error(ERR_SQLITE_PREPV2 + sqlite3_errmsg(_pDb));

    int64_t sequence{0};
    for (int64_t bookmark : bookmarks) {
        ++sequence;
        sqlite3_bind_int64(stmt, 1, bookmark);
        sqlite3_bind_int64(stmt, 2, sequence);
        if (sqlite3_step(stmt) != SQLITE_DONE)
            throw std::runtime_error(ERR_SQLITE_STEP + sqlite3_errmsg(_pDb));
        sqlite3_reset(stmt);
    }
}

void CtStorageSqlite::_write_object_to_db(const int64_t node_id, const int64_t offset, const CtWidgetDesc& desc)
{
    if (CtAnchWidgType::TableRich == desc.type) {
        CtXmlDocument xml_doc;
        CtXmlElement* pTable = xml_doc.create_root_node("table");
        pTable->set_attribute("col_widths", desc.getColWidthsStr());
        pTable->set_attribute("is_rich", "1");
        CtXmlHelper::rich_table_to_xml(pTable, desc);
        CHECKED_STMT(stmt, TABLE_TABLE_INSERT);
        stmt.bind(1, node_id);
        stmt.bind(2, offset);
        stmt.bind(3, desc.getJustification());
        stmt.bind(4, xml_doc.write_to_string());
        stmt.bind(5, static_cast<int64_t>(desc.getColWidthDefault()));
        stmt.bind(6, static_cast<int64_t>(desc.getColWidthDefault()));
        stmt.bind(7, desc.getTsCreation());
        stmt.bind(8, desc.getTsLastSave());
        stmt.run(_pDb);
        return;
    }
    std::string blob, link;
    switch (desc.type) {
        case CtAnchWidgType::ImagePng:
            blob = CtBase64::decode(desc.getContent());
            link = desc.getLink();
            break;
        case CtAnchWidgType::ImageAnchor:
            if ("coll" == desc.getAnchorState()) link = "state:coll";
            break;
        case CtAnchWidgType::ImageLatex:
            blob = desc.getContent();
            break;
        case CtAnchWidgType::ImageEmbFile:
            blob = CtBase64::decode(desc.getContent());
            break;
        case CtAnchWidgType::HorizLine:
            break;
        default:
            throw std::runtime_error("couldn't save object of type " + std::to_string(static_cast<int>(desc.type)));
    }
    CHECKED_STMT(stmt, TABLE_IMAGE_INSERT);
    stmt.bind(1, node_id);
    stmt.bind(2, offset);
    stmt.bind(3, desc.getJustification());
    stmt.bind(4, desc.getAnchorName());
    if (CtAnchWidgType::ImageAnchor != desc.type and CtAnchWidgType::HorizLine != desc.type) stmt.bind_blob(5, blob);
    stmt.bind(6, desc.getFileName());
    stmt.bind(7, link);
    stmt.bind(8, desc.getFileTime());
    stmt.bind(9, CtStrUtil::stoll_or_default(desc.getProperty("display_width"), 0));
    stmt.bind(10, CtStrUtil::stoll_or_default(desc.getProperty("display_height"), 0));
    stmt.bind(11, desc.getTsCreation());
    stmt.bind(12, desc.getTsLastSave());
    stmt.bind(13, desc.getProperty("ocr_text"));
    stmt.bind(14, desc.getProperty("ocr_boxes"));
    stmt.run(_pDb);
}

void CtStorageSqlite::_write_node_to_db(const CtTreeIter& tree_iter,
                                        const int64_t sequence,
                                        const int64_t node_father_id,
                                        CtStorageNodeState node_state,
                                        const int start_offset,
                                        const int end_offset,
                                        const bool isProtectedRoot)
{
    const int64_t node_id = tree_iter.get_node_id();

    if (node_state.hier) {
        // Always clear old hierarchy first: a node marked as "new" may already
        // have a DB row from a prior save (e.g. undo-of-delete then redo-of-add).
        _exec_bind_int64(TABLE_CHILDREN_DELETE, node_id);
        CHECKED_STMT(stmt, TABLE_CHILDREN_INSERT);
        stmt.bind(1, node_id);
        stmt.bind(2, node_father_id);
        stmt.bind(3, sequence);
        stmt.bind(4, static_cast<int64_t>(0)); // master_id, of the shared nodes of older versions
        stmt.run(_pDb);
    }
    if (not node_state.prop and not node_state.buff) return;

    if (not node_state.buff) {
        // The row of a page of another kind gets the text of the converted one, also when only the properties changed
        CHECKED_STMT(stmt, "SELECT syntax FROM node WHERE node_id=?");
        stmt.bind(1, node_id);
        if (SQLITE_ROW != sqlite3_step(stmt) or CtConst::RICH_TEXT_ID != stmt.text(0)) node_state.buff = true;
    }

    /* is_ro is bitfield [ custom_icon_id | is_readonly ] */
    const int64_t is_ro = (tree_iter.get_node_read_only() ? 1 : 0) | static_cast<int64_t>(tree_iter.get_node_custom_icon_id()) << 1;
    /* is_richtxt is bitfield [ strike | underline | italic | foreground_rgb24 | foreground_set | is_bold | is_rich ] */
    int64_t is_richtxt{0x01};
    if (tree_iter.get_node_is_bold()) is_richtxt |= 0x02;
    if (tree_iter.get_node_is_italic()) is_richtxt |= static_cast<int64_t>(1) << 27;
    if (tree_iter.get_node_is_underline()) is_richtxt |= static_cast<int64_t>(1) << 28;
    if (tree_iter.get_node_is_strikethrough()) is_richtxt |= static_cast<int64_t>(1) << 29;
    const std::string foreground = tree_iter.get_node_foreground();
    if (not foreground.empty()) {
        is_richtxt |= 0x04;
        is_richtxt |= static_cast<int64_t>(CtRgbUtil::get_rgb24int_from_str_any(foreground.c_str() + 1)) << 3;
    }
    /* level is bitfield [ ... | hide_child_from_agent | hide_me_from_agent | is_protected_root | line_wrap | exclude_child_from_search | exclude_me_from_search ] */
    int64_t level{0};
    if (tree_iter.get_node_is_excluded_from_search()) level |= 0x01;
    if (tree_iter.get_node_children_are_excluded_from_search()) level |= 0x02;
    if (tree_iter.get_node_line_wrap()) level |= 0x04;
    // Bit 3 mirrors CtProtectedAreas, which is authoritative. It is written so
    // that a protected_area row can be recognised as stale on load, and it never
    // leaves this layer: nothing above the storage reads it.
    if (isProtectedRoot) level |= 0x08;
    if (tree_iter.get_node_is_hidden_from_agent()) level |= 0x10;
    if (tree_iter.get_node_children_are_hidden_from_agent()) level |= 0x20;

    if (not node_state.buff) {
        CHECKED_STMT(stmt, "UPDATE node SET name=?, tags=?, is_ro=?, is_richtxt=?, level=? WHERE node_id=?");
        stmt.bind(1, tree_iter.get_node_name());
        stmt.bind(2, tree_iter.get_node_tags());
        stmt.bind(3, is_ro);
        stmt.bind(4, is_richtxt);
        stmt.bind(5, level);
        stmt.bind(6, node_id);
        stmt.run(_pDb);
        return;
    }

    // The content of a protected root lives in its encrypted blob, never in the
    // node row. Its objects get no rows either, and any left from before it was
    // protected are deleted below.
    CtNodeContent content;
    if (not isProtectedRoot) {
        const CtTextBufferPtr pTextBuffer = tree_iter.get_node_text_buffer();
        if (not pTextBuffer) throw std::runtime_error(str::format(_("Failed to retrieve the content of the node '%s'"), tree_iter.get_node_name()));
        content = buildContentFromBuffer(pTextBuffer, start_offset, end_offset);
        convertOldObjects(content); // the pages have none, and nothing may stop a document from being saved
    }
    // Always clear old objects: a "new" node may have stale DB rows.
    _exec_bind_int64(TABLE_CODEBOX_DELETE, node_id);
    _exec_bind_int64(TABLE_TABLE_DELETE, node_id);
    _exec_bind_int64(TABLE_IMAGE_DELETE, node_id);
    bool has_table{false}, has_image{false};
    int64_t offset{0}; // in characters
    for (const CtContentElement& elem : content.getElements()) {
        if (elem.isTextSpan()) {
            offset += CtOffset::num_chars(elem.textSpan.text);
            continue;
        }
        _write_object_to_db(node_id, offset, elem.widget);
        (CtAnchWidgType::TableRich == elem.widget.type ? has_table : has_image) = true;
        ++offset;
    }
    CtXmlDocument xml_doc;
    CtXmlHelper::content_to_xml(xml_doc.create_root_node("node"), content, false/*with_objects*/);
    const std::string node_txt = xml_doc.write_to_string();

    if (node_state.prop) {
        // Always delete first, see the children table comment above.
        _exec_bind_int64(TABLE_NODE_DELETE, node_id);
        CHECKED_STMT(stmt, TABLE_NODE_INSERT);
        stmt.bind(1, node_id);
        stmt.bind(2, tree_iter.get_node_name());
        stmt.bind(3, node_txt);
        stmt.bind(4, CtConst::RICH_TEXT_ID);
        stmt.bind(5, tree_iter.get_node_tags());
        stmt.bind(6, is_ro);
        stmt.bind(7, is_richtxt);
        stmt.bind(8, static_cast<int64_t>(0)); // has_codebox
        stmt.bind(9, static_cast<int64_t>(has_table));
        stmt.bind(10, static_cast<int64_t>(has_image));
        stmt.bind(11, level);
        stmt.bind(12, tree_iter.get_node_creating_time());
        stmt.bind(13, tree_iter.get_node_modification_time());
        stmt.run(_pDb);
    }
    else {
        CHECKED_STMT(stmt, "UPDATE node SET txt=?, syntax=?, is_richtxt=?, has_codebox=0, has_table=?, has_image=?, ts_lastsave=? WHERE node_id=?");
        stmt.bind(1, node_txt);
        stmt.bind(2, CtConst::RICH_TEXT_ID);
        stmt.bind(3, is_richtxt);
        stmt.bind(4, static_cast<int64_t>(has_table));
        stmt.bind(5, static_cast<int64_t>(has_image));
        stmt.bind(6, tree_iter.get_node_modification_time());
        stmt.bind(7, node_id);
        stmt.run(_pDb);
    }

    // a protected root keeps its canvases inside the encrypted blob only, so its rows are cleared
    if (isProtectedRoot) _write_drawing_canvases_to_db(node_id, {});
    else _write_drawing_canvases_to_db(node_id, _pCtMainWin->get_node_drawing_canvases(tree_iter));
}

std::list<CtStorageSqlite::ChildRow> CtStorageSqlite::_get_children_from_db(const int64_t father_id) const
{
    // a file of an older version does not have master_id
    const bool has_master_id = not Sqlite3StmtAuto{_pDb, "SELECT master_id FROM children"}.is_unknown(_pDb);
    CHECKED_STMT(stmt, has_master_id ? "SELECT node_id, master_id, sequence FROM children WHERE father_id=? ORDER BY sequence ASC"
                                     : "SELECT node_id, 0, sequence FROM children WHERE father_id=? ORDER BY sequence ASC");
    std::list<ChildRow> node_children;
    stmt.bind(1, father_id);
    while (stmt.row()) node_children.push_back(ChildRow{stmt.integer(0), stmt.integer(1), stmt.integer(2)});
    return node_children;
}

std::map<int64_t, std::vector<CtStorageSqlite::ChildRow>> CtStorageSqlite::_get_lost_nodes(const std::unordered_set<int64_t>& seen_ids) const
{
    struct LostNode { int64_t father_id; ChildRow row; };
    std::map<int64_t, LostNode> lostById;
    const auto f_read = [&](const char* sql) {
        CHECKED_STMT(stmt, sql);
        while (stmt.row()) {
            const int64_t node_id = stmt.integer(0);
            if (0 != node_id and 0u == seen_ids.count(node_id)) lostById[node_id] = LostNode{stmt.integer(1), ChildRow{node_id, stmt.integer(2), stmt.integer(3)}};
        }
    };
    // a file of an older version does not have master_id
    if (Sqlite3StmtAuto{_pDb, "SELECT master_id FROM children"}.is_unknown(_pDb)) {
        f_read("SELECT n.node_id, c.father_id, 0, c.sequence FROM node n LEFT JOIN children c ON c.node_id=n.node_id");
    }
    else {
        f_read("SELECT n.node_id, c.father_id, c.master_id, c.sequence FROM node n LEFT JOIN children c ON c.node_id=n.node_id");
        // the nodes that show the page of another one have no page of their own
        f_read("SELECT node_id, father_id, master_id, sequence FROM children WHERE master_id IN (SELECT node_id FROM node)");
    }
    std::map<int64_t, std::vector<ChildRow>> childrenOf;
    for (const auto& [node_id, lost] : lostById) childrenOf[lost.father_id].push_back(lost.row);
    for (auto& [father_id, rows] : childrenOf) {
        std::stable_sort(rows.begin(), rows.end(), [](const ChildRow& a, const ChildRow& b) { return a.sequence < b.sequence; });
    }

    std::map<int64_t, std::vector<ChildRow>> ret;
    std::unordered_set<int64_t> placed;
    for (const auto& [node_id, lost] : lostById) {
        if (0u != placed.count(node_id)) continue;
        // up to the highest one, or once around when they are below each other
        int64_t top_id{node_id};
        std::unordered_set<int64_t> passed{top_id};
        for (int64_t father_id = lost.father_id; 0u != lostById.count(father_id) and passed.insert(father_id).second; father_id = lostById.at(father_id).father_id) {
            top_id = father_id;
        }
        placed.insert(top_id);
        ret[0].push_back(lostById.at(top_id).row);
        std::vector<int64_t> fathers{top_id};
        while (not fathers.empty()) {
            const int64_t father_id = fathers.back();
            fathers.pop_back();
            const auto it = childrenOf.find(father_id);
            if (childrenOf.end() == it) continue;
            for (const ChildRow& row : it->second) {
                if (not placed.insert(row.node_id).second) continue;
                ret[father_id].push_back(row);
                fathers.push_back(row.node_id);
            }
        }
    }
    return ret;
}

CtNodeData CtStorageSqlite::_new_node_for_the_lost() const
{
    int64_t max_id = _read_protected_max_id();
    for (const char* sql : {"SELECT MAX(node_id) FROM node", "SELECT MAX(node_id) FROM children"}) {
        CHECKED_STMT(stmt, sql);
        if (stmt.row()) max_id = std::max(max_id, stmt.integer(0));
    }
    CHECKED_STMT(stmt, "SELECT MAX(sequence) FROM children WHERE father_id=0");
    CtNodeData nodeData;
    nodeData.nodeId = max_id + 1;
    nodeData.sequence = (stmt.row() ? stmt.integer(0) : 0) + 1;
    nodeData.name = _("Recovered Nodes");
    nodeData.tsCreation = std::time(nullptr);
    nodeData.tsLastSave = nodeData.tsCreation;
    nodeData.pTextBuffer = _pCtMainWin->get_new_text_buffer();
    return nodeData;
}

void CtStorageSqlite::_remove_db_node_with_children(const int64_t node_id)
{
    _exec_bind_int64(TABLE_CODEBOX_DELETE, node_id);
    _exec_bind_int64(TABLE_TABLE_DELETE, node_id);
    _exec_bind_int64(TABLE_IMAGE_DELETE, node_id);
    _exec_bind_int64(TABLE_DRAWING_CANVAS_DELETE, node_id);
    _exec_bind_int64(TABLE_DRAWING_STROKE_DELETE, node_id);
    _exec_bind_int64(TABLE_NODE_DELETE, node_id);
    _exec_bind_int64(TABLE_CHILDREN_DELETE, node_id);
    // a protected root takes its encrypted blob with it
    remove_protected_area(node_id);

    for (const ChildRow& child : _get_children_from_db(node_id)) _remove_db_node_with_children(child.node_id);
}

void CtStorageSqlite::_exec_no_callback(const char* sqlCmd) const
{
    char* p_err_msg{nullptr};
    if (SQLITE_OK != sqlite3_exec(_pDb, sqlCmd, nullptr, nullptr, &p_err_msg)) {
        const std::string msg = std::string{"!! sqlite3 '"} + sqlCmd + "': " + (p_err_msg ? p_err_msg : "");
        sqlite3_free(p_err_msg);
        throw std::runtime_error(msg);
    }
}

void CtStorageSqlite::_exec_bind_int64(const char* sqlCmd, const int64_t bind_int64)
{
    CHECKED_STMT(stmt, sqlCmd);
    stmt.bind(1, bind_int64);
    stmt.run(_pDb);
}

std::vector<CtString> CtStorageSqlite::read_protected_node_names(const fs::path& path)
{
    _open_db(path);
    std::vector<CtString> names;
    // a file without areas may not have the table
    Sqlite3StmtAuto stmt{_pDb, "SELECT n.name FROM protected_area p JOIN node n ON n.node_id = p.node_id WHERE n.level & 8 ORDER BY n.name"};
    while (not stmt.is_unknown(_pDb) and stmt.row()) names.push_back(stmt.text(0));
    return names;
}

std::vector<CtStorageSqlite::ReadNode> CtStorageSqlite::read_nodes(const fs::path& path)
{
    _file_path = path;
    _open_db(path); // storage is temp so can just open db
    _exec_no_callback("BEGIN"); // no other program writes while it is read
    const std::string problems = _database_problems();
    if (not problems.empty()) throw std::runtime_error(problems);

    std::unordered_set<int64_t> seen_ids;
    const auto f_read_node = [&](const ChildRow& row, const int64_t sequence) {
        seen_ids.insert(row.node_id);
        CtNodeData nodeData = _node_from_db(row.node_id, row.master_id, sequence);
        // the file will be closed
        nodeData.pTextBuffer = _buffer_from_db(row.master_id > 0 ? row.master_id : row.node_id);
        if (not nodeData.pTextBuffer) throw std::runtime_error(str::format(_("Failed to retrieve the content of the node '%s'"), nodeData.name));
        return nodeData;
    };
    std::function<std::vector<ReadNode>(int64_t)> f_read_children;
    f_read_children = [&](const int64_t father_id) {
        std::vector<ReadNode> nodes;
        int64_t sequence{0};
        for (const ChildRow& row : _get_children_from_db(father_id)) {
            CtNodeData nodeData = f_read_node(row, ++sequence);
            nodes.push_back(ReadNode{std::move(nodeData), f_read_children(row.node_id)});
        }
        return nodes;
    };
    std::vector<ReadNode> nodes = f_read_children(0);
    const auto lost = _get_lost_nodes(seen_ids);
    if (not lost.empty()) {
        std::function<std::vector<ReadNode>(int64_t)> f_read_lost;
        f_read_lost = [&](const int64_t father_id) {
            std::vector<ReadNode> lostNodes;
            const auto it = lost.find(father_id);
            if (lost.end() == it) return lostNodes;
            for (const ChildRow& row : it->second) {
                CtNodeData nodeData = f_read_node(row, static_cast<int64_t>(lostNodes.size()) + 1);
                lostNodes.push_back(ReadNode{std::move(nodeData), f_read_lost(row.node_id)});
            }
            return lostNodes;
        };
        CtNodeData newNode = _new_node_for_the_lost();
        nodes.push_back(ReadNode{std::move(newNode), f_read_lost(0)});
    }
    _close_db();
    return nodes;
}

std::unordered_set<std::string> CtStorageSqlite::_get_table_field_names(const std::string& table_name) const
{
    // Only names written in this file must come here
    Sqlite3StmtAuto stmt{_pDb, ("PRAGMA table_info(" + table_name + ")").c_str()};
    std::unordered_set<std::string> fields;
    while (not stmt.is_unknown(_pDb) and stmt.row()) fields.insert(stmt.text(1));
    return fields;
}

// Columns that were added to the first version of each table, in the order of its CREATE TABLE
static const std::vector<std::pair<const char*, std::vector<std::pair<const char*, const char*>>>> ADDED_COLUMNS{
    {"node", {{"ts_creation", "INTEGER"}, {"ts_lastsave", "INTEGER"}}},
    {"image", {{"filename", "TEXT"}, {"link", "TEXT"}, {"time", "TEXT"}, {"display_width", "INTEGER"}, {"display_height", "INTEGER"},
               {"ts_creation", "INTEGER"}, {"ts_lastsave", "INTEGER"}, {"ocr_text", "TEXT"}, {"ocr_boxes", "TEXT"}}},
    {"codebox", {{"ts_creation", "INTEGER"}, {"ts_lastsave", "INTEGER"}, {"auto_resize_h", "INTEGER"}, {"auto_resize_w", "INTEGER"}}},
    {"grid", {{"ts_creation", "INTEGER"}, {"ts_lastsave", "INTEGER"}}},
    {"children", {{"master_id", "INTEGER"}}},
    {"drawing_canvas", {{"name", "TEXT DEFAULT ''"}, {"bg_color", "TEXT DEFAULT '#ffffff'"}, {"bg_opacity", "REAL DEFAULT 0.15"},
                        {"show_border_inactive", "INTEGER DEFAULT 0"}, {"ts_creation", "INTEGER DEFAULT 0"}, {"ts_lastsave", "INTEGER DEFAULT 0"}}},
    {"drawing_stroke", {{"element_type", "INTEGER DEFAULT 0"}, {"filled", "INTEGER DEFAULT 0"}, {"text_content", "TEXT DEFAULT ''"},
                        {"font_family", "TEXT DEFAULT 'Sans'"}, {"font_size", "REAL DEFAULT 14.0"}, {"line_style", "INTEGER DEFAULT 0"},
                        {"rotation", "REAL DEFAULT 0.0"}, {"arrow_head", "INTEGER DEFAULT 0"}, {"arrow_style", "INTEGER DEFAULT 0"},
                        {"fill_color", "TEXT DEFAULT '#ffffff'"}, {"font_tf_a", "REAL DEFAULT 1.0"}, {"font_tf_b", "REAL DEFAULT 0.0"},
                        {"font_tf_c", "REAL DEFAULT 0.0"}, {"font_tf_d", "REAL DEFAULT 1.0"}}},
};

void CtStorageSqlite::_fix_db_tables()
{
    _exec_no_callback(TABLE_DRAWING_CANVAS_CREATE);
    _exec_no_callback(TABLE_DRAWING_STROKE_CREATE);
    for (const auto& [table_name, columns] : ADDED_COLUMNS) {
        const auto fields = _get_table_field_names(table_name);
        for (const auto& [name, type] : columns) {
            if (0u != fields.count(name)) continue;
            _exec_no_callback(("ALTER TABLE " + std::string{table_name} + " ADD COLUMN " + name + " " + type).c_str());
        }
    }
    _drawingFields.clear();
}

std::vector<CtDrawingCanvas> CtStorageSqlite::_drawing_canvases_from_db(const int64_t node_id) const
{
    std::vector<CtDrawingCanvas> canvases;
    if (_drawingFields.empty()) {
        std::unordered_map<std::string, std::unordered_set<std::string>> fields;
        for (const char* table : {"drawing_canvas", "drawing_stroke"}) fields[table] = _get_table_field_names(table);
        _drawingFields = std::move(fields);
    }
    if (_drawingFields.at("drawing_canvas").empty() or _drawingFields.at("drawing_stroke").empty()) return canvases;

    // a column that the file does not have is read as NULL
    auto f_select = [this](const char* table, const std::vector<const char*>& columns) {
        const auto& fields = _drawingFields.at(table);
        std::string sql{"SELECT "};
        for (const char* name : columns) sql += (0u != fields.count(name) ? std::string{name} : std::string{"NULL"}) + ",";
        sql.back() = ' ';
        return sql + "FROM " + table;
    };
    const std::string sql_canvas = f_select("drawing_canvas", {"canvas_index", "x", "y", "width", "height", "corner_radius", "name", "bg_color",
        "bg_opacity", "show_border_inactive", "ts_creation", "ts_lastsave"}) + " WHERE node_id=? ORDER BY canvas_index";
    CHECKED_STMT(cStmt, sql_canvas.c_str());
    cStmt.bind(1, node_id);
    auto f_double = [](Sqlite3StmtAuto& stmt, const int iCol, double& value) { if (not stmt.is_null(iCol)) value = sqlite3_column_double(stmt, iCol); };
    while (cStmt.row()) {
        CtDrawingCanvas canvas;
        const int64_t canvasIdx = cStmt.integer(0);
        f_double(cStmt, 1, canvas.x);
        f_double(cStmt, 2, canvas.y);
        f_double(cStmt, 3, canvas.width);
        f_double(cStmt, 4, canvas.height);
        f_double(cStmt, 5, canvas.cornerRadius);
        canvas.name = cStmt.text(6);
        const std::string bgColor = cStmt.text(7);
        if (not bgColor.empty()) canvas.bgColor = bgColor;
        f_double(cStmt, 8, canvas.bgOpacity);
        canvas.showBorderWhenInactive = 0 != cStmt.integer(9);
        canvas.tsCreation = cStmt.integer(10);
        canvas.tsLastSave = cStmt.integer(11);

        const std::string sql_stroke = f_select("drawing_stroke", {"color", "width", "opacity", "points", "element_type", "filled", "text_content",
            "font_family", "font_size", "line_style", "rotation", "arrow_head", "arrow_style", "fill_color", "font_tf_a", "font_tf_b", "font_tf_c", "font_tf_d"})
            + " WHERE node_id=? AND canvas_index=? ORDER BY stroke_index";
        CHECKED_STMT(sStmt, sql_stroke.c_str());
        sStmt.bind(1, node_id);
        sStmt.bind(2, canvasIdx);
        while (sStmt.row()) {
            CtDrawingStroke stroke;
            stroke.color = sStmt.text(0);
            f_double(sStmt, 1, stroke.lineWidth);
            f_double(sStmt, 2, stroke.opacity);
            // "x,y;x,y;..."
            for (const std::string& point : str::split(sStmt.text(3), ";", true/*compress*/)) {
                const size_t comma = point.find(',');
                if (std::string::npos == comma) break;
                stroke.points.push_back({QByteArray::fromStdString(point.substr(0, comma)).toDouble(), QByteArray::fromStdString(point.substr(comma + 1)).toDouble()});
            }
            stroke.type = static_cast<CtDrawingElementType>(sStmt.integer(4));
            stroke.filled = 0 != sStmt.integer(5);
            stroke.textContent = sStmt.text(6);
            const std::string fontFamily = sStmt.text(7);
            if (not fontFamily.empty()) stroke.fontFamily = fontFamily;
            f_double(sStmt, 8, stroke.fontSize);
            stroke.lineStyle = static_cast<CtDrawingLineStyle>(sStmt.integer(9));
            f_double(sStmt, 10, stroke.rotation);
            stroke.arrowHead = static_cast<CtDrawingArrowHead>(sStmt.integer(11));
            stroke.arrowStyle = static_cast<CtDrawingArrowStyle>(sStmt.integer(12));
            const std::string fillColor = sStmt.text(13);
            if (not fillColor.empty()) stroke.fillColor = fillColor;
            f_double(sStmt, 14, stroke.fontTransform.a);
            f_double(sStmt, 15, stroke.fontTransform.b);
            f_double(sStmt, 16, stroke.fontTransform.c);
            f_double(sStmt, 17, stroke.fontTransform.d);
            canvas.strokes.push_back(std::move(stroke));
        }
        canvases.push_back(std::move(canvas));
    }
    return canvases;
}

void CtStorageSqlite::_write_drawing_canvases_to_db(const int64_t node_id, const std::vector<CtDrawingCanvas>& canvases)
{
    _exec_no_callback(TABLE_DRAWING_CANVAS_CREATE);
    _exec_no_callback(TABLE_DRAWING_STROKE_CREATE);
    _exec_bind_int64(TABLE_DRAWING_CANVAS_DELETE, node_id);
    _exec_bind_int64(TABLE_DRAWING_STROKE_DELETE, node_id);

    for (size_t ci = 0; ci < canvases.size(); ++ci) {
        const CtDrawingCanvas& canvas = canvases[ci];
        CHECKED_STMT(cStmt, "INSERT INTO drawing_canvas(node_id,canvas_index,x,y,width,height,corner_radius,name,bg_color,bg_opacity,"
            "show_border_inactive,ts_creation,ts_lastsave) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
        cStmt.bind(1, node_id);
        cStmt.bind(2, static_cast<int64_t>(ci));
        cStmt.bind_double(3, canvas.x);
        cStmt.bind_double(4, canvas.y);
        cStmt.bind_double(5, canvas.width);
        cStmt.bind_double(6, canvas.height);
        cStmt.bind_double(7, canvas.cornerRadius);
        cStmt.bind(8, canvas.name);
        cStmt.bind(9, canvas.bgColor);
        cStmt.bind_double(10, canvas.bgOpacity);
        cStmt.bind(11, static_cast<int64_t>(canvas.showBorderWhenInactive));
        cStmt.bind(12, canvas.tsCreation);
        cStmt.bind(13, canvas.tsLastSave);
        cStmt.run(_pDb);

        for (size_t si = 0; si < canvas.strokes.size(); ++si) {
            const CtDrawingStroke& stroke = canvas.strokes[si];
            CHECKED_STMT(sStmt, "INSERT INTO drawing_stroke(node_id,canvas_index,stroke_index,"
                "color,width,opacity,points,element_type,filled,text_content,font_family,font_size,"
                "line_style,rotation,arrow_head,arrow_style,fill_color,"
                "font_tf_a,font_tf_b,font_tf_c,font_tf_d) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
            sStmt.bind(1, node_id);
            sStmt.bind(2, static_cast<int64_t>(ci));
            sStmt.bind(3, static_cast<int64_t>(si));
            sStmt.bind(4, stroke.color);
            sStmt.bind_double(5, stroke.lineWidth);
            sStmt.bind_double(6, stroke.opacity);
            std::string points;
            for (const auto& point : stroke.points) {
                if (not points.empty()) points += ";";
                // with a point for the decimals in every language
                points += QByteArray::number(point.x, 'f', 6).toStdString() + "," + QByteArray::number(point.y, 'f', 6).toStdString();
            }
            sStmt.bind(7, points);
            sStmt.bind(8, static_cast<int64_t>(stroke.type));
            sStmt.bind(9, static_cast<int64_t>(stroke.filled));
            sStmt.bind(10, stroke.textContent);
            sStmt.bind(11, stroke.fontFamily);
            sStmt.bind_double(12, stroke.fontSize);
            sStmt.bind(13, static_cast<int64_t>(stroke.lineStyle));
            sStmt.bind_double(14, stroke.rotation);
            sStmt.bind(15, static_cast<int64_t>(stroke.arrowHead));
            sStmt.bind(16, static_cast<int64_t>(stroke.arrowStyle));
            sStmt.bind(17, stroke.fillColor);
            sStmt.bind_double(18, stroke.fontTransform.a);
            sStmt.bind_double(19, stroke.fontTransform.b);
            sStmt.bind_double(20, stroke.fontTransform.c);
            sStmt.bind_double(21, stroke.fontTransform.d);
            sStmt.run(_pDb);
        }
    }
}
