/*
 * ct_main_win_file.cc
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

#include "ct_main_win.h"
#include "ct_actions.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_logging.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_ocr.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_text_view.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include <QDateTime>
#include <QFileInfo>
#include <cmath>
#include <ctime>
#include <set>
#include <tuple>

void CtMainWin::window_title_update(std::optional<bool> saveNeeded)
{
    if (not saveNeeded.has_value()) saveNeeded = get_file_save_needed();
    CtString title;
    if (saveNeeded.value()) title += "*";
    if (_uCtMenu) _uCtMenu->set_sensitive("ct_save", saveNeeded.value());
    if (not _uCtStorage->get_file_path().empty()) {
        title += _uCtStorage->get_file_name().string() + " - " + fs::to_show(_uCtStorage->get_file_dir()) + " - ";
    }
    title += CtString{"Morello "} + CtConst::CT_VERSION;
    setWindowTitle(title);
}

void CtMainWin::update_window_save_not_needed()
{
    window_title_update(false/*saveNeeded*/);
    _fileSaveNeeded = _backgroundSaveNeeded = false;
    _forget_rescued();
    // Also the pages that were changed while another one was shown
    _uCtTreestore->foreach([](CtTreeIter& treeIter) {
        if (treeIter.get_node_buffer_already_loaded()) treeIter.get_node_text_buffer()->set_modified(false);
        return false; /* continue */
    });
}

void CtMainWin::update_window_save_needed(const CtSaveNeededUpdType update_type,
                                          const bool /*new_machine_state*/,
                                          const CtTreeIter* give_tree_iter)
{
    _forget_rescued();
    CtTreeIter treeIter = give_tree_iter ? *give_tree_iter : curr_tree_iter();
    if (treeIter) {
        _nodesEditedSinceLastVisit.insert(treeIter.get_node_id());
        // so that the change of an object is written also when the text is the same
        if (CtSaveNeededUpdType::nbuf == update_type and treeIter.get_node_buffer_already_loaded()) treeIter.get_node_text_buffer()->set_modified(true);
    }
    if (not _fileSaveNeeded) {
        window_title_update(true/*saveNeeded*/);
        _fileSaveNeeded = true;
    }
    switch (update_type) {
        case CtSaveNeededUpdType::None:
            break;
        case CtSaveNeededUpdType::nbuf:
            if (not treeIter) break;
            treeIter.pending_edit_db_node_buff();
            treeIter.set_node_modification_time(std::time(nullptr));
            update_statusbar_info_later();
            break;
        case CtSaveNeededUpdType::npro:
            if (treeIter) treeIter.pending_edit_db_node_prop();
            break;
        case CtSaveNeededUpdType::ndel: {
            if (not treeIter) break;
            std::vector<int64_t> rm_node_ids = treeIter.get_children_node_ids();
            rm_node_ids.push_back(treeIter.get_node_id());
            _uCtStorage->pending_rm_db_nodes(rm_node_ids);
        } break;
        case CtSaveNeededUpdType::book:
            _uCtStorage->pending_edit_db_bookmarks();
            break;
    }
}

bool CtMainWin::get_file_save_needed() const
{
    if (_fileSaveNeeded) return true;
    const CtTextBufferPtr pBuffer = curr_buffer();
    return pBuffer and pBuffer->get_modified();
}

// An empty tree is a document, unless it is what a document that could not be opened has left
bool CtMainWin::has_document() const
{
    return not _hasOpenFailed or not _uCtTreestore->empty() or get_file_save_needed();
}

bool CtMainWin::file_open(const fs::path& filepath_given,
                          const std::string& node_to_focus,
                          const std::string& anchor_to_focus,
                          const bool is_reload/*= false*/)
{
    // the document is the real file, so that a save or a backup does not replace a link to it
    const fs::path filepath_real = fs::canonical(filepath_given);
    const fs::path filepath = CtStorageControl::why_not_supported(filepath_real).empty() ? filepath_real : filepath_given;
    if (not fs::exists(filepath)) {
        CtDialogs::error_dialog(str::format(_("The Path %s does Not Exist"), fs::to_show(filepath)), *this);
        return false;
    }
    if (const CtString reason = CtStorageControl::why_not_supported(filepath); not reason.empty()) {
        // not a document, but its text can go into a new node
        if (not fs::is_directory(filepath) and CtDocType::None == fs::get_doc_type_from_file_ext(filepath) and file_insert_plain_text(filepath)) {
            return true;
        }
        CtDialogs::error_dialog(reason, *this);
        return false;
    }
    // check if there is a previous open file with unsaved changes
    if (not is_reload and not file_save_ask_user()) return false;

    _ensure_curr_doc_in_recent_docs();
    const int64_t sameDocumentId = is_reload or filepath == _uCtStorage->get_file_path() ? _documentId : 0;
    CtProtectedAreas::NewAreas newAreas = is_reload ? _uCtProtectedAreas->take_new_areas() : CtProtectedAreas::NewAreas{};
    reset(); // before load_from, that fills the tree
    _hasOpenFailed = true; // until it is loaded

    CtString error_or_warning;
    std::unique_ptr<CtStorageControl> uNewStorage;
    const auto f_load = [&]() {
        auto on_scope_exit = scope_guard([this](void*) { user_active() = true; });
        user_active() = false;
        error_or_warning.clear();
        uNewStorage.reset(CtStorageControl::load_from(this, filepath, error_or_warning));
        if (not uNewStorage) _uCtTreestore->clear();
        return static_cast<bool>(uNewStorage);
    };
    fs::path filepath_parked;
    if (not f_load()) {
        if (error_or_warning.raw() == CtStorageSqlite::in_use_text(filepath)) {
            // it is not damaged
            CtDialogs::error_dialog(error_or_warning, *this);
            return false;
        }
        CtDialogs::error_dialog(str::format(_("Error Parsing the Document:\n\"%s\""), error_or_warning), *this);
        if (not CtDialogs::question_dialog(_("Do you want to Open the Last Backup?"), *this)) return false;
        filepath_parked = CtStorageControl::get_temporary_path(filepath);
        if (not CtStorageControl::move_document(filepath, filepath_parked)) {
            // the damaged file stays, without the copy that may have been made of it
            if (fs::is_regular_file(filepath)) fs::remove(filepath_parked);
            CtDialogs::error_dialog(str::format(_("You Have No Write Access to %s"), filepath.parent_path().string()), *this);
            return false;
        }
        ctlog::debug("parked {} -> {}", filepath.string(), filepath_parked.string());
        std::string first_backup_file;
        CtStorageControl::get_first_backup_file_or_dir(first_backup_file, filepath.string(), _pCtConfig);
        int missing_backup{0};
        for (int b = 0; b < 100 and missing_backup <= 3; ++b) {
            const fs::path curr_backup_file{first_backup_file + std::string(static_cast<size_t>(b), '~')};
            if (not fs::is_regular_file(curr_backup_file)) {
                ++missing_backup;
                continue;
            }
            missing_backup = 0;
            // the backup stays where it is
            if (not fs::copy_file(curr_backup_file, filepath)) continue;
            if (f_load()) {
                ctlog::debug("recovered from {}", curr_backup_file.string());
                break;
            }
            fs::remove(filepath);
        }
        if (not uNewStorage) {
            CtDialogs::error_dialog(_("Failed to Load from Backup Data"), *this);
            CtStorageControl::move_document(filepath_parked, filepath);
            return false;
        }
    }
    _uCtStorage = std::move(uNewStorage);
    _hasOpenFailed = false;
    if (sameDocumentId > 0) _documentId = sameDocumentId;
    _uCtProtectedAreas->put_new_areas(std::move(newAreas));

    // The nodes are known to the undo before one of them is shown
    _uCommandBridge->initializeFromExistingDocument();
    window_title_update(false/*saveNeeded*/);

    const auto iterDocsRestore = _pCtConfig->recentDocsRestore.find(filepath.string());
    const bool has_restore = iterDocsRestore != _pCtConfig->recentDocsRestore.end();
    if (has_restore) _uCtTreestore->treeview_set_tree_expanded_collapsed_string(iterDocsRestore->second.exp_coll_str, *_pTreeView);

    bool node_is_set{false};
    if (not node_to_focus.empty()) {
        if (const CtTreeIter treeIter = _uCtTreestore->get_node_from_node_name(node_to_focus)) {
            _pTreeView->set_cursor_safe(treeIter);
            _pTextView->setFocus();
            node_is_set = true;
            if (not anchor_to_focus.empty()) _uCtActions->current_node_scroll_to_anchor(anchor_to_focus);
        }
        else {
            CtDialogs::warning_dialog(str::format(_("No node named '%s' found."), node_to_focus), *this);
        }
    }
    if (not _no_gui and not node_is_set) {
        if (has_restore) {
            const CtRecentDocRestore restore = iterDocsRestore->second;
            _uCtTreestore->treeview_set_tree_path_n_text_cursor(_pTreeView, restore.node_path, restore.cursor_pos, restore.v_adj_val);
        }
        else {
            _uCtTreestore->treeview_set_tree_path_n_text_cursor(_pTreeView, "0", CtFileOffset{0}, 0);
        }
        _pTextView->setFocus();
    }

    _pCtConfig->recentDocsFilepaths.move_or_push_front(fs::canonical(filepath));

    drawings_changed();
    if (_uOcrScan) _uOcrScan->document_opened();
    if (not error_or_warning.empty()) CtDialogs::warning_dialog(error_or_warning, *this);
    if (not filepath_parked.empty()) {
        CtDialogs::info_dialog(str::format(_("The file as it was before is now in %s"), fs::to_show(filepath_parked)), *this);
    }
    if (not is_reload) _show_document_warnings(filepath);
    _show_timeline_message(_uCtStorage->take_timeline_message());
    return true;
}

void CtMainWin::_show_timeline_message(const CtString& message)
{
    if (not message.empty()) CtDialogs::warning_dialog(message, *this);
}

void CtMainWin::_show_document_warnings(const fs::path& filepath)
{
    if (const size_t numSeparated = _uCtStorage->get_num_separated_shared_nodes()) {
        CtDialogs::info_dialog(str::format(_("Nodes that showed the page of another node: %s. Morello has given each of them a copy of its own, and the file keeps them when it is saved."), numSeparated), *this);
    }
    if (const size_t numRecovered = _uCtStorage->get_num_recovered_nodes()) {
        CtDialogs::warning_dialog(str::format(_("The document was damaged. Nodes that had no place in the tree: %s. They are now in the node \"%s\" at its end, and stay there when you save."), numRecovered, _("Recovered Nodes")), *this);
    }
    const std::string file_ext = filepath.extension();
    if (file_ext == CtConst::CTDOC_SQLITE_NOENC_LEGACY) {
        CtDialogs::warning_dialog(
            str::format(_("You are loading a legacy document format (%s).\nUse \"Save As\" to save it as a %s file to correctly support all features of this version."),
                        file_ext, CtConst::CTDOC_SQLITE_NOENC), *this);
    }
}

bool CtMainWin::_ask_attached_files_closed()
{
    if (not _uCtActions->get_were_embfiles_opened()) return true;
    if (not CtDialogs::question_dialog(CtString{_("Temporary Files were Created and Opened with External Applications.")} + "\n\n" +
                                       _("Quit the External Applications Before Quit Morello.") + "\n\n" +
                                       _("Did you Quit the External Applications?"), *this)) return false;
    return _uCtActions->embfiles_take_changes_or_ask();
}

bool CtMainWin::file_save_ask_user()
{
    _pToolStrip->save_waiting_value();
    _pTimelinePanel->stop_replay();
    if (not _ask_attached_files_closed()) return false;
    if (not get_file_save_needed() or not _uCtStorage->has_real_changes()) {
        _save_background_changes();
        if (not _isSessionEnding) {
            _show_timeline_message(_uCtStorage->take_timeline_message());
            offer_to_delete_backups();
        }
        return true;
    }
    switch (CtDialogs::exit_save_dialog(*this)) {
        case CtYesNoCancel::Cancel: return false;
        case CtYesNoCancel::No: return true;
        case CtYesNoCancel::Yes: break;
    }
    _uCtActions->file_save();
    // still needed when something went wrong in the save
    return not get_file_save_needed();
}

// With no change of the user in the document
void CtMainWin::_save_background_changes()
{
    const fs::path filePath = _uCtStorage->get_file_path();
    if (filePath.empty() or not fs::exists(filePath) or _uCtStorage->is_changed_outside()) return;
    try {
        CtString error;
        if (_backgroundSaveNeeded and QFileInfo{QString::fromStdString(filePath.string())}.isWritable()) {
            _uCommandBridge->endTextEditSession();
            const bool ok = _uCtStorage->save(false/*need_vacuum*/, error);
            if (const CtTreeIter treeIter = curr_tree_iter()) _uCommandBridge->beginTextEditSession(treeIter.get_node_id());
            if (ok) update_window_save_not_needed();
            else ctlog::error("{}: {}", __FUNCTION__, CtMiscUtil::error_for_log(error));
        }
        else {
            _uCtStorage->write_timeline();
        }
    }
    catch (const std::exception& e) {
        ctlog::error("{}: {}", __FUNCTION__, e.what());
    }
}

bool CtMainWin::file_save(const bool need_vacuum)
{
    _pToolStrip->save_waiting_value();
    // it shows past content in the page, that must not go into the file
    _pTimelinePanel->stop_replay();
    _autoSaveCounter = 0;
    const fs::path filePath = _uCtStorage->get_file_path();
    if (filePath.empty()) return false;
    if (not get_file_save_needed() and not _backgroundSaveNeeded and not need_vacuum) return false;
    if (not has_document()) return false;
    if (fs::exists(filePath) and not QFileInfo{QString::fromStdString(filePath.string())}.isWritable()) {
        CtDialogs::error_dialog(str::format(_("Cannot Save: \"%s\" is Read-Only"), fs::to_show(filePath)), *this);
        return false;
    }
    if (_uCtStorage->is_changed_outside()) {
        // no other question for this change by itself
        _fileStateAsked = fs::file_state(filePath);
        switch (CtDialogs::changed_outside_dialog(*this)) {
            case CtYesNoCancel::Yes: return file_save_as(filePath);
            case CtYesNoCancel::No:
                if (_ask_attached_files_closed()) (void)_file_reload();
                return false;
            case CtYesNoCancel::Cancel: return false;
        }
    }
    _uCommandBridge->endTextEditSession();
    CtString error;
    const bool ok = _uCtStorage->save(need_vacuum, error);
    if (const CtTreeIter treeIter = curr_tree_iter()) _uCommandBridge->beginTextEditSession(treeIter.get_node_id());
    if (ok) {
        update_window_save_not_needed();
        if (not error.empty()) CtDialogs::warning_dialog(error, *this);
        _show_timeline_message(_uCtStorage->take_timeline_message());
        return true;
    }
    CtDialogs::error_dialog(error, *this);
    return false;
}

bool CtMainWin::file_save_as(const fs::path& new_filepath_given)
{
    const fs::path new_filepath = fs::canonical(new_filepath_given);
    // The whole document, in the place of what another program has written
    const bool is_over_itself = fs::is_same_file(new_filepath, _uCtStorage->get_file_path());
    _pTimelinePanel->stop_replay();
    _autoSaveCounter = 0;
    _uCommandBridge->endTextEditSession();
    CtString error;
    std::unique_ptr<CtStorageControl> uNewStorage{CtStorageControl::save_as(this, new_filepath, error, CtExporting::NONESAVEAS)};
    if (not uNewStorage) {
        CtDialogs::error_dialog(error, *this);
        if (const CtTreeIter treeIter = curr_tree_iter()) _uCommandBridge->beginTextEditSession(treeIter.get_node_id());
        return false;
    }
    // the same place in the new file
    _pCtConfig->recentDocsFilepaths.move_or_push_front(new_filepath);
    _pCtConfig->recentDocsRestore[new_filepath.string()] = _curr_doc_restore();

    // instead of setting all inner states, it's easier just to re-open file
    const fs::path old_filepath = _uCtStorage->get_file_path();
    const CtString timeline_message = uNewStorage->take_timeline_message();
    const int64_t documentId = _documentId;
    uNewStorage.reset();
    update_window_save_not_needed();   // no question about the old file
    const bool is_open = file_open(new_filepath, ""/*node*/, ""/*anchor*/, is_over_itself/*is_reload*/);
    if (is_open) {
        _documentId = documentId;
        _uCtActions->embfiles_saved_as(old_filepath, _uCtStorage->get_file_path());
    }
    _show_timeline_message(timeline_message);
    return is_open;
}

void CtMainWin::offer_to_delete_backups()
{
    const std::map<int64_t, int64_t> nodes = _uCtProtectedAreas->get_new_saved_areas().nodes;
    if (nodes.empty()) return;
    if (not _uCtStorage->are_new_areas_in_file()) return; // the backups can be the only files with the content
    // the ones to delete, and the ones that nobody can tell about
    const auto f_find = [&]() {
        std::pair<std::vector<fs::path>, std::vector<fs::path>> ret;
        for (const fs::path& filepath : _uCtStorage->get_backup_files()) {
            const std::optional<bool> hasPlain = CtStorageSqlite::has_plain_nodes(filepath, nodes);
            if (not hasPlain) ret.second.push_back(filepath);
            else if (*hasPlain) ret.first.push_back(filepath);
        }
        return ret;
    };
    auto [plain, unknown] = f_find();
    _uCtProtectedAreas->forget_new_saved_areas(); // asked once
    if (not plain.empty()) {
        CtString message = CtString{_("The document is saved, and its protected area was checked.")} + "\n\n" +
                           _("However, the backups of the document still have the content of the area without encryption. Anyone who can open the files can read the text that you have just protected, without the password.") + "\n\n" +
                           str::format(_("Number of Backup Files: %s"), plain.size()) + "\n";
        std::set<std::string> folders;
        for (const fs::path& filepath : plain) folders.insert(fs::to_show(filepath.parent_path()));
        for (const std::string& folder : folders) message += CtString{str::format(_("Folder: %s"), folder)} + "\n";
        message += CtString{"\n"} + _("The backups also have older versions of the other nodes.") + "\n\n\n" +
                   _("Delete the Backups without Encryption?") + "\n\n" +
                   _("Deleted files cannot be brought back.");
        if (not CtDialogs::question_dialog(message, *this, true/*isNoDefault*/)) return;
        // an autosave meanwhile has given the files other names
        std::tie(plain, unknown) = f_find();
        for (const fs::path& filepath : plain) {
            if (not fs::remove(filepath) or fs::exists(filepath)) unknown.push_back(filepath);
        }
    }
    if (unknown.empty()) return;
    CtString message = CtString{_("These backups could not be read or deleted. They can have the content of the protected area without encryption:")} + "\n\n";
    for (const fs::path& filepath : unknown) message += CtString{fs::to_show(filepath)} + "\n";
    CtDialogs::warning_dialog(message, *this);
}

/*static*/int64_t CtMainWin::_new_document_id()
{
    static int64_t s_last{0};
    return ++s_last;
}

void CtMainWin::reset()
{
    auto on_scope_exit = scope_guard([this](void*) { user_active() = true; });
    user_active() = false;

    _documentId = _new_document_id();
    if (_uOcrScan) _uOcrScan->document_closed();
    _uCtActions->find_forget();
    _fileStateAsked = {};
    CtTreeIter none;
    _uCtTreestore->text_view_apply_textbuffer(none, _pTextView);
    _uCtStorage.reset(CtStorageControl::create_dummy_storage(this));
    _uCtActions->embfiles_forget_protected();
    _uCtProtectedAreas->clear(); // a new document has no protected areas yet
    _uCommandBridge->resetForNewDocument();

    _prevTreeIter = CtTreeIter{};
    _nodesPlaces.clear();
    _nodesEditedSinceLastVisit.clear();
    _visitedNodes.clear();
    _visitedNodesIdx = 0;
    _uCtTreestore->clear();
    _pTimelinePanel->clear();

    update_window_save_not_needed();
    update_selected_node_statusbar_info();
}

void CtMainWin::file_autosave_restart()
{
    _autoSaveCounter = 0;
    _timerAutosave.stop();
    _timerAutosaveAfterReplay.stop();
    if (not _no_gui and _pCtConfig->autosaveOn and _pCtConfig->autosaveMinutes > 0) _timerAutosave.start();
}

void CtMainWin::file_autosave_due()
{
    if (_pTimelinePanel->isReplaying()) {
        // a timeline replay shows past content in the node; saving now would store it
        _timerAutosaveAfterReplay.start();
        return;
    }
    // A document without a file yet would ask for a name in the middle of the work
    if (not get_file_save_needed() or _uCtStorage->get_file_path().empty()) return;
    // the user decides when another program has changed the file
    if (not _uCtStorage->is_changed_outside()) (void)file_save(false/*need_vacuum*/);
}

void CtMainWin::mod_time_check()
{
    // What the user is in the middle of works with the pages that are there now: the next check is soon
    if (not user_active() or is_user_busy() or not _uCtStorage->is_changed_outside()) return;
    const fs::path file_path = _uCtStorage->get_file_path();
    // Another program has written the file. The question comes once for each time that it does, and with changes here the user decides
    const fs::FileState state = fs::file_state(file_path);
    if (state == _fileStateAsked) return;
    // It may be in the middle of its writing: the next check looks again
    const int64_t age = QDateTime::currentMSecsSinceEpoch() - state.mtimeMs;
    if ((age >= 0 and age < 1000) or CtStorageSqlite::is_in_use(file_path)) return;
    _fileStateAsked = state;
    _pToolStrip->save_waiting_value();
    _pTimelinePanel->stop_replay();
    const auto on_scope_exit = scope_guard([this](void*) { if (not _uCtStorage->is_changed_outside()) _fileStateAsked = {}; });
    if (get_file_save_needed() and _uCtStorage->has_real_changes()) {
        switch (CtDialogs::changed_outside_dialog(*this)) {
            case CtYesNoCancel::Yes: (void)file_save_as(file_path); return;
            case CtYesNoCancel::No: break;
            case CtYesNoCancel::Cancel: return;
        }
        if (not _ask_attached_files_closed()) return;
    }
    else if (not file_save_ask_user()) return;
    (void)_file_reload();
}

bool CtMainWin::_file_reload()
{
    const fs::path file_path = _uCtStorage->get_file_path();
    if (not file_open(file_path, ""/*node*/, ""/*anchor*/, true/*is_reload*/)) return false;
    _pStatusBar->update_status(_("The Document was Reloaded After External Update to CT* File."));
    return true;
}

// The program goes on with the document: the copy is not needed
void CtMainWin::_forget_rescued()
{
    if (_rescuedAs.empty()) return;
    _pCtConfig->rescuedUntold.erase(_rescuedAs.string());
    _rescuedAs.clear();
}

void CtMainWin::file_save_without_questions()
{
    _isSessionEnding = true;
    if (_no_gui or not _rescuedAs.empty()) return;
    _pToolStrip->save_waiting_value();
    _pTimelinePanel->stop_replay();
    _uCtActions->embfiles_take_changes_before_lock();
    if (not has_document()) return;
    if (not get_file_save_needed() or not _uCtStorage->has_real_changes()) {
        _save_background_changes();
        return;
    }
    const fs::path filePath = _uCtStorage->get_file_path();
    CtString error;
    _uCommandBridge->endTextEditSession();
    try {
        // as the autosave does
        const bool in_place = _pCtConfig->autosaveOn and fs::is_regular_file(filePath) and not _uCtStorage->is_changed_outside() and
                              QFileInfo{QString::fromStdString(filePath.string())}.isWritable();
        if (in_place and _uCtStorage->save(false/*need_vacuum*/, error)) update_window_save_not_needed();
        else {
            if (in_place) ctlog::error("{}: {}", __FUNCTION__, CtMiscUtil::error_for_log(error));
            const std::string name = (filePath.empty() ? "document" : filePath.stem()) + "_rescued_" +
                                     QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz").toStdString() + ".ctbx";
            const fs::path rescued = fs::get_cherrytree_configdir() / name;
            const std::unique_ptr<CtStorageControl> uStorage{CtStorageControl::save_as(this, rescued, error, CtExporting::NONESAVEAS)};
            if (uStorage) {
                // the document may be in a folder that only the user can open
                for (const fs::path& file : {rescued, CtTimelineStorage::get_timeline_file_path(rescued)}) {
                    if (fs::is_regular_file(file)) fs::make_private(file);
                }
                _rescuedAs = rescued;
                _pCtConfig->rescuedDocs[rescued.string()] = _pCtConfig->get_original_of_rescued(filePath).value_or(filePath.string());
                _pCtConfig->rescuedUntold.insert(rescued.string());
            }
            else ctlog::error("{}: {}", __FUNCTION__, CtMiscUtil::error_for_log(error));
        }
    }
    catch (const std::exception& e) {
        ctlog::error("{}: {}", __FUNCTION__, e.what());
    }
    if (const CtTreeIter treeIter = curr_tree_iter()) _uCommandBridge->beginTextEditSession(treeIter.get_node_id());
}

bool CtMainWin::file_insert_plain_text(const fs::path& filepath)
{
    CtString utf8_text;
    if (not CtStrUtil::file_any_encoding_to_utf8(filepath.string(), utf8_text)) return false;
    (void)_uCtActions->node_child_exist_or_create(CtTreeIter{}, filepath.filename().string());
    const CtTextBufferPtr pBuffer = curr_buffer();
    if (not pBuffer) return false;
    pBuffer->insert(pBuffer->end(), utf8_text);
    text_undo_point(*_pTextView);
    return true;
}

CtRecentDocRestore CtMainWin::_curr_doc_restore() const
{
    CtRecentDocRestore restore;
    restore.exp_coll_str = _uCtTreestore->treeview_get_tree_expanded_collapsed_string(*_pTreeView);
    if (const CtTreeIter treeIter = curr_tree_iter()) {
        restore.node_path = treeIter.get_path();
        if (const CtTextBufferPtr pTextBuffer = treeIter.get_node_text_buffer()) {
            restore.cursor_pos = pTextBuffer->to_file_offset(pTextBuffer->property_cursor_position());
        }
        restore.v_adj_val = static_cast<int>(std::round(text_scroll_pos()));
    }
    return restore;
}

void CtMainWin::_ensure_curr_doc_in_recent_docs()
{
    const fs::path currDocFilePath = _uCtStorage->get_file_path();
    if (currDocFilePath.empty()) return;
    _pCtConfig->recentDocsFilepaths.move_or_push_front(fs::canonical(currDocFilePath));
    _pCtConfig->recentDocsRestore[currDocFilePath.string()] = _curr_doc_restore();
}
