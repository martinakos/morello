/*
 * ct_actions_tree.cc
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
#include "ct_command_bridge.h"
#include "ct_clipboard.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_node_commands.h"
#include "ct_storage_control.h"
#include "ct_text_view.h"
#include "ct_timeline_panel.h"
#include "ct_tree_view.h"
#include <algorithm>
#include <ctime>

namespace {

int64_t node_id_or_root(const CtTreeIter& treeIter)
{
    return treeIter ? treeIter.get_node_id() : 0;
}

void for_each_in_subtree(const CtTreeIter& treeIter, const std::function<void(const CtTreeIter&, int /*level*/)>& func, const int level = 0)
{
    func(treeIter, level);
    for (CtTreeIter childIter = treeIter.first_child(); childIter; ++childIter) for_each_in_subtree(childIter, func, level + 1);
}

int num_children(const CtDocumentModel& model, const int64_t parentId)
{
    const auto parent = model.getNodeById(parentId);
    return parent ? static_cast<int>(parent->getChildren().size()) : 0;
}

void show_unreadable(const CtString& nodeName, CtMainWin* pCtMainWin)
{
    CtDialogs::error_dialog(str::format(_("Failed to retrieve the content of the node '%s'"), nodeName), *pCtMainWin);
}

} // namespace

// ---- New nodes

void CtActions::node_child_add()
{
    if (_is_there_selected_node_or_error()) (void)_node_add(true/*add_as_child*/);
}

void CtActions::node_duplicate()
{
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (not _node_copy_protected_check(currIter, currIter.parent(), false/*withSubnodes*/)) return;
    (void)_node_duplicate(currIter, nullptr, true/*select_new*/);
}

int64_t CtActions::node_duplicate_cli(const int64_t source_node_id, const CtString* pNewName)
{
    const CtTreeIter sourceIter = _pCtMainWin->get_tree_store().get_node_from_node_id(source_node_id);
    return sourceIter ? node_id_or_root(_node_duplicate(sourceIter, pNewName, false/*select_new*/)) : 0;
}

CtTreeIter CtActions::_node_duplicate(const CtTreeIter& sourceIter, const CtString* pNewName, const bool select_new)
{
    if (not _pCtMainWin->unlock_for_action(sourceIter)) return {}; // the copy would be empty
    CtNodeData nodeData = _pCtMainWin->get_tree_store().get_node_data(sourceIter, true/*loadTextBuffer*/);
    if (not nodeData.pTextBuffer) {
        show_unreadable(nodeData.name, _pCtMainWin);
        return {};
    }
    if (pNewName) nodeData.name = *pNewName;
    return _node_add_with_data(sourceIter, nodeData, false/*add_as_child*/, select_new);
}

CtTreeIter CtActions::_node_add(const bool add_as_child)
{
    if (_in_action) return {};
    _in_action = true;
    const auto on_scope_exit = scope_guard([this](void*) { _in_action = false; });
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (add_as_child and not _pCtMainWin->unlock_for_action(currIter)) return {};
    CtNodeData nodeData{};
    nodeData.lineWrap = _pCtConfig->newNodeLineWrap;
    const int depth = currIter ? currIter.get_depth() + (add_as_child ? 1 : 0) : 0;
    if (not CtDialogs::node_prop_dialog(add_as_child ? _("New Child Node Properties") : _("New Node Properties"), add_as_child ? _("Add Subnode") : _("Add Node"),
                                        _pCtMainWin, nodeData, depth, _pCtMainWin->get_tree_store().get_used_tags()))
    {
        return {};
    }
    return _node_add_with_data(_pCtMainWin->curr_tree_iter(), nodeData, add_as_child);
}

CtTreeIter CtActions::_node_add_with_data(const CtTreeIter& curr_iter, CtNodeData& nodeData, const bool add_as_child, const bool select_new)
{
    if (add_as_child and not _pCtMainWin->unlock_for_action(curr_iter)) return {};
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    CtDocumentModel* pModel = bridge.getDocumentModel().get();

    nodeData.nodeId = treeStore.node_id_get();
    nodeData.tsCreation = std::time(nullptr);
    nodeData.tsLastSave = nodeData.tsCreation;

    int64_t parentId{0};
    int position{0};
    if (add_as_child or not curr_iter) {
        parentId = node_id_or_root(curr_iter);
        position = num_children(*pModel, parentId);
    }
    else {
        parentId = node_id_or_root(curr_iter.parent());
        position = curr_iter.get_position() + 1;
    }
    const CtNodeContent content = nodeData.pTextBuffer ? buildContentFromBuffer(nodeData.pTextBuffer) : CtNodeContent{};
    bridge.pushNodeCommand(std::make_unique<AddNodeCommand>(pModel, nodeData.nodeId, parentId, position,
                                                            static_cast<const CtNodeProps&>(nodeData), content, nodeData.drawingCanvases));

    const CtTreeIter nodeIter = treeStore.get_node_from_node_id(nodeData.nodeId);
    if (not nodeIter) return {};
    treeStore.nodes_sequences_fix(nodeIter.parent(), false/*process_children*/);
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::None, false/*new_machine_state*/, &nodeIter);
    if (select_new) {
        _pCtMainWin->get_tree_view().set_cursor_safe(nodeIter);
        _pCtMainWin->get_text_view().setFocus();
    }
    return nodeIter;
}

CtTreeIter CtActions::node_child_exist_or_create(const CtTreeIter& parentIter, const std::string& nodeName)
{
    for (CtTreeIter childIter = parentIter ? parentIter.first_child() : _pCtMainWin->get_tree_store().get_iter_first(); childIter; ++childIter) {
        if (childIter.get_node_name() == CtString{nodeName}) {
            _pCtMainWin->get_tree_view().set_cursor_safe(childIter);
            return childIter;
        }
    }
    CtNodeData nodeData{};
    nodeData.name = nodeName;
    nodeData.lineWrap = _pCtConfig->newNodeLineWrap;
    return _node_add_with_data(parentIter, nodeData, true/*add_as_child*/);
}

// ---- Copies of a node with the ones below it, also from another window

void CtActions::node_subnodes_copy()
{
    if (_is_there_selected_node_or_error()) _pCtMainWin->signal_app_tree_node_copy().emit();
}

void CtActions::node_subnodes_paste()
{
    CT_ONE_ACTION_AT_A_TIME();
    _pCtMainWin->signal_app_tree_node_paste().emit();
}

void CtActions::node_subnodes_duplicate()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (_is_there_selected_node_or_error()) node_subnodes_paste2(_pCtMainWin->curr_tree_iter(), _pCtMainWin);
}

void CtActions::node_subnodes_paste2(const CtTreeIter& other_ct_tree_iter, CtMainWin* pWinToCopyFrom)
{
    const CtTreeIter besideIter = _pCtMainWin->curr_tree_iter();
    if (not _node_copy_protected_check(other_ct_tree_iter, besideIter ? besideIter.parent() : CtTreeIter{}, true/*withSubnodes*/, pWinToCopyFrom)) return;
    // What is in a locked area would be missing in the copy
    std::vector<int64_t> lockedIds;
    for_each_in_subtree(other_ct_tree_iter, [&](const CtTreeIter& treeIter, int) {
        if (pWinToCopyFrom->get_protected_areas().is_locked(treeIter.get_node_id())) lockedIds.push_back(treeIter.get_node_id());
    });
    for (const int64_t nodeId : lockedIds) {
        if (not pWinToCopyFrom->unlock_for_action(pWinToCopyFrom->get_tree_store().get_node_from_node_id(nodeId))) return;
    }
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    CtDocumentModel* pModel = bridge.getDocumentModel().get();

    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    const int64_t topParentId = currIter ? node_id_or_root(currIter.parent()) : 0;
    const int topPosition = currIter ? currIter.get_position() + 1 : num_children(*pModel, 0);

    // One command for all the nodes. The numbers are given here, because no node is in the
    // tree until the command runs
    auto compound = std::make_unique<CompoundCommand>("[" + std::to_string(other_ct_tree_iter.get_node_id()) + "] Duplicate node");
    const int64_t topNodeId = treeStore.node_id_get();
    int64_t nextNodeId = topNodeId;
    std::function<bool(const CtTreeIter&, int64_t, int)> f_add;
    f_add = [&](const CtTreeIter& sourceIter, const int64_t parentId, const int position) {
        CtNodeData nodeData = pWinToCopyFrom->get_tree_store().get_node_data(sourceIter, true/*loadTextBuffer*/);
        if (not nodeData.pTextBuffer) {
            show_unreadable(nodeData.name, _pCtMainWin);
            return false;
        }
        nodeData.nodeId = nextNodeId++;
        nodeData.tsCreation = std::time(nullptr);
        nodeData.tsLastSave = nodeData.tsCreation;
        const CtNodeContent content = buildContentFromBuffer(nodeData.pTextBuffer);
        compound->addCommand(std::make_unique<AddNodeCommand>(pModel, nodeData.nodeId, parentId, position,
                                                              static_cast<const CtNodeProps&>(nodeData), content, nodeData.drawingCanvases));
        int childPosition{0};
        for (CtTreeIter childIter = sourceIter.first_child(); childIter; ++childIter) {
            if (not f_add(childIter, nodeData.nodeId, childPosition++)) return false;
        }
        return true;
    };
    if (not f_add(other_ct_tree_iter, topParentId, topPosition)) return;
    bridge.pushNodeCommand(std::move(compound));

    if (const CtTreeIter topIter = treeStore.get_node_from_node_id(topNodeId)) {
        treeStore.nodes_sequences_fix(topIter.parent(), true/*process_children*/);
        _pCtMainWin->get_tree_view().set_cursor_safe(topIter);
    }
    _pCtMainWin->get_text_view().setFocus();
}

// ---- Changes of a node

void CtActions::tree_browse_tags()
{
    if (not CtDialogs::get_no_gui()) CtDialogs::tags_window(_pCtMainWin);
}

void CtActions::node_edit()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    CtNodeData nodeData = treeStore.get_node_data(treeIter, false/*loadTextBuffer*/);
    if (not CtDialogs::node_prop_dialog(_("Node Properties"), _("Save"), _pCtMainWin, nodeData, treeIter.get_depth(), treeStore.get_used_tags())) return;
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    bridge.pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), treeIter.get_node_id(),
                                                                       nodePropsFromIter(treeIter), static_cast<const CtNodeProps&>(nodeData)));
    _pCtMainWin->get_text_view().setFocus();
}

void CtActions::node_toggle_read_only()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    const CtNodeProps oldProps = nodePropsFromIter(treeIter);
    CtNodeProps newProps = oldProps;
    newProps.isReadOnly = not oldProps.isReadOnly;
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    bridge.pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), treeIter.get_node_id(), oldProps, newProps));
    _pCtMainWin->get_text_view().setFocus();
}

void CtActions::node_toggle_line_wrap()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    const CtNodeProps oldProps = nodePropsFromIter(treeIter);
    CtNodeProps newProps = oldProps;
    newProps.lineWrap = not oldProps.lineWrap;
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    bridge.pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), treeIter.get_node_id(), oldProps, newProps));
}

void CtActions::node_delete()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();

    // Deleting a locked area would throw away content nobody can see, and the
    // question below could not even name the nodes it is about to remove
    if (_pCtMainWin->get_protected_areas().is_locked(currIter.get_node_id())) {
        CtDialogs::error_dialog(CtString{_("This Password Protected Area is Locked.")} + "\n\n" +
                                _("Unlock it first, so that you can see what would be deleted."), *_pCtMainWin);
        return;
    }
    if (not _is_curr_node_not_read_only_or_error()) return;

    CtString names;
    size_t count{0u};
    CtString lockedNames;
    size_t numLocked{0u};
    for_each_in_subtree(currIter, [&](const CtTreeIter& treeIter, const int level) {
        if (_pCtMainWin->get_protected_areas().is_locked(treeIter.get_node_id())) {
            ++numLocked;
            if (numLocked <= 16u) lockedNames += CtString{"\n"} + CtString{_pCtConfig->charsListbul[0]} + " " + treeIter.get_node_name();
            else if (17u == numLocked) lockedNames += "\n...";
        }
        ++count;
        if (count <= 16u) {
            names += CtString{"\n"} + str::repeat(" ", level * 3) + CtString{_pCtConfig->charsListbul[0]} + " " + treeIter.get_node_name();
        }
        else if (17u == count) {
            names += "\n...";
        }
    });
    CtString message = str::no_markup(str::format(_("Are you sure to <b>Delete the node '%s'?</b>"), currIter.get_node_name()));
    if (count > 1u) message += CtString{"\n\n"} + str::no_markup(_("The node <b>has Children, they will be Deleted too!</b>")) + names;
    // How many there are is not known without the password
    if (numLocked > 0u) message += CtString{"\n\n"} + _("These Password Protected Areas are Locked. The nodes that are hidden in them will be Deleted too:") + lockedNames;
    if (not CtDialogs::question_dialog(message, *_pCtMainWin)) return;

    if (std::unique_ptr<CtCommand> pCommand = node_delete_build_command(currIter)) {
        _pCtMainWin->get_command_bridge()->pushNodeCommand(std::move(pCommand));
        _pCtMainWin->get_timeline_panel()->refresh_names();
    }
}

bool CtActions::node_delete_snapshot(const CtTreeIter& topCtIter, SubtreeSnapshot& rSnap, std::vector<int64_t>& rBookmarkedIds)
{
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    CtDocumentModel* pModel = _pCtMainWin->get_command_bridge()->getDocumentModel().get();

    // What is deleted comes from the pages, that have the changes that were not saved
    SubtreeSnapshot snap;
    std::vector<int64_t> bookmarkedIds;
    bool isUnreadable{false};
    for_each_in_subtree(topCtIter, [&](const CtTreeIter& treeIter, int) {
        if (isUnreadable) return;
        const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
        if (not pBuffer) {
            // undo would bring it back as an empty page
            isUnreadable = true;
            show_unreadable(treeIter.get_node_name(), _pCtMainWin);
            return;
        }
        SubtreeSnapshot::Entry entry;
        entry.nodeId = treeIter.get_node_id();
        entry.parentId = node_id_or_root(treeIter.parent());
        entry.sequence = treeIter.get_node_sequence();
        entry.position = treeIter.get_position();
        entry.props = nodePropsFromIter(treeIter);
        entry.content = buildContentFromBuffer(pBuffer);
        entry.drawingCanvases = treeIter.get_drawing_canvases();
        if (const auto node = pModel->getNodeById(entry.nodeId)) node->setContent(entry.content);
        if (treeStore.is_node_bookmarked(entry.nodeId)) bookmarkedIds.push_back(entry.nodeId);
        snap.entries.push_back(std::move(entry));
    });
    if (isUnreadable) return false;
    CtString error;
    if (not _pCtMainWin->get_protected_areas().seal_changes_below(topCtIter, error)) {
        CtDialogs::error_dialog(error, *_pCtMainWin);
        return false;
    }
    rSnap = std::move(snap);
    rBookmarkedIds = std::move(bookmarkedIds);
    return true;
}

std::unique_ptr<CtCommand> CtActions::node_delete_build_command(const CtTreeIter& topCtIter)
{
    CtDocumentModel* pModel = _pCtMainWin->get_command_bridge()->getDocumentModel().get();
    SubtreeSnapshot snap;
    std::vector<int64_t> bookmarkedIds;
    if (not node_delete_snapshot(topCtIter, snap, bookmarkedIds)) return {};
    std::set<int64_t> nodeIdsToRemove;
    for (const SubtreeSnapshot::Entry& entry : snap.entries) nodeIdsToRemove.insert(entry.nodeId);

    // The selection stays when it is somewhere else, or it goes to a neighbour
    int64_t nextSelectedId{-1};
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (currIter and 0u == nodeIdsToRemove.count(currIter.get_node_id())) {
        nextSelectedId = currIter.get_node_id();
    }
    else {
        CtTreeIter nextIter = topCtIter;
        --nextIter;
        if (not nextIter) { nextIter = topCtIter; ++nextIter; }
        if (not nextIter) nextIter = topCtIter.parent();
        if (nextIter) nextSelectedId = nextIter.get_node_id();
    }
    return std::make_unique<DeleteNodeCommand>(pModel, _pCtMainWin, snap, std::move(bookmarkedIds),
                                               std::vector<int64_t>(_pCtMainWin->_visitedNodes.begin(), _pCtMainWin->_visitedNodes.end()),
                                               _pCtMainWin->_visitedNodesIdx, nextSelectedId);
}

// ---- Moves

bool CtActions::_node_copy_protected_check(const CtTreeIter& sourceIter, const CtTreeIter& father_iter, const bool withSubnodes, CtMainWin* pSourceWin/*= nullptr*/)
{
    if (father_iter and 0 != _pCtMainWin->get_protected_areas().enclosing_area_id(father_iter)) return true;
    const CtProtectedAreas& areas = (pSourceWin ? pSourceWin : _pCtMainWin)->get_protected_areas();
    bool isProtected = 0 != areas.enclosing_area_id(sourceIter);
    if (withSubnodes) for_each_in_subtree(sourceIter, [&](const CtTreeIter& treeIter, int) { isProtected = isProtected or areas.is_protected_root(treeIter.get_node_id()); });
    return not isProtected or _pCtMainWin->confirm_copy_out_of_area();
}

// A move that crosses the border of a password protected area changes whether the node is encrypted
bool CtActions::_node_move_protected_check(const CtTreeIter& iter_to_move, const CtTreeIter& father_iter)
{
    const CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    if (not areas.has_any()) return true;
    const int64_t sourceAreaId = areas.enclosing_area_id(iter_to_move);
    const int64_t targetAreaId = father_iter ? areas.enclosing_area_id(father_iter) : 0;
    if (sourceAreaId == targetAreaId) return true;
    if (0 != targetAreaId) {
        bool hasArea{false};
        for_each_in_subtree(iter_to_move, [&](const CtTreeIter& treeIter, int) { hasArea = hasArea or areas.is_protected_root(treeIter.get_node_id()); });
        if (hasArea) {
            CtDialogs::error_dialog(_("A password protected area cannot contain another one."), *_pCtMainWin);
            return false;
        }
        return _pCtMainWin->unlock_for_action(_pCtMainWin->get_tree_store().get_node_from_node_id(targetAreaId));
    }
    // The root of an area takes it along
    if (areas.is_protected_root(iter_to_move.get_node_id())) return true;
    return _pCtMainWin->confirm_move_out_of_area();
}

void CtActions::node_move_after(const CtTreeIter& iter_to_move,
                                const CtTreeIter& father_iter,
                                const CtTreeIter& brother_iter,
                                const bool set_first,
                                const bool keep_focus)
{
    if (not _node_move_protected_check(iter_to_move, father_iter)) return;
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    CtDocumentModel* pModel = bridge.getDocumentModel().get();
    const int64_t nodeId = iter_to_move.get_node_id();
    const int64_t oldParentId = node_id_or_root(iter_to_move.parent());
    const int64_t newParentId = node_id_or_root(father_iter);
    const int oldPosition = iter_to_move.get_position();
    const bool sameParent = oldParentId == newParentId;

    // The position once the node is out of the old place
    int newPosition{0};
    if (brother_iter) {
        const int brotherPosition = brother_iter.get_position();
        newPosition = (sameParent and oldPosition < brotherPosition) ? brotherPosition : brotherPosition + 1;
    }
    else if (not set_first) {
        newPosition = std::max(0, num_children(*pModel, newParentId) - (sameParent ? 1 : 0));
    }
    if (sameParent and newPosition == oldPosition) return;

    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    bridge.pushNodeCommand(std::make_unique<MoveNodeCommand>(pModel, nodeId, oldParentId, oldPosition, newParentId, newPosition));
    if (keep_focus and currIter) _pCtMainWin->get_tree_view().set_cursor_safe(currIter);
}

void CtActions::node_up()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    CtTreeIter brotherIter = currIter;
    --brotherIter;
    if (not brotherIter) return;
    --brotherIter;
    node_move_after(currIter, currIter.parent(), brotherIter, true/*set_first*/);
}

void CtActions::node_down()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    CtTreeIter brotherIter = currIter;
    ++brotherIter;
    if (brotherIter) node_move_after(currIter, currIter.parent(), brotherIter);
}

void CtActions::node_right()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    CtTreeIter prevIter = currIter;
    --prevIter;
    if (prevIter) node_move_after(currIter, prevIter);
}

void CtActions::node_left()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    const CtTreeIter fatherIter = currIter.parent();
    if (fatherIter) node_move_after(currIter, fatherIter.parent(), fatherIter);
}

void CtActions::node_change_father()
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter fatherIter = CtDialogs::choose_node_dialog(_pCtMainWin, _("Select the New Parent"), _pCtMainWin->curr_tree_iter());
    if (fatherIter) _node_change_father_to(fatherIter);
}

void CtActions::move_to_parent(const CtString& targetNodeName)
{
    CT_ONE_ACTION_AT_A_TIME();
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter fatherIter = _pCtMainWin->get_tree_store().get_node_from_node_name(targetNodeName);
    if (fatherIter) _node_change_father_to(fatherIter);
    else CtDialogs::error_dialog(str::format(_("Node '%s' not found"), targetNodeName), *_pCtMainWin);
}

void CtActions::_node_change_father_to(const CtTreeIter& father_iter)
{
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (currIter == father_iter) {
        CtDialogs::error_dialog(_("The new parent can't be the very node to move!"), *_pCtMainWin);
        return;
    }
    if (currIter.parent() == father_iter) {
        CtDialogs::info_dialog(_("The new chosen parent is still the old parent!"), *_pCtMainWin);
        return;
    }
    for (CtTreeIter aboveIter = father_iter.parent(); aboveIter; aboveIter = aboveIter.parent()) {
        if (aboveIter == currIter) {
            CtDialogs::error_dialog(_("The new parent can't be one of his children!"), *_pCtMainWin);
            return;
        }
    }
    node_move_after(currIter, father_iter);
}

void CtActions::_sort(const bool whole_tree, const bool ascending)
{
    CT_ONE_ACTION_AT_A_TIME();
    if (whole_tree ? not _is_tree_not_empty_or_error() : not _is_there_selected_node_or_error()) return;
    CtDocumentModel::ChildrenOrder oldOrder, newOrder;
    std::function<void(int64_t, CtTreeIter)> f_sort;
    f_sort = [&](const int64_t parentId, CtTreeIter treeIter) {
        std::vector<int64_t> ids;
        std::vector<std::pair<CtString, int64_t>> names;
        for (; treeIter; ++treeIter) {
            ids.push_back(treeIter.get_node_id());
            names.emplace_back(treeIter.get_node_name().lowercase(), ids.back());
            if (whole_tree) f_sort(ids.back(), treeIter.first_child());
        }
        std::stable_sort(names.begin(), names.end(), [ascending](const auto& left, const auto& right) {
            const int compared = CtStrUtil::natural_compare(left.first, right.first);
            return ascending ? compared < 0 : compared > 0;
        });
        std::vector<int64_t> sortedIds;
        for (const auto& [name, nodeId] : names) sortedIds.push_back(nodeId);
        if (sortedIds == ids) return;
        oldOrder[parentId] = std::move(ids);
        newOrder[parentId] = std::move(sortedIds);
    };
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    const CtTreeIter fatherIter = (whole_tree or not currIter) ? CtTreeIter{} : currIter.parent();
    f_sort(node_id_or_root(fatherIter), fatherIter ? fatherIter.first_child() : _pCtMainWin->get_tree_store().get_iter_first());
    if (newOrder.empty()) return;
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    bridge.pushNodeCommand(std::make_unique<SortNodesCommand>(bridge.getDocumentModel().get(), node_id_or_root(currIter),
                                                              std::move(oldOrder), std::move(newOrder)));
}

// ---- The visited nodes

void CtActions::_node_go(const int step)
{
    auto& visited = _pCtMainWin->_visitedNodes;
    auto& index = _pCtMainWin->_visitedNodesIdx;
    if (visited.empty() or (step < 0 and 0u == index) or (step > 0 and index + 1u >= visited.size())) return;
    index = step < 0 ? index - 1u : index + 1u;
    _pCtMainWin->_navigatingHistory = true;
    const auto on_exit = scope_guard([this](void*) { _pCtMainWin->_navigatingHistory = false; });
    if (const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(visited[index])) {
        _pCtMainWin->get_tree_view().set_cursor_safe(treeIter);
        _pCtMainWin->get_tree_view().scrollTo(_pCtMainWin->get_tree_store().to_index(treeIter), QAbstractItemView::PositionAtCenter);
    }
}

// ---- The tree

void CtActions::tree_info()
{
    if (not _is_tree_not_empty_or_error()) return;
    CtSummaryInfo summaryInfo{};
    if (_pCtMainWin->get_tree_store().populate_summary_info(summaryInfo)) CtDialogs::summary_info_dialog(_pCtMainWin, summaryInfo);
}

// ---- Password protected areas

void CtActions::node_protect()
{
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    if (areas.is_protected_root(treeIter.get_node_id())) {
        CtDialogs::error_dialog(_("This node is already password protected."), *_pCtMainWin);
        return;
    }
    if (0 != areas.enclosing_area_id(treeIter)) {
        CtDialogs::error_dialog(_("This node is already inside a password protected area."), *_pCtMainWin);
        return;
    }
    const CtString password = CtDialogs::new_area_password_dialog(treeIter.get_node_name(), *_pCtMainWin);
    if (password.empty()) return;
    CtString error;
    if (not areas.protect(treeIter, password, error)) {
        CtDialogs::error_dialog(error, *_pCtMainWin);
        return;
    }
    _pCtMainWin->get_tree_store().update_node_aux_icon(treeIter);
}

void CtActions::node_unprotect()
{
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    const int64_t nodeId = treeIter.get_node_id();
    if (not areas.is_protected_root(nodeId)) {
        CtDialogs::error_dialog(_("This node is not password protected."), *_pCtMainWin);
        return;
    }
    if (not CtDialogs::question_dialog(CtString{_("Remove the Password Protection?")} + "\n\n" +
                                       _("This node and its subnodes will no longer be encrypted."), *_pCtMainWin))
    {
        return;
    }
    const CtString password = CtDialogs::ask_area_password_dialog(treeIter.get_node_name(), *_pCtMainWin);
    if (password.empty()) return;
    CtString error;
    if (not areas.unprotect(nodeId, password, error)) {
        CtDialogs::error_dialog(error, *_pCtMainWin);
        return;
    }
    _pCtMainWin->get_tree_store().update_node_aux_icon(treeIter);
}

void CtActions::node_change_password()
{
    if (not _is_there_selected_node_or_error()) return;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    const int64_t nodeId = treeIter.get_node_id();
    if (not areas.is_protected_root(nodeId)) {
        CtDialogs::error_dialog(_("This node is not password protected."), *_pCtMainWin);
        return;
    }
    const CtString oldPassword = CtDialogs::ask_area_password_dialog(treeIter.get_node_name(), *_pCtMainWin);
    if (oldPassword.empty()) return;
    CtString error;
    if (not areas.unlock(nodeId, oldPassword, error)) {
        CtDialogs::error_dialog(error, *_pCtMainWin);
        return;
    }
    const CtString newPassword = CtDialogs::new_area_password_dialog(treeIter.get_node_name(), *_pCtMainWin, false/*isNewArea*/);
    if (newPassword.empty()) return;
    if (not areas.change_password(nodeId, newPassword, error)) {
        CtDialogs::error_dialog(error, *_pCtMainWin);
        return;
    }
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &treeIter);
}

void CtActions::tree_lock_protected_areas()
{
    CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    if (areas.has_any()) areas.lock_all();
    else CtDialogs::info_dialog(_("This document has no password protected areas."), *_pCtMainWin);
}

void CtActions::node_link_to_clipboard()
{
    if (_is_there_selected_node_or_error()) CtClipboard{_pCtMainWin}.node_link_to_clipboard(_pCtMainWin->curr_tree_iter());
}
