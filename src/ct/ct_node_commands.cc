/*
 * ct_node_commands.cc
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

#include "ct_node_commands.h"
#include "ct_logging.h"
#include <algorithm>
#include <stdexcept>

// The commands throw before anything is changed when the nodes are not the ones that they have left

namespace {

std::shared_ptr<CtNodeModel> node_at(const CtDocumentModel& model, const int64_t nodeId, const int64_t parentId)
{
    const auto node = model.getNodeById(nodeId);
    if (!node || !node->getParent() || node->getParent()->getNodeId() != parentId) {
        throw std::runtime_error("node " + std::to_string(nodeId) + " is not below node " + std::to_string(parentId));
    }
    return node;
}

void check_parent(const CtDocumentModel& model, const int64_t parentId)
{
    if (!model.getNodeById(parentId)) throw std::runtime_error("no parent node " + std::to_string(parentId));
}

} // anonymous namespace

// ─── EditNodePropertiesCommand ────────────────────────────────────────────────

EditNodePropertiesCommand::EditNodePropertiesCommand(CtDocumentModel* model,
                                                     int64_t nodeId,
                                                     const CtNodeProps& oldProps,
                                                     const CtNodeProps& newProps)
    : _model(model), _nodeId(nodeId), _oldProps(oldProps), _newProps(newProps)
{}

void EditNodePropertiesCommand::execute()
{
    auto node = _model->getNodeById(_nodeId);
    if (!node) {
        throw std::runtime_error("no node " + std::to_string(_nodeId));
    }
    node->applyProps(_newProps);
    _model->notifyNodePropertiesChanged(_nodeId, _oldProps, _newProps);
}

void EditNodePropertiesCommand::undo()
{
    auto node = _model->getNodeById(_nodeId);
    if (!node) {
        throw std::runtime_error("no node " + std::to_string(_nodeId));
    }
    node->applyProps(_oldProps);
    _model->notifyNodePropertiesChanged(_nodeId, _newProps, _oldProps);
}

std::string EditNodePropertiesCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Edit node properties";
}

// ─── AddNodeCommand ───────────────────────────────────────────────────────────

AddNodeCommand::AddNodeCommand(CtDocumentModel* model,
                               int64_t nodeId,
                               int64_t parentId,
                               int position,
                               const CtNodeProps& props,
                               const CtNodeContent& initialContent,
                               std::vector<CtDrawingCanvas> drawingCanvases)
    : _model(model), _nodeId(nodeId), _parentId(parentId), _position(position),
      _props(props), _initialContent(initialContent),
      _drawingCanvases(std::move(drawingCanvases))
{}

void AddNodeCommand::execute()
{
    check_parent(*_model, _parentId);
    auto node = _model->getNodeById(_nodeId);
    if (node && node->getParent()) throw std::runtime_error("node " + std::to_string(_nodeId) + " is there already");
    if (!node) {
        node = _model->createNode(_nodeId);
        if (!node) throw std::runtime_error("node " + std::to_string(_nodeId) + " cannot be made");
        node->applyProps(_props);
        node->setContent(_initialContent);
        node->getDrawingCanvasesMut() = _drawingCanvases;
    }
    _model->addNode(node, _parentId, _position);
    _model->notifyNodeAdded(_nodeId, _parentId);
}

void AddNodeCommand::undo()
{
    const auto node = node_at(*_model, _nodeId, _parentId);
    if (!node->getChildren().empty()) throw std::runtime_error("there are nodes below node " + std::to_string(_nodeId));
    // The redo brings back what goes away now
    _props = node->captureProps();
    _initialContent = node->getContent();
    _drawingCanvases = node->getDrawingCanvases();
    _model->removeNode(_nodeId);
    _model->notifyNodeDeleted(_nodeId);
}

std::string AddNodeCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Add node";
}

void AddNodeCommand::collectNeededNodeIds(std::set<int64_t>& rNodeIds) const
{
    rNodeIds.insert({_nodeId, _parentId});
    rNodeIds.erase(0); // the root of the tree
}

void AddNodeCommand::collectPlaceChanges(std::vector<CtPlaceChange>& rChanges) const
{
    rChanges.push_back({_nodeId, CtPlaceChange::NOT_IN_TREE, _parentId, -1, _position});
}

// ─── DeleteNodeCommand ────────────────────────────────────────────────────────

DeleteNodeCommand::DeleteNodeCommand(CtDocumentModel* model,
                                     CtNodeDeletionView* pView,
                                     const SubtreeSnapshot& snap,
                                     std::vector<int64_t> bookmarkedIds,
                                     std::vector<int64_t> visitedSnapshot,
                                     size_t visitedIdx,
                                     int64_t nextSelectedId)
    : _model(model), _pView(pView), _snap(snap),
      _bookmarkedIds(std::move(bookmarkedIds)),
      _visitedSnapshot(std::move(visitedSnapshot)),
      _visitedIdx(visitedIdx),
      _nextSelectedId(nextSelectedId)
{}

void DeleteNodeCommand::execute()
{
    if (_snap.entries.empty()) return;
    (void)node_at(*_model, _snap.entries.front().nodeId, _snap.entries.front().parentId);

    // The next node is selected first, so that the view never selects a deleted one
    if (_pView) _pView->onBeforeNodesDeleted(_nextSelectedId);
    _model->removeNodeWithChildren(_snap.entries.front().nodeId); // onNodeDeleted for each node, bottom up
    if (_pView) _pView->onNodesDeleted();
}

void DeleteNodeCommand::redo()
{
    // An area may have been locked or unlocked since then
    if (_pView && !_snap.entries.empty()) _pView->takeNodes(_snap.entries.front().nodeId, _snap, _bookmarkedIds);
    execute();
}

void DeleteNodeCommand::undo()
{
    if (_snap.entries.empty()) return;
    check_parent(*_model, _snap.entries.front().parentId);
    for (const SubtreeSnapshot::Entry& entry : _snap.entries) {
        if (_model->getNodeById(entry.nodeId)) throw std::runtime_error("node " + std::to_string(entry.nodeId) + " is there already");
    }

    _model->restoreSubtree(_snap); // onNodeAdded for each node
    if (_pView) _pView->onNodesRestored(_snap.entries.front().nodeId, _bookmarkedIds, _visitedSnapshot, _visitedIdx);
}

std::string DeleteNodeCommand::getDescription() const
{
    return "[" + std::to_string(_snap.entries.empty() ? -1 : _snap.entries.front().nodeId) + "] Delete node";
}

void DeleteNodeCommand::collectNeededNodeIds(std::set<int64_t>& rNodeIds) const
{
    for (const SubtreeSnapshot::Entry& entry : _snap.entries) rNodeIds.insert({entry.nodeId, entry.parentId});
    rNodeIds.erase(0);
}

void DeleteNodeCommand::collectPlaceChanges(std::vector<CtPlaceChange>& rChanges) const
{
    // From the bottom up
    for (auto it = _snap.entries.rbegin(); it != _snap.entries.rend(); ++it) rChanges.push_back({it->nodeId, it->parentId, CtPlaceChange::NOT_IN_TREE, it->position, -1});
}

void DeleteNodeCommand::setPositions(const std::vector<CtPlaceChange>& changes)
{
    auto it = changes.rbegin();
    for (SubtreeSnapshot::Entry& entry : _snap.entries) entry.position = (it++)->oldPosition;
}

bool DeleteNodeCommand::forgetArea(const int64_t areaId, const std::function<bool(int64_t)>& isInArea)
{
    const auto itRoot = std::find_if(_snap.entries.begin(), _snap.entries.end(), [areaId](const SubtreeSnapshot::Entry& entry) { return entry.nodeId == areaId; });
    if (_snap.entries.end() == itRoot) {
        return std::none_of(_snap.entries.begin(), _snap.entries.end(), [&isInArea](const SubtreeSnapshot::Entry& entry) { return isInArea(entry.nodeId); });
    }
    // Its text is in the encrypted text of the area
    itRoot->content = CtNodeContent{};
    itRoot->drawingCanvases.clear();
    const auto f_is_below_root = [&](const int64_t nodeId) { return nodeId != areaId && isInArea(nodeId); };
    _snap.entries.erase(std::remove_if(_snap.entries.begin(), _snap.entries.end(),
                                       [&](const SubtreeSnapshot::Entry& entry) { return f_is_below_root(entry.nodeId); }), _snap.entries.end());
    _bookmarkedIds.erase(std::remove_if(_bookmarkedIds.begin(), _bookmarkedIds.end(), f_is_below_root), _bookmarkedIds.end());
    return true;
}

// ─── MoveNodeCommand ──────────────────────────────────────────────────────────

MoveNodeCommand::MoveNodeCommand(CtDocumentModel* model,
                                 int64_t nodeId,
                                 int64_t oldParentId,
                                 int oldPosition,
                                 int64_t newParentId,
                                 int newPosition)
    : _model(model), _nodeId(nodeId),
      _oldParentId(oldParentId), _oldPosition(oldPosition),
      _newParentId(newParentId), _newPosition(newPosition)
{}

void MoveNodeCommand::_move(const int64_t fromParentId, const int64_t toParentId, const int position)
{
    (void)node_at(*_model, _nodeId, fromParentId);
    if (!_model->moveNode(_nodeId, toParentId, position)) throw std::runtime_error("node " + std::to_string(_nodeId) + " cannot be moved");
    _model->notifyNodeMoved(_nodeId, toParentId, position);
}

void MoveNodeCommand::execute() { _move(_oldParentId, _newParentId, _newPosition); }
void MoveNodeCommand::undo() { _move(_newParentId, _oldParentId, _oldPosition); }

std::string MoveNodeCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Move node";
}

void MoveNodeCommand::collectNeededNodeIds(std::set<int64_t>& rNodeIds) const
{
    rNodeIds.insert({_nodeId, _oldParentId, _newParentId});
    rNodeIds.erase(0);
}

void MoveNodeCommand::collectPlaceChanges(std::vector<CtPlaceChange>& rChanges) const
{
    rChanges.push_back({_nodeId, _oldParentId, _newParentId, _oldPosition, _newPosition});
}

void MoveNodeCommand::setPositions(const std::vector<CtPlaceChange>& changes)
{
    _oldPosition = changes.front().oldPosition;
    _newPosition = changes.front().newPosition;
}

// ─── SortNodesCommand ─────────────────────────────────────────────────────────

SortNodesCommand::SortNodesCommand(CtDocumentModel* model,
                                   int64_t nodeId,
                                   CtDocumentModel::ChildrenOrder oldOrder,
                                   CtDocumentModel::ChildrenOrder newOrder)
    : _model(model), _nodeId(nodeId), _oldOrder(std::move(oldOrder)), _newOrder(std::move(newOrder))
{}

void SortNodesCommand::execute()
{
    _model->setChildrenOrder(_newOrder);
}

void SortNodesCommand::undo()
{
    _model->setChildrenOrder(_oldOrder);
}

std::string SortNodesCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Sort nodes";
}

void SortNodesCommand::collectNeededNodeIds(std::set<int64_t>& rNodeIds) const
{
    collectNodeIds(rNodeIds);
    for (const auto& [parentId, children] : _oldOrder) {
        if (0 != parentId) rNodeIds.insert(parentId);
    }
}

bool SortNodesCommand::forgetArea(const int64_t /*areaId*/, const std::function<bool(int64_t)>& isInArea)
{
    for (CtDocumentModel::ChildrenOrder* pOrder : {&_oldOrder, &_newOrder}) {
        for (auto it = pOrder->begin(); it != pOrder->end();) {
            if (isInArea(it->first)) it = pOrder->erase(it);
            else ++it;
        }
    }
    if (_oldOrder.empty()) return false;
    if (isInArea(_nodeId)) _nodeId = _oldOrder.begin()->first;
    return true;
}
