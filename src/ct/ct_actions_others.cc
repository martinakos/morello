/*
 * ct_actions_others.cc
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


#include "ct_actions.h"
#include "ct_buffer_converter.h"
#include "ct_clipboard.h"
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_filesystem.h"
#include "ct_image.h"
#include "ct_logging.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_ocr.h"
#include "ct_open.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_text_iter_util.h"
#include "ct_headings.h"
#include "ct_image_crop.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"
#include <QApplication>
#include <QDateTime>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <ctime>
#include <new>
#include <optional>

namespace {

bool is_anchor(const CtWidgetDesc& desc, const CtString& name)
{
    return CtAnchWidgType::ImageAnchor == desc.type and name == desc.getAnchorName();
}

} // namespace

// ---- What is common to all objects

void CtActions::object_clicked(CtAnchoredWidget* pWidget, const Qt::MouseButton button, const bool double_click, const QPoint& globalPos)
{
    const bool right = Qt::RightButton == button;
    if (auto pImage = dynamic_cast<CtImagePng*>(pWidget)) {
        curr_image_anchor = pImage;
        if (right) _pCtMainWin->get_ct_menu().show_popup_menu(CtMenu::POPUP_MENU_TYPE::Image, globalPos);
        else if (double_click) {
            _pCtMainWin->get_tool_strip().update_context();
            _pCtMainWin->get_tool_strip().set_current_tab("picture");
        }
        else if (not pImage->get_link().empty()) link_clicked(pImage->get_link(), Qt::MiddleButton == button);
    }
    else if (auto pAnchor = dynamic_cast<CtImageAnchor*>(pWidget)) {
        curr_anchor_anchor = pAnchor;
        if (right) _pCtMainWin->get_ct_menu().show_popup_menu(CtMenu::POPUP_MENU_TYPE::Anchor, globalPos);
        else if (double_click) anchor_edit();
    }
    else if (auto pLatex = dynamic_cast<CtImageLatex*>(pWidget)) {
        curr_latex_anchor = pLatex;
        if (right) _pCtMainWin->get_ct_menu().show_popup_menu(CtMenu::POPUP_MENU_TYPE::Latex, globalPos);
        else if (double_click) latex_edit();
    }
    else if (auto pFile = dynamic_cast<CtImageEmbFile*>(pWidget)) {
        curr_file_anchor = pFile;
        if (right) _pCtMainWin->get_ct_menu().show_popup_menu(CtMenu::POPUP_MENU_TYPE::EmbFile, globalPos);
        else if (double_click) embfile_open();
    }
    else if (auto pTable = dynamic_cast<CtTableRich*>(pWidget)) {
        curr_table_anchor = pTable;
        if (right) _pCtMainWin->get_ct_menu().show_popup_menu(CtMenu::POPUP_MENU_TYPE::TableCell, globalPos);
    }
}

void CtActions::_object_to_clipboard(CtAnchoredWidget* pWidget, const bool cut)
{
    if (not pWidget or not pWidget->get_parent_view()) return;
    if (cut and not _is_curr_node_not_read_only_or_error()) return;
    CtTextView& view = *pWidget->get_parent_view();
    pWidget->select_in_text();
    if (cut) {
        view.setFocus();
        CtClipboard{_pCtMainWin}.cut(view);
    }
    else CtClipboard{_pCtMainWin}.copy(view);
}

void CtActions::_object_delete(CtAnchoredWidget* pWidget, const std::string& description)
{
    if (not pWidget or not pWidget->get_parent_view() or not _is_curr_node_not_read_only_or_error()) return;
    CtTextView& view = *pWidget->get_parent_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    const int offset = pWidget->getOffset();
    curr_image_anchor.clear();
    curr_latex_anchor.clear();
    curr_file_anchor.clear();
    curr_anchor_anchor.clear();
    view.setFocus();
    // What was typed in a cell is a step of its own. In a window that is not active the focus does not end it
    CtCommandBridge* const pBridge = _pCtMainWin->get_command_bridge();
    if (not view.is_table_cell() and pBridge->isTrackingRichCell()) pBridge->endWidgetEdit();
    const auto f_erase = [&]() { (void)pBuffer->erase(pBuffer->get_iter_at_offset(offset), pBuffer->get_iter_at_offset(offset + 1)); };
    if (view.is_table_cell()) {
        _pCtMainWin->text_change(view, CtMainWin::TextChange::Other, description, f_erase);
    }
    else {
        _pCtMainWin->text_undo_point(view);
        f_erase();
        _pCtMainWin->text_undo_point(view);
    }
}

void CtActions::_picture_save(const CtImage* pImage)
{
    if (not pImage) return;
    const CtPixbufPtr picture = pImage->get_orig_pixbuf(); // the widget may go away while the window is open
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirImg;
    args.filter_name = _("PNG Image");
    args.filter_pattern = {"*.png"};
    args.extension = ".png";
    const std::string filepath = CtDialogs::file_save_as_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtConfig->pickDirImg = fs::path{filepath}.parent_path().string();
    if (not picture or not picture->save(filepath)) CtDialogs::error_dialog(str::format(_("Write to %s Failed"), filepath), *_pCtMainWin);
}

// ---- Links in the text

bool CtActions::_link_select()
{
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    if (not pBuffer) return false;
    if (view.get_hovering_link_offset() >= 0) pBuffer->place_cursor(pBuffer->get_iter_at_offset(view.get_hovering_link_offset()));
    return not CtTextIterUtil::link_check_around_cursor(pBuffer).empty();
}

void CtActions::link_copy()
{
    if (_link_select()) CtClipboard{_pCtMainWin}.copy(_active_view());
}

void CtActions::link_dismiss()
{
    if (_is_curr_node_not_read_only_or_error() and _link_select()) _remove_text_formatting(true/*dismiss_link*/);
}

void CtActions::link_clicked(const CtString& link, const bool from_wheel)
{
    const CtLinkEntry entry = CtMiscUtil::get_link_entry_from_property(link);
    const auto f_absolute = [this](const std::string& target) {
        const fs::path filepath = fs::path{target}.string_native();
        return filepath.is_relative() ? fs::canonical(filepath, _pCtMainWin->get_ct_storage()->get_file_path().parent_path()) : filepath;
    };
    const auto f_open = [](const fs::path& filepath) {
        (void)CtOpen::path(filepath);
    };
    const auto f_open_folder = [&](const fs::path& folderpath) {
        if (fs::is_directory(folderpath)) f_open(folderpath);
        else CtDialogs::error_dialog(str::format(_("The Folder Link '%s' is Not Valid."), folderpath.string()), *_pCtMainWin);
    };
    switch (entry.type) {
        case CtLinkType::Webs:
            (void)CtOpen::web(str::replace(entry.webs, "amp;", ""));
            break;
        case CtLinkType::File: {
            const fs::path filepath = f_absolute(entry.file);
            if (from_wheel) f_open_folder(filepath.parent_path());
            else if (fs::is_regular_file(filepath)) f_open(filepath);
            else CtDialogs::error_dialog(str::format(_("The File Link '%s' is Not Valid."), filepath.string()), *_pCtMainWin);
            break;
        }
        case CtLinkType::Fold: {
            const fs::path folderpath = f_absolute(entry.fold);
            f_open_folder(from_wheel ? folderpath.parent_path() : folderpath);
            break;
        }
        case CtLinkType::Node: {
            const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(entry.node_id);
            if (not treeIter) {
                CtDialogs::error_dialog(str::format(_("The Link Refers to a Node that Does Not Exist Anymore (Id = %s)"), std::to_string(entry.node_id)), *_pCtMainWin);
                return;
            }
            _pCtMainWin->get_tree_view().set_cursor_safe(treeIter);
            _pCtMainWin->get_text_view().setFocus();
            if (not entry.anch.empty()) current_node_scroll_to_anchor(entry.anch);
            break;
        }
        case CtLinkType::None:
            CtDialogs::error_dialog(str::format("Tag Name Not Recognized! (%s)", link), *_pCtMainWin);
            break;
    }
}

// ---- Anchors

void CtActions::anchor_cut()    { _object_to_clipboard(curr_anchor_anchor, true/*cut*/); }
void CtActions::anchor_copy()   { _object_to_clipboard(curr_anchor_anchor, false/*cut*/); }
void CtActions::anchor_delete() { _object_delete(curr_anchor_anchor, "Delete anchor"); }

void CtActions::anchor_edit()
{
    if (not curr_anchor_anchor or not _is_curr_node_not_read_only_or_error()) return;
    const CtString old = curr_anchor_anchor->get_anchor_name();
    const CtString name = CtDialogs::img_n_entry_dialog(*_pCtMainWin, _("Edit Anchor"), old, "ct_anchor", _pCtConfig->timestampFormat,
                                                        curr_anchor_anchor->getTsCreation(), curr_anchor_anchor->getTsLastSave());
    if (not curr_anchor_anchor or name.empty() or name == old) return;
    CtWidgetDesc desc = curr_anchor_anchor->to_widget_desc(0);
    desc.setProperty("anchor", name);
    object_change(curr_anchor_anchor, desc, "Edit anchor");
}

void CtActions::anchor_link_to_clipboard()
{
    if (curr_anchor_anchor) CtClipboard{_pCtMainWin}.anchor_link_to_clipboard(_pCtMainWin->curr_tree_iter(), curr_anchor_anchor->get_anchor_name());
}

void CtActions::current_node_scroll_to_anchor(const CtString& anchor_name)
{
    if (not _is_there_selected_node_or_error()) return;
    CtTextView& view = _pCtMainWin->get_text_view();
    for (const CtWidgetDesc& desc : get_objects(view.get_buffer(), 0, view.get_buffer()->end().get_offset())) {
        if (is_anchor(desc, anchor_name)) {
            view.set_selection_at_offset_n_delta(desc.getCharOffset(), 1);
            view.setFocus();
            return;
        }
        for (size_t row = 0; row < desc.richTableData.size(); ++row) {
            for (size_t col = 0; col < desc.richTableData[row].size(); ++col) {
                for (const CtWidgetDesc& embedded : desc.richTableData[row][col].embeddedWidgets) {
                    if (not is_anchor(embedded, anchor_name)) continue;
                    view.set_selection_at_offset_n_delta(desc.getCharOffset(), 1);
                    auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(view.get_buffer()->get_iter_at_offset(desc.getCharOffset())));
                    if (not pTable) return;
                    pTable->set_current_row_column(row, col);
                    CtTextView& cell = pTable->curr_cell_text_view();
                    cell.get_buffer()->place_cursor(cell.get_buffer()->get_iter_at_offset(embedded.getCharOffset()));
                    pTable->grab_focus();
                    return;
                }
            }
        }
    }
    if (const std::optional<CtHeading> heading = CtHeadings::find(view.get_buffer(), anchor_name)) {
        view.set_selection_at_offset_n_delta(heading->offset, 0);
        view.setFocus();
        return;
    }
    CtDialogs::warning_dialog(str::format(_("No anchor named '%s' found"), anchor_name), *_pCtMainWin);
}

// ---- Attached files

// Without the name of the file, that is protected too
static CtString changed_in_locked_area(CtMainWin* pCtMainWin, const int64_t areaId)
{
    return CtString{str::format(_("An attached file was changed in another program, but its password protected area '%s' is locked."),
                                pCtMainWin->get_tree_store().get_node_name_from_node_id(areaId))} + "\n\n";
}

void CtActions::embfile_cut()    { _object_to_clipboard(curr_file_anchor, true/*cut*/); }
void CtActions::embfile_copy()   { _object_to_clipboard(curr_file_anchor, false/*cut*/); }
void CtActions::embfile_delete() { _object_delete(curr_file_anchor, "Delete attached file"); }

void CtActions::embfile_save()
{
    if (not curr_file_anchor) return;
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirFile;
    args.curr_file_name = fs::allowed_filename(curr_file_anchor->get_file_name().string());
    const std::string blob = curr_file_anchor->get_raw_blob();
    const std::string filepath = CtDialogs::file_save_as_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtConfig->pickDirFile = fs::path{filepath}.parent_path().string();
    if (not fs::file_set_contents(filepath, blob)) CtDialogs::error_dialog(str::format(_("Write to %s Failed"), filepath), *_pCtMainWin);
}

void CtActions::embfile_open()
{
    if (not curr_file_anchor) return;
    if (0 == curr_file_anchor->getTsCreation()) curr_file_anchor->setTsCreation(std::time(nullptr));
    const CtWidgetDesc desc = curr_file_anchor->to_widget_desc(0);
    const int64_t node_id = _pCtMainWin->curr_tree_iter().get_node_id();
    const std::string blob = curr_file_anchor->get_raw_blob();
    const std::string file_name = curr_file_anchor->get_file_name().string();
    const std::string ts_creation = desc.getProperty("ts_creation");
    CtEmbFileOpened* pOpened{nullptr};
    for (CtEmbFileOpened& opened : _embfiles_open) {
        if (_embfile_is_here(opened) and node_id == opened.node_id and file_name == opened.file_name and ts_creation == opened.ts_creation and blob == opened.last_content) pOpened = &opened;
    }
    if (not pOpened) {
        // each opened file has a name of its own, also when two attached files have the same one
        const std::string tmp_name = std::to_string(node_id) + "-" + std::to_string(++_embfiles_opened) + "-" +
            std::to_string(QCoreApplication::applicationPid()) + "-" + fs::allowed_filename(file_name);
        _embfiles_open.push_back(CtEmbFileOpened{_pCtMainWin->get_ct_storage()->get_file_path(), _pCtMainWin->get_ct_tmp()->getHiddenFilePath(tmp_name), {}, node_id, file_name, ts_creation, blob, {std::hash<std::string>{}(blob)}});
        pOpened = &_embfiles_open.back();
    }
    // A change of another program that is not in the page yet stays
    if (not fs::is_regular_file(pOpened->tmp_filepath) or fs::file_state(pOpened->tmp_filepath) == pOpened->state) {
        if (not fs::file_set_contents(pOpened->tmp_filepath.string(), blob)) {
            CtDialogs::error_dialog(str::format(_("Write to %s Failed"), pOpened->tmp_filepath.string()), *_pCtMainWin);
            return;
        }
        pOpened->state = fs::file_state(pOpened->tmp_filepath);
    }
    if (not CtDialogs::get_no_gui()) (void)CtOpen::path(pOpened->tmp_filepath);
    if (not _uEmbfilesTimer) {
        _uEmbfilesTimer = std::make_unique<QTimer>();
        QObject::connect(_uEmbfilesTimer.get(), &QTimer::timeout, _uEmbfilesTimer.get(), [this]() {
            if (_pCtMainWin->is_user_busy()) return;
            (void)_embfiles_check(false/*isQuiet*/);
            _embfiles_delete_locked();
        });
        _uEmbfilesTimer->start(500);
    }
}

bool CtActions::_embfile_is_here(const CtEmbFileOpened& opened) const
{
    return opened.document == _pCtMainWin->get_ct_storage()->get_file_path();
}

void CtActions::embfiles_saved_as(const fs::path& from, const fs::path& to)
{
    for (CtEmbFileOpened& opened : _embfiles_open) {
        if (opened.document == from) opened.document = to;
    }
}

int CtActions::_embfile_rank(const CtEmbFileOpened& opened, const CtWidgetDesc& desc, const bool isInItsPage) const
{
    const bool isName = CtImageEmbFile::sanitize_filename(desc.getFileName()).string() == opened.file_name;
    const bool isTime = desc.getProperty("ts_creation") == opened.ts_creation;
    if (not isTime and not (isName and isInItsPage)) return 0; // in another page it can be another file with the same content
    const std::string content = CtBase64::decode(desc.getContent());
    const bool isContent = content == opened.last_content;
    // or another one with the same name. Undo can bring back an older content
    if (not isInItsPage and not isContent and 0u == opened.past_contents.count(std::hash<std::string>{}(content))) return 0;
    if (isName and isContent) return isTime ? 4 : 3;
    if (isName) return isTime ? 2 : 0;
    return isContent ? 1 : 0; // the undo of a rename
}

int CtActions::_embfile_best_rank(const CtEmbFileOpened& opened, const CtTextBufferPtr& pBuffer, const bool isInItsPage) const
{
    int best{0};
    if (not pBuffer) return best;
    const auto f_look = [&](const CtWidgetDesc& desc) {
        if (CtAnchWidgType::ImageEmbFile == desc.type) best = std::max(best, _embfile_rank(opened, desc, isInItsPage));
    };
    for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
        // the data of large pictures is not needed
        const CtEmbeddedObject* const pObject = pAnchor->pObject.get();
        if (pObject ? not dynamic_cast<const CtImageEmbFile*>(pObject) and not dynamic_cast<const CtTableRich*>(pObject)
                    : CtAnchWidgType::ImageEmbFile != pAnchor->desc.type and CtAnchWidgType::TableRich != pAnchor->desc.type) continue;
        const CtWidgetDesc desc = pAnchor->widget_desc(0);
        f_look(desc);
        for (const auto& row : desc.richTableData) {
            for (const CtCellContent& cell : row) {
                for (const CtWidgetDesc& embedded : cell.embeddedWidgets) f_look(embedded);
            }
        }
    }
    return best;
}

bool CtActions::_embfile_follow(CtEmbFileOpened& opened)
{
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    if (const CtTreeIter treeIter = treeStore.get_node_from_node_id(opened.node_id)) {
        if (_embfile_best_rank(opened, treeIter.get_node_text_buffer(), true/*isInItsPage*/) > 0) return true;
    }
    // A page where it was pasted is in memory
    int best{0};
    treeStore.foreach([&](CtTreeIter& treeIter) {
        const int rank = treeIter.get_node_buffer_already_loaded() ? _embfile_best_rank(opened, treeIter.get_node_text_buffer(), false/*isInItsPage*/) : 0;
        if (rank > best) {
            best = rank;
            opened.node_id = treeIter.get_node_id();
        }
        return false; /* continue */
    });
    return best > 0;
}

/*static*/CtString CtActions::_embfile_without_place(const CtEmbFileOpened& opened)
{
    return CtString{str::format(_("The attached file '%s' was changed in another program, but it is not in the document any more."), opened.file_name)} + "\n\n" +
           str::format(_("The changed file is %s. Copy it to another folder if you need it: Morello deletes it when it closes."), fs::to_show(opened.tmp_filepath));
}

void CtActions::embfiles_take_changes_before_lock()
{
    // the page where it is now may be the one that is locked
    for (CtEmbFileOpened& opened : _embfiles_open) {
        if (_embfile_is_here(opened) and 0 == _pCtMainWin->get_protected_areas().locked_area_of(opened.node_id)) (void)_embfile_follow(opened);
    }
    _embfiles_wait();
    while (_embfiles_check(true/*isQuiet*/, true/*isLast*/)) {}
}

bool CtActions::embfiles_take_changes_or_ask()
{
    int64_t areaId{0};
    for (CtEmbFileOpened& opened : _embfiles_open) {
        if (not _embfile_is_here(opened) or not fs::is_regular_file(opened.tmp_filepath) or fs::file_state(opened.tmp_filepath) == opened.state) continue;
        if (const int64_t lockedId = _pCtMainWin->get_protected_areas().locked_area_of(opened.node_id)) {
            areaId = lockedId;
            opened.is_user_told = true;
        }
        else if (not _embfile_follow(opened)) {
            opened.is_user_told = true;
            if (not CtDialogs::question_dialog(_embfile_without_place(opened) + "\n\n" + _("Continue anyway?"), *_pCtMainWin)) return false;
        }
    }
    if (0 != areaId and not CtDialogs::question_dialog(changed_in_locked_area(_pCtMainWin, areaId) + _("The change will be lost.") + " " + _("Continue anyway?"), *_pCtMainWin)) {
        return false;
    }
    _embfiles_wait();
    while (_embfiles_check(false/*isQuiet*/, true/*isLast*/)) {}
    return true;
}

void CtActions::embfiles_forget_protected()
{
    const CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    if (not areas.has_any()) return;
    _embfiles_open.erase(std::remove_if(_embfiles_open.begin(), _embfiles_open.end(), [&](const CtEmbFileOpened& opened) {
        if (0 == areas.locked_area_of(opened.node_id) and 0 == areas.enclosing_area_id(_pCtMainWin->get_tree_store().get_node_from_node_id(opened.node_id))) return false;
        if (fs::is_regular_file(opened.tmp_filepath)) (void)fs::remove(opened.tmp_filepath);
        return true;
    }), _embfiles_open.end());
}

// The copies are not encrypted. One with a change that is not in the page stays, and so does one that is open:
// programs like LibreOffice have a file of their own beside it then, and cannot save when it was deleted
void CtActions::_embfiles_delete_locked()
{
    for (const CtEmbFileOpened& opened : _embfiles_open) {
        if (not fs::is_regular_file(opened.tmp_filepath) or 0 == _pCtMainWin->get_protected_areas().locked_area_of(opened.node_id)) continue;
        try {
            if (fs::get_dir_entries(opened.tmp_filepath.parent_path()).size() > 1u) continue;
            if (fs::file_get_contents(opened.tmp_filepath.string()) == opened.last_content) (void)fs::remove(opened.tmp_filepath);
        }
        catch (const std::exception&) {} // another program has it: the next round tries it again
    }
}

void CtActions::area_was_locked()
{
    _embfiles_delete_locked();
    find_forget_locked();
}

// The other program may write the file in several parts: it is complete when nothing was written for a moment
static bool is_being_written(const fs::FileState& state)
{
    const int64_t age = QDateTime::currentMSecsSinceEpoch() - state.mtimeMs;
    return age >= 0 and age < 500;
}

// Waits shortly for the files that are being written: afterwards they are not looked at any more
void CtActions::_embfiles_wait()
{
    for (int i = 0; i < 40; ++i) {
        if (std::none_of(_embfiles_open.begin(), _embfiles_open.end(), [](const CtEmbFileOpened& opened) {
            const fs::FileState state = fs::file_state(opened.tmp_filepath);
            return state != opened.state and is_being_written(state);
        })) return;
        QThread::msleep(50);
    }
}

// The attached files that were changed by another program go back to the page
bool CtActions::_embfiles_check(const bool isQuiet, const bool isLast)
{
    for (size_t i = 0; i < _embfiles_open.size(); ++i) {
        CtEmbFileOpened& opened = _embfiles_open[i];
        if (not _embfile_is_here(opened)) continue;
        if (not fs::is_regular_file(opened.tmp_filepath)) continue; // some programs delete it and write it again
        const fs::FileState state = fs::file_state(opened.tmp_filepath);
        if (state == opened.state or (not isLast and is_being_written(state))) continue;
        // The change waits for the password
        if (const int64_t areaId = _pCtMainWin->get_protected_areas().locked_area_of(opened.node_id)) {
            if (isQuiet or std::exchange(opened.is_user_told, true)) continue;
            CtDialogs::warning_dialog(changed_in_locked_area(_pCtMainWin, areaId) + _("Unlock the area, and the change goes into its page."), *_pCtMainWin);
            return false;
        }
        if (opened.is_user_told and not _embfile_follow(opened)) continue; // undo can bring it back
        std::string content;
        try { content = fs::file_get_contents(opened.tmp_filepath.string()); }
        catch (const std::exception&) { continue; } // the other program is still writing it
        if (not isLast and fs::file_state(opened.tmp_filepath) != state) continue;
        if (content == opened.last_content) {
            opened.state = state;
            continue;
        }
        // it shows past content in the page
        _pCtMainWin->get_timeline_panel()->stop_replay();
        if (not _embfile_follow(opened)) {
            if (isQuiet) continue;
            opened.is_user_told = true;
            CtDialogs::warning_dialog(_embfile_without_place(opened), *_pCtMainWin);
            return false;
        }
        const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(opened.node_id);
        if (isQuiet and treeIter.get_node_read_only()) continue;
        opened.state = state;
        opened.is_user_told = false;

        if (treeIter.get_node_read_only()) {
            CtDialogs::warning_dialog(_("Cannot Edit Attached File in Read Only Node."), *_pCtMainWin);
            return false;
        }
        _pCtMainWin->get_tree_view().set_cursor_safe(treeIter);
        if (_pCtMainWin->curr_tree_iter().get_node_id() != opened.node_id) continue;

        CtImageEmbFile* pFound{nullptr};
        int best{0};
        const auto f_look = [&](const CtTextBufferPtr& pBuffer) {
            for (CtAnchoredWidget* pWidget : get_anchored_widgets(pBuffer)) {
                auto pFile = dynamic_cast<CtImageEmbFile*>(pWidget);
                const int rank = pFile ? _embfile_rank(opened, pFile->to_widget_desc(0), true/*isInItsPage*/) : 0;
                if (rank <= best) continue;
                best = rank;
                pFound = pFile;
            }
        };
        const CtTextBufferPtr pPage = _pCtMainWin->get_text_view().get_buffer();
        f_look(pPage);
        for (CtAnchoredWidget* pWidget : get_anchored_widgets(pPage)) {
            auto pTable = dynamic_cast<CtTableRich*>(pWidget);
            if (not pTable) continue;
            for (size_t row = 0; row < pTable->get_num_rows(); ++row) {
                for (size_t col = 0; col < pTable->get_num_columns(); ++col) {
                    if (const CtTextBufferPtr pCell = pTable->get_cell_buffer(row, col)) f_look(pCell);
                }
            }
        }
        if (not pFound) continue;
        opened.last_content = content;
        opened.past_contents.insert(std::hash<std::string>{}(content));
        opened.file_name = pFound->get_file_name().string(); // the undo of a rename
        const CtWidgetDesc fresh = CtImageEmbFile::make_desc(opened.file_name, content, std::time(nullptr));
        CtWidgetDesc desc = pFound->to_widget_desc(0);
        desc.contentData = fresh.contentData;
        desc.setProperty("time", fresh.getProperty("time"));
        object_change(pFound, desc, "Update attached file");
        _pCtMainWin->get_status_bar().update_status(_("Attached File Automatically Updated:") + CtConst::CHAR_SPACE + opened.file_name);
        return true; // the next one, in the next round
    }
    return false;
}

void CtActions::embfile_rename()
{
    if (not curr_file_anchor or not _is_curr_node_not_read_only_or_error()) return;
    const std::string old = curr_file_anchor->get_file_name().string();
    const CtString name = CtDialogs::img_n_entry_dialog(*_pCtMainWin, _("Rename"), old, "", _pCtConfig->timestampFormat,
                                                        curr_file_anchor->getTsCreation(), curr_file_anchor->getTsLastSave());
    if (not curr_file_anchor or name.empty()) return;
    const std::string new_name = CtImageEmbFile::sanitize_filename(std::string{name}).string();
    if (new_name == old) return;
    CtWidgetDesc desc = curr_file_anchor->to_widget_desc(0);
    for (CtEmbFileOpened& opened : _embfiles_open) {
        if (opened.file_name == old and opened.ts_creation == desc.getProperty("ts_creation")) opened.file_name = new_name;
    }
    desc.setProperty("filename", new_name);
    object_change(curr_file_anchor, desc, "Rename attached file");
}

// ---- LaTeX

void CtActions::latex_cut()    { _object_to_clipboard(curr_latex_anchor, true/*cut*/); }
void CtActions::latex_copy()   { _object_to_clipboard(curr_latex_anchor, false/*cut*/); }
void CtActions::latex_delete() { _object_delete(curr_latex_anchor, "Delete LaTeX"); }

void CtActions::latex_edit()
{
    if (not curr_latex_anchor or not _is_curr_node_not_read_only_or_error()) return;
    CtImageLatex::ensureRenderingBinariesTested();
    const CtString old = curr_latex_anchor->get_latex_text();
    const CtString latex_text = CtDialogs::latex_handle_dialog(*_pCtMainWin, old, curr_latex_anchor->getTsCreation(), curr_latex_anchor->getTsLastSave());
    if (not curr_latex_anchor or latex_text.empty() or latex_text == old) return;
    CtWidgetDesc desc = curr_latex_anchor->to_widget_desc(0);
    desc.contentData = CtImageLatex::make_desc(latex_text).contentData;
    object_change(curr_latex_anchor, desc, "Edit LaTeX");
}

// ---- Images

void CtActions::image_cut()    { _object_to_clipboard(curr_image_anchor, true/*cut*/); }
void CtActions::image_copy()   { _object_to_clipboard(curr_image_anchor, false/*cut*/); }
void CtActions::image_delete() { _object_delete(curr_image_anchor, "Delete image"); }
void CtActions::image_save()   { _picture_save(curr_image_anchor); }

void CtActions::_image_change(CtWidgetDesc desc, const QSize& origSize, const QSize& size, const std::string& description)
{
    if (size == origSize) {
        desc.properties.erase("display_width");
        desc.properties.erase("display_height");
    }
    else {
        desc.setProperty("display_width", std::to_string(size.width()));
        desc.setProperty("display_height", std::to_string(size.height()));
    }
    const CtChildAnchorPtr pAnchor = curr_image_anchor->getTextChildAnchor();
    object_change(curr_image_anchor, desc, description);
    // the page has a new object for the changed picture
    if (pAnchor) curr_image_anchor = dynamic_cast<CtImagePng*>(pAnchor->pObject.get());
}

void CtActions::_image_pixels_change(const std::function<CtPixbufPtr(const CtPixbuf&)>& f_change, const QSize& size, const std::string& description)
{
    if (not curr_image_anchor or not _is_curr_node_not_read_only_or_error()) return;
    CtString error = _("Image Format Not Recognized");
    {
        QApplication::setOverrideCursor(Qt::WaitCursor); // a second for a picture of 12 megapixels
        const auto on_scope_exit = scope_guard([](void*) { QApplication::restoreOverrideCursor(); });
        std::optional<CtWidgetDesc> desc;
        QSize origSize;
        try {
            if (const CtPixbufPtr original = curr_image_anchor->get_orig_pixbuf()) {
                error = _("There is not enough memory for this image");
                if (const CtPixbufPtr picture = f_change(*original)) {
                    const std::string data = CtImagePng::make_desc(picture).contentData;
                    desc = curr_image_anchor->to_widget_desc(0);
                    CtImagePng::check_memory_for(desc->contentData.size() + data.size());
                    desc->contentData = data;
                    origSize = QSize{picture->get_width(), picture->get_height()};
                }
            }
        }
        catch (const std::bad_alloc&) { desc.reset(); }
        if (desc) {
            desc->properties.erase("ocr_text");
            desc->properties.erase("ocr_boxes");
            _image_change(*desc, origSize, size, description);
            return;
        }
    }
    // Its data stays as it is
    CtDialogs::error_dialog(error, *_pCtMainWin);
}

void CtActions::image_set_size(const QSize& size)
{
    if (not curr_image_anchor or not _is_curr_node_not_read_only_or_error()) return;
    const QSize newSize = size.expandedTo(QSize{1, 1});
    if (newSize == curr_image_anchor->get_display_size()) return;
    _image_change(curr_image_anchor->to_widget_desc(0), curr_image_anchor->get_orig_size(), newSize, "Image size");
}

void CtActions::image_turn(const bool clockwise)
{
    if (not curr_image_anchor) return;
    _image_pixels_change([clockwise](const CtPixbuf& picture) { return picture.rotate_simple(clockwise); }, curr_image_anchor->get_display_size().transposed(),
                         clockwise ? "Rotate image right" : "Rotate image left");
}

void CtActions::image_flip(const bool horizontal)
{
    if (not curr_image_anchor) return;
    _image_pixels_change([horizontal](const CtPixbuf& picture) { return picture.flip(horizontal); }, curr_image_anchor->get_display_size(),
                         horizontal ? "Flip image horizontally" : "Flip image vertically");
}

// The first time a frame on the page, and the second time the picture is cut to it
void CtActions::image_crop()
{
    if (not curr_image_anchor or not _is_curr_node_not_read_only_or_error()) return;
    const QPointer<CtImagePng> pImage = curr_image_anchor;
    if (CtImageCrop* const pCrop = CtImageCrop::of(pImage)) {
        pCrop->apply();
        return;
    }
    if (not pImage->get_parent_view()) return;
    if (not pImage->get_orig_pixbuf()) {
        CtDialogs::error_dialog(_("Image Format Not Recognized"), *_pCtMainWin);
        return;
    }
    pImage->get_parent_view()->setFocus();
    pImage->select_in_text();
    if (not pImage) return;
    pImage->clear_ocr_highlight();
    auto pCrop = new CtImageCrop{pImage, &_pCtMainWin->get_text_view()};
    pCrop->signal_end().connect([this]() { _pCtMainWin->get_tool_strip().update_states_later(); });
    pCrop->signal_apply().connect([this, pImage](const QRect crop) {
        // The key that has arrived is of the picture that goes away
        QMetaObject::invokeMethod(_pCtMainWin, [this, pImage, crop]() {
            CtPixbufPtr pixbuf = pImage ? pImage->get_orig_pixbuf() : CtPixbufPtr{};
            if (not pixbuf) return;
            const QSize shown = pImage->get_display_size();
            const QSize size{std::max(1, qRound(1. * shown.width() * crop.width() / pixbuf->get_width())),
                             std::max(1, qRound(1. * shown.height() * crop.height() / pixbuf->get_height()))};
            pixbuf.reset(); // the change needs its memory
            curr_image_anchor = pImage;
            _image_pixels_change([crop](const CtPixbuf& picture) { return CtPixbuf::create(picture.image().copy(crop)); }, size, "Crop image");
            _pCtMainWin->get_tool_strip().update_states();
        }, Qt::QueuedConnection);
    });
    _pCtMainWin->get_tool_strip().update_states_later();
}

static CtOcrScan* ocr_scan_or_tell(CtMainWin* pCtMainWin)
{
    CtOcrScan* const pOcrScan = pCtMainWin->get_ocr_scan();
    if (not pOcrScan) CtDialogs::error_dialog(str::format(_("The files to read the text of images are not in %s"), CtOcrReader::model_dir()), *pCtMainWin);
    return pOcrScan;
}

void CtActions::image_ocr()
{
    if (not curr_image_anchor or not _is_there_selected_node_or_error()) return;
    if (CtOcrScan* const pOcrScan = ocr_scan_or_tell(_pCtMainWin)) {
        pOcrScan->read_picture(_pCtMainWin->curr_tree_iter().get_node_id(), curr_image_anchor->to_widget_desc(0).getContent());
    }
}

void CtActions::reocr_all_images()
{
    if (CtOcrScan* const pOcrScan = ocr_scan_or_tell(_pCtMainWin)) pOcrScan->read_all(true/*again*/);
}

void CtActions::image_link_edit()
{
    if (not curr_image_anchor or not _is_curr_node_not_read_only_or_error()) return;
    const CtString old = curr_image_anchor->get_link();
    _link_entry = CtLinkEntry{};
    if (old.empty()) {
        _link_entry.type = CtLinkType::Webs;
    }
    else {
        _link_entry = CtMiscUtil::get_link_entry_from_property(old);
        if (CtLinkType::None == _link_entry.type) {
            CtDialogs::error_dialog(str::format("Tag Name Not Recognized! (%s)", old), *_pCtMainWin);
            return;
        }
    }
    if (not CtDialogs::link_handle_dialog(*_pCtMainWin, old.empty()/*isNew*/, _link_entry)) return;
    const CtString link = CtMiscUtil::get_link_property_from_entry(_link_entry);
    if (not curr_image_anchor or link.empty() or link == old) return;
    CtWidgetDesc desc = curr_image_anchor->to_widget_desc(0);
    desc.setProperty("link", link);
    object_change(curr_image_anchor, desc, "Edit image link");
}

void CtActions::image_link_dismiss()
{
    if (not curr_image_anchor or curr_image_anchor->get_link().empty() or not _is_curr_node_not_read_only_or_error()) return;
    CtWidgetDesc desc = curr_image_anchor->to_widget_desc(0);
    desc.properties.erase("link");
    object_change(curr_image_anchor, desc, "Dismiss image link");
}
