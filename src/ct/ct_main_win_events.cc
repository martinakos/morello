/*
 * ct_main_win_events.cc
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
#include "ct_clipboard.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_drawing.h"
#include "ct_logging.h"
#include "ct_icons.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_ocr.h"
#include "ct_spell.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_table.h"
#include "ct_text_iter_util.h"
#include "ct_text_view.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QMimeData>
#include <QPointer>
#include <QScrollBar>
#include <QThread>
#include <cmath>
#include <ctime>

// Shared by the selection in the tree and by the opening of a document, so both behave the same
bool CtMainWin::prompt_unlock_if_locked(const CtTreeIter& treeIter)
{
    if (_no_gui or not treeIter) return true;
    if (not _uCtProtectedAreas->is_locked(treeIter.get_node_id())) return true;

    const CtString password = CtDialogs::ask_area_password_dialog(treeIter.get_node_name(), *this);
    if (password.empty()) return false; // cancelled
    CtString error;
    if (not _uCtProtectedAreas->unlock(treeIter.get_node_id(), password, error)) {
        CtDialogs::error_dialog(error, *this);
        return false;
    }
    _uCtTreestore->update_node_aux_icon(treeIter);
    return true;
}

bool CtMainWin::unlock_for_action(const CtTreeIter& treeIter)
{
    if (not treeIter or not _uCtProtectedAreas->is_locked(treeIter.get_node_id())) return true;
    (void)prompt_unlock_if_locked(treeIter);
    return not _uCtProtectedAreas->is_locked(treeIter.get_node_id());
}

bool CtMainWin::confirm_move_out_of_area()
{
    return CtDialogs::question_dialog(CtString{_("Move out of the Password Protected Area?")} + "\n\n" +
                                      _("This node and its subnodes will no longer be encrypted."), *this);
}

bool CtMainWin::confirm_copy_out_of_area()
{
    return CtDialogs::question_dialog(CtString{_("Copy out of the Password Protected Area?")} + "\n\n" + _("The copy will not be encrypted."), *this);
}

void CtMainWin::_on_tree_cursor_changed()
{
    if (_forceExit) return;
    _uCtProtectedAreas->note_activity();
    CtTreeIter treeIter = curr_tree_iter();
    if (not treeIter) {
        // just removed the last node on the tree?
        _prevTreeIter = treeIter;
        return;
    }
    const int64_t nodeId = treeIter.get_node_id();
    if (_prevTreeIter) {
        const int64_t prevNodeId = _prevTreeIter.get_node_id();
        if (prevNodeId == nodeId) return;
        _pTimelinePanel->on_node_leaving();
        const CtTextBufferPtr pTextBuffer = _prevTreeIter.get_node_text_buffer();
        if (pTextBuffer) {
            if (pTextBuffer->get_modified()) {
                _fileSaveNeeded = true;
                pTextBuffer->set_modified(false);
            }
            // The table of the cell is still there
            if (_uCommandBridge->isTrackingRichCell()) _uCommandBridge->endWidgetEdit();
            _uCommandBridge->endTextEditSession();
            // While going back over what was deselected, the view already shows another page
            if (_pTextView->get_buffer() == pTextBuffer) {
                const PagePlace place{pTextBuffer->property_cursor_position(), static_cast<int>(std::round(text_scroll_pos()))};
                _nodesPlaces[prevNodeId] = place;
                if (_nodesEditedSinceLastVisit.erase(prevNodeId) > 0) {
                    _pTimelinePanel->updateCursorScroll(prevNodeId, pTextBuffer->to_file_offset(place.cursor), place.scroll);
                }
            }
        }
    }

    // Landing on a locked protected area asks for its password. On cancel or on a
    // wrong password the selection bounces back, the same way a node whose
    // content cannot be loaded does just below.
    // Not in the middle of an undo or redo.
    if (user_active() and not _uCommandBridge->isUndoingOrRedoing() and not prompt_unlock_if_locked(treeIter)) {
        if (_prevTreeIter and _prevTreeIter.get_node_id() != nodeId) {
            const CtTreeIter prevTreeIter = _prevTreeIter;
            _prevTreeIter = CtTreeIter{};
            _pTreeView->set_cursor_safe(prevTreeIter);
            return;
        }
    }

    const CtTextBufferPtr pTextBuffer = treeIter.get_node_text_buffer();
    if (not pTextBuffer) {
        CtDialogs::error_dialog(str::format(_("Failed to retrieve the content of the node '%s'"), treeIter.get_node_name()), *this);
        if (_prevTreeIter and _prevTreeIter.get_node_id() != nodeId and _prevTreeIter.get_node_buffer_already_loaded()) {
            _pTreeView->set_cursor_safe(_prevTreeIter);
        }
        return;
    }
    _uCtTreestore->text_view_apply_textbuffer(treeIter, _pTextView);
    _pTimelinePanel->on_node_switched();

    if (user_active() and not _uCommandBridge->isInUndoRedo()) {
        const auto itPlace = _nodesPlaces.find(nodeId);
        if (itPlace != _nodesPlaces.end() and itPlace->second.cursor > 0) {
            text_view_apply_cursor_position(treeIter, itPlace->second.cursor, itPlace->second.scroll);
        }
        else {
            text_view_apply_cursor_position(treeIter, 0, 0);
        }
        _pTimelinePanel->add_visit(treeIter);
        update_selected_node_statusbar_info();
        update_node_zoom_label();
        // Go Back and Go Forward keep the list as it is
        if (not _navigatingHistory) _add_to_visited(nodeId);
    }

    // The canvases of this page, and none is being edited
    if (_pDrawingOverlay->isDrawingMode()) _pDrawingOverlay->setDrawingMode(false);
    _pDrawingOverlay->resetSelection();
    _pDrawingOverlay->refresh();

    // Begin new edit session for command bridge AFTER cursor restoration,
    // so the session captures the correct initial cursor position.
    // Skip during undo/redo — those operations restart the session themselves.
    if (not _uCommandBridge->isInUndoRedo()) {
        _uCommandBridge->beginTextEditSession(nodeId);
    }

    _prevTreeIter = treeIter;
}

void CtMainWin::_add_to_visited(const int64_t nodeId)
{
    // After going back, a new node takes the place of the ones that were ahead
    if (not _visitedNodes.empty() and _visitedNodesIdx + 1 < _visitedNodes.size()) {
        _visitedNodes.erase(_visitedNodes.begin() + static_cast<std::ptrdiff_t>(_visitedNodesIdx) + 1, _visitedNodes.end());
    }
    _visitedNodes.erase(std::remove(_visitedNodes.begin(), _visitedNodes.end(), nodeId), _visitedNodes.end());
    _visitedNodes.push_back(nodeId);
    while (_visitedNodes.size() > 50u) _visitedNodes.pop_front();
    _visitedNodesIdx = _visitedNodes.size() - 1u;
}

bool CtMainWin::_on_tree_key_press(QKeyEvent* pEvent)
{
    const CtTreeIter treeIter = curr_tree_iter();
    if (not treeIter) return false;
    const auto modifiers = pEvent->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
    const auto f_last = [](CtTreeIter iter, const std::function<CtTreeIter(CtTreeIter)>& f_next) {
        CtTreeIter result;
        for (iter = f_next(iter); iter; iter = f_next(iter)) result = iter;
        return result;
    };
    if (modifiers & Qt::ControlModifier) {
        CtTreeIter target;
        switch (pEvent->key()) {
            case Qt::Key_Up:    target = f_last(treeIter, [](CtTreeIter iter) { return --iter; }); break;
            case Qt::Key_Down:  target = f_last(treeIter, [](CtTreeIter iter) { return ++iter; }); break;
            case Qt::Key_Left:  target = f_last(treeIter, [](const CtTreeIter& iter) { return iter.parent(); }); break;
            case Qt::Key_Right: target = f_last(treeIter, [](const CtTreeIter& iter) { return iter.first_child(); }); break;
            case Qt::Key_Plus: case Qt::Key_Equal: zoom_tree(true); return true;
            case Qt::Key_Minus: zoom_tree(false); return true;
            case Qt::Key_0: zoom_tree(std::nullopt); return true;
            default: return false;
        }
        if (target) _pTreeView->set_cursor_safe(target);
        return true;
    }
    if (modifiers & (Qt::AltModifier | Qt::MetaModifier)) return false;
    switch (pEvent->key()) {
        case Qt::Key_Left:
            if (_pTreeView->row_expanded(treeIter) and treeIter.first_child()) _pTreeView->set_row_expanded(treeIter, false);
            else if (treeIter.parent()) _pTreeView->set_cursor_safe(treeIter.parent());
            return true;
        case Qt::Key_Right:
            _pTreeView->set_row_expanded(treeIter, true);
            return true;
        case Qt::Key_Return: case Qt::Key_Enter:
            if (_uCtProtectedAreas->is_locked(treeIter.get_node_id())) {
                if (unlock_for_action(treeIter)) _pTreeView->set_row_expanded(treeIter, true);
                return true;
            }
            _pTreeView->set_row_expanded(treeIter, not _pTreeView->row_expanded(treeIter));
            return true;
        case Qt::Key_Tab: case Qt::Key_Backtab:
            _uCtActions->toggle_focus_tree_text();
            return true;
        case Qt::Key_Delete:
            _uCtActions->node_delete();
            return true;
        case Qt::Key_Escape:
            if (not _pTreeView->is_filtered()) return false;
            _pTreePanel->end_find();
            return true;
        default: break;
    }
    const QString text = pEvent->text();
    if (not text.isEmpty() and text.at(0).isLetterOrNumber()) {
        _uCtActions->find_node_in_tree(text);
        return true;
    }
    return false;
}

void CtMainWin::_on_node_dropped(const CtTreeIter& movedIter, const CtTreeIter& targetIter, const int place, const bool shift)
{
    for (CtTreeIter iter = targetIter; iter; iter = iter.parent()) {
        if (iter == movedIter) {
            CtDialogs::error_dialog(_("The new parent can't be one of his children!"), *this);
            return;
        }
    }
    switch (static_cast<CtTreeView::DropPlace>(place)) {
        case CtTreeView::DropPlace::Before: {
            CtTreeIter prevIter = targetIter;
            --prevIter;
            _uCtActions->node_move_after(movedIter, targetIter.parent(), prevIter, true/*set_first*/, shift);
        } break;
        case CtTreeView::DropPlace::After:
            _uCtActions->node_move_after(movedIter, targetIter.parent(), targetIter, false/*set_first*/, shift);
            break;
        case CtTreeView::DropPlace::Into:
            _uCtActions->node_move_after(movedIter, targetIter, CtTreeIter{}, false/*set_first*/, shift);
            break;
    }
}

bool CtMainWin::_on_text_key_press(QKeyEvent*)
{
    return false;
}

double CtMainWin::text_scroll_pos() const
{
    return _pTextView->verticalScrollBar()->value();
}

void CtMainWin::text_scroll_to(const double pos)
{
    // Qt calculates the height of a long page little by little, and the scroll bar only
    // goes as far as it knows
    const QTextDocument* pDoc = _pTextView->document();
    (void)pDoc->documentLayout()->blockBoundingRect(pDoc->lastBlock());
    _pTextView->verticalScrollBar()->setValue(static_cast<int>(std::round(pos)));
}

void CtMainWin::text_view_apply_cursor_position(const CtTreeIter& treeIter, const int cursor_pos, const int v_adj_val)
{
    if (not treeIter) return;
    const CtTextBufferPtr pTextBuffer = treeIter.get_node_text_buffer();
    if (not pTextBuffer) return;
    pTextBuffer->place_cursor(pTextBuffer->get_iter_at_offset(std::clamp(cursor_pos, 0, pTextBuffer->end().get_offset())));
    if (_pTextView->get_buffer() == pTextBuffer) text_scroll_to(v_adj_val);
}

void CtMainWin::re_load_current_buffer()
{
    CtTreeIter treeIter = curr_tree_iter();
    if (_uCommandBridge->isTrackingRichCell()) _uCommandBridge->endWidgetEdit();
    _uCtTreestore->text_view_apply_textbuffer(treeIter, _pTextView);
}

void CtMainWin::no_node_is_selected()
{
    CtTreeIter none;
    _uCtTreestore->text_view_apply_textbuffer(none, _pTextView);
    update_selected_node_statusbar_info();
}

// ---- What the page asks for

bool CtMainWin::page_is_read_only() const
{
    const CtTreeIter treeIter = curr_tree_iter();
    return not treeIter or treeIter.get_node_read_only() or _uCtProtectedAreas->is_locked(treeIter.get_node_id());
}

bool CtMainWin::page_can_change()
{
    return _uCtActions->_is_there_selected_node_or_error() and _uCtActions->_is_curr_node_not_read_only_or_error();
}

void CtMainWin::user_activity()
{
    _forget_rescued();
    _isSessionEnding = false;
    _uCtProtectedAreas->note_activity();
}

bool CtMainWin::_is_user_busy(const QWidget* const pModalWindow, const int numWindows) const
{
    // The program itself is one event loop. A window, a drag and a download have another one inside of it
    return QThread::currentThread()->loopLevel() > 1 + numWindows or pModalWindow or QApplication::activePopupWidget() or
           Qt::NoButton != QApplication::mouseButtons() or _pDrawingOverlay->is_in_the_middle() or _uCtActions->find_state().isRunning or s_numWorks > 0;
}

bool CtMainWin::is_user_busy() const
{
    return _is_user_busy(QApplication::activeModalWidget(), 0);
}

bool CtMainWin::is_user_busy_for_agents() const
{
    const QWidget* const pModalWindow = QApplication::activeModalWidget();
    return pModalWindow and CtDialogs::INFO_WITH_COPY == pModalWindow->objectName() ? _is_user_busy(nullptr, 1) : is_user_busy();
}

void CtMainWin::text_will_change(CtTextView& view)
{
    // A page tells it to the bridge itself
    if (not view.is_table_cell() or not _uCommandBridge->isActive()) return;
    if (not _uCommandBridge->isTrackingRichCell() or _uCommandBridge->getActiveRichCellBuffer() != view.get_buffer()) view_got_focus(view);
}

void CtMainWin::text_undo_point(CtTextView& view)
{
    if (not _uCommandBridge->isActive()) return;
    if (view.is_table_cell()) {
        text_will_change(view);
        _uCommandBridge->flushRichCellSession();
        return;
    }
    const CtTreeIter treeIter = curr_tree_iter();
    if (not treeIter) return;
    _uCommandBridge->endTextEditSession();
    _uCommandBridge->beginTextEditSession(treeIter.get_node_id());
}

void CtMainWin::format_change(CtTextView& view, const char* name, const std::function<void()>& f_change)
{
    const CtTreeIter treeIter = curr_tree_iter();
    if (not _uCommandBridge->isActive() or not treeIter) {
        f_change();
        return;
    }
    if (view.is_table_cell()) {
        text_will_change(view);
        _uCommandBridge->flushRichCellSession();
        f_change();
        _uCommandBridge->commitRichCellFormatChange(ct_format("Format ({})", name));
        return;
    }
    const int64_t nodeId = treeIter.get_node_id();
    _uCommandBridge->endTextEditSession();
    _uCommandBridge->beginFormatChange(nodeId, name);
    f_change();
    _uCommandBridge->endFormatChange();
    _uCommandBridge->beginTextEditSession(nodeId);
}

void CtMainWin::text_change(CtTextView& view, const TextChange kind, const std::string& description, const std::function<void()>& f_change)
{
    const CtTreeIter treeIter = curr_tree_iter();
    if (not _uCommandBridge->isActive() or not treeIter or _uCommandBridge->isSuppressingTextEdits()) {
        f_change();
        return;
    }
    if (view.is_table_cell()) {
        view_got_focus(view);
        _uCommandBridge->flushRichCellSession();
        _uCommandBridge->cancelRichCellSession();
        f_change();
        _uCommandBridge->commitRichCellFormatChange(description);
        return;
    }
    const int64_t nodeId = treeIter.get_node_id();
    _uCommandBridge->endTextEditSession();
    if (TextChange::Cut == kind) _uCommandBridge->beginCut(nodeId);
    else _uCommandBridge->beginPaste(nodeId, TextChange::PastePlain != kind/*useSnapshotPath*/);
    f_change();
    if (TextChange::Cut == kind) _uCommandBridge->endCut();
    else _uCommandBridge->endPaste(description);
    _uCommandBridge->beginTextEditSession(nodeId);
}

int64_t CtMainWin::get_node_id_from_name(const CtString& name) const
{
    const CtTreeIter treeIter = _uCtTreestore->get_node_from_node_name(name);
    return treeIter ? treeIter.get_node_id() : 0;
}

CtString CtMainWin::get_link_tooltip(const CtString& link) const
{
    const CtLinkEntry entry = CtMiscUtil::get_link_entry_from_property(link);
    if (CtLinkType::Node != entry.type) return CtPageContext::get_link_tooltip(link);
    CtString tooltip = _uCtTreestore->get_node_name_from_node_id(entry.node_id);
    if (tooltip.empty()) tooltip = link;
    if (not entry.anch.empty()) tooltip += CtString{"#"} + entry.anch;
    return tooltip;
}

void CtMainWin::cursor_moved(CtTextView& view)
{
    const CtTextBufferPtr& pBuffer = view.get_buffer();
    if (not pBuffer or _forceExit) return;
    const CtTextIter iter = pBuffer->get_insert()->get_iter();
    _pStatusBar->new_cursor_pos(iter.get_line() + 1, iter.get_line_offset());
    // Typing moves the cursor too. Only a move without a change of the text ends what is typed
    const CursorPlace place{pBuffer.get(), pBuffer->document()->revision(), iter.get_offset()};
    const bool moved = place.pBuffer == _lastCursorPlace.pBuffer and place.revision == _lastCursorPlace.revision and place.offset != _lastCursorPlace.offset;
    _lastCursorPlace = place;
    if (moved and _userActive and not view.is_table_cell() and not _uCommandBridge->isInUndoRedo()) _uCommandBridge->onCursorMoved();
    // the number of words of the selection
    update_statusbar_info_later();
}

void CtMainWin::text_context_menu(CtTextView& view, const QPoint& globalPos)
{
    // The menu is for this cell. In a window that is not active the focus does not tell it
    if (view.is_table_cell()) view_got_focus(view);
    if (const std::optional<std::pair<int, int>> word = view.get_spell() ? view.get_spell()->misspelled_at(view.get_buffer()->cursor().position()) : std::nullopt) {
        auto pMenu = new QMenu{this};
        pMenu->setAttribute(Qt::WA_DeleteOnClose);
        _fill_spell_menu(pMenu, view, word->first, word->second);
        _uCtMenu->fill_popup_menu(pMenu, view.is_table_cell() ? CtMenu::POPUP_MENU_TYPE::TableCell : CtMenu::POPUP_MENU_TYPE::Text);
        pMenu->popup(globalPos);
        return;
    }
    const int linkOffset = view.get_hovering_link_offset();
    if (linkOffset < 0) {
        _uCtMenu->show_popup_menu(view.is_table_cell() ? CtMenu::POPUP_MENU_TYPE::TableCell : CtMenu::POPUP_MENU_TYPE::Text, globalPos);
        return;
    }
    const CtTextBufferPtr& pBuffer = view.get_buffer();
    CtTextIter start, end;
    if (not pBuffer->get_selection_bounds(start, end) or linkOffset < start.get_offset() or linkOffset > end.get_offset()) {
        pBuffer->place_cursor(pBuffer->get_iter_at_offset(linkOffset));
    }
    if (view.is_table_cell()) _uCtMenu->show_popup_menu({CtMenu::POPUP_MENU_TYPE::Link, CtMenu::POPUP_MENU_TYPE::TableCell}, globalPos);
    else _uCtMenu->show_popup_menu(CtMenu::POPUP_MENU_TYPE::Link, globalPos);
}

// What to do with a word that is not in the dictionary
void CtMainWin::_fill_spell_menu(QMenu* pMenu, CtTextView& view, const int start, const int end)
{
    const CtTextBufferPtr pBuffer = view.get_buffer();
    const CtString word = pBuffer->get_text(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
    const QPointer<CtTextView> pView{&view};
    std::vector<CtString> suggestions = CtSpell::get().suggestions(word);
    if (suggestions.size() > 8u) suggestions.resize(8u);
    for (const CtString& suggestion : suggestions) {
        QAction* pAction = pMenu->addAction(QString{suggestion}.replace("&", "&&"), this, [this, pView, word, suggestion, start, end]() {
            if (not pView or not page_can_change()) return;
            const CtTextBufferPtr pNow = pView->get_buffer();
            const CtTextIter from = pNow->get_iter_at_offset(start), to = pNow->get_iter_at_offset(end);
            if (pNow->get_text(from, to) != word) return;
            const std::map<std::string, std::string> attributes = from.get_attributes();
            text_change(*pView, TextChange::Other, "Correct spelling", [&]() {
                (void)pNow->erase(from, to);
                const CtTextIter after = pNow->insert_with_attributes(pNow->get_iter_at_offset(start), suggestion, attributes);
                pNow->place_cursor(after);
            });
        });
        QFont font = pAction->font();
        font.setBold(true);
        pAction->setFont(font);
    }
    if (suggestions.empty()) pMenu->addAction(QString{_("No Suggestions")})->setEnabled(false);
    pMenu->addSeparator();
    pMenu->addAction(CtIcons::command_icon("ct_add"), QString{_("_Add to Dictionary")}.replace("_", "&"), this, [word]() { CtSpell::get().add_to_dictionary(word); });
    pMenu->addAction(QString{_("_Ignore")}.replace("_", "&"), this, [word]() { CtSpell::get().ignore(word); });
    pMenu->addSeparator();
}

CtTextView& CtMainWin::active_text_view() const
{
    return _pActiveCell and _uCommandBridge->isTrackingRichCell() ? *_pActiveCell : *_pTextView;
}

void CtMainWin::view_got_focus(CtTextView& view)
{
    _pActiveCell = view.is_table_cell() ? &view : nullptr;
    if (_pToolStrip) _pToolStrip->update_states_later();
    if (not _uCommandBridge->isActive()) return;
    if (not view.is_table_cell()) {
        if (_uCommandBridge->isTrackingRichCell()) _uCommandBridge->endWidgetEdit();
        return;
    }
    auto pTable = dynamic_cast<CtTableRich*>(view.parentWidget());
    size_t row, col;
    if (not pTable or not pTable->find_cell(&view, row, col)) return;
    pTable->set_current_row_column(row, col);
    _uCtActions->curr_table_anchor = pTable;
    if (_uOcrScan) _uOcrScan->cell_entered(view.get_buffer());
    if (const CtTreeIter treeIter = curr_tree_iter()) {
        _uCommandBridge->beginWidgetEdit(treeIter.get_node_id(), pTable, static_cast<int>(row), static_cast<int>(col));
    }
}

void CtMainWin::view_lost_focus(CtTextView& view)
{
    if (not view.is_table_cell()) return;
    // Only the cell that has the focus shows a selection. For the middle button it is still there
    const CtTextBufferPtr& pBuffer = view.get_buffer();
    CtTextIter start, end;
    if (pBuffer and pBuffer->get_selection_bounds(start, end)) {
        const QString text = pBuffer->get_text(start, end);
        pBuffer->place_cursor(pBuffer->get_insert()->get_iter());
        if (QGuiApplication::clipboard()->supportsSelection()) QGuiApplication::clipboard()->setText(text, QClipboard::Selection);
    }
    // Another cell, or the page, does it when it gets the focus
    const auto pNew = QApplication::focusWidget();
    if (_uCommandBridge->isTrackingRichCell() and not dynamic_cast<CtTextView*>(pNew)) _uCommandBridge->endWidgetEdit();
}

void CtMainWin::link_clicked(CtTextView&, const CtString& link, const bool from_wheel)
{
    _uCtActions->link_clicked(link, from_wheel);
}

void CtMainWin::clipboard_copy(CtTextView& view) { CtClipboard{this}.copy(view); }
void CtMainWin::clipboard_cut(CtTextView& view) { CtClipboard{this}.cut(view); }
void CtMainWin::clipboard_paste(CtTextView& view) { CtClipboard{this}.paste(view); }

QMimeData* CtMainWin::selection_to_mime(CtTextView& view)
{
    CtTextIter start, end;
    if (not view.get_buffer()->get_selection_bounds(start, end)) return new QMimeData;
    return CtClipboard{this}.selection_to_mime(view.get_buffer(), start, end);
}

bool CtMainWin::mime_dropped(CtTextView& view, const QMimeData* pData)
{
    view.get_buffer()->place_cursor(view.get_buffer()->get_insert()->get_iter());
    return CtClipboard{this}.paste_mime(view, pData);
}

void CtMainWin::text_move(CtTextView& from, CtTextView& to, const std::function<void()>& f_move)
{
    const CtTreeIter treeIter = curr_tree_iter();
    if (not _uCommandBridge->isActive() or not treeIter or _uCommandBridge->isSuppressingTextEdits()) {
        f_move();
        return;
    }
    const int64_t nodeId = treeIter.get_node_id();
    // The page with its cells before and after. This ends the edit of a cell too
    _uCommandBridge->beginPaste(nodeId, true/*useSnapshotPath*/);
    f_move();
    for (const CtTextView* pView : {&from, &to}) {
        if (auto pTable = dynamic_cast<CtTableRich*>(pView->parentWidget())) pTable->setTsLastSave(std::time(nullptr));
    }
    _uCommandBridge->endPaste("Move text");
    _uCommandBridge->beginTextEditSession(nodeId);
    _uCommandBridge->resumeCellEdit();
}

void CtMainWin::object_clicked(CtAnchoredWidget* pWidget, const Qt::MouseButton button, const bool double_click, const QPoint& globalPos)
{
    _uCtActions->object_clicked(pWidget, button, double_click, globalPos);
}

void CtMainWin::object_changed(CtAnchoredWidget*)
{
    update_window_save_needed(CtSaveNeededUpdType::nbuf);
}

// ---- Nodes deleted, and back

void CtMainWin::onBeforeNodesDeleted(const int64_t nextSelectedId)
{
    // The view must not show a page that goes away
    const CtTreeIter nextIter = nextSelectedId > 0 ? _uCtTreestore->get_node_from_node_id(nextSelectedId) : CtTreeIter{};
    // When the page stays open, no other one is selected, and what is typed in it still has to become a step
    if (not nextIter or not _prevTreeIter or _prevTreeIter.get_node_id() != nextSelectedId) _prevTreeIter = CtTreeIter{};
    if (nextIter) {
        _pTreeView->set_cursor_safe(nextIter);
        return;
    }
    _pTreeView->setCurrentIndex(QModelIndex{});
    no_node_is_selected();
}

void CtMainWin::takeNodes(const int64_t topNodeId, SubtreeSnapshot& rSnap, std::vector<int64_t>& rBookmarkedIds)
{
    const CtTreeIter topIter = _uCtTreestore->get_node_from_node_id(topNodeId);
    if (not topIter or not _uCtActions->node_delete_snapshot(topIter, rSnap, rBookmarkedIds)) {
        throw std::runtime_error("node " + std::to_string(topNodeId) + " cannot be read");
    }
}

void CtMainWin::onNodesDeleted()
{
    const auto f_is_gone = [this](const int64_t nodeId) { return not _uCtTreestore->get_node_from_node_id(nodeId); };
    size_t ahead{0u};
    for (size_t i = 0; i < _visitedNodes.size(); ++i) {
        if (i > _visitedNodesIdx and not f_is_gone(_visitedNodes[i])) ++ahead;
    }
    _visitedNodes.erase(std::remove_if(_visitedNodes.begin(), _visitedNodes.end(), f_is_gone), _visitedNodes.end());
    _visitedNodesIdx = _visitedNodes.size() > ahead ? _visitedNodes.size() - ahead - 1u : 0u;
    update_selected_node_statusbar_info();
}

void CtMainWin::onNodesRestored(const int64_t topNodeId,
                                const std::vector<int64_t>& bookmarkedIds,
                                const std::vector<int64_t>& visitedIds,
                                const size_t visitedIdx)
{
    for (const int64_t nodeId : bookmarkedIds) (void)_uCtTreestore->bookmarks_add(nodeId);
    if (not bookmarkedIds.empty()) _uCtStorage->pending_edit_db_bookmarks();
    _visitedNodes.assign(visitedIds.begin(), visitedIds.end());
    _visitedNodesIdx = visitedIdx;
    if (const CtTreeIter treeIter = _uCtTreestore->get_node_from_node_id(topNodeId)) _pTreeView->set_cursor_safe(treeIter);
}

// ---- The window

void CtMainWin::changeEvent(QEvent* pEvent)
{
    QMainWindow::changeEvent(pEvent);
    if (QEvent::WindowStateChange == pEvent->type() and isVisible()) _remember_window_geometry();
}

void CtMainWin::closeEvent(QCloseEvent* pEvent)
{
    if (not _forceExit) {
        if (_rescuedAs.empty() and not file_save_ask_user()) {
            pEvent->ignore();
            return;
        }
        config_update_data_from_curr_status();
    }
    pEvent->accept();
    _uCtActions->find_forget(); // one that is going on stops
    _signalClosed.emit();
}
