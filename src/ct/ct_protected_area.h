/*
 * ct_protected_area.h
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

#include "ct_crypto.h"
#include "ct_types.h"
#include "ct_treestore.h"
#include <QElapsedTimer>
#include <QTimer>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class CtMainWin;

// One password protected area: the subtree rooted at nodeId, serialised to XML
// and encrypted. While the area is locked these bytes are all that exists of the
// descendants; they have no rows of their own in any table.
struct CtProtectedAreaRecord
{
    int64_t                        nodeId{0};
    CtCrypto::CtEncryptedEnvelope envelope;
    int64_t                        tsLastSave{0};
};

// Serialisation of a protected subtree to and from the XML that goes inside the
// encrypted payload, in the format of the XML documents of cherrytree. Only the walk of
// the subtree lives here: CtStorageXmlHelper::node_to_xml handles a single node.
namespace CtProtectedAreaSerial {

// The subtree rooted at rootIter, the root node itself included, as a standalone
// XML document. Empty string on failure.
std::string subtree_to_xml(CtMainWin* pCtMainWin, CtTreeIter& rootIter);

// Rebuild from such a document: the root's own content is applied to rootIter and
// the descendants are appended beneath it. rootIter must have no children.
// A descendant whose number another node has gets a new one, also in the links and the
// bookmarks of the area; pRenumbered tells whether there was any.
bool subtree_from_xml(CtMainWin* pCtMainWin, const std::string& xmlText, CtTreeIter& rootIter, bool* pRenumbered = nullptr);

} // namespace CtProtectedAreaSerial

// Runtime owner of the password protected areas of the open document.
//
// Holds only CtMainWin*: CtMainWin::_reset_CtTreestore_CtTreeview() destroys and
// rebuilds the tree store on every document open or save as, so a cached
// CtTreeStore& or CtTreeView* would dangle.
//
// The password is a parameter rather than something this class prompts for, so
// that it stays testable without a display. The dialogs live in the UI layer.
class CtProtectedAreas
{
public:
    explicit CtProtectedAreas(CtMainWin* pCtMainWin);
    ~CtProtectedAreas() { clear(); }

    CtProtectedAreas(const CtProtectedAreas&) = delete;
    CtProtectedAreas& operator=(const CtProtectedAreas&) = delete;

    // document lifecycle
    // every area starts locked; staleAreaIds are blobs the storage found orphaned
    void load_records(std::vector<CtProtectedAreaRecord> records,
                      const std::vector<int64_t>& staleAreaIds = {},
                      const int64_t maxNodeId = 0);
    void clear();                                                  // wipes the derived keys

    // queries
    bool   has_any() const { return not _records.empty(); }
    bool   is_protected_root(const int64_t nodeId) const { return 0u != _records.count(nodeId); }
    bool   is_unlocked(const int64_t nodeId) const { return 0u != _derivedKeys.count(nodeId); }
    bool   is_locked(const int64_t nodeId) const { return is_protected_root(nodeId) and not is_unlocked(nodeId); }
    // the protected root at or above this node, 0 when the node is not in an area
    int64_t enclosing_area_id(CtTreeIter iter) const;
    // The locked area that has the content of this node: its root, or the one that the node was in when it was
    // locked. 0 when there is none
    int64_t locked_area_of(const int64_t nodeId) const;
    std::vector<int64_t> area_ids() const;
    // The highest number that is known of a node in the areas, also while they are locked. In a document of
    // an older version it is not known until they are unlocked
    int64_t max_node_id() const { return _maxNodeId; }

    // The timeline is kept in a file of its own without encryption, so for what happens
    // inside an area it only says "Visited" or "Protected", on the root of the area.
    // The "Protected" entry for an area, without the time
    CtTimelineEntry protected_timeline_entry(const int64_t areaId) const;
    // The area of the node of a timeline entry, 0 when it is not in one. A node not in
    // the tree (locked away, or deleted) is recognised by the path in the entry.
    int64_t timeline_entry_area_id(const CtTimelineEntry& entry) const;
    // Replaces the entries on nodes in areas, and on the nodes in areaByNode, with one
    // "Protected" and one "Visited" entry for each stay in an area. The entries are
    // newest first. False when there was nothing to replace.
    bool hide_timeline_content(std::vector<CtTimelineEntry>& entries,
                               const std::unordered_map<int64_t, int64_t>& areaByNode = {}) const;
    // Does the same in the open timeline for a node now in an area and those below it;
    // the timeline file is written with the document
    void hide_timeline_content_of(CtTreeIter iter);

    // Node ids that must not get rows of their own: every descendant of every
    // protected root currently present in the tree. The roots themselves keep
    // their rows, so they stay visible while locked.
    std::set<int64_t> node_ids_owned_by_areas() const;

    // lifecycle of one area
    bool protect(CtTreeIter rootIter, const std::string& password, CtString& rError);
    bool unprotect(const int64_t nodeId, const std::string& password, CtString& rError);
    // the password is checked also when the area is already unlocked
    bool unlock(const int64_t nodeId, const std::string& password, CtString& rError);
    // re-seals an already unlocked area under a new password, with a fresh salt
    bool change_password(const int64_t nodeId, const std::string& newPassword, CtString& rError);
    // One that was deleted while it was unlocked is locked when undo brings it back
    bool lock(const int64_t nodeId, CtString& rError);
    void lock_all();
    // Encrypts again the unlocked areas with changes, topIter or below it: they are about to be deleted,
    // and can be locked before undo brings them back
    bool seal_changes_below(CtTreeIter topIter, CtString& rError);

    // storage integration: the areas to write to the document, all of them for a new file.
    // With a topIter, only the ones whose root is that node or is below it.
    // Seals again the ones with changes. Throws when that fails
    std::vector<const CtProtectedAreaRecord*> records_for_save(const bool all, const CtTreeIter& topIter = CtTreeIter{});
    // the document has what records_for_save gave, and not the areas to remove
    void note_saved();
    // Areas whose blob must be deleted from the document, because the protection
    // was removed or the record turned out to be stale. They stay until note_saved
    const std::set<int64_t>& area_ids_to_remove() const { return _areaIdsToRemove; }

    // The protections that the document has since it was opened, for the question about the backups from before them
    // (CtMainWin::offer_to_delete_backups). For each area, the numbers of its nodes at that time, with their creation
    struct NewAreas {
        std::set<int64_t> areaIds;
        std::map<int64_t, int64_t> nodes;
    };
    // Only the ones that are in the file of the document
    NewAreas get_new_saved_areas() const;
    // Whether these records, read from the file, have the new areas as they are here
    bool are_new_areas_in(const std::vector<CtProtectedAreaRecord>& records) const;
    void forget_new_saved_areas();
    // The same document is opened again. What was not saved then is not protected in it
    NewAreas take_new_areas() { return std::exchange(_newAreas, NewAreas{}); }
    void     put_new_areas(NewAreas newAreas);

    // Inactivity relock. The areas lock when the user has done nothing in the window for the time
    // of the preferences. While he is busy with something that works with the pages
    // (CtMainWin::is_user_busy) they stay open, and the time counts from its end.
    void timer_restart();
    void timer_stop();
    void note_activity() { _idleTime.start(); }
    int msPerMinute{60*1000}; // shorter in the tests

private:
    // collects the ids of every node below rootIter, deepest last
    std::vector<int64_t> _descendant_ids(CtTreeIter rootIter) const;
    // drops the descendants from the model, which makes the observer tear down
    // the rows of the tree, the nav history, the bookmarks and the pending db state
    void _drop_descendants(CtTreeIter rootIter);
    bool _reseal_from_tree(const int64_t nodeId, CtString& rError);
    // Undo and redo must not bring back the text of the area
    void _purge_history(const int64_t areaId);
    void _forget_key(const int64_t nodeId);
    void _lock_when_idle();
    int _lock_time() const; // milliseconds, 0 for never
    // the area has these nodes now, in the tree and in its encrypted text
    void _note_nodes(const CtTreeIter& rootIter);
    // whether the nodes of an unlocked area changed since it was sealed
    bool _has_changes(CtTreeIter rootIter) const;

    NewAreas          _newAreas;
    std::set<int64_t> _areaIdsToRemove;
    std::set<int64_t> _areaIdsToWrite;                    // sealed since the document was saved, or deleted
    std::map<int64_t, std::vector<int64_t>> _sealedNodes; // the nodes of an area when it was sealed or unlocked
    int64_t _maxNodeId{0};

    CtMainWin* const _pCtMainWin;
    QTimer _lockTimer;
    QElapsedTimer _idleTime;
    std::map<int64_t, CtProtectedAreaRecord> _records;
    std::map<int64_t, std::string>           _derivedKeys; // unlocked areas only
};
