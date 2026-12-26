/*
 * ct_treestore.h
 *
 * Copyright 2009-2026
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

#include "ct_document_model.h"
#include "ct_text_buffer.h"
#include "ct_types.h"
#include <QAbstractItemModel>
#include <functional>
#include <list>
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

class CtMainWin;
class CtTextView;
class CtTreeView;
struct CtTreeRow;

struct CtNodeData : public CtNodeProps
{
    int64_t                      nodeId{0};
    int64_t                      sequence{-1};
    CtTextBufferPtr              pTextBuffer;        // empty until the page is needed
    std::vector<CtDrawingCanvas> drawingCanvases;
};

// A row of the tree. It turns to false when the row is removed, or after the last one of its siblings
class CtTreeIter
{
public:
    CtTreeIter() = default;
    CtTreeIter(const std::shared_ptr<CtTreeRow>& pRow, CtMainWin* pCtMainWin) : _pRow{pRow}, _pCtMainWin{pCtMainWin} {}

    explicit operator bool() const { return not _pRow.expired(); }
    // Next and previous sibling
    CtTreeIter& operator++();
    CtTreeIter& operator--();
    CtTreeIter  operator++(int) { CtTreeIter ret{*this}; ++*this; return ret; }
    CtTreeIter  operator--(int) { CtTreeIter ret{*this}; --*this; return ret; }
    friend bool operator==(const CtTreeIter& a, const CtTreeIter& b) { return a._pRow.lock() == b._pRow.lock(); }
    friend bool operator!=(const CtTreeIter& a, const CtTreeIter& b) { return not (a == b); }

    CtTreeIter  parent() const;
    CtTreeIter  first_child() const;
    CtTreeIter  last_child() const;
    int         get_position() const;       // among its siblings
    int         get_depth() const;          // 0 for the nodes at the top
    std::string get_path() const;           // such as 0:2:1

    bool          get_node_is_excluded_from_search() const;
    void          set_node_is_excluded_from_search(const bool val);
    bool          get_node_children_are_excluded_from_search() const;
    void          set_node_children_are_excluded_from_search(const bool val);
    bool          get_node_line_wrap() const;
    void          set_node_line_wrap(const bool val);
    bool          get_node_is_hidden_from_agent() const;
    void          set_node_is_hidden_from_agent(const bool val);
    bool          get_node_children_are_hidden_from_agent() const;
    void          set_node_children_are_hidden_from_agent(const bool val);
    bool          get_node_is_bold() const;
    bool          get_node_is_italic() const;
    bool          get_node_is_underline() const;
    bool          get_node_is_strikethrough() const;
    void          set_node_is_bold(const bool val);
    void          set_node_is_italic(const bool val);
    void          set_node_is_underline(const bool val);
    void          set_node_is_strikethrough(const bool val);
    bool          get_node_read_only() const;
    void          set_node_read_only(const bool val);
    int64_t       get_node_sequence() const;
    void          set_node_sequence(const int64_t num);
    int64_t       get_node_id() const;
    std::vector<int64_t> get_children_node_ids() const;
    uint32_t      get_node_custom_icon_id() const;
    std::string   get_node_icon() const;
    std::string   get_node_aux_icon() const; // the small one beside the first
    CtString      get_node_name() const;
    void          set_node_name(const CtString& node_name);
    CtString      get_node_tags() const;
    std::string   get_node_foreground() const;
    int64_t       get_node_creating_time() const;
    int64_t       get_node_modification_time() const;
    void          set_node_modification_time(const int64_t modification_time);

    void            set_node_text_buffer(const CtTextBufferPtr& new_buffer);
    // Reads the page from the file the first time
    CtTextBufferPtr get_node_text_buffer() const;
    bool            get_node_buffer_already_loaded() const;

    const std::vector<CtDrawingCanvas>& get_drawing_canvases() const;
    void set_drawing_canvases(const std::vector<CtDrawingCanvas>& canvases);

    void pending_edit_db_node_prop();
    void pending_edit_db_node_buff();
    void pending_edit_db_node_hier();
    void pending_new_db_node();

    static bool get_hit_exclusion_from_search() { return _hitExclusionFromSearch; }
    static void clear_hit_exclusion_from_search() { _hitExclusionFromSearch = false; }

private:
    friend class CtTreeStore;
    std::shared_ptr<CtTreeRow> _row(const char* func) const;

    std::weak_ptr<CtTreeRow> _pRow;
    CtMainWin*               _pCtMainWin{nullptr};

    static bool _hitExclusionFromSearch;
};
using CtTreeRowIter = CtTreeIter;

namespace CtMiscUtil {

// The name of the node with the ones of the nodes above it
std::string get_node_hierarchical_name(const CtTreeIter& tree_iter,
                                       const char* separator = "--",
                                       const bool for_filename = true,
                                       const bool root_to_leaf = true,
                                       const bool trail_node_id = false,
                                       const char* trailer = "");

} // namespace CtMiscUtil

CtNodeProps nodePropsFromIter(const CtTreeIter& iter);
// Everything but the text
CtNodeData nodeDataFromModel(const CtNodeModel& node);

// The nodes of the document, as the tree view shows them
class CtTreeStore : public QAbstractItemModel
{
    Q_OBJECT
public:
    static constexpr int ROLE_AUX_ICON = Qt::UserRole + 1;   // name of the small icon after the one of the node
    static constexpr const char* DRAG_MIME = "application/x-morello-node";

    explicit CtTreeStore(CtMainWin* pCtMainWin);
    ~CtTreeStore() override;

    // ---- QAbstractItemModel
    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex{}) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex{}) const override;
    int columnCount(const QModelIndex& = QModelIndex{}) const override { return 1; }
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    Qt::DropActions supportedDropActions() const override { return Qt::MoveAction; }
    QStringList mimeTypes() const override { return {DRAG_MIME}; }
    QMimeData* mimeData(const QModelIndexList& indexes) const override;

    QModelIndex to_index(const CtTreeIter& treeIter) const;
    CtTreeIter  to_iter(const QModelIndex& index) const;

    // ---- rows
    CtTreeIter get_iter_first() const;
    CtTreeIter get_ct_iter_first() const { return get_iter_first(); }
    CtTreeIter get_iter(const std::string& path) const;
    // In the order of the tree. It stops when the function returns true
    bool       foreach(const std::function<bool(CtTreeIter&)>& func) const;
    size_t     nodes_count() const { return _byId.size(); }
    bool       empty() const;

    CtTreeIter append_node(const CtNodeData& nodeData, const CtTreeIter& parentIter = {});
    // position -1 is after the last one
    CtTreeIter insert_node(const CtNodeData& nodeData, const CtTreeIter& parentIter, int position);
    CtTreeIter insert_node_after(const CtNodeData& nodeData, const CtTreeIter& afterIter);
    void       remove_node(const CtTreeIter& treeIter);
    void       move_node(const CtTreeIter& treeIter, const CtTreeIter& newParentIter, int newPosition);
    void       clear();

    CtNodeData get_node_data(const CtTreeIter& treeIter, const bool loadTextBuffer) const;
    void       update_node_data(const CtTreeIter& treeIter, const CtNodeData& nodeData);
    void       update_node_props(const CtTreeIter& treeIter, const CtNodeProps& props);
    void       update_node_icon(const CtTreeIter& treeIter);
    void       update_node_aux_icon(const CtTreeIter& treeIter);
    void       update_nodes_icon();

    // ---- the views
    void        text_view_apply_textbuffer(CtTreeIter& treeIter, CtTextView* pTextView);
    void        treeview_set_tree_path_n_text_cursor(CtTreeView* pTreeView,
                                                     const std::string& node_path,
                                                     const CtFileOffset cursor_pos,
                                                     const int v_adj_val);
    std::string treeview_get_tree_expanded_collapsed_string(const CtTreeView& treeView) const;
    void        treeview_set_tree_expanded_collapsed_string(const std::string& expanded_collapsed_string, CtTreeView& treeView);

    // ---- the document
    // A number that no node has, also not the ones deleted since the last save
    int64_t                         node_id_get() const;
    void                            add_used_tags(const CtString& tags);
    const std::set<CtString>&       get_used_tags() const { return _usedTags; }
    CtString                        get_node_name_from_node_id(const int64_t node_id) const;
    CtTreeIter                      get_node_from_node_id(const int64_t node_id) const;
    CtTreeIter                      get_node_from_node_name(const CtString& node_name) const;

    // Bookmarks are not shown: the ones of the file are kept, for cherrytree
    bool                            is_node_bookmarked(const int64_t node_id) const;
    bool                            bookmarks_add(const int64_t nodeId);
    bool                            bookmarks_remove(const int64_t nodeId);
    const std::list<int64_t>&       bookmarks_get() const { return _bookmarks; }
    void                            bookmarks_set(const std::list<int64_t>& bookmarks) { _bookmarks = bookmarks; }

    void                            nodes_sequences_fix(const CtTreeIter& father_iter, const bool process_children);
    unsigned                        tree_clear_property_exclude_from_search();
    bool                            populate_summary_info(CtSummaryInfo& summaryInfo) const;

    std::string                     get_node_icon(const int nodeDepth, const uint32_t customIconId) const;
    int                             get_tree_icon_size() const;

    // Name, tags or any other property of a node, and nodes that come and go
    CtSignal<void()>& signal_nodes_changed() { return _signalNodesChanged; }

private:
    friend class CtTreeIter;
    CtTreeRow* _row(const QModelIndex& index) const;
    CtTreeIter _iter(CtTreeRow* pRow) const;
    void       _changed(const CtTreeRow* pRow);
    void       _update_icons(CtTreeRow& row, const bool also_below);
    std::string _aux_icon(const CtTreeRow& row) const;

    CtMainWin* const                        _pCtMainWin;
    std::shared_ptr<CtTreeRow>              _pRoot;       // not a node
    std::unordered_map<int64_t, CtTreeRow*> _byId;
    std::list<int64_t>                      _bookmarks;
    std::set<CtString>                      _usedTags;
    std::list<CtConnection>                 _curr_node_conn;
    CtSignal<void()>                        _signalNodesChanged;
};
