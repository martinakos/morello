/*
 * ct_timeline_panel.h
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

#pragma once

#include "ct_command.h"
#include "ct_drawing_types.h"
#include "ct_node_content.h"
#include "ct_treestore.h"
#include "ct_types.h"
#include <QAbstractItemModel>
#include <QPersistentModelIndex>
#include <QTimer>
#include <QTreeView>
#include <QWidget>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <vector>

class CtMainWin;
class CtTextView;

// The recent actions and visits, the newest first. The rows at the top are the entries: the
// consecutive actions on one node, and the visit that started them. Below each one, its actions
class CtTimelineModel : public QAbstractItemModel
{
    Q_OBJECT
public:
    enum Column { ColIcon, ColNode, ColOperation, ColTime, NUM_COLUMNS };
    struct Group {
        int64_t nodeId{0};
        std::vector<CtTimelineEntry> actions; // the newest first
        std::optional<CtTimelineEntry> visit;
        int64_t serial{0};                    // one less than the entry below
    };
    explicit CtTimelineModel(CtMainWin* pCtMainWin, QObject* pParent) : QAbstractItemModel{pParent}, _pCtMainWin{pCtMainWin} {}

    const std::deque<Group>& groups() const { return _groups; }
    // All of them must be changed through these, so that the list is right
    void add_group(int64_t nodeId, const std::optional<CtTimelineEntry>& visit);
    void add_action(const CtTimelineEntry& entry); // to the newest group
    void replace_newest_action(const CtTimelineEntry& entry);
    // The entry takes the place of the newest ones
    void join_newest_actions(const CtTimelineEntry& entry, size_t numReplaced);
    void set_groups(std::deque<Group>&& groups);
    // For changes in what the rows show, or in data that they do not show
    std::deque<Group>& groups_mut() { return _groups; }
    void update_all_rows();

    bool find_node_name(int64_t nodeId, std::string& name, std::string& path) const;
    // Empty for the row of a group
    const CtTimelineEntry* action_at(const QModelIndex& index) const;
    const Group* group_at(const QModelIndex& index) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override;
    QModelIndex parent(const QModelIndex& index) const override;
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& = {}) const override { return NUM_COLUMNS; }
    QVariant data(const QModelIndex& index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QString _operation_of(const Group& group) const;
    QString _time_text(int64_t timestamp) const;

    CtMainWin* const _pCtMainWin;
    std::deque<Group> _groups;
};

// The list of the timeline. A click on an action shows what it changed, in the page
class CtTimelinePanel : public QWidget
{
    Q_OBJECT
public:
    explicit CtTimelinePanel(CtMainWin* pCtMainWin);

    void add_entry(const CtTimelineEntry& entry);
    // The user opened a node: an entry for it on top, when visits are shown and the
    // newest entry is on another node
    void add_visit(const CtTreeIter& visitedIter);
    // Action type of the saved entry that records a visit
    static constexpr const char* VISIT_ACTION_TYPE{"VIS"};
    // Something was done inside a password protected area: only that is recorded, on the
    // root of the area, once for each stay in it
    void add_protected_entry(int64_t areaId);
    static constexpr const char* PROTECTED_ACTION_TYPE{"PRT"};
    // Replaces the entries on nodes that are now inside a password protected area
    void hide_protected_content();
    void clear();

    std::vector<CtTimelineEntry> get_all_entries() const;
    void load_entries(const std::vector<CtTimelineEntry>& entries);

    void refresh_names();
    void update_show_icons();
    // The text, the columns and the icons get the size of the config
    void apply_zoom();
    static int normal_font_size();
    // The name and path stored with the newest action on the node; false when none
    bool find_node_name(int64_t nodeId, std::string& name, std::string& path) const { return _pModel->find_node_name(nodeId, name, path); }

    // Also while the place of an action is highlighted
    bool isReplaying() const { return _timer.isActive(); }
    // The page is again as it was before the replay
    void stop_replay();

    QTreeView& getTreeView() { return *_pTreeView; }
    CtTimelineModel& getModel() { return *_pModel; }

    // Offset correction: apply shifts from a new command to all older entries for the same node
    void adjustOffsetsForNode(int64_t nodeId, const std::vector<CtCommand::OffsetShift>& shifts);

    // Update cursor/scroll on the top-level row for a node (navigate-away path)
    void updateCursorScroll(int64_t nodeId, CtFileOffset cursorPos, int scrollPos);

    // The tree is leaving a node: the replay's changes to its buffer are not edits
    void on_node_leaving();
    // The tree has switched to another node: a running replay or highlight stops
    void on_node_switched();

    // What a click on a row does
    void activate_row(const QModelIndex& index);

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    struct ReplayState {
        enum class Kind { None, Text, Drawing, Highlight, Canvas, TreeRow } kind{Kind::None};
        int64_t nodeId{-1};
        int  cycle{0};
        bool showingBefore{true};
        // text
        CtNodeContent restoreContent, beforeContent, afterContent;
        CtTextBufferPtr pBuffer;
        bool bufferWasModified{false};
        int    cursorPos{-1};
        double scrollPos{-1.0};
        double shownScrollPos{-1.0}; // where the page was after the last state was shown
        // drawing
        std::vector<CtDrawingCanvas> restoreCanvases, beforeCanvases, afterCanvases;
        int canvasIdx{-1};
    };

    void _changed();
    void _fill_groups(const std::vector<CtTimelineEntry>& entries); // newest first
    void _unfold_only(int groupRow); // none with -1

    void _open_node(int64_t nodeId);
    bool _select_node(int64_t nodeId);
    void _navigate_to_entry(const CtTimelineEntry& entry);

    // The actions on the node with these types, the newest first, up to the entry. Empty when it is not there
    std::vector<const CtTimelineEntry*> _actions_until(const CtTimelineEntry& entry, const std::set<std::string>& actionTypes) const;
    void _replay_entry(const CtTimelineEntry& entry);
    bool _replay_text(const CtTimelineEntry& entry);
    bool _replay_drawing(const CtTimelineEntry& entry);
    void _highlight_place(const CtTimelineEntry& entry);
    void _flash_canvas(int canvasIdx);
    void _flash_tree_row();
    void _on_timer();
    void _watch_input(bool isWatching);

    void _show_content(const CtNodeContent& content, const CtNodeContent* pOtherState);
    void _show_canvases(const std::vector<CtDrawingCanvas>& canvases, const std::vector<CtDrawingCanvas>* pOtherState);

    void _scroll_to_span(double top, double height);
    void _scroll_to_text(int offset, int length);
    void _scroll_to_canvas(const CtDrawingCanvas& canvas, const CtDrawingCanvas* pOtherCanvas);

    void _highlight_content_change(const CtNodeContent& shown, const CtNodeContent& other);
    void _highlight_canvas_change(const std::vector<CtDrawingCanvas>& shown, const std::vector<CtDrawingCanvas>& other, int canvasIdx);
    // With the scroll offsets of the page added
    std::vector<QRect> _text_range_page_rects(const CtTextView& view, int start, int end) const;
    void _highlight_page_rects(std::vector<QRect> pageRects);

    CtMainWin* const _pCtMainWin;
    QTreeView*       _pTreeView{nullptr};
    CtTimelineModel* _pModel{nullptr};
    QTimer           _timer;
    bool             _isWatchingInput{false};
    double           _zoom{1.0};
    ReplayState      _replay;
    // the timeline itself is opening a node: not a visit
    bool _selectingNode{false};
};
