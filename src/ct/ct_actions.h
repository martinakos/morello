/*
 * ct_actions.h
 *
 * Copyright 2026
 * martinakos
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

#include "ct_const.h"
#include "ct_main_win.h"
#include "ct_text_buffer.h"
#include "ct_types.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class CtAnchoredWidget;
class CtCommand;
class CtTextView;

// What the menus, the toolbars and the shortcuts do
class CtActions
{
public:
    explicit CtActions(CtMainWin* pCtMainWin);
    ~CtActions();

    CtMainWin* getCtMainWin() const { return _pCtMainWin; }

    bool _is_there_selected_node_or_error();
    bool _is_tree_not_empty_or_error();
    bool _is_curr_node_not_read_only_or_error();
    bool _is_there_text_selection_or_error();

    // ---- ct_actions_file.cc
    void file_new();
    void file_open();
    void file_save() { _file_save(false); }
    void file_vacuum() { _file_save(true); }
    void file_save_as();
    void quit_or_hide_window();
    void doc_path_to_clipboard();
    void dialog_preferences();
    void preferences_import();
    void preferences_export();
    void command_selnode() { command_selnode_str(CtString{}); }
    void command_selnode_str(const CtString& entryStr);
    void command_palette();

    // ---- ct_actions_tree.cc
    void node_add() { (void)_node_add(false/*add_as_child*/); }
    void node_child_add();
    void node_duplicate();
    // For the command line. The number of the new node, 0 when the source is not there
    int64_t node_duplicate_cli(const int64_t source_node_id, const CtString* pNewName);
    void node_subnodes_duplicate();
    void node_subnodes_copy();
    void node_subnodes_paste();
    void node_subnodes_paste2(const CtTreeIter& other_ct_tree_iter, CtMainWin* pWinToCopyFrom);
    // The node with this name below the parent, that is made when it is not there
    CtTreeIter node_child_exist_or_create(const CtTreeIter& parentIter, const std::string& nodeName, const bool focusIfExisting = true);
    void node_edit();
    void node_delete();
    // The command that deletes a node and the ones below it, without asking
    std::unique_ptr<CtCommand> node_delete_build_command(const CtTreeIter& topCtIter);
    void node_toggle_read_only();
    void node_protect();
    void node_unprotect();
    void node_change_password();
    void tree_lock_protected_areas();
    // An export writes the protected content without encryption. False when the user does not want it
    bool _protected_areas_warn_before_export();
    void node_date_from_root() { _node_date(false/*from_sel_not_root*/); }
    void node_date_from_sel() { _node_date(true/*from_sel_not_root*/); }
    void node_up();
    void node_down();
    void node_right();
    void node_left();
    void node_change_father();
    void move_to_parent(const CtString& targetNodeName);
    // Without a brother it goes to the end of the ones of the parent, or to the start with set_first
    void node_move_after(const CtTreeIter& iter_to_move,
                         const CtTreeIter& father_iter,
                         const CtTreeIter& brother_iter = CtTreeIter{},
                         const bool set_first = false,
                         const bool keep_focus = false);
    void tree_sort_ascending() { _sort(true/*whole_tree*/, true/*ascending*/); }
    void tree_sort_descending() { _sort(true, false); }
    void node_siblings_sort_ascending() { _sort(false, true); }
    void node_siblings_sort_descending() { _sort(false, false); }
    void tree_info();
    void tree_clear_property_exclude_from_search();
    void node_link_to_clipboard();
    void node_go_back() { _node_go(-1); }
    void node_go_forward() { _node_go(1); }
    void tree_browse_tags();

    // ---- ct_actions_view.cc
    void toggle_show_hide_tree();
    void toggle_show_hide_menubar();
    void toggle_show_hide_toolbars();
    void toggle_show_hide_statusbar();
    void toggle_show_hide_tree_lines();
    void toggle_show_hide_timeline_panel();
    void toggle_agent_access();
    void toggle_focus_tree_text();
    void nodes_expand_all();
    void nodes_collapse_all();
    void toolbar_icons_size_increase() { _toolbar_icons_size(1); }
    void toolbar_icons_size_decrease() { _toolbar_icons_size(-1); }
    void toggle_fullscreen();

    // ---- ct_actions_format.cc
    // Gives an attribute to a part of a text, or to the selected text. Without a value it asks for it
    void apply_tag(const CtString& tag_property,
                   CtString property_value = "",
                   std::optional<CtTextIter> iter_sel_start = std::nullopt,
                   std::optional<CtTextIter> iter_sel_end = std::nullopt,
                   CtTextBufferPtr text_buffer = CtTextBufferPtr{});
    // Selects the word where the cursor is
    bool apply_tag_try_automatic_bounds(const CtTextBufferPtr& text_buffer, CtTextIter iter_start);
    void save_tags_at_cursor_as_latest();
    void apply_tags_latest();
    void remove_text_formatting() { _remove_text_formatting(false/*dismiss_link*/); }
    void apply_tag_foreground() { _format_selection("foreground", CtConst::TAG_FOREGROUND, ""); }
    void apply_tag_background() { _format_selection("background", CtConst::TAG_BACKGROUND, ""); }
    void apply_tag_bold() { _format_selection("bold", CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY); }
    void apply_tag_italic() { _format_selection("italic", CtConst::TAG_STYLE, CtConst::TAG_PROP_VAL_ITALIC); }
    void apply_tag_underline() { _format_selection("underline", CtConst::TAG_UNDERLINE, CtConst::TAG_PROP_VAL_SINGLE); }
    void apply_tag_strikethrough() { _format_selection("strikethrough", CtConst::TAG_STRIKETHROUGH, CtConst::TAG_PROP_VAL_TRUE); }
    void apply_tag_small() { _format_selection("small", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SMALL); }
    void apply_tag_superscript() { _format_selection("superscript", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUP); }
    void apply_tag_subscript() { _format_selection("subscript", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUB); }
    void apply_tag_monospace() { _format_selection("monospace", CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE); }
    void apply_tag_h1() { _format_paragraph(CtConst::TAG_PROP_VAL_H1, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H1); }
    void apply_tag_h2() { _format_paragraph(CtConst::TAG_PROP_VAL_H2, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H2); }
    void apply_tag_h3() { _format_paragraph(CtConst::TAG_PROP_VAL_H3, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H3); }
    void apply_tag_h4() { _format_paragraph(CtConst::TAG_PROP_VAL_H4, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H4); }
    void apply_tag_h5() { _format_paragraph(CtConst::TAG_PROP_VAL_H5, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H5); }
    void apply_tag_h6() { _format_paragraph(CtConst::TAG_PROP_VAL_H6, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H6); }
    void apply_tag_justify_left() { _format_paragraph("justify_left", CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_LEFT); }
    void apply_tag_justify_center() { _format_paragraph("justify_center", CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_CENTER); }
    void apply_tag_justify_right() { _format_paragraph("justify_right", CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_RIGHT); }
    void apply_tag_justify_fill() { _format_paragraph("justify_fill", CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_FILL); }
    void apply_tag_indent() { _change_indent(1); }
    void reduce_tag_indent() { _change_indent(-1); }
    void list_bulleted_handler() { _list_handler(CtListType::Bullet); }
    void list_numbered_handler() { _list_handler(CtListType::Number); }
    void list_todo_handler() { _list_handler(CtListType::Todo); }
    void apply_tag_link();
    void highlight_as_code();

    // ---- ct_actions_edit.cc
    void requested_step_back();
    void requested_step_ahead();
    void image_insert();
    void latex_insert();
    void table_insert();
    void embfile_insert();
    void anchor_handle();
    void toc_insert();
    void timestamp_insert();
    void special_char_insert();
    void emoji_insert();
    void horiz_line_insert();
    void headers_toc_expand();
    void headers_toc_collapse();
    void text_selection_lower_case();
    void text_selection_upper_case();
    void text_selection_toggle_case();
    void toggle_ena_dis_spellcheck();
    void cut_rich_text();
    void copy_rich_text();
    void paste_rich_text();
    void cut_as_plain_text();
    void copy_as_plain_text();
    void paste_as_plain_text();
    void text_row_cut();
    void text_row_copy();
    void text_row_delete();
    void text_row_selection_duplicate();
    void text_row_up();
    void text_row_down();

    // ---- ct_actions_others.cc
    void current_node_scroll_to_anchor(const CtString& anchor_name);
    bool get_were_embfiles_opened() const { return _embfiles_opened > 0u; }
    void link_cut();
    void link_copy();
    void link_dismiss();
    void link_delete();
    void anchor_cut();
    void anchor_copy();
    void anchor_delete();
    void anchor_edit();
    void anchor_link_to_clipboard();
    void embfile_cut();
    void embfile_copy();
    void embfile_delete();
    void embfile_save();
    void embfile_open();
    void embfile_rename();
    void latex_save();
    void latex_edit();
    void latex_cut();
    void latex_copy();
    void latex_delete();
    void image_save();
    void image_edit();
    void image_cut();
    void image_copy();
    void image_delete();
    void image_link_edit();
    void image_link_dismiss();
    void image_ocr();
    void ocr_all_images();
    void reocr_all_images();

    // ---- ct_actions_table.cc
    void table_cut();
    void table_copy();
    void table_delete();
    void table_column_add();
    void table_column_cut();
    void table_column_copy();
    void table_column_paste();
    void table_column_delete();
    void table_column_left();
    void table_column_right();
    void table_column_increase_width();
    void table_column_decrease_width();
    void table_row_add();
    void table_row_cut();
    void table_row_copy();
    void table_row_paste();
    void table_row_delete();
    void table_row_up();
    void table_row_down();
    void table_rows_sort_descending();
    void table_rows_sort_ascending();
    void table_cell_align_left();
    void table_cell_align_center();
    void table_cell_align_right();
    void table_edit_properties();
    void table_export();

    // ---- ct_actions_find.cc
    void find_in_selected_node();
    void find_in_multiple_nodes_act();
    void find_a_node();
    void find_again();
    void find_back();
    void replace_in_selected_node();
    void replace_in_multiple_nodes();
    void replace_again();
    void find_allmatchesdialog_restore();

    // ---- ct_actions_import.cc
    void import_nodes_from_ct_file();
    void import_node_from_plaintext_file();
    void import_nodes_from_plaintext_directory();
    void import_node_from_html_file();
    void import_node_from_html_directory();
    void import_node_from_md_file();
    void import_nodes_from_md_directory();

    // ---- ct_actions_export.cc
    void export_print_page_setup();
    void export_print();
    void export_to_pdf();
    void export_to_html();
    void export_to_txt();
    void export_to_ct();

    // ---- ct_actions_help.cc
    void check_for_newer_version();
    void online_help();
    void online_home();
    void online_code();
    void online_issues();
    void folder_cfg_open();
    void dialog_about();

    // ---- drawing
    void new_drawing_canvas();
    void toggle_drawing_mode();

private:
    void _file_save(const bool need_vacuum);

    CtTreeIter _node_add(const bool add_as_child);
    CtTreeIter _node_add_with_data(const CtTreeIter& curr_iter, CtNodeData& nodeData, const bool add_as_child, const bool select_new = true);
    CtTreeIter _node_duplicate(const CtTreeIter& sourceIter, const CtString* pNewName, const bool select_new);
    bool _node_move_protected_check(const CtTreeIter& iter_to_move, const CtTreeIter& father_iter);
    void _node_change_father_to(const CtTreeIter& father_iter);
    void _node_date(const bool from_sel_not_root);
    void _node_go(const int step);
    void _sort(const bool whole_tree, const bool ascending);

    void _toolbar_icons_size(const int change);

    // The text where the user writes: the page or a cell of a table
    CtTextView& _active_view() const;
    bool _can_format_or_error();
    void _format_selection(const char* name, const CtString& tag_property, const CtString& value);
    void _format_paragraph(const char* name, const CtString& tag_property, const CtString& value);
    void _change_indent(const int change);
    void _list_handler(const CtListType listType);
    void _remove_text_formatting(const bool dismiss_link);
    // Removes the attributes that remove_text_formatting removes, or only the links
    void _remove_format_tags(const CtTextBufferPtr& text_buffer, const int start, const int end, const bool dismiss_link);
    void _save_tags_as_latest(const CtTextBufferPtr& pTextBuffer, const int offset);

    void _not_ready(const char* what);

    CtMainWin* const _pCtMainWin;
    CtConfig* const  _pCtConfig;
    bool             _in_action{false};
    CtLinkEntry      _link_entry;
    size_t           _embfiles_opened{0u};
};

// Some actions run a dialog, and must not start again while it is open
#define CT_ONE_ACTION_AT_A_TIME() \
    if (_in_action) return; \
    _in_action = true; \
    const auto on_scope_exit = scope_guard([this](void*) { _in_action = false; })
