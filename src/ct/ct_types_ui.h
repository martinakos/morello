/*
 * ct_types_ui.h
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
#include "ct_text_buffer.h"

struct CtTextRange
{
    CtTextIter iter_start;
    CtTextIter iter_end;
    int leading_chars_num{0};
};

namespace Gtk { class Dialog; }

class CtMatchDialogStore : public Gtk::ListStore
{
public:
    const size_t cMaxMatchesInPage;
    struct CtMatchModelColumns : public Gtk::TreeModelColumnRecord {
        Gtk::TreeModelColumn<int64_t>         node_id;
        Gtk::TreeModelColumn<CtString>  node_name;
        Gtk::TreeModelColumn<CtString>  node_hier_name;
        Gtk::TreeModelColumn<int>            start_offset;
        Gtk::TreeModelColumn<int>            end_offset;
        Gtk::TreeModelColumn<int>            line_num;
        Gtk::TreeModelColumn<CtString>  line_content;
        Gtk::TreeModelColumn<CtAnchWidgType> anch_type;
        Gtk::TreeModelColumn<int>            anch_cell_idx;
        Gtk::TreeModelColumn<int>            anch_offs_start;
        Gtk::TreeModelColumn<int>            anch_offs_end;
        CtMatchModelColumns() {
            add(node_id);
            add(node_name);
            add(node_hier_name);
            add(start_offset);
            add(end_offset);
            add(line_num);
            add(line_content);
            add(anch_type);
            add(anch_cell_idx);
            add(anch_offs_start);
            add(anch_offs_end);
        }
    } columns;
    std::array<int, 2>  dlg_size{0,0};
    std::array<int, 2>  dlg_pos{0,0};
    std::string         saved_path;

    static Glib::RefPtr<CtMatchDialogStore> create(const size_t maxMatchesInPage);

    void deep_clear();
    CtMatchRowData* add_row(const int64_t node_id,
                            const CtString& node_name,
                            const CtString& node_hier_name,
                            const int start_offset,
                            const int end_offset,
                            const int line_num,
                            const CtString& line_content,
                            const CtAnchWidgType anch_type,
                            const int anch_cell_idx,
                            const int anch_offs_start,
                            const int anch_offs_end);
    void load_current_page();
    void load_next_page();
    void load_prev_page();
    size_t get_tot_matches();
    bool is_multipage();
    bool has_next_page();
    bool has_prev_page();
    std::string get_this_page_range();
    std::string get_next_page_range();
    std::string get_prev_page_range();

private:
    CtMatchDialogStore(const size_t maxMatchesInPage)
     : cMaxMatchesInPage{maxMatchesInPage}
    {}
    CtTreeRowIter _add_row(const CtMatchRowData& row_data);

    int                         _page_idx{0};
    std::vector<CtMatchRowData> _all_matches;
};

enum class CtCurrFindType { None, SingleNode, MultipleNodes };

struct CtSearchState {
    bool           replace_active{false};
    bool           replace_subsequent{false};
    CtCurrFindType curr_find_type{CtCurrFindType::None};
    std::string    curr_find_pattern;
    bool           from_find_iterated{false};
    int64_t         find_iterated_last_name_n_tags_id{0};
    int64_t         find_iterated_last_drawing_canvases_id{0};
    int64_t         find_iterated_last_text_in_images_id{0};
    bool           from_find_back{false};
    bool           find_back_exclude_obj_offs_zero{false};
    size_t         find_iter_anchlist_idx{0u};
    size_t         find_iter_anchlist_size{0u};

    bool           first_useful_node{false};
    int            counted_nodes{0};
    int            processed_nodes{0};
    int            latest_matches{0};

    int            matches_num;
    bool           all_matches_first_in_node{false};

    int            latest_node_offset_match_start{-1};
    int            latest_node_offset_match_end{-1};
    int64_t         latest_node_offset_node_id{-1};

    std::unique_ptr<Gtk::Dialog> iteratedfinddialog;
    int            iterDialogPos[2]{-1,-1};

    std::unique_ptr<Gtk::Dialog> searchfinddialog;
    int            searchDialogPos[2]{-1,-1};

    std::pair<int,int>               latest_match_offsets{-1,-1};
    Glib::RefPtr<CtMatchDialogStore> match_store;
    Gtk::Dialog*                     pMatchStoreDialog{nullptr};
    bool                             in_loading{false};
};

class CtAnchoredWidget;
struct CtAnchMatch {
    int               start_offset;
    CtString     line_content;
    CtAnchWidgType    anch_type;
    size_t            anch_cell_idx;
    int               anch_offs_start;
    int               anch_offs_end;
    CtAnchoredWidget* pAnchWidg;
};

using CtAnchMatchList = std::vector<std::shared_ptr<CtAnchMatch>>;
