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
        ctlog::error("EditNodePropertiesCommand::execute — node {} not found", _nodeId);
        return;
    }
    node->applyProps(_newProps);
    _model->notifyNodePropertiesChanged(_nodeId, _oldProps, _newProps);
}

void EditNodePropertiesCommand::undo()
{
    auto node = _model->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("EditNodePropertiesCommand::undo — node {} not found", _nodeId);
        return;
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
    // Re-use existing node if it was previously created (redo path)
    if (!_model->getNodeById(_nodeId)) {
        auto node = _model->createNode(_nodeId);
        if (!node) {
            ctlog::error("AddNodeCommand::execute — createNode({}) failed", _nodeId);
            return;
        }
        node->applyProps(_props);
        node->setContent(_initialContent);
        node->getDrawingCanvasesMut() = _drawingCanvases;
    }
    auto node = _model->getNodeById(_nodeId);
    if (!node) return;

    _model->addNode(node, _parentId, _position);
    _model->notifyNodeAdded(_nodeId, _parentId);
}

void AddNodeCommand::undo()
{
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

    // The next node is selected first, so that the view never selects a deleted one
    if (_pView) _pView->onBeforeNodesDeleted(_nextSelectedId);
    _model->removeNodeWithChildren(_snap.entries.front().nodeId); // onNodeDeleted for each node, bottom up
    if (_pView) _pView->onNodesDeleted();
}

void DeleteNodeCommand::undo()
{
    if (_snap.entries.empty()) return;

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

void MoveNodeCommand::execute()
{
    if (_model->moveNode(_nodeId, _newParentId, _newPosition))
        _model->notifyNodeMoved(_nodeId, _newParentId, _newPosition);
}

void MoveNodeCommand::undo()
{
    if (_model->moveNode(_nodeId, _oldParentId, _oldPosition))
        _model->notifyNodeMoved(_nodeId, _oldParentId, _oldPosition);
}

std::string MoveNodeCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Move node";
}

void MoveNodeCommand::collectNeededNodeIds(std::set<int64_t>& rNodeIds) const
{
    rNodeIds.insert({_nodeId, _oldParentId, _newParentId});
    rNodeIds.erase(0);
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
