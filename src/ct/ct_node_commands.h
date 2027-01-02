/*
 * ct_node_commands.h
 *
 * Node-operation commands for the undo/redo system.
 * Covers add, delete, move, and property-edit operations on tree nodes.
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
#include "ct_document_model.h"
#include <memory>
#include <vector>
#include <utility>

// What the main window does around the deletion of nodes. The commands do not depend on it
class CtNodeDeletionView {
public:
    virtual ~CtNodeDeletionView() = default;
    // nextSelectedId is the node to select, or -1 when no node is left
    virtual void onBeforeNodesDeleted(int64_t nextSelectedId) = 0;
    virtual void onNodesDeleted() = 0;
    // The nodes as they are now, before they are deleted again. Throws when one cannot be read
    virtual void takeNodes(int64_t topNodeId, SubtreeSnapshot& rSnap, std::vector<int64_t>& rBookmarkedIds) = 0;
    virtual void onNodesRestored(int64_t topNodeId,
                                 const std::vector<int64_t>& bookmarkedIds,
                                 const std::vector<int64_t>& visitedIds,
                                 size_t visitedIdx) = 0;
};

// ─── EditNodePropertiesCommand ────────────────────────────────────────────────
// Undo/redo a change to a node's metadata (name, tags, read-only, etc.).
// Used by node_edit, node_toggle_read_only and node_toggle_line_wrap.
class EditNodePropertiesCommand : public CtCommand {
public:
    EditNodePropertiesCommand(CtDocumentModel* model,
                              int64_t nodeId,
                              const CtNodeProps& oldProps,
                              const CtNodeProps& newProps);

    void execute() override;
    void undo() override;
    std::string getDescription() const override;
    int64_t getNodeId() const override { return _nodeId; }
    std::string getActionType() const override { return "NPr"; }

private:
    CtDocumentModel* _model;
    int64_t _nodeId;
    CtNodeProps _oldProps;
    CtNodeProps _newProps;
};

// ─── AddNodeCommand ───────────────────────────────────────────────────────────
// Undo/redo adding a single node to the tree.
// execute() creates and attaches the node; undo() removes it, and keeps it for the redo.
class AddNodeCommand : public CtCommand {
public:
    AddNodeCommand(CtDocumentModel* model,
                   int64_t nodeId,
                   int64_t parentId,
                   int position,
                   const CtNodeProps& props,
                   const CtNodeContent& initialContent,
                   std::vector<CtDrawingCanvas> drawingCanvases = {});

    void execute() override;
    void undo() override;
    std::string getDescription() const override;
    int64_t getNodeId() const override { return _nodeId; }
    void collectNeededNodeIds(std::set<int64_t>& rNodeIds) const override;
    void collectPlaceChanges(std::vector<CtPlaceChange>& rChanges) const override;
    void setPositions(const std::vector<CtPlaceChange>& changes) override { _position = changes.front().newPosition; }
    std::string getActionType() const override { return "NAd"; }

private:
    CtDocumentModel* _model;
    int64_t _nodeId;
    int64_t _parentId;
    int _position;
    CtNodeProps _props;
    CtNodeContent _initialContent;
    std::vector<CtDrawingCanvas> _drawingCanvases;
};

// ─── DeleteNodeCommand ────────────────────────────────────────────────────────
// Undo/redo deleting a node (and its subtree).
// execute() removes the subtree from the model (the observer updates the view).
// undo() restores the snapshot with original node ids intact.
class DeleteNodeCommand : public CtCommand {
public:
    DeleteNodeCommand(CtDocumentModel* model,
                      CtNodeDeletionView* pView,
                      const SubtreeSnapshot& snap,
                      std::vector<int64_t> bookmarkedIds,
                      std::vector<int64_t> visitedSnapshot,
                      size_t visitedIdx,
                      int64_t nextSelectedId);

    void execute() override;
    void undo() override;
    void redo() override;
    std::string getDescription() const override;
    int64_t getNodeId() const override {
        return _snap.entries.empty() ? -1 : _snap.entries.front().nodeId;
    }
    void collectNeededNodeIds(std::set<int64_t>& rNodeIds) const override;
    void collectPlaceChanges(std::vector<CtPlaceChange>& rChanges) const override;
    void setPositions(const std::vector<CtPlaceChange>& changes) override;
    // The root of an area that was deleted with other nodes comes back locked
    bool forgetArea(int64_t areaId, const std::function<bool(int64_t)>& isInArea) override;
    std::string getActionType() const override { return "NDe"; }

private:
    CtDocumentModel* _model;
    CtNodeDeletionView* _pView;
    SubtreeSnapshot _snap;
    std::vector<int64_t> _bookmarkedIds;   // which deleted nodes were bookmarked
    std::vector<int64_t> _visitedSnapshot; // nav history at time of deletion
    size_t _visitedIdx;
    int64_t _nextSelectedId; // node to select after deletion (may be -1)
};

// ─── MoveNodeCommand ──────────────────────────────────────────────────────────
// Undo/redo moving a node to a new parent / position.
// execute() and undo() are symmetric moveNode() calls.
class MoveNodeCommand : public CtCommand {
public:
    MoveNodeCommand(CtDocumentModel* model,
                    int64_t nodeId,
                    int64_t oldParentId,
                    int oldPosition,
                    int64_t newParentId,
                    int newPosition);

    // The protected areas of the node before and after the move, 0 for none
    void setAreas(int64_t oldAreaId, int64_t newAreaId) { _oldAreaId = oldAreaId; _newAreaId = newAreaId; }
    int64_t getOldAreaId() const { return _oldAreaId; }
    int64_t getNewAreaId() const { return _newAreaId; }

    void execute() override;
    void undo() override;
    std::string getDescription() const override;
    int64_t getNodeId() const override { return _nodeId; }
    void collectNeededNodeIds(std::set<int64_t>& rNodeIds) const override;
    void collectPlaceChanges(std::vector<CtPlaceChange>& rChanges) const override;
    void setPositions(const std::vector<CtPlaceChange>& changes) override;
    std::string getActionType() const override { return "NMv"; }

private:
    void _move(int64_t fromParentId, int64_t toParentId, int position);

    CtDocumentModel* _model;
    int64_t _oldAreaId{0};
    int64_t _newAreaId{0};
    int64_t _nodeId;
    int64_t _oldParentId;
    int _oldPosition;
    int64_t _newParentId;
    int _newPosition;
};

// ─── SortNodesCommand ─────────────────────────────────────────────────────────
// The children of one or more nodes in another order.
class SortNodesCommand : public CtCommand {
public:
    // nodeId is the node that the command is shown with
    SortNodesCommand(CtDocumentModel* model,
                     int64_t nodeId,
                     CtDocumentModel::ChildrenOrder oldOrder,
                     CtDocumentModel::ChildrenOrder newOrder);

    void execute() override;
    void undo() override;
    std::string getDescription() const override;
    int64_t getNodeId() const override { return _nodeId; }
    void collectNeededNodeIds(std::set<int64_t>& rNodeIds) const override;
    std::pair<CtChildrenOrder*, CtChildrenOrder*> getOrders() override { return {&_oldOrder, &_newOrder}; }
    // The nodes outside of the area are still sorted
    bool forgetArea(int64_t areaId, const std::function<bool(int64_t)>& isInArea) override;
    std::string getActionType() const override { return "NMv"; }

private:
    CtDocumentModel* _model;
    int64_t _nodeId;
    CtDocumentModel::ChildrenOrder _oldOrder;
    CtDocumentModel::ChildrenOrder _newOrder;
};
