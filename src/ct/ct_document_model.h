/*
 * ct_document_model.h
 *
 * Copyright 2009-2025
 * Giuseppe Penone <giuspen@gmail.com>
 * Evgenii Gurianov <https://github.com/txe>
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

#include <map>
#include <memory>
#include <vector>
#include <set>
#include <unordered_map>
#include "ct_string.h"
#include "ct_node_content.h"
#include "ct_drawing_types.h"

// Forward declarations
class CtDocumentObserver;

// Plain-data node properties — no GTK pointers, safe to copy for undo/redo
struct CtNodeProps {
    CtString name;
    CtString tags;
    bool isReadOnly{false};
    bool isBold{false};
    bool isItalic{false};
    bool isUnderline{false};
    bool isStrikethrough{false};
    uint32_t customIconId{0};
    std::string foregroundRgb24;
    bool excludeMeFromSearch{false};
    bool excludeChildrenFromSearch{false};
    bool lineWrap{false};
    bool hideMeFromAgent{false};
    bool hideChildrenFromAgent{false};
    int64_t tsCreation{0};
    int64_t tsLastSave{0};
};

// Depth-first snapshot of a subtree; used by DeleteNodeCommand for undo
struct SubtreeSnapshot {
    struct Entry {
        int64_t nodeId{0};
        int64_t parentId{0};   // 0 = root
        int    position{-1};
        int64_t sequence{-1};
        CtNodeProps props;
        CtNodeContent content;
        std::vector<CtDrawingCanvas> drawingCanvases;
    };
    std::vector<Entry> entries; // depth-first order; restore in this order
};

// Represents a single node's properties and content
// This is the model representation - no GTK dependencies
class CtNodeModel {
public:
    CtNodeModel(int64_t nodeId);
    ~CtNodeModel() = default;

    // Node identification
    int64_t getNodeId() const { return _nodeId; }

    // Node properties
    CtString getName() const { return _name; }
    void setName(const CtString& name) { _name = name; }

    CtString getTags() const { return _tags; }
    void setTags(const CtString& tags) { _tags = tags; }


    bool isReadOnly() const { return _isReadOnly; }
    void setReadOnly(bool readOnly) { _isReadOnly = readOnly; }

    bool isBold() const { return _isBold; }
    void setBold(bool bold) { _isBold = bold; }

    bool isItalic() const { return _isItalic; }
    void setItalic(bool italic) { _isItalic = italic; }

    bool isUnderline() const { return _isUnderline; }
    void setUnderline(bool underline) { _isUnderline = underline; }

    bool isStrikethrough() const { return _isStrikethrough; }
    void setStrikethrough(bool strikethrough) { _isStrikethrough = strikethrough; }

    uint32_t getCustomIconId() const { return _customIconId; }
    void setCustomIconId(uint32_t iconId) { _customIconId = iconId; }

    std::string getForegroundRgb24() const { return _foregroundRgb24; }
    void setForegroundRgb24(const std::string& color) { _foregroundRgb24 = color; }

    bool isExcludedFromSearch() const { return _excludeMeFromSearch; }
    void setExcludedFromSearch(bool excluded) { _excludeMeFromSearch = excluded; }

    bool areChildrenExcludedFromSearch() const { return _excludeChildrenFromSearch; }
    void setChildrenExcludedFromSearch(bool excluded) { _excludeChildrenFromSearch = excluded; }

    bool isLineWrap() const { return _lineWrap; }
    void setLineWrap(bool lineWrap) { _lineWrap = lineWrap; }
    bool isHiddenFromAgent() const { return _hideMeFromAgent; }
    void setHiddenFromAgent(bool hidden) { _hideMeFromAgent = hidden; }
    bool areChildrenHiddenFromAgent() const { return _hideChildrenFromAgent; }
    void setChildrenHiddenFromAgent(bool hidden) { _hideChildrenFromAgent = hidden; }

    int64_t getCreationTime() const { return _tsCreation; }
    void setCreationTime(int64_t timestamp) { _tsCreation = timestamp; }

    int64_t getLastSaveTime() const { return _tsLastSave; }
    void setLastSaveTime(int64_t timestamp) { _tsLastSave = timestamp; }

    int64_t getSequence() const { return _sequence; }
    void setSequence(int64_t seq) { _sequence = seq; }

    // Node content (stored as structured model)
    const CtNodeContent& getContent() const { return _content; }
    CtNodeContent& getContent() { return _content; }
    void setContent(const CtNodeContent& content);

    // Drawing canvases
    const std::vector<CtDrawingCanvas>& getDrawingCanvases() const { return _drawingCanvases; }
    std::vector<CtDrawingCanvas>& getDrawingCanvasesMut() { return _drawingCanvases; }

    // Tree structure
    CtNodeModel* getParent() const { return _parent; }
    void setParent(CtNodeModel* parent) { _parent = parent; }

    const std::vector<std::shared_ptr<CtNodeModel>>& getChildren() const { return _children; }
    void clearChildren() { _children.clear(); }
    void addChild(std::shared_ptr<CtNodeModel> child);
    void insertChild(size_t index, std::shared_ptr<CtNodeModel> child);
    void removeChild(std::shared_ptr<CtNodeModel> child);
    void removeChildAt(size_t index);
    int getChildIndex(const std::shared_ptr<CtNodeModel>& child) const;

    // Bulk property capture/restore (for undo/redo)
    CtNodeProps captureProps() const;
    void applyProps(const CtNodeProps& p);

    // Helper methods

private:
    // Node identification
    int64_t _nodeId;
    int64_t _sequence{-1};

    // Node properties
    CtString _name;
    CtString _tags;
    bool _isReadOnly{false};
    uint32_t _customIconId{0};
    bool _isBold{false};
    bool _isItalic{false};
    bool _isUnderline{false};
    bool _isStrikethrough{false};
    bool _excludeMeFromSearch{false};
    bool _excludeChildrenFromSearch{false};
    bool _lineWrap{false};
    bool _hideMeFromAgent{false};
    bool _hideChildrenFromAgent{false};
    std::string _foregroundRgb24;
    int64_t _tsCreation{0};
    int64_t _tsLastSave{0};

    // Structured content model
    CtNodeContent _content;

    // Drawing canvases (floating overlays)
    std::vector<CtDrawingCanvas> _drawingCanvases;

    // Tree structure
    CtNodeModel* _parent{nullptr};
    std::vector<std::shared_ptr<CtNodeModel>> _children;
};

// Observer interface for document changes
class CtDocumentObserver {
public:
    virtual ~CtDocumentObserver() = default;

    // Node content changed (text, widgets, etc.)
    virtual void onNodeChanged(int64_t nodeId) = 0;

    // Node added to tree
    virtual void onNodeAdded(int64_t nodeId, int64_t parentId) = 0;

    // Node deleted from tree
    virtual void onNodeDeleted(int64_t nodeId) = 0;

    // Node moved in tree
    virtual void onNodeMoved(int64_t nodeId, int64_t newParentId, int newPosition) = 0;

    // Tree structure changed significantly (e.g., mass operations)
    virtual void onTreeStructureChanged() = 0;

    // Node properties changed (name, tags, read-only, bold, icon, color, exclude flags)
    // Separate from onNodeChanged so property-only changes don't trigger a buffer rebuild.
    virtual void onNodePropertiesChanged(int64_t /*nodeId*/,
                                         const CtNodeProps& /*oldProps*/,
                                         const CtNodeProps& /*newProps*/) {}

    // Drawing canvases changed (strokes added/removed, canvas moved/resized)
    virtual void onNodeDrawingChanged(int64_t /*nodeId*/) {}
};

// The document model - represents the entire document tree
// This is separate from GTK views and can be tested independently
class CtDocumentModel {
public:
    CtDocumentModel();
    ~CtDocumentModel();

    // Observer management
    void addObserver(CtDocumentObserver* observer);
    void removeObserver(CtDocumentObserver* observer);

    // Node access
    std::shared_ptr<CtNodeModel> getNodeById(int64_t nodeId) const;
    std::shared_ptr<CtNodeModel> getRootNode() const { return _rootNode; }

    // Node operations
    std::shared_ptr<CtNodeModel> createNode(int64_t nodeId);
    bool addNode(std::shared_ptr<CtNodeModel> node, int64_t parentId, int position = -1);
    bool removeNode(int64_t nodeId);
    bool removeNodeWithChildren(int64_t nodeId);   // recursive, notifies bottom-up
    bool moveNode(int64_t nodeId, int64_t newParentId, int newPosition);
    // The children of each parent in another order. A list must have the same nodes
    using ChildrenOrder = std::map<int64_t, std::vector<int64_t>>;
    void setChildrenOrder(const ChildrenOrder& order);

    // Property and content mutations (called by node commands)
    bool updateNodeProperties(int64_t nodeId, const CtNodeProps& p);
    bool setNodeContent(int64_t nodeId, const CtNodeContent& c, bool notify = true);

    // Subtree snapshot/restore for delete-undo (identity-preserving)
    SubtreeSnapshot snapshotSubtree(int64_t nodeId) const;
    bool restoreSubtree(const SubtreeSnapshot& snap);

    // Notification methods (called by commands)
    void notifyNodeChanged(int64_t nodeId);
    void notifyNodeAdded(int64_t nodeId, int64_t parentId);
    void notifyNodeDeleted(int64_t nodeId);
    void notifyNodeMoved(int64_t nodeId, int64_t newParentId, int newPosition);
    void notifyTreeStructureChanged();
    void notifyNodePropertiesChanged(int64_t nodeId, const CtNodeProps& oldP, const CtNodeProps& newP);
    void notifyNodeDrawingChanged(int64_t nodeId);

    // Notification suppression for batching updates
    // Used by CompoundCommand to avoid intermediate buffer rebuilds during undo/redo
    void suppressNotifications(bool suppress);

    // Utility
    void clear();
    void reset(); // Like clear() but preserves root node
    int64_t generateUniqueNodeId();

private:
    // Root node (virtual, not displayed)
    std::shared_ptr<CtNodeModel> _rootNode;

    // Fast lookup by node ID
    std::unordered_map<int64_t, std::shared_ptr<CtNodeModel>> _nodeMap;

    // Observers
    std::vector<CtDocumentObserver*> _observers;

    // For generating unique node IDs
    int64_t _nextNodeId{1};

    // Notification suppression
    int _suppressionDepth{0};  // Depth counter for nesting
    std::set<int64_t> _pendingChangedNodes;
};
