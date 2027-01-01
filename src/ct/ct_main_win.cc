/*
 * ct_main_win.cc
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
#include "ct_drawing.h"
#include "ct_style.h"
#include "ct_icons.h"
#include "ct_logging.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_ocr.h"
#include "ct_object_host.h"
#include "ct_page_frame.h"
#include "ct_spell.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_text_iter_util.h"
#include "ct_text_view.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include <QGuiApplication>
#include <QMenu>
#include <QScreen>
#include <QScrollBar>
#include <QSplitter>
#include <QVBoxLayout>
#include <cmath>

CtMainWin::CtMainWin(const bool no_gui, CtConfig* pCtConfig, CtTmp* pCtTmp, const CtTextTagTablePtr& pTagTable)
 : CtPageContext{pCtConfig, pTagTable}
 , _no_gui{no_gui}
 , _pCtTmp{pCtTmp}
{
    if (_no_gui) CtDialogs::set_no_gui(true);
    CtIcons::set_dark(_pCtConfig->is_dark());
    setWindowIcon(CtIcons::icon(CtConst::APP_BIN_NAME));
    setContextMenuPolicy(Qt::NoContextMenu);

    _uCtTreestore = std::make_unique<CtTreeStore>(this);
    _uCtProtectedAreas = std::make_unique<CtProtectedAreas>(this);
    _uCtStorage.reset(CtStorageControl::create_dummy_storage(this));
    _uCommandBridge = std::make_unique<CtCommandBridge>(this);
    _uCommandBridge->setActive(true);

    auto pCentral = new QWidget;
    auto pLayout = new QVBoxLayout{pCentral};
    pLayout->setContentsMargins(0, 0, 0, 0);
    pLayout->setSpacing(0);
    _pSplitterTree = new QSplitter{Qt::Horizontal};
    _pSplitterTree->setChildrenCollapsible(false);
    _pTreeView = new CtTreeView{pCtConfig};
    _pTreePanel = new CtTreePanel{_pTreeView};
    _pSplitterTree->addWidget(_pTreePanel);
    _pSplitterRight = new QSplitter{Qt::Horizontal};
    _pSplitterRight->setChildrenCollapsible(false);
    _pTextView = new CtTextView{this};
    _pPageFrame = new CtPageFrame{_pTextView};
    _pSplitterRight->addWidget(_pPageFrame);
    _pDrawingOverlay = new CtDrawingOverlay{this};
    _pTimelinePanel = new CtTimelinePanel{this};
    _pSplitterRight->addWidget(_pTimelinePanel);
    _pSplitterRight->setStretchFactor(0, 1);
    _pSplitterRight->setStretchFactor(1, 0);
    _pSplitterTree->addWidget(_pSplitterRight);
    _pPageFrame->set_handle(_pSplitterTree->handle(1));
    _pSplitterTree->setStretchFactor(0, 0);
    _pSplitterTree->setStretchFactor(1, 1);
    pLayout->addWidget(_pSplitterTree, 1);
    _pStatusBar = new CtStatusBar;
    _pStatusBar->set_restore_callback([this]() { update_selected_node_statusbar_info(); });
    _pStatusBar->set_zoom_callback([this](const std::string& commandId) { _uCtMenu->find_action(commandId)->pAction->trigger(); });
    _pStatusBar->set_zoom_menu_filler([this](QMenu* pMenu) { _build_zoom_menu(pMenu); });
    pLayout->addWidget(_pStatusBar);
    setCentralWidget(pCentral);

    _pTreeView->set_tree_store(_uCtTreestore.get());
    _pTreeView->signal_cursor_changed().connect([this]() { _on_tree_cursor_changed(); });
    _pTreeView->signal_current_clicked().connect([this]() { (void)unlock_for_action(curr_tree_iter()); });
    _pTreeView->signal_key_press().connect([this](QKeyEvent* pEvent) { return _on_tree_key_press(pEvent); });
    _pTreeView->signal_zoom().connect([this](const bool bigger) { zoom_tree(bigger); });
    _pTreeView->signal_node_dropped().connect([this](const CtTreeIter& movedIter, const CtTreeIter& targetIter, const CtTreeView::DropPlace place, const bool shift) {
        _on_node_dropped(movedIter, targetIter, static_cast<int>(place), shift);
    });
    _pTextView->signal_key_press().connect([this](QKeyEvent* pEvent) { return _on_text_key_press(pEvent); });
    _pTextView->setEnabled(false);

    _uCtActions = std::make_unique<CtActions>(this);
    _uCtMenu = std::make_unique<CtMenu>(this);
    if (not _no_gui and CtOcrReader::is_available()) _uOcrScan = std::make_unique<CtOcrScan>(this);
    _pTreeView->signal_context_menu().connect([this](const QPoint& globalPos) { _uCtMenu->show_popup_menu(CtMenu::POPUP_MENU_TYPE::Node, globalPos); });
    for (const char* commandId : {"nodes_all_expand", "nodes_all_collapse"}) {
        const CtMenuAction* const pCommand = _uCtMenu->find_action(commandId);
        _pTreePanel->add_button(pCommand->pAction, pCommand->image);
    }
    _pTreePanel->set_find_action(_uCtMenu->find_action("select_node")->pAction);
    _pTreePanel->signal_find_left().connect([this]() { _pTextView->setFocus(); });
    _uCtMenu->set_recent_docs_filler([this](QMenu* pMenu) { _build_recent_docs_menu(pMenu); });
    _pToolStrip = new CtToolStrip{this,
        [this](QMenu* pMenu) { _build_undo_menu(pMenu, true/*isUndo*/); },
        [this](QMenu* pMenu) { _build_undo_menu(pMenu, false/*isUndo*/); },
        [this](QMenu* pMenu) { _build_recent_docs_menu(pMenu); },
        [this](QMenu* pMenu) { _build_zoom_menu(pMenu); }};
    pLayout->insertWidget(0, _pToolStrip);
    _pTreeView->signal_cursor_will_change().connect([this]() { _pToolStrip->save_waiting_value(); });

    _timerStatusbar.setSingleShot(true);
    _timerStatusbar.setInterval(300);
    connect(&_timerStatusbar, &QTimer::timeout, this, [this]() { update_selected_node_statusbar_info(); });
    _timerAutosave.setInterval(60 * 1000);
    connect(&_timerAutosave, &QTimer::timeout, this, [this]() {
        if (++_autoSaveCounter < _pCtConfig->autosaveMinutes) return;
        _autoSaveCounter = 0;
        file_autosave_due();
    });
    _timerAutosaveAfterReplay.setSingleShot(true);
    _timerAutosaveAfterReplay.setInterval(500);
    connect(&_timerAutosaveAfterReplay, &QTimer::timeout, this, [this]() { file_autosave_due(); });
    file_autosave_restart();
    if (not _no_gui) {
        _timerModTime.setInterval(5 * 1000);
        connect(&_timerModTime, &QTimer::timeout, this, [this]() { mod_time_check(); });
        _timerModTime.start();
    }

    // The window, where it was the last time and inside a screen that is still there
    const int* const rect = _pCtConfig->winRect;
    resize(std::max(300, rect[2]), std::max(200, rect[3]));
    if (QGuiApplication::screenAt(QPoint{rect[0] + 20, rect[1] + 20})) move(rect[0], rect[1]);
    _pSplitterTree->setSizes({_pCtConfig->hpanedPos, std::max(100, width() - _pCtConfig->hpanedPos)});
    _pSplitterRight->setSizes({std::max(100, width() - _pCtConfig->hpanedPos - _pCtConfig->hpanedRightPos), _pCtConfig->hpanedRightPos});
    connect(_pSplitterTree, &QSplitter::splitterMoved, this, [this]() { _remember_window_geometry(); });
    connect(_pSplitterRight, &QSplitter::splitterMoved, this, [this]() { _remember_window_geometry(); });
    if (_pCtConfig->winIsMaximised) setWindowState(windowState() | Qt::WindowMaximized);

    config_apply();
    window_title_update(false/*saveNeeded*/);
    update_selected_node_statusbar_info();
}

CtMainWin::~CtMainWin()
{
    _userActive = false;
    _forceExit = true;
    _uOcrScan.reset();
    _uCtActions->embfiles_forget_protected();
    // The views first: they give the data of the objects back to the text
    _pTextView->set_buffer(CtTextBufferPtr{});
    _pTreeView->set_tree_store(nullptr);
    _uCtMenu.reset();
    delete takeCentralWidget();
    _uCtActions.reset();
    _uCommandBridge.reset();
    _uCtProtectedAreas.reset();
    _uCtStorage.reset();
    _uCtTreestore.reset();
    delete_removed_widgets(this);
}

CtTextBufferPtr CtMainWin::curr_buffer() const
{
    return _pTextView->get_buffer();
}

CtTreeIter CtMainWin::curr_tree_iter() const
{
    return _pTreeView->get_selected();
}

std::vector<CtDrawingCanvas> CtMainWin::get_node_drawing_canvases(const CtTreeIter& treeIter) const
{
    const auto pNodeModel = _uCommandBridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
    return pNodeModel ? pNodeModel->getDrawingCanvases() : treeIter.get_drawing_canvases();
}

void CtMainWin::apply_for_each_window(const std::function<void(CtMainWin*)>& func)
{
    if (_applyForEachWindow) _applyForEachWindow(func);
    else func(this);
}

void CtMainWin::config_apply()
{
    show_hide_tree_view(_pCtConfig->treeVisible);
    show_hide_statusbar(_pCtConfig->statusbarVisible);
    show_hide_timeline_panel(_pCtConfig->timelinePanelVisible);
    update_theme();
    if (_pCtConfig->enableSpellCheck) (void)CtSpell::get().set_language(_pCtConfig->spellCheckLang);
    _pTextView->update_spell_check();
}

void CtMainWin::update_theme()
{
    apply_fonts();
    _pTreeView->apply_config();
    _pTreePanel->apply_config();
    _pTextView->set_theme_colors(*_pCtConfig);
    _pPageFrame->set_border(_pCtConfig->pageBorder);
    _pTextView->get_object_host()->apply_zoom(get_rt_zoom_scale_factor());
    update_node_zoom_label();
}

void CtMainWin::on_zoom_changed()
{
    apply_for_each_window([](CtMainWin* pWin) {
        pWin->get_text_view().get_object_host()->apply_zoom(pWin->get_rt_zoom_scale_factor());
        pWin->update_node_zoom_label();
        pWin->drawings_changed();
    });
}

std::function<void()> CtMainWin::keep_place_in_zoom(const std::optional<QPoint>& globalPos)
{
    std::vector<std::pair<QPointer<CtTextView>, CtTextView::Place>> places;
    apply_for_each_window([&](CtMainWin* pWin) {
        CtTextView& view = pWin->get_text_view();
        // at the start of the page, the start stays
        if (not view.get_buffer() or 0 == view.verticalScrollBar()->value()) return;
        QPoint pos{40, 0}; // in the first cell, when there is a table
        const QRect shown = view.viewport()->rect();
        if (pWin == this and globalPos) pos = view.viewport()->mapFromGlobal(*globalPos);
        else if (const QRect cursor = view.get_iter_rect(view.get_buffer()->get_iter_at_offset(view.get_buffer()->property_cursor_position())); shown.contains(cursor.center())) {
            pos = cursor.center();
        }
        pos = QPoint{std::clamp(pos.x(), 0, std::max(0, shown.width() - 1)), std::clamp(pos.y(), 0, std::max(0, shown.height() - 1))};
        places.emplace_back(&view, view.get_place_at(pos));
    });
    return [places]() {
        for (const auto& [pView, place] : places) if (pView) pView->scroll_place_back(place);
    };
}

void CtMainWin::drawings_changed()
{
    _pDrawingOverlay->refresh();
}

void CtMainWin::update_drawing_mode_toggle(const bool on)
{
    if (CtMenuAction* const pAction = _uCtMenu ? _uCtMenu->find_action("toggle_drawing_mode") : nullptr) pAction->pAction->setChecked(on);
}

void CtMainWin::zoom_tree(const std::optional<bool> is_increase)
{
    const double size_pre = CtFontUtil::get_font_size_d(_pCtConfig->treeFont);
    if (0 == _pCtConfig->treeResetFontSize) _pCtConfig->treeResetFontSize = static_cast<int>(std::round(size_pre));
    const double size_new = is_increase.has_value() ? std::max(6.0, size_pre + (is_increase.value() ? 1.0 : -1.0)) : _pCtConfig->treeResetFontSize;
    if (size_new == size_pre) return;
    _pCtConfig->treeFont = CtFontUtil::get_font_str(CtFontUtil::get_font_family(_pCtConfig->treeFont), size_new);
    apply_for_each_window([](CtMainWin* pWin) {
        pWin->get_tree_store().update_nodes_icon();
        pWin->get_tree_view().apply_config();
    });
}

void CtMainWin::zoom_timeline(const std::optional<bool> is_increase)
{
    const int normal = CtTimelinePanel::normal_font_size();
    const int size_pre = _pCtConfig->timelineFontSize > 0 ? _pCtConfig->timelineFontSize : normal;
    const int size_new = is_increase.has_value() ? std::clamp(size_pre + (is_increase.value() ? 1 : -1), 6, 72) : normal;
    if (size_new == size_pre) return;
    _pCtConfig->timelineFontSize = size_new == normal ? 0 : size_new;
    apply_for_each_window([](CtMainWin* pWin) { pWin->get_timeline_panel()->apply_zoom(); });
}

void CtMainWin::update_node_zoom_label()
{
    _pStatusBar->update_zoom_level(static_cast<int>(std::round(100.0 * get_rt_zoom_scale_factor())));
}

int CtMainWin::get_word_count() const
{
    CtTextBufferPtr pBuffer = curr_buffer();
    if (_uCommandBridge->isTrackingRichCell()) {
        if (const CtTextBufferPtr pCellBuffer = _uCommandBridge->getActiveRichCellBuffer()) pBuffer = pCellBuffer;
    }
    if (not pBuffer) return 0;
    CtTextIter start, end;
    if (pBuffer->get_selection_bounds(start, end)) return CtTextIterUtil::get_words_count(pBuffer->get_text(start, end));
    return CtTextIterUtil::get_words_count(pBuffer->get_text());
}

void CtMainWin::update_statusbar_info_later()
{
    if (not _no_gui) _timerStatusbar.start();
    if (_pToolStrip) _pToolStrip->update_states_later();
}

void CtMainWin::update_selected_node_statusbar_info()
{
    if (_isUpdatingStatusbarInfo or _forceExit) return;
    if (_pToolStrip) _pToolStrip->update_states_later(); // another page
    _isUpdatingStatusbarInfo = true;
    auto on_scope_exit = scope_guard([this](void*) { _isUpdatingStatusbarInfo = false; });

    const CtTreeIter treeIter = curr_tree_iter();
    if (not treeIter) {
        _pStatusBar->update_status(_("No Node is Selected"));
        return;
    }
    CtStatusBar::Values values;
    values[CtStatusBar::Node] = std::to_string(treeIter.get_node_id());
    values[CtStatusBar::Tags] = treeIter.get_node_tags();
    if (_pCtConfig->enableSpellCheck) values[CtStatusBar::SpellCheck] = _pCtConfig->spellCheckLang;
    values[CtStatusBar::WordCount] = std::to_string(get_word_count());

    size_t totalBytes = treeIter.get_node_name().bytes() + treeIter.get_node_tags().bytes();
    if (const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer()) {
        totalBytes += pBuffer->get_text().bytes();
        for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
            const CtWidgetDesc desc = pAnchor->widget_desc(0);
            totalBytes += desc.contentData.size();
            for (const auto& row : desc.richTableData) {
                for (const CtCellContent& cell : row) totalBytes += cell.getPlainText().bytes();
            }
        }
    }
    values[CtStatusBar::Size] = totalBytes < 1024 ? CtString{str::format("%s B", totalBytes)} :
        CtString{totalBytes < 1024 * 1024 ? QString::number(totalBytes / 1024.0, 'f', 1) + " KB" : QString::number(totalBytes / (1024.0 * 1024.0), 'f', 1) + " MB"};

    size_t children{0u};
    for (CtTreeIter child = treeIter.first_child(); child; ++child) ++children;
    values[CtStatusBar::Subnodes] = std::to_string(children);
    if (children > 0u) {
        const size_t descendants = treeIter.get_children_node_ids().size();
        if (descendants != children) values[CtStatusBar::Subnodes] += CtConst::CHAR_SLASH + std::to_string(descendants);
    }
    _pStatusBar->update_node_fields(values);
}

void CtMainWin::status_push(const CtString& text)
{
    _pStatusBar->push(text);
    // It is shown before a work that does not let the window draw
    if (isVisible()) _pStatusBar->repaint();
}

void CtMainWin::status_pop()
{
    _pStatusBar->pop();
}

void CtMainWin::error_msg_from_thread(const std::string& message)
{
    QMetaObject::invokeMethod(this, [this, message]() { CtDialogs::error_dialog(message, *this); }, Qt::QueuedConnection);
}

void CtMainWin::show_hide_tree_view(const bool visible) { _pTreePanel->setVisible(visible); }
void CtMainWin::show_hide_statusbar(const bool visible) { _pStatusBar->setVisible(visible); }
void CtMainWin::show_hide_tree_lines() { _pTreeView->viewport()->update(); }
void CtMainWin::show_hide_timeline_panel(const bool visible) { _pTimelinePanel->setVisible(_pCtConfig->timelineEnabled and visible); }

void CtMainWin::menu_rebuild_tool_strip()
{
    _pToolStrip->rebuild();
}

void CtMainWin::theme_changed()
{
    CtIcons::set_dark(_pCtConfig->is_dark());
    CtStyle::set_theme(*_pCtConfig);
    update_theme();
    _pDrawingOverlay->theme_changed();
    _uCtMenu->update_shortcuts(); // gives the actions their icons
    menu_rebuild_tool_strip();
    _uCtTreestore->update_nodes_icon();
    _pTimelinePanel->update_show_icons();
    if (CtTextBufferPtr pBuffer = curr_buffer()) re_load_current_buffer();
}

void CtMainWin::preferences_changed()
{
    config_apply();
    theme_changed();
    file_autosave_restart();
    get_protected_areas().timer_restart();
    update_selected_node_statusbar_info();
}

void CtMainWin::_build_undo_menu(QMenu* pMenu, const bool isUndo)
{
    pMenu->clear();
    text_undo_point(active_text_view()); // the word that is being typed is the first step
    const std::vector<std::string> descriptions = isUndo ? _uCommandBridge->getUndoStackDescriptions() : _uCommandBridge->getRedoStackDescriptions();
    if (descriptions.empty()) {
        pMenu->addAction(isUndo ? _("No actions to undo") : _("No actions to redo"))->setEnabled(false);
        return;
    }
    size_t count{0u};
    for (const std::string& description : descriptions) {
        ++count;
        pMenu->addAction(CtMenu::escape_mnemonic(description), this, [this, isUndo, count]() {
            (void)_pDrawingOverlay->cancelDrag();
            if (isUndo) _uCommandBridge->undo(count);
            else _uCommandBridge->redo(count);
        });
    }
}

// The list of the 100% button of the strip and of the number in the status bar
void CtMainWin::_build_zoom_menu(QMenu* pMenu)
{
    pMenu->clear();
    for (const int percent : {50, 75, 100, 125, 150, 200}) {
        pMenu->addAction(QString{"%1%"}.arg(percent), this, [this, percent]() { zoom_text_to(percent); });
    }
}

void CtMainWin::_build_recent_docs_menu(QMenu* pMenu)
{
    pMenu->clear();
    QMenu* pMenuRemove{nullptr};
    if (_pCtConfig->rememberRecentDocs) {
        for (const fs::path& filepath : _pCtConfig->recentDocsFilepaths) {
            pMenu->addAction(CtIcons::command_icon(fs::exists(filepath) ? "ct_open" : "ct_urgent"), CtMenu::escape_mnemonic(fs::to_show(filepath)), this,
                             [this, path = filepath.string()]() { open_recent_document(path); });
        }
        if (not _pCtConfig->recentDocsFilepaths.empty()) pMenuRemove = pMenu->addMenu(CtIcons::command_icon("ct_edit_delete"), _("Remove from list"));
    }
    if (not pMenuRemove) {
        pMenu->addAction(_("No Recent Documents"))->setEnabled(false);
        return;
    }
    for (const fs::path& filepath : _pCtConfig->recentDocsFilepaths) {
        pMenuRemove->addAction(CtIcons::command_icon("ct_edit_delete"), CtMenu::escape_mnemonic(fs::to_show(filepath)), this,
                               [this, path = filepath]() { _pCtConfig->recentDocsFilepaths.remove(path); });
    }
}

void CtMainWin::open_recent_document(const std::string& filepath)
{
    if (fs::exists(filepath)) {
        (void)file_open(filepath, ""/*node*/, ""/*anchor*/);
        return;
    }
    CtDialogs::error_dialog(str::format(_("The Path %s does Not Exist"), filepath), *this);
    _pCtConfig->recentDocsFilepaths.move_or_push_back(filepath);
}

void CtMainWin::tree_node_paste_from_other_window(CtMainWin* pWinToCopyFrom, const int64_t nodeIdToCopyFrom)
{
    if (not pWinToCopyFrom) {
        CtDialogs::warning_dialog(_("No Previous Node Copy Was Performed During This Session or the Source Tree is No Longer Available."), *this);
        return;
    }
    const CtTreeIter other_ct_tree_iter = pWinToCopyFrom->get_tree_store().get_node_from_node_id(nodeIdToCopyFrom);
    if (not other_ct_tree_iter) {
        CtDialogs::warning_dialog(_("The Source Tree Node is No Longer Available."), *this);
        return;
    }
    _uCtActions->node_subnodes_paste2(other_ct_tree_iter, pWinToCopyFrom);
}

void CtMainWin::_remember_window_geometry()
{
    _pCtConfig->winIsMaximised = isMaximized();
    const QRect rect = normalGeometry();
    if (rect.width() > 0 and rect.height() > 0) {
        _pCtConfig->winRect[0] = isMaximized() ? rect.x() : x();
        _pCtConfig->winRect[1] = isMaximized() ? rect.y() : y();
        _pCtConfig->winRect[2] = rect.width();
        _pCtConfig->winRect[3] = rect.height();
    }
    if (_pTreeView->isVisible()) _pCtConfig->hpanedPos = _pSplitterTree->sizes().at(0);
    if (_pTimelinePanel->isVisible()) _pCtConfig->hpanedRightPos = _pSplitterRight->sizes().at(1);
}

void CtMainWin::config_update_data_from_curr_status()
{
    _ensure_curr_doc_in_recent_docs();
    if (isVisible()) _remember_window_geometry();
}

void CtMainWin::spell_check_changed()
{
    if (_pCtConfig->enableSpellCheck and not CtSpell::get().set_language(_pCtConfig->spellCheckLang)) {
        CtDialogs::error_dialog(str::format(_("There is no spell checking dictionary for '%s'. Choose another one in the preferences."), _pCtConfig->spellCheckLang), *this);
    }
    _pTextView->update_spell_check();
    for (QWidget* pWidget : _pTextView->findChildren<QWidget*>()) {
        if (auto pView = dynamic_cast<CtTextView*>(pWidget)) pView->update_spell_check();
    }
    update_selected_node_statusbar_info();
    if (_pToolStrip) _pToolStrip->update_states_later();
}
