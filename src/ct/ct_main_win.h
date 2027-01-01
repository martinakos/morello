/*
 * ct_main_win.h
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

#pragma once

#include "ct_node_commands.h"
#include "ct_page_context.h"
#include "ct_protected_area.h"
#include "ct_signal.h"
#include "ct_treestore.h"
#include "ct_types.h"
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <deque>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>

class CtActions;
class CtAgentServer;
class CtCommandBridge;
class CtMenu;
class CtOcrScan;
class CtStatusBar;
class CtStorageControl;
class CtPageFrame;
class CtTextView;
class CtDrawingOverlay;
class CtTimelinePanel;
class CtToolStrip;
class CtTmp;
class CtTreePanel;
class CtTreeView;
class QMenu;
class QSplitter;

// The window of one document
class CtMainWin : public QMainWindow, public CtPageContext, public CtNodeDeletionView
{
    Q_OBJECT
public:
    CtMainWin(bool no_gui, CtConfig* pCtConfig, CtTmp* pCtTmp, const CtTextTagTablePtr& pTagTable);
    ~CtMainWin() override;

    // ---- the parts
    CtTextBufferPtr   curr_buffer() const;
    CtTreeIter        curr_tree_iter() const;
    CtTreeStore&      get_tree_store() const { return *_uCtTreestore; }
    CtTreeView&       get_tree_view() const { return *_pTreeView; }
    CtTreePanel&      get_tree_panel() const { return *_pTreePanel; }
    CtTextView&       get_text_view() const { return *_pTextView; }
    // The page, or the cell of a table where the user is writing
    CtTextView&       active_text_view() const;
    CtStatusBar&      get_status_bar() const { return *_pStatusBar; }
    CtMenu&           get_ct_menu() const { return *_uCtMenu; }
    CtStorageControl* get_ct_storage() const { return _uCtStorage.get(); }
    CtProtectedAreas& get_protected_areas() const { return *_uCtProtectedAreas; }
    CtActions*        get_ct_actions() const { return _uCtActions.get(); }
    CtOcrScan*        get_ocr_scan() const { return _uOcrScan.get(); } // null when OCR is not available
    // Of the program: lets an AI agent work on the documents
    CtAgentServer*    get_agent_server() const { return _pAgentServer; }
    void              set_agent_server(CtAgentServer* pAgentServer) { _pAgentServer = pAgentServer; }
    CtTmp*            get_ct_tmp() const { return _pCtTmp; }
    CtCommandBridge*  get_command_bridge() const { return _uCommandBridge.get(); }
    CtToolStrip&      get_tool_strip() const { return *_pToolStrip; }
    CtTimelinePanel*  get_timeline_panel() const { return _pTimelinePanel; }

    // False while the program itself selects nodes and changes pages
    bool&         user_active() { return _userActive; }
    bool&         force_exit() { return _forceExit; }
    bool          no_gui() const { return _no_gui; }

    // ---- files (ct_main_win_file.cc)
    bool file_open(const fs::path& filepath, const std::string& node_to_focus, const std::string& anchor_to_focus, const bool is_reload = false);
    bool has_document() const;
    bool file_save_ask_user();
    bool file_save(const bool need_vacuum);
    bool file_save_as(const fs::path& new_filepath);
    // The system ends the program. What cannot go into the file of the document goes into a new one in the folder of the configuration
    void file_save_without_questions();
    // That file, as long as it has all that is not saved
    const fs::path& rescued_as() const { return _rescuedAs; }
    // After a node was protected and the user has saved: the backups from before have it without encryption
    void offer_to_delete_backups();
    bool file_insert_plain_text(const fs::path& filepath);
    void file_autosave_restart();
    // the autosave interval has passed: save now, or once a timeline replay has finished
    void file_autosave_due();
    void mod_time_check(); // of the file of the document
    void reset();
    void update_window_save_needed(const CtSaveNeededUpdType update_type = CtSaveNeededUpdType::None,
                                   const bool new_machine_state = false,
                                   const CtTreeIter* give_tree_iter = nullptr);
    void update_window_save_not_needed();
    // Something that the user did not do is not in the file: it is saved without a question
    void background_save_needed() { _backgroundSaveNeeded = true; }
    bool get_file_save_needed() const;
    void window_title_update(std::optional<bool> saveNeeded = std::nullopt);
    // Writes in the configuration what has to be there the next time
    void config_update_data_from_curr_status();

    // ---- the page
    void   text_view_apply_cursor_position(const CtTreeIter& treeIter, const int cursor_pos, const int v_adj_val);
    double text_scroll_pos() const;
    void   text_scroll_to(double pos);
    // Shows the page of the selected node again, after it was replaced
    void   re_load_current_buffer();
    void   resetPrevTreeIter() { _prevTreeIter = CtTreeIter{}; }
    // The last node was deleted
    void   no_node_is_selected();
    // An event of the keyboard, the mouse or an input method in this window or in one that belongs to it
    void   user_activity();
    // In the middle of something that works with the pages: a window or a menu that is open, a drag, a search
    bool   is_user_busy() const;
    // A work that reads a whole document, such as a print. No window asks something meanwhile
    static void work_started() { ++s_numWorks; }
    static void work_ended() { --s_numWorks; }
    // The same for the changes of an AI agent: the window with the commands to connect it does not count
    bool   is_user_busy_for_agents() const;
    // Tells the documents apart that this window and the others show. The same one when it is loaded again or saved as another file
    int64_t document_id() const { return _documentId; }
    // Asks for the password when the node is a locked protected area. True when the node can be shown
    bool   prompt_unlock_if_locked(const CtTreeIter& treeIter);
    // Before a node goes below this one, or is copied. False when it stays locked: a node in a locked area would be in no file
    bool   unlock_for_action(const CtTreeIter& treeIter);
    // The question before a node leaves its protected area
    bool   confirm_move_out_of_area();
    bool   confirm_copy_out_of_area();
    // The canvases of a page as they are now, also while they are being changed
    std::vector<CtDrawingCanvas> get_node_drawing_canvases(const CtTreeIter& treeIter) const;
    // Shows them again
    void   drawings_changed();
    CtDrawingOverlay* get_drawing_overlay() const { return _pDrawingOverlay; }
    void   update_drawing_mode_toggle(bool on);

    // ---- what the window shows
    void config_apply();
    void update_theme();
    void update_selected_node_statusbar_info();
    // The same, when the user stops writing for a moment
    void update_statusbar_info_later();
    void update_node_zoom_label();
    int  get_word_count() const;
    void status_push(const CtString& text);
    void status_pop();
    // May be called from any thread
    void error_msg_from_thread(const std::string& message);
    // The spelling was switched on or off, or has another language
    void spell_check_changed();
    // The icons of the configuration are other ones
    // The colours and the icons, after the theme is another one
    void theme_changed();
    // All the preferences may be different
    void preferences_changed();
    void menu_rebuild_tool_strip();
    void show_hide_statusbar(bool visible);
    void show_hide_tree_lines();
    void show_hide_tree_view(bool visible);
    void show_hide_timeline_panel(bool visible);
    void zoom_tree(const std::optional<bool> is_increase);
    void zoom_timeline(std::optional<bool> is_increase);
    void tree_node_paste_from_other_window(CtMainWin* pWinToCopyFrom, const int64_t nodeIdToCopyFrom);
    void open_recent_document(const std::string& filepath);

    // ---- CtPageContext
    void on_zoom_changed() override;
    std::function<void()> keep_place_in_zoom(const std::optional<QPoint>& globalPos) override;
    bool page_is_read_only() const override;
    bool page_can_change() override;
    void text_will_change(CtTextView& view) override;
    void text_undo_point(CtTextView& view) override;
    void format_change(CtTextView& view, const char* name, const std::function<void()>& f_change) override;
    enum class TextChange { Cut, Paste, PastePlain, Other };
    // Runs a change of the text of a view as one step for the undo. PastePlain is for a text
    // without format and without objects
    void text_change(CtTextView& view, const TextChange kind, const std::string& description, const std::function<void()>& f_change);
    int64_t get_node_id_from_name(const CtString& name) const override;
    CtString get_link_tooltip(const CtString& link) const override;
    void cursor_moved(CtTextView& view) override;
    void text_context_menu(CtTextView& view, const QPoint& globalPos) override;
    void view_got_focus(CtTextView& view) override;
    void view_lost_focus(CtTextView& view) override;
    void link_clicked(CtTextView& view, const CtString& link, bool from_wheel) override;
    void clipboard_copy(CtTextView& view) override;
    void clipboard_cut(CtTextView& view) override;
    void clipboard_paste(CtTextView& view) override;
    QMimeData* selection_to_mime(CtTextView& view) override;
    bool mime_dropped(CtTextView& view, const QMimeData* pData) override;
    void text_move(CtTextView& from, CtTextView& to, const std::function<void()>& f_move) override;
    void object_clicked(CtAnchoredWidget* pWidget, Qt::MouseButton button, bool double_click, const QPoint& globalPos) override;
    void object_changed(CtAnchoredWidget* pWidget) override;

    // ---- CtNodeDeletionView
    void onBeforeNodesDeleted(int64_t nextSelectedId) override;
    void onNodesDeleted() override;
    void takeNodes(int64_t topNodeId, SubtreeSnapshot& rSnap, std::vector<int64_t>& rBookmarkedIds) override;
    void onNodesRestored(int64_t topNodeId,
                         const std::vector<int64_t>& bookmarkedIds,
                         const std::vector<int64_t>& visitedIds,
                         size_t visitedIdx) override;

    // ---- the program
    CtSignal<void()>& signal_app_new_instance() { return _signalAppNewInstance; }
    CtSignal<void()>& signal_app_tree_node_copy() { return _signalAppTreeNodeCopy; }
    CtSignal<void()>& signal_app_tree_node_paste() { return _signalAppTreeNodePaste; }
    // The window has been closed, and nothing is left to save
    CtSignal<void()>& signal_closed() { return _signalClosed; }
    void set_apply_for_each_window(std::function<void(const std::function<void(CtMainWin*)>&)> func) { _applyForEachWindow = std::move(func); }
    void apply_for_each_window(const std::function<void(CtMainWin*)>& func);

    // The nodes that were visited, for Go Back and Go Forward
    std::deque<int64_t> _visitedNodes;
    size_t              _visitedNodesIdx{0};
    bool                _navigatingHistory{false};

protected:
    void closeEvent(QCloseEvent* pEvent) override;
    void changeEvent(QEvent* pEvent) override;

private:
    void _on_tree_cursor_changed();
    bool _on_tree_key_press(QKeyEvent* pEvent);
    void _on_node_dropped(const CtTreeIter& movedIter, const CtTreeIter& targetIter, int place, bool shift);
    bool _on_text_key_press(QKeyEvent* pEvent);
    void _add_to_visited(int64_t nodeId);
    void _remember_window_geometry();
    void _ensure_curr_doc_in_recent_docs();
    CtRecentDocRestore _curr_doc_restore() const;
    void _show_document_warnings(const fs::path& filepath);
    void _show_timeline_message(const CtString& message);
    void _build_undo_menu(QMenu* pMenu, bool isUndo);
    void _fill_spell_menu(QMenu* pMenu, CtTextView& view, int start, int end);
    void _build_recent_docs_menu(QMenu* pMenu);
    void _build_zoom_menu(QMenu* pMenu);

    struct CursorPlace {
        const CtTextBuffer* pBuffer{nullptr};
        int revision{0};
        int offset{0};
    };
    CursorPlace  _lastCursorPlace;

    const bool   _no_gui;
    CtAgentServer* _pAgentServer{nullptr};
    CtTmp* const _pCtTmp;

    std::unique_ptr<CtTreeStore>      _uCtTreestore;
    std::unique_ptr<CtProtectedAreas> _uCtProtectedAreas;
    std::unique_ptr<CtCommandBridge>  _uCommandBridge;
    std::unique_ptr<CtStorageControl> _uCtStorage;
    std::unique_ptr<CtActions>        _uCtActions;
    std::unique_ptr<CtOcrScan>        _uOcrScan;
    std::unique_ptr<CtMenu>           _uCtMenu;

    QSplitter*             _pSplitterTree{nullptr};
    QSplitter*             _pSplitterRight{nullptr};
    CtTreeView*            _pTreeView{nullptr};
    CtTreePanel*           _pTreePanel{nullptr}; // has the tree
    CtTextView*            _pTextView{nullptr};
    CtPageFrame*           _pPageFrame{nullptr}; // around the page
    QPointer<CtTextView>   _pActiveCell;
    CtTimelinePanel*       _pTimelinePanel{nullptr};
    CtDrawingOverlay*      _pDrawingOverlay{nullptr};
    CtStatusBar*           _pStatusBar{nullptr};
    CtToolStrip*           _pToolStrip{nullptr};

    bool _userActive{true};
    static inline int s_numWorks{0};
    bool _forceExit{false};
    bool _fileSaveNeeded{false};
    bool _backgroundSaveNeeded{false};
    bool _hasOpenFailed{false};
    static int64_t _new_document_id();
    int64_t _documentId{_new_document_id()};
    bool _is_user_busy(const QWidget* pModalWindow, int numWindows) const;
    fs::path _rescuedAs;
    void _forget_rescued();
    bool     _isSessionEnding{false}; // until the user does something
    void _save_background_changes();
    bool _ask_attached_files_closed();
    bool _file_reload();
    bool _isUpdatingStatusbarInfo{false};
    int  _autoSaveCounter{0};
    CtTreeIter _prevTreeIter;
    struct PagePlace { int cursor; int scroll; };
    std::unordered_map<int64_t, PagePlace> _nodesPlaces;
    std::unordered_set<int64_t>            _nodesEditedSinceLastVisit;
    fs::FileState _fileStateAsked; // of a change of the file by another program that the user has seen
    QTimer _timerAutosave, _timerAutosaveAfterReplay, _timerModTime, _timerStatusbar;

    CtSignal<void()> _signalAppNewInstance, _signalAppTreeNodeCopy, _signalAppTreeNodePaste, _signalClosed;
    std::function<void(const std::function<void(CtMainWin*)>&)> _applyForEachWindow;
};
