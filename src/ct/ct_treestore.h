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

#include "ct_types.h"
#include "ct_drawing.h"
#include <gtkmm.h>
#include <set>
#include <unordered_map>

class CtMainWin;
class CtAnchoredWidget;
class CtTreeView;

struct CtNodeData
{
    int64_t         nodeId{0};
    int64_t         sharedNodesMasterId{0};
    int64_t         sequence{-1};
    // the following fields are ignored in a shared node, the master id's are used
    CtString  name;
    std::string    syntax;
    CtString  tags;
    bool           isReadOnly{false};
    uint32_t        customIconId{0};
    bool           isBold{false};
    bool           isItalic{false};
    bool           isUnderline{false};
    bool           isStrikethrough{false};
    bool           excludeMeFromSearch{false};
    bool           excludeChildrenFromSearch{false};
    bool           lineWrap{false};
    bool           hideMeFromAgent{false};
    bool           hideChildrenFromAgent{false};
    std::string    foregroundRgb24;
    int64_t         tsCreation{0};
    int64_t         tsLastSave{0};
    CtTextBufferPtr pTextBuffer;
    std::list<CtAnchoredWidget*> anchoredWidgets;
    std::vector<CtDrawingCanvas> drawingCanvases;
};

struct CtTreeModelColumns : public Gtk::TreeModelColumnRecord
{
    CtTreeModelColumns() {
        add(rColPixbuf); add(colNodeName); add(rColTextBuffer); add(colNodeUniqueId); add(colSharedNodesMasterId);
        add(colSyntaxHighlighting); add(colNodeSequence); add(colNodeTags); add(colNodeIsReadOnly);
        add(colNodeIsExcludedFromSearch); add(colNodeChildrenAreExcludedFromSearch); add(colNodeLineWrap);
        add(colNodeIsHiddenFromAgent); add(colNodeChildrenAreHiddenFromAgent);
        add(rColPixbufAux); add(colCustomIconId); add(colWeight); add(colForeground);
        add(colStyle); add(colUnderline); add(colStrikethrough);
        add(colTsCreation); add(colTsLastSave); add(colAnchoredWidgets); add(colDrawingCanvases);
    }
    Gtk::TreeModelColumn<CtPixbufPtr>    rColPixbuf;
    Gtk::TreeModelColumn<CtString>                colNodeName;
    Gtk::TreeModelColumn<CtTextBufferPtr>  rColTextBuffer;
    Gtk::TreeModelColumn<int64_t>                       colNodeUniqueId;
    Gtk::TreeModelColumn<int64_t>                       colSharedNodesMasterId;
    Gtk::TreeModelColumn<std::string>                  colSyntaxHighlighting;
    Gtk::TreeModelColumn<int64_t>                       colNodeSequence;
    Gtk::TreeModelColumn<CtString>                colNodeTags;
    Gtk::TreeModelColumn<bool>                         colNodeIsReadOnly;
    Gtk::TreeModelColumn<bool>                         colNodeIsExcludedFromSearch;
    Gtk::TreeModelColumn<bool>                         colNodeChildrenAreExcludedFromSearch;
    Gtk::TreeModelColumn<bool>                         colNodeLineWrap;
    Gtk::TreeModelColumn<bool>                         colNodeIsHiddenFromAgent;
    Gtk::TreeModelColumn<bool>                         colNodeChildrenAreHiddenFromAgent;
    Gtk::TreeModelColumn<CtPixbufPtr>    rColPixbufAux;
    Gtk::TreeModelColumn<uint16_t>                      colCustomIconId;
    Gtk::TreeModelColumn<int>                          colWeight;
    Gtk::TreeModelColumn<std::string>                  colForeground;
    Gtk::TreeModelColumn<Pango::Style>                 colStyle;
    Gtk::TreeModelColumn<Pango::Underline>             colUnderline;
    Gtk::TreeModelColumn<bool>                         colStrikethrough;
    Gtk::TreeModelColumn<int64_t>                       colTsCreation;
    Gtk::TreeModelColumn<int64_t>                       colTsLastSave;
    Gtk::TreeModelColumn<std::list<CtAnchoredWidget*>> colAnchoredWidgets;
    Gtk::TreeModelColumn<std::vector<CtDrawingCanvas>> colDrawingCanvases;
};

class CtMainWin;

class CtTreeIter : public CtTreeRowIter
{
public:
    CtTreeIter(CtTreeRowIter iter, const CtTreeModelColumns* _columns, CtMainWin* pCtMainWin);
    CtTreeIter() {} // invalid, casting to bool will give false

    CtTreeIter  parent() const;
    CtTreeIter  first_child() const;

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
    int64_t        get_node_sequence() const;
    int64_t        get_node_id() const;
    void          set_node_id(const int64_t new_id);
    int64_t        get_node_shared_master_id() const;
    void          set_node_shared_master_id(const int64_t new_master_id);
    int64_t        get_node_id_data_holder() const;
    std::vector<int64_t> get_children_node_ids() const;
    uint16_t       get_node_custom_icon_id() const;
    CtPixbufPtr get_node_icon() const;
    CtString get_node_name() const;
    void          set_node_name(const CtString& node_name);
    CtString get_node_tags() const;
    std::string   get_node_foreground() const;
    std::string   get_node_syntax_highlighting() const;
    bool          get_node_is_rich_text() const;
    bool          get_node_is_plain_text() const;
    bool          get_node_is_text() const;
    bool          get_node_is_code() const { return not get_node_is_text(); }
    int64_t        get_node_creating_time() const;
    int64_t        get_node_modification_time() const;
    void          set_node_modification_time(const int64_t modification_time);
    void          set_node_sequence(int64_t num);

    void                      set_node_text_buffer(CtTextBufferPtr new_buffer, const std::string& new_syntax_highlighting);
    CtTextBufferPtr get_node_text_buffer() const;
    bool                      get_node_buffer_already_loaded() const;

    std::vector<CtDrawingCanvas> get_drawing_canvases() const;
    void set_drawing_canvases(const std::vector<CtDrawingCanvas>& canvases);

    void                         remove_all_embedded_widgets();
    std::list<CtAnchoredWidget*> get_anchored_widgets_fast(const char doSort = 'n') const;
    std::list<CtAnchoredWidget*> get_anchored_widgets(const int start_offset = -1,
                                                      const int end_offset = -1,
                                                      const bool also_links = false) const;
    CtAnchoredWidget*            get_anchored_widget(CtChildAnchorPtr rChildAnchor) const;

    void pending_edit_db_node_prop();
    void pending_edit_db_node_buff();
    void pending_edit_db_node_hier();
    void pending_new_db_node();

    const char* get_cherrytree_filepath() const;

    static int  get_pango_weight_from_is_bold(const bool isBold);
    static bool get_is_bold_from_pango_weight(const int pangoWeight);

    static bool get_hit_exclusion_from_search() { return _hitExclusionFromSearch; }
    static void clear_hit_exclusion_from_search() { _hitExclusionFromSearch = false; }

private:
    const CtTreeModelColumns* _pColumns{nullptr};
    CtMainWin*                _pCtMainWin{nullptr};

    static bool _hitExclusionFromSearch;
};

class CtTextView;

class CtTreeStore : public sigc::trackable
{
public:
    CtTreeStore(CtMainWin* pCtMainWin);
    virtual ~CtTreeStore();

    void          tree_view_connect(Gtk::TreeView* pTreeView);
    void          text_view_apply_textbuffer(CtTreeIter& treeIter, CtTextView* pTextView);

    void          get_node_data(const CtTreeRowIter& treeIter, CtNodeData& nodeData, const bool loadTextBuffer);
    bool          populate_summary_info(CtSummaryInfo& summaryInfo);
    unsigned      tree_clear_property_exclude_from_search();
    unsigned      populate_shared_nodes_map(CtSharedNodesMap& sharedNodesMap) const;

    void          update_node_data(const CtTreeRowIter& treeIter, const CtNodeData& nodeData);
    void          update_node_icon(const CtTreeRowIter& treeIter);
    void          update_nodes_icon(CtTreeRowIter father_iter,  bool cherry_only);
    void          update_node_aux_icon(const CtTreeRowIter& treeIter);

    CtTreeRowIter append_node(CtNodeData* pNodeData, const CtTreeRowIter* pParentIter=nullptr);
    CtTreeRowIter insert_node(CtNodeData* pNodeData, const CtTreeRowIter& afterIter);

    void addAnchoredWidgets(CtTreeIter ctTreeIter, std::list<CtAnchoredWidget*> anchoredWidgetList, Gtk::TextView* pTextView);

    void treeview_set_tree_path_n_text_cursor(CtTreeView* pTreeView,
                                              const std::string& node_path,
                                              const int cursor_pos,
                                              const int v_adj_val);
    std::string treeview_get_tree_expanded_collapsed_string(Gtk::TreeView& treeView);
    void        treeview_set_tree_expanded_collapsed_string(const std::string& expanded_collapsed_string, Gtk::TreeView& treeView, bool nodes_bookm_exp);

    int64_t                         node_id_get(int64_t original_id=-1,
                                               std::unordered_map<int64_t,int64_t> remapping_ids=std::unordered_map<int64_t,int64_t>{});
    void                           add_used_tags(const CtString& tags);
    const std::set<CtString>& get_used_tags() { return _usedTags; }
    bool                           is_node_bookmarked(const int64_t node_id);
    std::string                    get_node_name_from_node_id(const int64_t node_id);
    CtTreeIter                     get_node_from_node_id(const int64_t node_id);
    CtTreeIter                     get_node_from_node_name(const CtString& node_name);

    bool                           bookmarks_add(int64_t nodeId);
    bool                           bookmarks_remove(int64_t nodeId);
    const std::list<int64_t>&       bookmarks_get();
    void                           bookmarks_set(const std::list<int64_t>& bookmarks);

    Glib::RefPtr<Gtk::TreeStore>    get_store() { return _rTreeStore; }
    CtTreeRowIter                   get_iter_first();
    CtTreeIter                      get_ct_iter_first();
    CtTreeRowIter                   get_tree_iter_last_sibling(const Gtk::TreeNodeChildren& children);
    Gtk::TreePath                   get_path(CtTreeRowIter tree_iter);
    CtTreeIter                      get_iter(Gtk::TreePath& path);
    CtTreeIter                      to_ct_tree_iter(CtTreeRowIter tree_iter) const;

    void nodes_sequences_fix(CtTreeRowIter father_iter, bool process_children);

    const CtTreeModelColumns& get_columns() const { return _columns; }

    void pending_edit_db_bookmarks();
    void pending_rm_db_nodes(const std::vector<int64_t>& node_ids);
    const char* get_node_icon(int nodeDepth, const std::string &syntax, uint32_t customIconId);
    int get_tree_icon_size() const;

protected:
    CtPixbufPtr _get_node_icon(int nodeDepth, const std::string &syntax, uint32_t customIconId);
    void                      _iter_delete_anchored_widgets(const Gtk::TreeModel::Children& children);

    void _on_textbuffer_modified_changed(CtTextBufferPtr pTextBuffer);
    void _on_textbuffer_insert(const CtTextIter& pos, const CtString& text, int bytes);
    void _on_textbuffer_erase(const CtTextIter& range_start, const CtTextIter& range_end);
    void _on_textbuffer_mark_set(const CtTextIter& iter, const CtTextMarkPtr& rMark);

private:
    CtTreeModelColumns              _columns;
    Glib::RefPtr<Gtk::TreeStore>    _rTreeStore;
    std::list<int64_t>               _bookmarks;
    std::set<CtString>         _usedTags;
    std::map<int64_t, CtString> _nodes_names_dict; // for link tooltips
    std::list<CtConnection>     _curr_node_sigc_conn;
    CtMainWin*                      _pCtMainWin;
    mutable int                     _cached_icon_size{-1};
    mutable CtString           _cached_tree_font;
};
