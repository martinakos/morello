/*
 * ct_timeline_panel.h
 *
 * Copyright 2026
 * martinakos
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
#include "ct_treestore.h"
#include "ct_types.h"
#include <QWidget>
#include <deque>
#include <optional>
#include <vector>

class CtMainWin;

// The recent actions and visits, the newest first. The consecutive ones on a node are together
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
    void remove_entries_for_node(int64_t nodeId);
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
    // The name and path stored with the newest action on the node; false when none
    bool find_node_name(int64_t nodeId, std::string& name, std::string& path) const;

    bool isReplaying() const { return false; }

    // Offset correction: apply shifts from a new command to all older entries for the same node
    void adjustOffsetsForNode(int64_t nodeId, const std::vector<CtCommand::OffsetShift>& shifts);

    // Update cursor/scroll on the top-level row for a node (navigate-away path)
    void updateCursorScroll(int64_t nodeId, CtFileOffset cursorPos, int scrollPos);

    // The tree is leaving a node: the replay's changes to its buffer are not edits
    void on_node_leaving() {}
    // The tree has switched to another node: a running replay or highlight stops
    void on_node_switched() {}

private:
    // The consecutive actions on one node, the newest first, and the visit that started them
    struct Group {
        int64_t nodeId{0};
        std::vector<CtTimelineEntry> actions;
        std::optional<CtTimelineEntry> visit;
    };
    // From actions newest first
    void _fill_groups(const std::vector<CtTimelineEntry>& entries);
    void _changed();

    CtMainWin* const _pCtMainWin;
    std::deque<Group> _groups;
    // the timeline itself is opening a node: not a visit
    bool _selectingNode{false};
};
