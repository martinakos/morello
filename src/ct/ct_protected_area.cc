/*
 * ct_protected_area.cc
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

#include "ct_protected_area.h"
#include "ct_drawing.h"
#include "ct_main_win.h"
#include "ct_storage_xml.h"
#include "ct_command_bridge.h"
#include "ct_logging.h"
#include "ct_command.h"
#include "ct_storage_control.h"
#include "ct_text_view.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_misc_utils.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <optional>
#include <ctime>
#include "ct_actions.h"
#include "ct_buffer_converter.h"
#include "ct_xml_helper.h"

namespace CtProtectedAreaSerial {

namespace {

const char PAYLOAD_ROOT_ELEMENT[]{"cherrytree_protected_area"};
const char PAYLOAD_VERSION[]{"1"};

// Older versions, and other programs, may have given the number of a node of a locked area to a new node.
// The nodes of the area whose number is taken, with a new number for each one
std::map<int64_t, int64_t> new_ids_of_taken(CtMainWin* pCtMainWin,
                                            const std::map<int64_t, const CtXmlElement*>& elementById,
                                            const int64_t rootNodeId)
{
    const CtTreeStore& treeStore = pCtMainWin->get_tree_store();
    std::set<int64_t> ids;
    for (const auto& [nodeId, pElement] : elementById) {
        if (nodeId != rootNodeId) ids.insert(nodeId);
    }
    // Undo can bring back a deleted node. No step is about the nodes of the area: they went away with the lock
    std::set<int64_t> inHistory;
    if (CtCommandBridge* const pBridge = pCtMainWin->get_command_bridge()) inHistory = pBridge->getCommandManager().nodesInCommandsOf(ids);

    int64_t nextId = treeStore.node_id_get();
    if (not ids.empty()) nextId = std::max(nextId, *ids.rbegin() + 1);
    if (not inHistory.empty()) nextId = std::max(nextId, *inHistory.rbegin() + 1);
    std::map<int64_t, int64_t> newIds;
    for (const int64_t nodeId : ids) {
        if (treeStore.get_node_from_node_id(nodeId) or 0u != inHistory.count(nodeId)) newIds[nodeId] = nextId++;
    }
    return newIds;
}

// In the texts, the pictures and the cells of the tables
void change_links_to_nodes(CtXmlElement* pElement, const std::map<int64_t, int64_t>& newIds)
{
    // "node 12", or "node 12 name of the anchor"
    const std::string link = pElement->get_attribute_value(CtConst::TAG_LINK).raw();
    const std::string start = CtConst::LINK_TYPE_NODE + CtConst::CHAR_SPACE;
    if (str::startswith(link, start)) {
        const size_t end = std::min(link.find(CtConst::CHAR_SPACE, start.size()), link.size());
        const auto it = newIds.find(CtStrUtil::stoll_or_default(link.substr(start.size(), end - start.size()), 0));
        if (newIds.end() != it) pElement->set_attribute(CtConst::TAG_LINK, start + std::to_string(it->second) + link.substr(end));
    }
    for (CtXmlNode* const pChild : pElement->get_children()) {
        if (auto pChildElement = dynamic_cast<CtXmlElement*>(pChild)) change_links_to_nodes(pChildElement, newIds);
    }
}

} // anonymous namespace

std::string subtree_to_xml(CtMainWin* pCtMainWin, CtTreeIter& rootIter)
{
    if (not rootIter) {
        ctlog::error("!! {} invalid root iter", __FUNCTION__);
        return std::string{};
    }
    try {
        CtXmlDocument xmlDoc;
        CtXmlElement* pRootElement = xmlDoc.create_root_node(PAYLOAD_ROOT_ELEMENT);
        pRootElement->set_attribute("version", PAYLOAD_VERSION);

        std::function<void(const CtTreeIter&, CtXmlElement*)> f_nodeToXmlRecursive;
        f_nodeToXmlRecursive = [&](const CtTreeIter& treeIter, CtXmlElement* pParentElement) {
            CtXmlElement* pNodeElement = CtStorageXmlHelper::node_to_xml(pCtMainWin, treeIter, pParentElement);
            for (CtTreeIter child = treeIter.first_child(); child; ++child) f_nodeToXmlRecursive(child, pNodeElement);
        };
        f_nodeToXmlRecursive(rootIter, pRootElement);

        // Bookmarks pointing into the area travel with it: locking drops the
        // nodes from the tree, and BridgeObserver::onNodeDeleted removes their
        // bookmarks, so without this they would be lost on the first lock.
        {
            CtTreeStore& ctTreeStore = pCtMainWin->get_tree_store();
            std::vector<std::string> bookmarkedIds;
            const auto f_add = [&](const int64_t nodeId) {
                if (ctTreeStore.is_node_bookmarked(nodeId)) bookmarkedIds.push_back(std::to_string(nodeId));
            };
            f_add(rootIter.get_node_id());
            for (const int64_t nodeId : rootIter.get_children_node_ids()) f_add(nodeId);
            if (not bookmarkedIds.empty()) {
                pRootElement->set_attribute("bookmarks", str::join(bookmarkedIds, ","));
            }
        }
        return xmlDoc.write_to_string();
    }
    catch (std::exception& e) {
        ctlog::error("!! {} node {}", __FUNCTION__, rootIter.get_node_id());
        return std::string{};
    }
}

bool subtree_from_xml(CtMainWin* pCtMainWin, const std::string& xmlText, CtTreeIter& rootIter, bool* pRenumbered/*= nullptr*/)
{
    if (not rootIter) {
        ctlog::error("!! {} invalid root iter", __FUNCTION__);
        return false;
    }
    try {
        CtXmlParser xmlParser;
        xmlParser.parse_memory(xmlText);
        if (not xmlParser) return false;
        CtXmlElement* pRootElement = xmlParser.get_document()->get_root_node();
        if (not pRootElement or pRootElement->get_name() != PAYLOAD_ROOT_ELEMENT) {
            ctlog::error("!! {} unexpected payload root element", __FUNCTION__);
            return false;
        }
        // exactly one <node>, the protected root itself
        CtXmlElement* pProtectedRootNodeElement{nullptr};
        for (CtXmlNode* pNode : pRootElement->get_children()) {
            if (pNode->get_name() == "node") {
                if (pProtectedRootNodeElement) {
                    ctlog::error("!! {} more than one root node in the payload", __FUNCTION__);
                    return false;
                }
                pProtectedRootNodeElement = static_cast<CtXmlElement*>(pNode);
            }
        }
        if (not pProtectedRootNodeElement) {
            ctlog::error("!! {} no node element in the payload", __FUNCTION__);
            return false;
        }

        CtTreeStore& ctTreeStore = pCtMainWin->get_tree_store();

        // the shared nodes of older versions have no page of their own, only the number of the node that has it
        std::map<int64_t, const CtXmlElement*> elementById;
        std::function<void(const CtXmlElement*)> f_collectElements;
        auto f_id = [](const CtXmlElement* pElement, const char* name) {
            return CtStrUtil::gint64_from_gstring(pElement->get_attribute_value(name).c_str());
        };
        f_collectElements = [&](const CtXmlElement* pElement) {
            elementById[f_id(pElement, "unique_id")] = pElement;
            for (const CtXmlNode* pNode : pElement->get_children("node")) f_collectElements(static_cast<const CtXmlElement*>(pNode));
        };
        f_collectElements(pProtectedRootNodeElement);
        auto f_page = [&](const CtXmlElement* pElement)->const CtXmlElement* {
            const auto it = elementById.find(f_id(pElement, "master_id"));
            return elementById.end() == it ? nullptr : it->second;
        };

        const std::map<int64_t, int64_t> newIds = new_ids_of_taken(pCtMainWin, elementById, rootIter.get_node_id());
        if (not newIds.empty()) change_links_to_nodes(pProtectedRootNodeElement, newIds);
        if (pRenumbered) *pRenumbered = not newIds.empty();
        const auto f_new_id = [&newIds](const int64_t nodeId) {
            const auto it = newIds.find(nodeId);
            return newIds.end() == it ? nodeId : it->second;
        };

        // the root node already exists in the tree, only its content comes back
        {
            CtXmlDocument pageDoc;
            const CtXmlElement* pPage = f_page(pProtectedRootNodeElement);
            CtXmlElement* pCopy = pageDoc.create_root_node_by_import(pPage ? pPage : pProtectedRootNodeElement);
            const CtTextBufferPtr pRootBuffer = pCtMainWin->get_new_text_buffer();
            buildBufferFromContent(CtStorageXmlHelper::content_from_xml(pCopy), pRootBuffer);
            pRootBuffer->set_modified(false);
            rootIter.set_node_text_buffer(pRootBuffer, false/*isEdit*/);
            const std::vector<CtDrawingCanvas> canvases = CtXmlHelper::drawing_canvases_from_xml(pCopy);
            rootIter.set_drawing_canvases(canvases);
            auto* pBridge = pCtMainWin->get_command_bridge();
            if (pBridge and pBridge->isActive()) {
                auto pNodeModel = pBridge->getDocumentModel()->getNodeById(rootIter.get_node_id());
                if (pNodeModel) pNodeModel->getDrawingCanvasesMut() = canvases;
            }
        }

        // and the descendants are appended back under it, with their ids
        std::function<void(CtXmlElement*, const CtTreeIter&)> f_childrenFromXmlRecursive;
        f_childrenFromXmlRecursive = [&](CtXmlElement* pParentElement, const CtTreeIter& parentIter) {
            int64_t sequence{0};
            for (CtXmlNode* pNode : pParentElement->get_children("node")) {
                CtXmlElement* pNodeElement = static_cast<CtXmlElement*>(pNode);
                const int64_t nodeId = f_new_id(f_id(pNodeElement, "unique_id"));
                const CtTreeIter newIter = CtStorageXmlHelper::node_from_xml(pCtMainWin, pNodeElement, ++sequence, parentIter, nodeId, f_page(pNodeElement));
                f_childrenFromXmlRecursive(pNodeElement, newIter);
            }
        };
        f_childrenFromXmlRecursive(pProtectedRootNodeElement, rootIter);

        // restore the bookmarks that were saved with the area
        const CtString bookmarksAttr = pRootElement->get_attribute_value("bookmarks");
        if (not bookmarksAttr.empty()) {
            bool anyAdded{false};
            for (const std::string& idStr : str::split(bookmarksAttr.raw(), ",")) {
                if (idStr.empty()) continue;
                const int64_t bookmarkNodeId = f_new_id(CtStrUtil::gint64_from_gstring(idStr.c_str()));
                if (ctTreeStore.bookmarks_add(bookmarkNodeId)) anyAdded = true;
            }
            if (anyAdded) {
                pCtMainWin->get_ct_storage()->pending_edit_db_bookmarks();
            }
        }
        return true;
    }
    catch (std::exception& e) {
        ctlog::error("!! {} node {}", __FUNCTION__, rootIter.get_node_id());
        return false;
    }
}

} // namespace CtProtectedAreaSerial

// ── CtProtectedAreas ───────────────────────────────────────────────────────

CtProtectedAreas::CtProtectedAreas(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
{
    _lockTimer.setSingleShot(true);
    QObject::connect(&_lockTimer, &QTimer::timeout, [this]() { _lock_when_idle(); });
}

void CtProtectedAreas::load_records(std::vector<CtProtectedAreaRecord> records,
                                    const std::vector<int64_t>& staleAreaIds,
                                    const int64_t maxNodeId)
{
    clear();
    _maxNodeId = maxNodeId;
    for (CtProtectedAreaRecord& record : records) {
        _records[record.nodeId] = std::move(record);
    }
    // orphaned blobs the storage spotted: clear them out on the next save
    for (const int64_t staleId : staleAreaIds) {
        _areaIdsToRemove.insert(staleId);
    }
    if (not staleAreaIds.empty()) {
        _pCtMainWin->background_save_needed();
    }
    // the tree was built before the areas were known, so the roots still show
    // whatever aux icon they had; refresh them now
    CtTreeStore& ctTreeStore = _pCtMainWin->get_tree_store();
    for (const auto& recordPair : _records) {
        CtTreeIter rootIter = ctTreeStore.get_node_from_node_id(recordPair.first);
        if (rootIter) ctTreeStore.update_node_aux_icon(rootIter);
    }
}

void CtProtectedAreas::clear()
{
    timer_stop();
    for (auto& keyPair : _derivedKeys) {
        CtCrypto::wipe(keyPair.second);
    }
    _derivedKeys.clear();
    _records.clear();
    _areaIdsToWrite.clear();
    _areaIdsToRemove.clear(); // another document may have an area with the same number
    _newAreas = NewAreas{};
    _sealedNodes.clear();
    _maxNodeId = 0;
}

std::vector<int64_t> CtProtectedAreas::area_ids() const
{
    std::vector<int64_t> ids;
    ids.reserve(_records.size());
    for (const auto& recordPair : _records) ids.push_back(recordPair.first);
    return ids;
}

int64_t CtProtectedAreas::enclosing_area_id(CtTreeIter iter) const
{
    while (iter) {
        const int64_t nodeId = iter.get_node_id();
        if (is_protected_root(nodeId)) return nodeId;
        iter = iter.parent();
    }
    return 0;
}

int64_t CtProtectedAreas::locked_area_of(const int64_t nodeId) const
{
    if (is_locked(nodeId)) return nodeId;
    if (_pCtMainWin->get_tree_store().get_node_from_node_id(nodeId)) return 0;
    for (const auto& [areaId, nodeIds] : _sealedNodes) {
        if (is_locked(areaId) and std::find(nodeIds.begin(), nodeIds.end(), nodeId) != nodeIds.end()) return areaId;
    }
    return 0;
}

CtTimelineEntry CtProtectedAreas::protected_timeline_entry(const int64_t areaId) const
{
    CtTimelineEntry entry;
    entry.nodeId = areaId;
    entry.actionType = CtTimelinePanel::PROTECTED_ACTION_TYPE;
    entry.actionDescription = _("Protected");
    if (CtTreeIter rootIter = _pCtMainWin->get_tree_store().get_node_from_node_id(areaId)) {
        entry.nodeName = rootIter.get_node_name().raw();
        entry.nodePath = CtMiscUtil::get_node_hierarchical_name(rootIter, " / ", false/*for_filename*/);
    }
    return entry;
}

int64_t CtProtectedAreas::timeline_entry_area_id(const CtTimelineEntry& entry) const
{
    if (_records.empty()) return 0;
    if (is_protected_root(entry.nodeId)) return entry.nodeId;
    CtTreeStore& ctTreeStore = _pCtMainWin->get_tree_store();
    if (CtTreeIter nodeIter = ctTreeStore.get_node_from_node_id(entry.nodeId)) {
        return enclosing_area_id(nodeIter);
    }
    for (const auto& recordPair : _records) {
        CtTreeIter rootIter = ctTreeStore.get_node_from_node_id(recordPair.first);
        if (not rootIter) continue;
        const std::string pathStart = CtMiscUtil::get_node_hierarchical_name(rootIter, " / ", false/*for_filename*/) + " / ";
        if (str::startswith(entry.nodePath, pathStart)) return recordPair.first;
    }
    return 0;
}

bool CtProtectedAreas::hide_timeline_content(std::vector<CtTimelineEntry>& entries,
                                             const std::unordered_map<int64_t, int64_t>& areaByNode) const
{
    std::vector<CtTimelineEntry> shown;
    bool changed{false};
    // the stay in an area being replaced: the positions of its entries in shown
    int64_t currAreaId{0};
    constexpr size_t none = std::numeric_limits<size_t>::max();
    size_t protectedIdx{none}, visitIdx{none};
    for (CtTimelineEntry& entry : entries) {
        int64_t areaId = timeline_entry_area_id(entry);
        if (0 == areaId) {
            const auto itArea = areaByNode.find(entry.nodeId);
            if (areaByNode.end() != itArea) areaId = itArea->second;
        }
        if (areaId != currAreaId) {
            currAreaId = areaId;
            protectedIdx = none;
            visitIdx = none;
        }
        if (0 == areaId) {
            shown.push_back(std::move(entry));
            continue;
        }
        const bool isVisit = CtTimelinePanel::VISIT_ACTION_TYPE == entry.actionType;
        if (entry.nodeId != areaId or (not isVisit and CtTimelinePanel::PROTECTED_ACTION_TYPE != entry.actionType)) {
            changed = true;
        }
        CtTimelineEntry hidden = protected_timeline_entry(areaId);
        hidden.timestamp = entry.timestamp;
        hidden.useDay = entry.useDay;
        if (isVisit) {
            hidden.actionType = entry.actionType;
            hidden.actionDescription = entry.actionDescription;
            // the visit that started the stay is the oldest, and comes after the actions
            if (none != visitIdx) {
                shown[visitIdx] = std::move(hidden);
                changed = true;
                continue;
            }
            visitIdx = shown.size();
        }
        else {
            if (none != protectedIdx) { // the newest is the one kept
                changed = true;
                continue;
            }
            protectedIdx = shown.size();
            if (none != visitIdx) {
                shown.insert(shown.begin() + visitIdx, std::move(hidden));
                std::swap(protectedIdx, visitIdx);
                changed = true;
                continue;
            }
        }
        shown.push_back(std::move(hidden));
    }
    entries = std::move(shown);
    return changed;
}

void CtProtectedAreas::hide_timeline_content_of(CtTreeIter iter)
{
    if (auto* pPanel = _pCtMainWin->get_timeline_panel()) pPanel->hide_protected_content();
    if (auto* pStorage = _pCtMainWin->get_ct_storage()) {
        std::vector<int64_t> nodeIds = _descendant_ids(iter);
        nodeIds.push_back(iter.get_node_id());
        pStorage->pending_hide_timeline_nodes(nodeIds, enclosing_area_id(iter));
    }
}

std::vector<int64_t> CtProtectedAreas::_descendant_ids(CtTreeIter rootIter) const
{
    return rootIter ? rootIter.get_children_node_ids() : std::vector<int64_t>{};
}

std::set<int64_t> CtProtectedAreas::node_ids_owned_by_areas() const
{
    std::set<int64_t> ids;
    if (_records.empty()) return ids;
    CtTreeStore& ctTreeStore = _pCtMainWin->get_tree_store();
    for (const auto& recordPair : _records) {
        CtTreeIter rootIter = ctTreeStore.get_node_from_node_id(recordPair.first);
        if (not rootIter) continue; // locked: the descendants are not in the tree
        for (const int64_t nodeId : _descendant_ids(rootIter)) ids.insert(nodeId);
    }
    return ids;
}

void CtProtectedAreas::_note_nodes(const CtTreeIter& rootIter)
{
    std::vector<int64_t> nodeIds = _descendant_ids(rootIter);
    for (const int64_t nodeId : nodeIds) _maxNodeId = std::max(_maxNodeId, nodeId);
    _sealedNodes[rootIter.get_node_id()] = std::move(nodeIds);
}

void CtProtectedAreas::_drop_descendants(CtTreeIter rootIter)
{
    auto* pBridge = _pCtMainWin->get_command_bridge();
    if (not pBridge or not pBridge->isActive()) {
        ctlog::error("!! {} the command bridge is required", __FUNCTION__);
        return;
    }
    // Remove through the model and let BridgeObserver::onNodeDeleted do the rest:
    // it erases the rows of the tree, cleans the navigation history and the bookmarks,
    // moves the cursor off a node about to die, and marks the rows for removal
    // from the database. Reimplementing that here would miss the stale iterator
    // guard it carries.
    std::vector<int64_t> childIds;
    for (CtTreeIter child = rootIter.first_child(); child; ++child) {
        childIds.push_back(child.get_node_id());
    }
    auto pDocModel = pBridge->getDocumentModel();
    for (const int64_t childId : childIds) {
        if (pDocModel->getNodeById(childId)) {
            pDocModel->removeNodeWithChildren(childId);
        }
    }
}

bool CtProtectedAreas::protect(CtTreeIter rootIter, const std::string& password, CtString& rError)
{
    if (not rootIter) { rError = _("Invalid node."); return false; }
    if (password.empty()) { rError = _("The Password Fields Must be Filled."); return false; }

    const int64_t rootNodeId = rootIter.get_node_id();
    if (is_protected_root(rootNodeId)) {
        rError = _("This node is already password protected.");
        return false;
    }
    if (0 != enclosing_area_id(rootIter)) {
        rError = _("This node is already inside a password protected area.");
        return false;
    }
    for (const int64_t descendantId : _descendant_ids(rootIter)) {
        if (is_protected_root(descendantId)) {
            rError = _("A password protected area cannot contain another one.");
            return false;
        }
    }
    const std::string payloadXml = CtProtectedAreaSerial::subtree_to_xml(_pCtMainWin, rootIter);
    if (payloadXml.empty()) { rError = _("Failed to read the content of the area."); return false; }

    CtProtectedAreaRecord record;
    record.nodeId = rootNodeId;
    record.tsLastSave = std::time(nullptr);
    if (not CtCrypto::seal(payloadXml, password, record.envelope)) {
        rError = _("Failed to encrypt the content of the area.");
        return false;
    }
    std::string derivedKey = CtCrypto::derive_key(password, record.envelope.kdfSalt, record.envelope.kdfIterations);
    if (derivedKey.empty()) { rError = _("Failed to derive the encryption key."); return false; }

    _records[rootNodeId] = std::move(record);
    _derivedKeys[rootNodeId] = std::move(derivedKey);
    _areaIdsToWrite.insert(rootNodeId);
    _note_nodes(rootIter);
    _pCtMainWin->get_tree_store().update_node_aux_icon(rootIter);
    _newAreas.areaIds.insert(rootNodeId);
    _newAreas.nodes[rootNodeId] = rootIter.get_node_creating_time();
    for (const int64_t descendantId : _descendant_ids(rootIter)) {
        _newAreas.nodes[descendantId] = _pCtMainWin->get_tree_store().get_node_from_node_id(descendantId).get_node_creating_time();
    }

    // the descendants keep living in the tree while the area is unlocked, but
    // their rows must go: from now on they exist only inside the blob
    std::vector<int64_t> descendantIds = _descendant_ids(rootIter);
    if (not descendantIds.empty()) {
        _pCtMainWin->get_ct_storage()->pending_rm_db_nodes(descendantIds);
    }
    hide_timeline_content_of(rootIter);
    // and the root's own row must be rewritten, or the plaintext that was
    // already saved in its txt column would simply stay there
    rootIter.pending_edit_db_node_prop();
    rootIter.pending_edit_db_node_buff();
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &rootIter);
    timer_restart();
    return true;
}

bool CtProtectedAreas::_reseal_from_tree(const int64_t nodeId, CtString& rError)
{
    auto itRecord = _records.find(nodeId);
    auto itKey = _derivedKeys.find(nodeId);
    if (_records.end() == itRecord or _derivedKeys.end() == itKey) {
        rError = _("The area is not unlocked.");
        return false;
    }
    CtTreeIter rootIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (not rootIter) { rError = _("Invalid node."); return false; }

    const std::string payloadXml = CtProtectedAreaSerial::subtree_to_xml(_pCtMainWin, rootIter);
    if (payloadXml.empty()) { rError = _("Failed to read the content of the area."); return false; }
    // seal_with_key keeps the salt, so the derived key stays valid and the
    // expensive derivation is not repeated; only the iv is fresh
    if (not CtCrypto::seal_with_key(payloadXml, itKey->second, itRecord->second.envelope)) {
        rError = _("Failed to encrypt the content of the area.");
        return false;
    }
    itRecord->second.tsLastSave = std::time(nullptr);
    _areaIdsToWrite.insert(nodeId);
    _note_nodes(rootIter);
    return true;
}

void CtProtectedAreas::_purge_history(const int64_t areaId)
{
    CtCommandBridge* const pBridge = _pCtMainWin->get_command_bridge();
    if (not pBridge or not pBridge->isActive()) return;
    std::map<int64_t, int64_t> parentIds;
    _pCtMainWin->get_tree_store().foreach([&parentIds](CtTreeIter& treeIter) {
        const CtTreeIter parentIter = treeIter.parent();
        parentIds[treeIter.get_node_id()] = parentIter ? parentIter.get_node_id() : 0;
        return false; /* continue */
    });
    pBridge->getCommandManager().forgetArea(areaId, parentIds);
}

bool CtProtectedAreas::seal_changes_below(CtTreeIter topIter, CtString& rError)
{
    std::vector<int64_t> nodeIds = _descendant_ids(topIter);
    nodeIds.push_back(topIter.get_node_id());
    for (const int64_t nodeId : nodeIds) {
        if (not is_unlocked(nodeId)) continue;
        if (_has_changes(_pCtMainWin->get_tree_store().get_node_from_node_id(nodeId)) and not _reseal_from_tree(nodeId, rError)) return false;
    }
    return true;
}

void CtProtectedAreas::_forget_key(const int64_t nodeId)
{
    const auto it = _derivedKeys.find(nodeId);
    if (_derivedKeys.end() == it) return;
    CtCrypto::wipe(it->second);
    _derivedKeys.erase(it);
}

bool CtProtectedAreas::lock(const int64_t nodeId, CtString& rError)
{
    if (not is_protected_root(nodeId)) { rError = _("This node is not password protected."); return false; }
    if (not is_unlocked(nodeId)) return true; // already locked, nothing to do

    CtTreeIter rootIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (not rootIter) {
        // Deleted: the undo of the deletion brings it back locked. Its encrypted text was made before the deletion
        _purge_history(nodeId);
        _forget_key(nodeId);
        _pCtMainWin->get_ct_actions()->area_was_locked();
        return true;
    }

    // What the user is in the middle of ends here, while its node is still in the tree
    _pCtMainWin->get_ct_actions()->embfiles_take_changes_before_lock();
    _pCtMainWin->get_tool_strip().save_waiting_value();
    _pCtMainWin->active_text_view().commit_composition();
    if (_pCtMainWin->get_drawing_overlay()->isDrawingMode() and nodeId == enclosing_area_id(_pCtMainWin->curr_tree_iter())) {
        _pCtMainWin->get_drawing_overlay()->setDrawingMode(false);
    }
    if (auto* pBridge = _pCtMainWin->get_command_bridge()) {
        pBridge->endWidgetEdit();
        pBridge->endTextEditSession();
    }

    const bool isSealedAgain = _has_changes(rootIter);
    if (isSealedAgain and not _reseal_from_tree(nodeId, rError)) return false;

    // Undo must not be able to resurrect the plaintext of nodes that are about
    // to leave the tree, and the root's own content is cleared too.
    _purge_history(nodeId);

    // Was the cursor inside the area, the root included? If so it has to leave
    // before the nodes are torn down: BridgeObserver::onNodeDeleted re-selects a
    // neighbour when the selected node is deleted, and doing that in the middle
    // of dropping a whole subtree re-enters and hangs. The target is picked now,
    // while the tree is whole, and it is outside the area so it cannot be one of
    // the nodes about to go.
    _drop_descendants(rootIter);

    // and the root keeps its row but not its content
    rootIter.set_node_text_buffer(_pCtMainWin->get_new_text_buffer(), false/*isEdit*/);
    // The model node of the root must be emptied as well: the drawing overlay
    // renders the canvases from the model and the storage writes them from
    // there, so leaving them in place would keep the drawings on screen and
    // save them outside the encrypted blob.
    {
        auto* pBridge = _pCtMainWin->get_command_bridge();
        if (pBridge and pBridge->isActive()) {
            auto pDocModel = pBridge->getDocumentModel();
            auto pNodeModel = pDocModel->getNodeById(nodeId);
            if (pNodeModel) {
                pNodeModel->setContent(CtNodeContent{});
                pNodeModel->getDrawingCanvasesMut().clear();
                // without the notification of the model, that says that the document has changed
                rootIter.set_drawing_canvases({});
                _pCtMainWin->drawings_changed();
            }
        }
    }

    _forget_key(nodeId);
    _pCtMainWin->get_tree_store().update_node_aux_icon(rootIter);

    // The text view keeps rendering the buffer object it was handed, so
    // replacing a node's buffer does not by itself change what is on screen:
    // without this the content stayed visible after the area had closed.
    // Re-applying whatever ends up selected is enough; moving the cursor is left
    // to BridgeObserver::onNodeDeleted, which already does it when the selected
    // node is one of the ones being dropped.
    // Another page keeps its tables, and the cell that is being edited.
    CtTreeIter currIterAfter = _pCtMainWin->curr_tree_iter();
    if (currIterAfter) {
        if (_pCtMainWin->get_text_view().get_buffer() != currIterAfter.get_node_text_buffer()) {
            _pCtMainWin->get_tree_store().text_view_apply_textbuffer(currIterAfter, &_pCtMainWin->get_text_view());
        }
        if (auto* pBridge = _pCtMainWin->get_command_bridge()) {
            pBridge->beginTextEditSession(currIterAfter.get_node_id());
            pBridge->resumeCellEdit();
        }
    }

    _pCtMainWin->get_ct_actions()->area_was_locked();
    // What was only read is in the file already
    if (isSealedAgain) _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &rootIter);
    return true;
}

void CtProtectedAreas::lock_all()
{
    CtString error;
    for (const int64_t nodeId : area_ids()) {
        if (is_unlocked(nodeId) and not lock(nodeId, error)) {
            ctlog::error("!! {} node {}: {}", __FUNCTION__, nodeId, error.raw());
        }
    }
}

bool CtProtectedAreas::unlock(const int64_t nodeId, const std::string& password, CtString& rError)
{
    auto itRecord = _records.find(nodeId);
    if (_records.end() == itRecord) { rError = _("This node is not password protected."); return false; }

    CtTreeIter rootIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (not rootIter) { rError = _("Invalid node."); return false; }

    std::string derivedKey = CtCrypto::derive_key(password,
                                                  itRecord->second.envelope.kdfSalt,
                                                  itRecord->second.envelope.kdfIterations);
    const auto itKey = _derivedKeys.find(nodeId);
    if (_derivedKeys.end() != itKey) {
        // nothing to restore, but the password still has to be the right one: changing
        // it and removing the protection rely on this check
        const bool rightPassword = not derivedKey.empty() and derivedKey == itKey->second;
        CtCrypto::wipe(derivedKey);
        if (not rightPassword) rError = _("Wrong Password");
        return rightPassword;
    }
    std::string payloadXml;
    if (not CtCrypto::unseal_with_key(itRecord->second.envelope, derivedKey, payloadXml)) {
        CtCrypto::wipe(derivedKey);
        rError = _("Wrong Password");
        return false;
    }
    bool isRenumbered{false};
    const bool restored = CtProtectedAreaSerial::subtree_from_xml(_pCtMainWin, payloadXml, rootIter, &isRenumbered);
    CtCrypto::wipe(payloadXml);
    if (not restored) {
        CtCrypto::wipe(derivedKey);
        rError = _("Failed to restore the content of the area.");
        return false;
    }

    // the restored nodes exist in the tree only; register them in the model.
    // CtDocumentModel::addNode does not notify, so this cannot create duplicate
    // rows (unlike removeNodeWithChildren, which does notify)
    auto* pBridge = _pCtMainWin->get_command_bridge();
    if (pBridge and pBridge->isActive()) {
        for (CtTreeIter child = rootIter.first_child(); child; ++child) {
            pBridge->registerSubtreeInModel(child, nodeId);
        }
    }
    _derivedKeys[nodeId] = std::move(derivedKey);
    const int64_t maxNodeIdBefore = _maxNodeId;
    _note_nodes(rootIter);
    if (isRenumbered) _sealedNodes.erase(nodeId); // the encrypted text has the old numbers
    // the document of an older version does not have the highest number
    if (isRenumbered or _maxNodeId > maxNodeIdBefore) _pCtMainWin->background_save_needed();
    _pCtMainWin->get_tree_store().update_node_aux_icon(rootIter);
    // the text view still has the empty page of the locked area
    if (CtTreeIter currIter = _pCtMainWin->curr_tree_iter(); currIter and currIter.get_node_id() == nodeId) {
        _pCtMainWin->get_tree_store().text_view_apply_textbuffer(currIter, &_pCtMainWin->get_text_view());
    }
    // now that its nodes are in the tree, every entry an earlier version wrote on them
    // can be recognised
    if (auto* pPanel = _pCtMainWin->get_timeline_panel()) pPanel->hide_protected_content();
    if (auto* pStorage = _pCtMainWin->get_ct_storage()) pStorage->hide_protected_content_in_timeline_file();
    timer_restart();
    return true;
}

bool CtProtectedAreas::unprotect(const int64_t nodeId, const std::string& password, CtString& rError)
{
    if (not is_protected_root(nodeId)) { rError = _("This node is not password protected."); return false; }
    // the password is required even when already unlocked, so that walking away
    // from an unlocked screen is not enough to strip the protection
    if (not unlock(nodeId, password, rError)) return false;

    CtTreeIter rootIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (not rootIter) { rError = _("Invalid node."); return false; }

    _forget_key(nodeId);
    _records.erase(nodeId);
    _areaIdsToWrite.erase(nodeId);
    _newAreas.areaIds.erase(nodeId);
    // the blob must be deleted from the document as well, otherwise reopening
    // reads it back and the area returns from the dead
    _areaIdsToRemove.insert(nodeId);
    _pCtMainWin->get_tree_store().update_node_aux_icon(rootIter);

    // the root's own content moves back out of the blob and into its row
    rootIter.pending_edit_db_node_prop();
    rootIter.pending_edit_db_node_buff();

    // the descendants get rows of their own again
    CtTreeStore& ctTreeStore = _pCtMainWin->get_tree_store();
    for (const int64_t descendantId : _descendant_ids(rootIter)) {
        CtTreeIter descendantIter = ctTreeStore.get_node_from_node_id(descendantId);
        if (descendantIter) descendantIter.pending_new_db_node();
    }
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &rootIter);
    return true;
}

std::vector<const CtProtectedAreaRecord*> CtProtectedAreas::records_for_save(const bool all, const CtTreeIter& topIter/*= CtTreeIter{}*/)
{
    std::vector<const CtProtectedAreaRecord*> records;
    for (const auto& [nodeId, record] : _records) {
        const CtTreeIter rootIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
        if (not rootIter) {
            // deleted: the document loses it with its node, and undo needs it to be written again
            _areaIdsToWrite.insert(nodeId);
            continue;
        }
        if (topIter) {
            CtTreeIter iter = rootIter;
            while (iter and iter.get_node_id() != topIter.get_node_id()) iter = iter.parent();
            if (not iter) continue;
        }
        // an unlocked area is sealed from what is in the tree; a locked one
        // already holds the bytes that must be written
        CtString error;
        if (is_unlocked(nodeId) and _has_changes(rootIter) and not _reseal_from_tree(nodeId, error)) {
            throw std::runtime_error(error);
        }
        if (all or 0u != _areaIdsToWrite.count(nodeId)) records.push_back(&record);
    }
    return records;
}

void CtProtectedAreas::note_saved()
{
    _areaIdsToRemove.clear();
    for (auto it = _areaIdsToWrite.begin(); it != _areaIdsToWrite.end();) {
        // the deleted ones are not in the document
        if (_pCtMainWin->get_tree_store().get_node_from_node_id(*it)) it = _areaIdsToWrite.erase(it);
        else ++it;
    }
}

CtProtectedAreas::NewAreas CtProtectedAreas::get_new_saved_areas() const
{
    NewAreas ret;
    for (const int64_t areaId : _newAreas.areaIds) {
        if (is_protected_root(areaId) and 0u == _areaIdsToWrite.count(areaId)) ret.areaIds.insert(areaId);
    }
    if (ret.areaIds.empty()) return ret;
    for (const auto& [nodeId, creation] : _newAreas.nodes) {
        // one that has left its area is in the document without encryption
        const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
        if (not treeIter or 0 != enclosing_area_id(treeIter)) ret.nodes[nodeId] = creation;
    }
    return ret;
}

bool CtProtectedAreas::are_new_areas_in(const std::vector<CtProtectedAreaRecord>& records) const
{
    for (const int64_t areaId : get_new_saved_areas().areaIds) {
        const auto it = std::find_if(records.begin(), records.end(), [areaId](const CtProtectedAreaRecord& record) { return areaId == record.nodeId; });
        if (records.end() == it) return false;
        const CtCrypto::CtEncryptedEnvelope &inFile = it->envelope, &here = _records.at(areaId).envelope;
        if (inFile.version != here.version or inFile.kdfIterations != here.kdfIterations or inFile.kdfSalt != here.kdfSalt or inFile.iv != here.iv or
            inFile.mac != here.mac or inFile.payload != here.payload) return false;
        const auto itKey = _derivedKeys.find(areaId);
        if (_derivedKeys.end() == itKey) continue; // locked: only the comparison is possible
        std::string payloadXml;
        const bool isReadable = CtCrypto::unseal_with_key(inFile, itKey->second, payloadXml) and not payloadXml.empty();
        CtCrypto::wipe(payloadXml);
        if (not isReadable) return false;
    }
    return true;
}

void CtProtectedAreas::forget_new_saved_areas()
{
    for (const int64_t areaId : get_new_saved_areas().areaIds) _newAreas.areaIds.erase(areaId);
    if (_newAreas.areaIds.empty()) _newAreas.nodes.clear();
}

void CtProtectedAreas::put_new_areas(NewAreas newAreas)
{
    for (auto it = newAreas.areaIds.begin(); it != newAreas.areaIds.end();) {
        it = is_protected_root(*it) ? std::next(it) : newAreas.areaIds.erase(it);
    }
    if (not newAreas.areaIds.empty()) _newAreas = std::move(newAreas);
}

bool CtProtectedAreas::_has_changes(CtTreeIter rootIter) const
{
    const auto itSealed = _sealedNodes.find(rootIter.get_node_id());
    const std::vector<int64_t> nodeIds = _descendant_ids(rootIter);
    if (_sealedNodes.end() == itSealed or itSealed->second != nodeIds) return true;
    const auto& pending = _pCtMainWin->get_ct_storage()->get_storage_sync_pending()->nodes_to_write_dict;
    return 0u != pending.count(rootIter.get_node_id()) or
           std::any_of(nodeIds.begin(), nodeIds.end(), [&pending](const int64_t nodeId) { return 0u != pending.count(nodeId); });
}

int CtProtectedAreas::_lock_time() const
{
    return std::max(0, _pCtMainWin->get_ct_config()->protectedAreaLockMinutes) * msPerMinute;
}

void CtProtectedAreas::_lock_when_idle()
{
    if (_derivedKeys.empty()) return; // the next unlock starts it again
    // Someone is there when a window is closed or a drag ends, also when the window belongs to the system
    const bool isBusy = _pCtMainWin->is_user_busy();
    if (isBusy) note_activity();
    const qint64 left = _lock_time() - _idleTime.elapsed();
    if (left > 0) {
        _lockTimer.start(static_cast<int>(isBusy ? std::min<qint64>(left, 1000) : left));
        return;
    }
    ctlog::debug("protected areas: relocking after {} idle min", _pCtMainWin->get_ct_config()->protectedAreaLockMinutes);
    lock_all();
    if (not _derivedKeys.empty()) timer_restart(); // one could not be encrypted
}

void CtProtectedAreas::timer_stop()
{
    _lockTimer.stop();
}

void CtProtectedAreas::timer_restart()
{
    timer_stop();
    note_activity();
    if (_records.empty()) return; // nothing to relock in this document
    if (0 == _lock_time()) {
        ctlog::debug("protected areas: inactivity relock disabled");
        return;
    }
    _lockTimer.start(_lock_time());
}

bool CtProtectedAreas::change_password(const int64_t nodeId, const std::string& newPassword, CtString& rError)
{
    if (not is_protected_root(nodeId)) { rError = _("This node is not password protected."); return false; }
    if (not is_unlocked(nodeId)) { rError = _("The area is not unlocked."); return false; }
    if (newPassword.empty()) { rError = _("The Password Fields Must be Filled."); return false; }

    CtTreeIter rootIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (not rootIter) { rError = _("Invalid node."); return false; }

    const std::string payloadXml = CtProtectedAreaSerial::subtree_to_xml(_pCtMainWin, rootIter);
    if (payloadXml.empty()) { rError = _("Failed to read the content of the area."); return false; }

    // a brand new salt, so the old derived key cannot open the new blob
    CtCrypto::CtEncryptedEnvelope envelope;
    if (not CtCrypto::seal(payloadXml, newPassword, envelope)) {
        rError = _("Failed to encrypt the content of the area.");
        return false;
    }
    std::string derivedKey = CtCrypto::derive_key(newPassword, envelope.kdfSalt, envelope.kdfIterations);
    if (derivedKey.empty()) { rError = _("Failed to derive the encryption key."); return false; }

    auto itKey = _derivedKeys.find(nodeId);
    if (_derivedKeys.end() != itKey) CtCrypto::wipe(itKey->second);
    _derivedKeys[nodeId] = std::move(derivedKey);
    _records[nodeId].envelope = std::move(envelope);
    _records[nodeId].tsLastSave = std::time(nullptr);
    _areaIdsToWrite.insert(nodeId);
    _note_nodes(rootIter);
    return true;
}

