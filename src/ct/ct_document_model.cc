/*
 * ct_document_model.cc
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

#include "ct_document_model.h"
#include "ct_logging.h"
#include <algorithm>
#include <functional>

// CtNodeModel implementation

CtNodeModel::CtNodeModel(int64_t nodeId)
    : _nodeId(nodeId)
{
}

void CtNodeModel::setContent(const CtNodeContent& content)
{
    _content = content;
}

void CtNodeModel::addChild(std::shared_ptr<CtNodeModel> child)
{
    if (!child) {
        ctlog::warn("Attempted to add null child to node {}", _nodeId);
        return;
    }

    child->setParent(this);
    _children.push_back(child);
}

void CtNodeModel::insertChild(size_t index, std::shared_ptr<CtNodeModel> child)
{
    if (!child) {
        ctlog::warn("Attempted to insert null child to node {}", _nodeId);
        return;
    }

    if (index > _children.size()) {
        index = _children.size();
    }

    child->setParent(this);
    _children.insert(_children.begin() + index, child);
}

void CtNodeModel::removeChild(std::shared_ptr<CtNodeModel> child)
{
    if (!child) {
        return;
    }

    auto it = std::find(_children.begin(), _children.end(), child);
    if (it != _children.end()) {
        (*it)->setParent(nullptr);
        _children.erase(it);
    }
}

void CtNodeModel::removeChildAt(size_t index)
{
    if (index >= _children.size()) {
        ctlog::warn("Attempted to remove child at invalid index {} from node {}", index, _nodeId);
        return;
    }

    _children[index]->setParent(nullptr);
    _children.erase(_children.begin() + index);
}

int CtNodeModel::getChildIndex(const std::shared_ptr<CtNodeModel>& child) const
{
    auto it = std::find(_children.begin(), _children.end(), child);
    if (it == _children.end()) {
        return -1;
    }
    return std::distance(_children.begin(), it);
}

CtNodeProps CtNodeModel::captureProps() const
{
    CtNodeProps p;
    p.name                    = _name;
    p.tags                    = _tags;
    p.isReadOnly               = _isReadOnly;
    p.isBold                  = _isBold;
    p.isItalic                = _isItalic;
    p.isUnderline             = _isUnderline;
    p.isStrikethrough         = _isStrikethrough;
    p.customIconId             = _customIconId;
    p.foregroundRgb24          = _foregroundRgb24;
    p.excludeMeFromSearch      = _excludeMeFromSearch;
    p.excludeChildrenFromSearch = _excludeChildrenFromSearch;
    p.lineWrap                 = _lineWrap;
    p.hideMeFromAgent          = _hideMeFromAgent;
    p.hideChildrenFromAgent    = _hideChildrenFromAgent;
    p.tsCreation               = _tsCreation;
    p.tsLastSave               = _tsLastSave;
    return p;
}

void CtNodeModel::applyProps(const CtNodeProps& p)
{
    _name                    = p.name;
    _tags                    = p.tags;
    _isReadOnly               = p.isReadOnly;
    _isBold                  = p.isBold;
    _isItalic                = p.isItalic;
    _isUnderline             = p.isUnderline;
    _isStrikethrough         = p.isStrikethrough;
    _customIconId             = p.customIconId;
    _foregroundRgb24          = p.foregroundRgb24;
    _excludeMeFromSearch      = p.excludeMeFromSearch;
    _excludeChildrenFromSearch = p.excludeChildrenFromSearch;
    _lineWrap                 = p.lineWrap;
    _hideMeFromAgent          = p.hideMeFromAgent;
    _hideChildrenFromAgent    = p.hideChildrenFromAgent;
    _tsCreation               = p.tsCreation;
    _tsLastSave               = p.tsLastSave;
}

// CtDocumentModel implementation

CtDocumentModel::CtDocumentModel()
{
    // Create a virtual root node (ID 0, not displayed)
    _rootNode = std::make_shared<CtNodeModel>(0);
    _rootNode->setName("__ROOT__");
    _nodeMap[0] = _rootNode;
    _nextNodeId = 1;
}

CtDocumentModel::~CtDocumentModel()
{
    clear();
}

void CtDocumentModel::addObserver(CtDocumentObserver* observer)
{
    if (!observer) {
        return;
    }

    // Avoid duplicates
    auto it = std::find(_observers.begin(), _observers.end(), observer);
    if (it == _observers.end()) {
        _observers.push_back(observer);
        ctlog::debug("Observer added to document model");
    }
}

void CtDocumentModel::removeObserver(CtDocumentObserver* observer)
{
    if (!observer) {
        return;
    }

    auto it = std::find(_observers.begin(), _observers.end(), observer);
    if (it != _observers.end()) {
        _observers.erase(it);
        ctlog::debug("Observer removed from document model");
    }
}

std::shared_ptr<CtNodeModel> CtDocumentModel::getNodeById(int64_t nodeId) const
{
    auto it = _nodeMap.find(nodeId);
    if (it != _nodeMap.end()) {
        return it->second;
    }
    return nullptr;
}

std::shared_ptr<CtNodeModel> CtDocumentModel::createNode(int64_t nodeId)
{
    // If nodeId is 0, generate a unique one
    if (nodeId == 0) {
        nodeId = generateUniqueNodeId();
    }

    // Check if node already exists
    if (_nodeMap.find(nodeId) != _nodeMap.end()) {
        ctlog::error("Attempted to create node with duplicate ID {}", nodeId);
        return nullptr;
    }

    auto node = std::make_shared<CtNodeModel>(nodeId);
    _nodeMap[nodeId] = node;

    ctlog::debug("Created node with ID {}", nodeId);
    return node;
}

bool CtDocumentModel::addNode(std::shared_ptr<CtNodeModel> node, int64_t parentId, int position)
{
    if (!node) {
        ctlog::error("Attempted to add null node");
        return false;
    }

    auto parent = getNodeById(parentId);
    if (!parent) {
        ctlog::error("Attempted to add node to non-existent parent {}", parentId);
        return false;
    }

    // Add to node map if not already there
    if (_nodeMap.find(node->getNodeId()) == _nodeMap.end()) {
        _nodeMap[node->getNodeId()] = node;
    }

    // Add to parent's children
    if (position < 0 || position >= static_cast<int>(parent->getChildren().size())) {
        parent->addChild(node);
    } else {
        parent->insertChild(position, node);
    }

    ctlog::debug("Added node {} to parent {}", node->getNodeId(), parentId);
    return true;
}

bool CtDocumentModel::removeNode(int64_t nodeId)
{
    auto node = getNodeById(nodeId);
    if (!node) {
        ctlog::error("Attempted to remove non-existent node {}", nodeId);
        return false;
    }

    // Can't remove root node
    if (nodeId == 0) {
        ctlog::error("Attempted to remove root node");
        return false;
    }

    // Remove from parent
    auto parent = node->getParent();
    if (parent) {
        parent->removeChild(node);
    }

    // Remove the node and its descendants from the map. No notifications are
    // sent for any of them; removeNodeWithChildren is the notifying variant.
    std::function<void(const CtNodeModel*)> f_eraseDescendants;
    f_eraseDescendants = [&](const CtNodeModel* n) {
        for (const auto& c : n->getChildren()) {
            f_eraseDescendants(c.get());
            _nodeMap.erase(c->getNodeId());
        }
    };
    f_eraseDescendants(node.get());
    _nodeMap.erase(nodeId);

    ctlog::debug("Removed node {}", nodeId);
    return true;
}

bool CtDocumentModel::moveNode(int64_t nodeId, int64_t newParentId, int newPosition)
{
    auto node = getNodeById(nodeId);
    if (!node) {
        ctlog::error("Attempted to move non-existent node {}", nodeId);
        return false;
    }

    auto newParent = getNodeById(newParentId);
    if (!newParent) {
        ctlog::error("Attempted to move node to non-existent parent {}", newParentId);
        return false;
    }

    // Can't move root node
    if (nodeId == 0) {
        ctlog::error("Attempted to move root node");
        return false;
    }

    // Remove from old parent
    auto oldParent = node->getParent();
    if (oldParent) {
        oldParent->removeChild(node);
    }

    // Add to new parent
    if (newPosition < 0 || newPosition >= static_cast<int>(newParent->getChildren().size())) {
        newParent->addChild(node);
    } else {
        newParent->insertChild(newPosition, node);
    }

    ctlog::debug("Moved node {} to parent {} at position {}", nodeId, newParentId, newPosition);
    return true;
}

void CtDocumentModel::notifyNodeChanged(int64_t nodeId)
{
    if (_suppressionDepth > 0) {
        // Notifications are suppressed, add to pending set
        _pendingChangedNodes.insert(nodeId);
        ctlog::debug("Notification suppressed (depth {}): node {} changed (pending)", _suppressionDepth, nodeId);
        return;
    }

    ctlog::debug("Notifying observers: node {} changed", nodeId);
    for (auto observer : _observers) {
        observer->onNodeChanged(nodeId);
    }
}

void CtDocumentModel::notifyNodeAdded(int64_t nodeId, int64_t parentId)
{
    ctlog::debug("Notifying observers: node {} added to parent {}", nodeId, parentId);
    for (auto observer : _observers) {
        observer->onNodeAdded(nodeId, parentId);
    }
}

void CtDocumentModel::notifyNodeDeleted(int64_t nodeId)
{
    ctlog::debug("Notifying observers: node {} deleted", nodeId);
    for (auto observer : _observers) {
        observer->onNodeDeleted(nodeId);
    }
}

void CtDocumentModel::notifyNodeMoved(int64_t nodeId, int64_t newParentId, int newPosition)
{
    ctlog::debug("Notifying observers: node {} moved to parent {} at position {}", nodeId, newParentId, newPosition);
    for (auto observer : _observers) {
        observer->onNodeMoved(nodeId, newParentId, newPosition);
    }
}

void CtDocumentModel::notifyTreeStructureChanged()
{
    ctlog::debug("Notifying observers: tree structure changed");
    for (auto observer : _observers) {
        observer->onTreeStructureChanged();
    }
}

void CtDocumentModel::suppressNotifications(bool suppress)
{
    if (suppress) {
        ++_suppressionDepth;
        ctlog::debug("Notification suppression enabled (depth: {})", _suppressionDepth);
    } else {
        if (_suppressionDepth > 0) {
            --_suppressionDepth;
            ctlog::debug("Notification suppression disabled (depth: {})", _suppressionDepth);

            // If we've returned to depth 0, fire all pending notifications
            if (_suppressionDepth == 0 && !_pendingChangedNodes.empty()) {
                ctlog::debug("Firing {} pending node change notifications", _pendingChangedNodes.size());
                for (int64_t nodeId : _pendingChangedNodes) {
                    for (auto observer : _observers) {
                        observer->onNodeChanged(nodeId);
                    }
                }
                _pendingChangedNodes.clear();
            }
        } else {
            ctlog::warn("Attempt to disable notification suppression when not suppressed");
        }
    }
}

void CtDocumentModel::clear()
{
    ctlog::debug("Clearing document model");
    _nodeMap.clear();
    _rootNode.reset();
    _nextNodeId = 1;
}

void CtDocumentModel::reset()
{
    ctlog::debug("Resetting document model (preserving root)");

    // Remove all children from root
    if (_rootNode) {
        _rootNode->clearChildren();
    }

    // Clear node map except root
    _nodeMap.clear();

    // Re-add root to map
    if (!_rootNode) {
        _rootNode = std::make_shared<CtNodeModel>(0);
        _rootNode->setName("__ROOT__");
    }
    _nodeMap[0] = _rootNode;

    _nextNodeId = 1;
}

int64_t CtDocumentModel::generateUniqueNodeId()
{
    // Keep incrementing until we find an unused ID
    while (_nodeMap.find(_nextNodeId) != _nodeMap.end()) {
        _nextNodeId++;
    }
    return _nextNodeId++;
}

bool CtDocumentModel::removeNodeWithChildren(int64_t nodeId)
{
    auto node = getNodeById(nodeId);
    if (!node) {
        ctlog::error("removeNodeWithChildren: node {} not found", nodeId);
        return false;
    }
    if (nodeId == 0) {
        ctlog::error("removeNodeWithChildren: cannot remove root node");
        return false;
    }

    // Post-order traversal: remove children first, then the node itself
    // Collect children ids before iterating (the vector may change)
    std::vector<int64_t> childIds;
    for (const auto& c : node->getChildren()) {
        childIds.push_back(c->getNodeId());
    }
    for (int64_t cid : childIds) {
        if (!removeNodeWithChildren(cid)) {
            return false;
        }
    }

    // Remove from parent and map, then notify
    auto parent = node->getParent();
    if (parent) {
        parent->removeChild(node);
    }
    _nodeMap.erase(nodeId);
    notifyNodeDeleted(nodeId);
    ctlog::debug("removeNodeWithChildren: removed node {}", nodeId);
    return true;
}

void CtDocumentModel::setChildrenOrder(const ChildrenOrder& order)
{
    bool changed{false};
    for (const auto& [parentId, childrenIds] : order) {
        const auto parent = getNodeById(parentId);
        if (!parent) continue;
        std::vector<std::shared_ptr<CtNodeModel>> children;
        for (const int64_t childId : childrenIds) {
            const auto child = getNodeById(childId);
            if (child && child->getParent() == parent.get()) children.push_back(child);
        }
        if (children.size() != parent->getChildren().size() || children == parent->getChildren()) continue;
        parent->clearChildren();
        for (const auto& child : children) parent->addChild(child);
        changed = true;
    }
    if (changed) notifyTreeStructureChanged();
}

bool CtDocumentModel::updateNodeProperties(int64_t nodeId, const CtNodeProps& p)
{
    auto node = getNodeById(nodeId);
    if (!node) {
        ctlog::error("updateNodeProperties: node {} not found", nodeId);
        return false;
    }
    CtNodeProps oldP = node->captureProps();
    node->applyProps(p);
    notifyNodePropertiesChanged(nodeId, oldP, p);
    return true;
}

bool CtDocumentModel::setNodeContent(int64_t nodeId, const CtNodeContent& c, bool notify)
{
    auto node = getNodeById(nodeId);
    if (!node) {
        ctlog::error("setNodeContent: node {} not found", nodeId);
        return false;
    }
    node->setContent(c);
    if (notify) {
        notifyNodeChanged(nodeId);
    }
    return true;
}

// Helper: depth-first snapshot walk
static void snapshotWalk(const CtNodeModel* node, int64_t parentId, SubtreeSnapshot& snap)
{
    SubtreeSnapshot::Entry e;
    e.nodeId        = node->getNodeId();
    e.parentId      = parentId;
    e.sequence      = node->getSequence();
    e.props         = node->captureProps();
    e.content       = node->getContent();
    e.drawingCanvases = node->getDrawingCanvases();

    // Determine position among parent's children
    const CtNodeModel* parent = node->getParent();
    if (parent) {
        int idx = 0;
        for (const auto& sib : parent->getChildren()) {
            if (sib->getNodeId() == node->getNodeId()) {
                e.position = idx;
                break;
            }
            ++idx;
        }
    }

    snap.entries.push_back(std::move(e));

    for (const auto& child : node->getChildren()) {
        snapshotWalk(child.get(), node->getNodeId(), snap);
    }
}

SubtreeSnapshot CtDocumentModel::snapshotSubtree(int64_t nodeId) const
{
    SubtreeSnapshot snap;
    auto node = getNodeById(nodeId);
    if (!node) {
        ctlog::error("snapshotSubtree: node {} not found", nodeId);
        return snap;
    }
    int64_t parentId = node->getParent() ? node->getParent()->getNodeId() : 0;
    snapshotWalk(node.get(), parentId, snap);
    return snap;
}

bool CtDocumentModel::restoreSubtree(const SubtreeSnapshot& snap)
{
    for (const auto& e : snap.entries) {
        // If the node already exists (e.g. partial restore), skip creation
        auto existing = getNodeById(e.nodeId);
        if (!existing) {
            auto node = createNode(e.nodeId);
            if (!node) {
                ctlog::error("restoreSubtree: failed to create node {}", e.nodeId);
                return false;
            }
            existing = node;
        }
        existing->applyProps(e.props);
        existing->setContent(e.content);
        existing->getDrawingCanvasesMut() = e.drawingCanvases;
        existing->setSequence(e.sequence);

        // A node that is still attached (partial restore) must not be appended
        // to its parent a second time.
        if (existing->getParent()) {
            continue;
        }
        if (!addNode(existing, e.parentId, e.position)) {
            ctlog::error("restoreSubtree: failed to add node {} to parent {}", e.nodeId, e.parentId);
            return false;
        }
        notifyNodeAdded(e.nodeId, e.parentId);
    }
    return true;
}

void CtDocumentModel::notifyNodePropertiesChanged(int64_t nodeId, const CtNodeProps& oldP, const CtNodeProps& newP)
{
    ctlog::debug("Notifying observers: node {} properties changed", nodeId);
    for (auto observer : _observers) {
        observer->onNodePropertiesChanged(nodeId, oldP, newP);
    }
}

void CtDocumentModel::notifyNodeDrawingChanged(int64_t nodeId)
{
    for (auto observer : _observers) {
        observer->onNodeDrawingChanged(nodeId);
    }
}
