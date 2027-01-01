/*
 * ct_actions.h
 *
 * Copyright 2009-2026 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2026 Evgenii Gurianov <https://github.com/txe>
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 * Changed for CherryTree DocModel and Morello in 2026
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
#include "ct_find_state.h"
#include "ct_image.h"
#include "ct_table.h"
#include "ct_types.h"
#include <QPointer>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class CtAnchoredWidget;
class CtCommand;
class CtTextView;
class QTimer;

// What the menus, the tool strip and the shortcuts do
class CtImporterInterface;
struct CtImportedNode;
class CtActions
{
public:
    explicit CtActions(CtMainWin* pCtMainWin);
    ~CtActions();

    // The objects that the actions of the context menus work on
    QPointer<CtTableRich>    curr_table_anchor;
    QPointer<CtImagePng>     curr_image_anchor;
    QPointer<CtImageLatex>   curr_latex_anchor;
    QPointer<CtImageEmbFile> curr_file_anchor;
    QPointer<CtImageAnchor>  curr_anchor_anchor;
    // The commands do not work on a table that the cursor has left, unless the table is selected in the page
    void forget_left_table();

    bool _is_there_selected_node_or_error();
    bool _is_tree_not_empty_or_error();
    bool _is_there_document_or_error();
    bool _is_curr_node_not_read_only_or_error();
    bool _is_step_allowed_or_error();
    bool _is_there_text_selection_or_error();

    // ---- ct_actions_file.cc
    void file_new();
    void file_open();
    void file_save() { _file_save(false); }
    void file_vacuum() { _file_save(true); }
    void file_save_as();
    void quit_or_hide_window();
    void dialog_preferences();
    void preferences_import();
    void preferences_export();
    // Goes to the field above the tree, with this text or with the one that it has
    void find_node_in_tree(const CtString& text);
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
    CtTreeIter node_child_exist_or_create(const CtTreeIter& parentIter, const std::string& nodeName);
    void node_edit();
    void node_delete();
    // The command that deletes a node and the ones below it, without asking
    std::unique_ptr<CtCommand> node_delete_build_command(const CtTreeIter& topCtIter);
    // What the undo of the deletion brings back. False, with a message, when a node cannot be read
    bool node_delete_snapshot(const CtTreeIter& topCtIter, SubtreeSnapshot& rSnap, std::vector<int64_t>& rBookmarkedIds);
    void node_toggle_read_only();
    void node_toggle_line_wrap();
    void node_protect();
    void node_unprotect();
    void node_change_password();
    void tree_lock_protected_areas();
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
    void node_link_to_clipboard();
    void node_go_back() { _node_go(-1); }
    void node_go_forward() { _node_go(1); }
    void tree_browse_tags();

    // ---- ct_actions_view.cc
    void toggle_show_hide_tree();
    void toggle_show_hide_statusbar();
    void toggle_show_hide_timeline_panel();
    void toggle_agent_access();
    void toggle_focus_tree_text();
    void nodes_expand_all();
    void nodes_collapse_all();
    void zoom_in() { _pCtMainWin->zoom_text(true); }
    void zoom_out() { _pCtMainWin->zoom_text(false); }
    void zoom_reset() { _pCtMainWin->zoom_text(std::nullopt); }
    void toggle_fullscreen();

    // ---- ct_actions_format.cc
    // Gives an attribute to a part of a text, or to the selected text. Without a value it asks for it
    void apply_tag(const CtString& tag_property,
                   CtString property_value = "",
                   std::optional<CtTextIter> iter_sel_start = std::nullopt,
                   std::optional<CtTextIter> iter_sel_end = std::nullopt,
                   CtTextBufferPtr text_buffer = CtTextBufferPtr{});
    // Selects the word where the cursor is
    bool apply_tag_try_automatic_bounds(const CtTextBufferPtr& text_buffer, const CtTextIter& iter_cursor);
    void save_tags_at_cursor_as_latest();
    void apply_tags_latest();
    void remove_text_formatting() { _remove_text_formatting(false/*dismiss_link*/); }
    void apply_tag_foreground() { _format_selection("foreground", CtConst::TAG_FOREGROUND, ""); }
    void apply_tag_background() { _format_selection("background", CtConst::TAG_BACKGROUND, ""); }
    void apply_tag_bold() { _format_selection("bold", CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY); }
    void apply_tag_italic() { _format_selection("italic", CtConst::TAG_STYLE, CtConst::TAG_PROP_VAL_ITALIC); }
    void apply_tag_underline() { _format_selection("underline", CtConst::TAG_UNDERLINE, CtConst::TAG_PROP_VAL_SINGLE); }
    void apply_tag_strikethrough() { _format_selection("strikethrough", CtConst::TAG_STRIKETHROUGH, CtConst::TAG_PROP_VAL_TRUE); }
    // The formats that a command would remove, because all the selected text has them, or the word at the cursor
    struct FormatState {
        std::set<std::string>      commands; // such as fmt_bold
        std::optional<std::string> scale;    // of the style: h1 to h6, small, empty for normal text. None when there are several
    };
    FormatState get_format_state() const;
    // The size of a heading, of small text, or empty for normal text
    void set_text_scale(const CtString& scale);
    void apply_tag_small() { _format_selection("small", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SMALL); }
    void apply_tag_superscript() { _format_selection("superscript", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUP); }
    void apply_tag_subscript() { _format_selection("subscript", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUB); }
    void apply_tag_monospace() { _format_selection("monospace", CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE); }
    void apply_tag_h1() { _format_paragraph(CtConst::TAG_PROP_VAL_H1, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H1); }
    void apply_tag_h2() { _format_paragraph(CtConst::TAG_PROP_VAL_H2, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H2); }
    void apply_tag_h3() { _format_paragraph(CtConst::TAG_PROP_VAL_H3, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H3); }
    void apply_tag_h4() { _format_paragraph(CtConst::TAG_PROP_VAL_H4, CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H4); }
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
    // The selected text, in the colours of a language
    void highlight_selection_as_code(const std::string& language);

    // ---- ct_actions_edit.cc
    void requested_step_back();
    void requested_step_ahead();
    void image_insert();
    void latex_insert();
    void table_insert();
    void embfile_insert();
    void anchor_handle();
    void toc_insert();
    void toc_insert(CtExporting toc_type);
    void timestamp_insert();
    void special_char_insert();
    void emoji_insert();
    void horiz_line_insert();
    void text_selection_lower_case();
    void text_selection_upper_case();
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

    // An attached file with this content. Nothing when it is too big and the user does not want it
    std::optional<CtWidgetDesc> embfile_desc_from_path(const std::string& filepath);
    // Inserts an object where the user is writing, in the page or in a cell, as one step for the undo
    void object_insert(CtWidgetDesc desc, const std::string& description);
    // Gives other data to an object, as one step for the undo
    void object_change(CtAnchoredWidget* pWidget, CtWidgetDesc newDesc, const std::string& description);

    // ---- ct_actions_others.cc
    void object_clicked(CtAnchoredWidget* pWidget, const Qt::MouseButton button, const bool double_click, const QPoint& globalPos);
    void link_clicked(const CtString& link, const bool from_wheel);
    void current_node_scroll_to_anchor(const CtString& anchor_name);
    bool get_were_embfiles_opened() const { return _embfiles_opened > 0u; }
    void link_copy();
    void link_dismiss();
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
    // The page has to be there for a change that another program has made
    void embfiles_take_changes_before_lock();
    // Before the document is closed. False when the user does not want to lose a change that has to wait for the password of its area
    bool embfiles_take_changes_or_ask();
    // The document has another file now, and the attached files that are open belong to it
    void embfiles_saved_as(const fs::path& from, const fs::path& to);
    // Deletes the copies of the attached files of the protected areas: the document is closed
    void embfiles_forget_protected();
    void latex_edit();
    void latex_cut();
    void latex_copy();
    void latex_delete();
    // Changes of the size and of the pixels of the current picture, each one a step for the undo
    void image_set_size(const QSize& size);
    void image_turn(bool clockwise);
    void image_flip(bool horizontal);
    void image_save();
    void image_crop();
    void image_cut();
    void image_copy();
    void image_delete();
    void image_link_edit();
    void image_link_dismiss();
    void image_ocr();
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
    // The focus can be in a field that goes on after the change: then it stays there
    void table_set_props(const CtTableOps::PropsChange& change, const std::string& description, bool keep_focus);
    void table_export();

    // ---- ct_actions_find.cc
    void find_in_selected_node();
    // The window for the search, with this text to look for when there is one
    void find_in_multiple_nodes_act(const CtString& text = {});
    void find_a_node();
    void replace_in_selected_node();
    void replace_in_multiple_nodes();
    // The window with the matches of the last search
    void find_allmatchesdialog_restore();
    // What the search dialog starts, with the options and the state below
    void find_start();
    // The document is closed: its matches go away, and a search that is going on stops
    void find_forget();
    // An area was locked: its matches and the copies of its attached files go away
    void area_was_locked();
    void find_forget_locked();
    // As the search in several nodes with the options of the last one, for the field of the tool strip
    void find_text_in_all_nodes(const CtString& text); // without the limits of the last search
    // Changes these matches of the last search in one step, that one undo takes back. Returns how many have changed.
    // Nothing when their pages are not as they were found, and then nothing is changed
    std::optional<size_t> find_replace(const std::vector<size_t>& chosen, const CtString& with);
    void find_show_match(const CtFindMatch& match);
    void find_clear_highlights();
    CtSearchOptions& find_options() { return _findOptions; }
    CtFindState&     find_state() { return _findState; }

    // ---- ct_actions_import.cc
    void import_nodes_from_ct_file();
    void import_nodes_from_ct_file(const fs::path& filepath);
    void import_node_from_plaintext_file();
    void import_nodes_from_plaintext_directory();
    void import_node_from_html_file();
    void import_node_from_html_directory();
    void import_node_from_md_file();
    void import_nodes_from_md_directory();
    // Adds the nodes under this one, or under the root of the tree, as one step for the undo
    void import_nodes(CtImportedNode& imported, const CtTreeIter& parentIter);

    // ---- ct_actions_export.cc
    void export_print_page_setup();
    void export_print();
    void export_to_pdf();
    void export_to_html();
    void export_to_txt();
    void export_to_ct();
    // Without questions, for the command line: the whole document. False after a failure
    bool export_to_pdf_auto(const std::string& dir, bool overwrite);
    bool export_to_html_auto(const std::string& dir, bool overwrite, bool single_file);
    bool export_to_txt_auto(const std::string& dir, bool overwrite, bool single_file);

    // ---- ct_actions_help.cc
    void check_for_newer_version();
    void online_help();
    void online_home();
    void online_code();
    void online_issues();
    void folder_cfg_open();
    void dialog_about();

    // ---- drawing
    void toggle_drawing_mode();

private:
    // The path for a new document, without the one in use. Empty when cancelled
    std::string _ask_new_document_path(const fs::path& proposed_name);
    // Locked areas are not in an export: all of them, or only this node. False when the user does not want to go on without them
    bool _protected_areas_warn_before_export(const std::optional<int64_t> onlyNodeId = std::nullopt);
    // Files without encryption get the text of the areas that are open. False when the user does not want it.
    // A Morello file keeps the encryption of the areas that are whole in it
    bool _protected_areas_ask_before_export(const CtExporting export_type, const bool is_morello_file = false);
    // The same for the protected areas of another document
    bool _protected_areas_warn_before_import(const fs::path& filepath);
    // An empty auto_path asks the user what to export and where
    bool _export_print(bool save_to_pdf, const fs::path& auto_path, bool auto_overwrite);
    bool _export_to_html(const fs::path& auto_path, bool auto_overwrite);
    bool _export_to_txt(const fs::path& auto_path, bool auto_overwrite);
    // The options that are not null are asked. The selection is from start to end, that is -1 for all the page
    CtExporting _ask_what_to_export(int& start, int& end, bool* pNewNodePage, bool* pIndexInPage, bool* pSingleFile);
    fs::path _ask_export_filepath(const fs::path& proposed_name, const char* extension, const CtString& filter_name);
    void _import_from_file(CtImporterInterface& importer);
    void _import_from_dir(CtImporterInterface& importer);
    void _import_path(CtImporterInterface& importer, const fs::path& path);
    // The table where the user is, or false after saying that there is none
    bool _is_there_table_or_error(const bool to_change = true);
    // Changes the current table as one step for the undo, and goes to a cell of it
    void _table_change(const std::string& description, const std::function<bool(CtWidgetDesc& table, size_t& row, size_t& col)>& f_change, bool keep_focus = false);
    // Gives the current picture this content, shown with this size
    void _image_change(CtWidgetDesc desc, const QSize& origSize, const QSize& size, const std::string& description);
    // Nothing changes when the picture cannot be read or the new one cannot be made
    void _image_pixels_change(const std::function<CtPixbufPtr(const CtPixbuf&)>& f_change, const QSize& size, const std::string& description);
    void _table_column_width(const int change);
    void _table_cell_align(const std::string& halign);
    void _object_to_clipboard(CtAnchoredWidget* pWidget, const bool cut);
    void _object_delete(CtAnchoredWidget* pWidget, const std::string& description);
    // The text of the link under the mouse is selected. False when there is no link
    bool _link_select();
    void _picture_save(const CtImage* pImage);
    // The first change of an attached file by another program goes back to its page. True when there was one
    bool _embfiles_check(const bool isQuiet, const bool isLast = false);
    void _embfiles_wait();
    void _embfiles_delete_locked();
    // Replaces a part of the text where the user is writing, as one step for the undo
    void _text_replace(const char* description, const int start, const int end, const CtNodeContent& content);
    void _text_selection_change_case(const char change_type);

    CtExportOptions _export_options;

    // The object may be made again while the file is open, also in another page: it is found by its name, date and content
    struct CtEmbFileOpened {
        fs::path    document;
        fs::path    tmp_filepath;
        fs::FileState state; // of the file, when its content was the one of the page
        int64_t     node_id{0};
        std::string file_name;
        std::string ts_creation;
        std::string last_content;
        std::set<size_t> past_contents; // hashes of all the contents that it has had
        bool        is_user_told{false}; // that the change has to wait for the password of the area, or that there is no place for it
    };
    bool    _embfile_is_here(const CtEmbFileOpened& opened) const;
    // How well an attached file of a page fits: 0 when it is another one
    int     _embfile_rank(const CtEmbFileOpened& opened, const CtWidgetDesc& desc, const bool isInItsPage) const;
    int     _embfile_best_rank(const CtEmbFileOpened& opened, const CtTextBufferPtr& pBuffer, const bool isInItsPage) const;
    // The page that has it now, which it remembers. False when no page has it
    bool    _embfile_follow(CtEmbFileOpened& opened);
    static CtString _embfile_without_place(const CtEmbFileOpened& opened);
    std::vector<CtEmbFileOpened> _embfiles_open;
    std::unique_ptr<QTimer> _uEmbfilesTimer;

    void _file_save(const bool need_vacuum);

    CtTreeIter _node_add(const bool add_as_child);
    CtTreeIter _node_add_with_data(const CtTreeIter& curr_iter, CtNodeData& nodeData, const bool add_as_child, const bool select_new = true);
    CtTreeIter _node_duplicate(const CtTreeIter& sourceIter, const CtString* pNewName, const bool select_new);
    // The question before a node is copied from a protected area to a parent outside of it: the copy is not encrypted
    bool _node_copy_protected_check(const CtTreeIter& sourceIter, const CtTreeIter& father_iter, bool withSubnodes, CtMainWin* pSourceWin = nullptr);
    bool _node_move_protected_check(const CtTreeIter& iter_to_move, const CtTreeIter& father_iter);
    void _node_change_father_to(const CtTreeIter& father_iter);
    void _node_go(const int step);
    void _sort(const bool whole_tree, const bool ascending);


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

    void _find_dialog(CtFindState::Type type, bool replace, const CtString& text = {});
    std::vector<int64_t> _find_nodes();
    std::vector<CtFindMatch> _find_in_node(const CtTreeIter& treeIter, const CtFinder& finder);
    // Nothing when the regular expression is not valid: the user has been told
    std::optional<CtFinder> _find_make_finder(const CtSearchOptions& options);

    CtMainWin* const _pCtMainWin;
    CtConfig* const  _pCtConfig;
    bool             _in_action{false};
    CtLinkEntry      _link_entry;
    CtSearchOptions  _findOptions;
    CtFindState      _findState;
    size_t           _embfiles_opened{0u};
};

// Some actions run a dialog, and must not start again while it is open
#define CT_ONE_ACTION_AT_A_TIME() \
    if (_in_action) return; \
    _in_action = true; \
    const auto on_scope_exit = scope_guard([this](void*) { _in_action = false; })
