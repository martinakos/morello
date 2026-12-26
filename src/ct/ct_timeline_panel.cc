/*
 * ct_timeline_panel.cc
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

#include "ct_timeline_panel.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_storage_control.h"
#include <algorithm>
#include <ctime>

CtTimelinePanel::CtTimelinePanel(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
{
}

void CtTimelinePanel::_changed()
{
    if (auto* pStorage = _pCtMainWin->get_ct_storage()) pStorage->pending_edit_db_timeline();
}

void CtTimelinePanel::add_entry(const CtTimelineEntry& entry)
{
    // newest on top; the action joins the newest entry when that is on the same node,
    // otherwise it starts a new entry
    if (_groups.empty() or _groups.front().nodeId != entry.nodeId) _groups.push_front(Group{entry.nodeId, {}, {}});
    std::vector<CtTimelineEntry>& actions = _groups.front().actions;
    actions.insert(actions.begin(), entry);
    _changed();
}

void CtTimelinePanel::add_visit(const CtTreeIter& visitedIter)
{
    const CtConfig* pConfig = _pCtMainWin->get_ct_config();
    if (not pConfig->timelineEnabled or not pConfig->timelineShowVisits or _selectingNode or not visitedIter) return;
    // inside a password protected area the visit is to its root: the names below it are protected
    const int64_t areaId = _pCtMainWin->get_protected_areas().enclosing_area_id(visitedIter);
    const CtTreeIter treeIter = 0 == areaId ? visitedIter : _pCtMainWin->get_tree_store().get_node_from_node_id(areaId);
    if (not _groups.empty() and _groups.front().nodeId == treeIter.get_node_id()) return;

    CtTimelineEntry visit;
    visit.nodeId = treeIter.get_node_id();
    visit.timestamp = std::time(nullptr);
    visit.useDay = pConfig->timelineUseDay;
    visit.actionType = VISIT_ACTION_TYPE;
    visit.actionDescription = _("Visited");
    visit.nodeName = treeIter.get_node_name();
    visit.nodePath = CtMiscUtil::get_node_hierarchical_name(treeIter, " / ", false/*for_filename*/);
    _groups.push_front(Group{visit.nodeId, {}, visit});
    _changed();
}

void CtTimelinePanel::updateCursorScroll(const int64_t nodeId, const CtFileOffset cursorPos, const int scrollPos)
{
    // the newest entry of the node is the one navigation returns to
    for (Group& group : _groups) {
        if (group.nodeId == nodeId and not group.actions.empty()) {
            group.actions.front().cursorPos = cursorPos;
            group.actions.front().scrollPos = scrollPos;
            return;
        }
    }
}

void CtTimelinePanel::remove_entries_for_node(const int64_t nodeId)
{
    std::vector<CtTimelineEntry> entries = get_all_entries();
    const auto newEnd = std::remove_if(entries.begin(), entries.end(), [nodeId](const CtTimelineEntry& entry) { return entry.nodeId == nodeId; });
    if (entries.end() == newEnd) return;
    entries.erase(newEnd, entries.end());
    // built again, so that the entries before and after the ones removed join
    // when they are on the same node
    _fill_groups(entries);
    _changed();
}

void CtTimelinePanel::add_protected_entry(const int64_t areaId)
{
    CtTimelineEntry entry = _pCtMainWin->get_protected_areas().protected_timeline_entry(areaId);
    entry.timestamp = std::time(nullptr);
    entry.useDay = _pCtMainWin->get_ct_config()->timelineUseDay;
    if (entry.nodeName.empty()) (void)find_node_name(areaId, entry.nodeName, entry.nodePath);

    if (not _groups.empty() and _groups.front().nodeId == areaId and not _groups.front().actions.empty() and
        PROTECTED_ACTION_TYPE == _groups.front().actions.front().actionType)
    {
        _groups.front().actions.front() = entry; // the time of the last change
        _changed();
        return;
    }
    add_entry(entry);
}

void CtTimelinePanel::hide_protected_content()
{
    std::vector<CtTimelineEntry> entries = get_all_entries();
    if (not _pCtMainWin->get_protected_areas().hide_timeline_content(entries)) return;
    _fill_groups(entries);
    _changed();
}

void CtTimelinePanel::clear()
{
    _groups.clear();
    _changed();
}

std::vector<CtTimelineEntry> CtTimelinePanel::get_all_entries() const
{
    // newest first: the actions of each entry, then the visit that started it
    std::vector<CtTimelineEntry> entries;
    for (const Group& group : _groups) {
        entries.insert(entries.end(), group.actions.begin(), group.actions.end());
        if (group.visit) entries.push_back(*group.visit);
    }
    return entries;
}

void CtTimelinePanel::load_entries(const std::vector<CtTimelineEntry>& entries)
{
    // Prune by use-day if configured
    const int currentUseDay = _pCtMainWin->get_ct_config()->timelineUseDay;
    const int maxUseDays = _pCtMainWin->get_ct_config()->timelineMaxUseDays;

    // newest first; files written when entries were grouped by node are not in time order
    std::vector<CtTimelineEntry> sorted = entries;
    std::stable_sort(sorted.begin(), sorted.end(), [](const CtTimelineEntry& a, const CtTimelineEntry& b) {
        return a.timestamp > b.timestamp;
    });
    std::vector<CtTimelineEntry> kept;
    for (const CtTimelineEntry& entry : sorted) {
        if (maxUseDays > 0 and currentUseDay - entry.useDay > maxUseDays) continue;
        kept.push_back(entry);
    }
    _fill_groups(kept);
}

void CtTimelinePanel::_fill_groups(const std::vector<CtTimelineEntry>& entries)
{
    _groups.clear();
    // newest first, so the visit that started an entry comes after its actions:
    // older entries go in another entry
    for (const CtTimelineEntry& entry : entries) {
        if (_groups.empty() or _groups.back().visit or _groups.back().nodeId != entry.nodeId) {
            _groups.push_back(Group{entry.nodeId, {}, {}});
        }
        if (VISIT_ACTION_TYPE == entry.actionType) _groups.back().visit = entry;
        else _groups.back().actions.push_back(entry);
    }
}

void CtTimelinePanel::refresh_names()
{
    for (Group& group : _groups) {
        // the actions of a node still there keep its current name and path, which then
        // show if it is deleted
        const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(group.nodeId);
        if (not treeIter) continue;
        const std::string name = treeIter.get_node_name();
        const std::string path = CtMiscUtil::get_node_hierarchical_name(treeIter, " / ", false/*for_filename*/);
        const auto f_set = [&](CtTimelineEntry& entry) { entry.nodeName = name; entry.nodePath = path; };
        for (CtTimelineEntry& entry : group.actions) f_set(entry);
        if (group.visit) f_set(*group.visit);
    }
}

bool CtTimelinePanel::find_node_name(const int64_t nodeId, std::string& name, std::string& path) const
{
    for (const Group& group : _groups) {
        if (group.nodeId != nodeId) continue;
        const auto f_found = [&](const CtTimelineEntry& entry) {
            if (entry.nodeName.empty()) return false;
            name = entry.nodeName;
            path = entry.nodePath;
            return true;
        };
        for (const CtTimelineEntry& entry : group.actions) if (f_found(entry)) return true;
        if (group.visit and f_found(*group.visit)) return true;
    }
    return false;
}

void CtTimelinePanel::adjustOffsetsForNode(const int64_t nodeId, const std::vector<CtCommand::OffsetShift>& shifts)
{
    if (shifts.empty()) return;
    for (Group& group : _groups) {
        if (group.nodeId != nodeId) continue;
        for (CtTimelineEntry& entry : group.actions) {
            entry.regionOffset = CtFileOffset{CtCommand::applyOffsetShifts(entry.regionOffset.value, shifts)};
        }
    }
}
