/*
 * ct_menu_actions.cc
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

#include "ct_actions.h"
#include "ct_menu.h"
#include "ct_i18n.h"

void CtMenu::_init_actions(CtActions* pActions)
{
    // stubs for menu bar
    _add(CtMenuAction{"", "FileMenu", "", _("_File"), "", "", nullptr});
    _add(CtMenuAction{"", "EditMenu", "", _("_Edit"), "", "", nullptr});
    _add(CtMenuAction{"", "InsertMenu", "", _("_Insert"), "", "", nullptr});
    _add(CtMenuAction{"", "FormatMenu", "", _("F_ormat"), "", "", nullptr});
    _add(CtMenuAction{"", "TreeMenu", "", _("_Tree"), "", "", nullptr});
    _add(CtMenuAction{"", "ToolsMenu", "", _("Too_ls"), "", "", nullptr});
    _add(CtMenuAction{"", "SearchMenu", "", _("_Search"), "", "", nullptr});
    _add(CtMenuAction{"", "ViewMenu", "", _("_View"), "", "", nullptr});
    _add(CtMenuAction{"", "HelpMenu", "", _("_Help"), "", "", nullptr});

    // stubs for sumenu bar
    _add(CtMenuAction{"", "TreeDateSubMenu", "ct_calendar", _("Insert _Date Node"), "", "", nullptr});
    _add(CtMenuAction{"", "TreeMoveSubMenu", "ct_go-jump", _("Node _Move"), "", "", nullptr});
    _add(CtMenuAction{"", "TreeProtectSubMenu", "ct_shield", _("Password _Protection"), "", "", nullptr});
    _add(CtMenuAction{"", "TreeSortSubMenu", "ct_sort-asc", _("Nod_es Sort"), "", "", nullptr});
    _add(CtMenuAction{"", "ImportSubMenu", CtConst::STR_STOCK_CT_IMP, _("_Import"), "", "", nullptr});
    _add(CtMenuAction{"", "ExportSubMenu", "ct_export_from_cherrytree", _("_Export"), "", "", nullptr});
    _add(CtMenuAction{"", "PrefSubMenu", "ct_preferences", _("_Preferences"), "", "", nullptr});
    _add(CtMenuAction{"", "RecentDocsSubMenu", "ct_open", _("_Recent Documents"), "",
        _("Open a Recent Morello Document"), nullptr});
    _add(CtMenuAction{"", "ChangeCaseSubMenu", "ct_case_toggle", _("C_hange Case"), "", "", nullptr});
    _add(CtMenuAction{"", "ListSubMenu", "ct_list_bulleted", _("L_ist"), "", "", nullptr});
    _add(CtMenuAction{"", "JustifySubMenu", "ct_justify-center", _("_Justify"), "", "", nullptr});
    _add(CtMenuAction{"", "FontSubMenu", "ct_fonts", _("Toggle _Font Property"), "", "", nullptr});
    _add(CtMenuAction{"", "HeadingSubMenu", "ct_fmt-txt-h1", _("_Toggle Heading Property"), "", "", nullptr});
    _add(CtMenuAction{"", "InsertSubMenu", "ct_insert", _("I_nsert"), "", "", nullptr});
    _add(CtMenuAction{"", "FindSubMenu", "ct_find", _("_Find"), "", "", nullptr});
    _add(CtMenuAction{"", "ReplaceSubMenu", "ct_find_replace", _("_Replace"), "", "", nullptr});
    _add(CtMenuAction{"", "RowSubMenu", "ct_edit", _("Ro_w"), "", "", nullptr});
    _add(CtMenuAction{"", "ColumnSubMenu", "ct_table_edit", _("Co_lumn"), "", "", nullptr});
    _add(CtMenuAction{"", "TableRowSubMenu", "ct_table_edit", _("_Row"), "", "", nullptr});
    _add(CtMenuAction{"", "TableSubMenu", "ct_table_edit", _("_Table"), "", "", nullptr});
    _add(CtMenuAction{"", "FormattingSubMenu", "ct_fmt-txt", _("F_ormat"), "", "", nullptr});

    // main actions
    {
        const CtString file_cat = _("File");
        _add(CtMenuAction{file_cat, "ct_new_inst", "ct_new-instance", _("_New Instance..."), "",
            _("Start a New Instance of Morello"), [pActions](){ pActions->file_new(); }});
        _add(CtMenuAction{file_cat, "ct_open_file", "ct_open", _("_Open File..."), "<control>o",
            _("Open a Morello File"), [pActions](){ pActions->file_open(); }});
        _add(CtMenuAction{file_cat, "ct_save", "ct_save", _("_Save"), "<control>s",
            _("Save File"), [pActions](){ pActions->file_save(); }});
        _add(CtMenuAction{file_cat, "ct_vacuum", "ct_clear", _("Save and _Vacuum"), "",
            _("Save File and Vacuum"), [pActions](){ pActions->file_vacuum(); }});
        _add(CtMenuAction{file_cat, "ct_save_as", "ct_save-as", _("Save _As..."), "<control><shift>s",
            _("Save File As"), [pActions](){ pActions->file_save_as(); }});
        _add(CtMenuAction{file_cat, "print_page_setup", "ct_print", _("Pa_ge Setup..."), "",
            _("Set up the Page for Printing"), [pActions](){ pActions->export_print_page_setup(); }});
        _add(CtMenuAction{file_cat, "do_print", "ct_print", _("P_rint..."), "<control>p",
            _("Print"), [pActions](){ pActions->export_print(); }});
        _add(CtMenuAction{file_cat, "preferences_dlg", "ct_preferences", _("_Preferences"), "<shift><alt>p",
            _("Preferences"), [pActions](){ pActions->dialog_preferences(); } });
        _add(CtMenuAction{file_cat, "pref_import", CtConst::STR_STOCK_CT_IMP, _("_Import Preferences..."), "",
            _("Import Preferences"), [pActions](){ pActions->preferences_import(); } });
        _add(CtMenuAction{file_cat, "pref_export", "ct_export_from_cherrytree", _("_Export Preferences..."), "",
            _("Export Preferences"), [pActions](){ pActions->preferences_export(); } });
        _add(CtMenuAction{file_cat, "tree_parse_info", "ct_info", _("Tree In_fo"), "",
            _("Tree Summary Information"), [pActions](){ pActions->tree_info(); }});
        _add(CtMenuAction{file_cat, "doc_path_clip", "ct_edit_copy", _("_Document Path to Clipboard"), "",
            _("Copy Document Path to Clipboard"), [pActions](){ pActions->doc_path_to_clipboard(); }});
        _add(CtMenuAction{file_cat, "quit_app", "ct_quit-app", _("_Quit"), "<control>q",
            _("Quit the Application"), [pActions](){ pActions->quit_or_hide_window(); }});
    }
    {
        const CtString editor_cat = _("Edit/Insert");
        _add(CtMenuAction{editor_cat, "act_undo", "ct_undo", _("_Undo"), "<control>z",
            _("Undo Last Operation"), [pActions](){ pActions->requested_step_back(); }});
        _add(CtMenuAction{editor_cat, "act_redo", "ct_redo", _("_Redo"), "<control>y",
            _("Redo Previously Discarded Operation"), [pActions](){ pActions->requested_step_ahead(); }});
        _add(CtMenuAction{editor_cat, "handle_image", "ct_image_insert", _("Insert I_mage..."), "<shift><alt>i",
            _("Insert an Image"), [pActions](){ pActions->image_insert(); }});
        _add(CtMenuAction{editor_cat, "handle_latex", "ct_latex_insert", _("Insert Late_x..."), "<shift><alt>g",
            _("Insert LatexBox"), [pActions](){ pActions->latex_insert(); }});
        _add(CtMenuAction{editor_cat, "handle_table", "ct_table_insert", _("Insert _Table..."), "<shift><alt>h",
            _("Insert a Table"), [pActions](){ pActions->table_insert(); }});
        _add(CtMenuAction{editor_cat, "handle_embfile", "ct_file_icon", _("Insert _File..."), "<shift><alt>e",
            _("Insert File"), [pActions](){ pActions->embfile_insert(); }});
        _add(CtMenuAction{editor_cat, "handle_link", "ct_link_handle", _("Insert/Edit _Link..."), "<control>l",
            _("Insert a Link/Edit the Underlying Link"), [pActions](){ pActions->apply_tag_link(); }});
        _add(CtMenuAction{editor_cat, "handle_anchor", "ct_anchor_insert", _("Insert _Anchor..."), "<shift><alt>a",
            _("Insert an Anchor"), [pActions](){ pActions->anchor_handle(); }});
        _add(CtMenuAction{editor_cat, "new_drawing_canvas", "ct_image_insert", _("New _Drawing Canvas"), "<shift><alt>y",
            _("Create a New Drawing Canvas"), [pActions](){ pActions->new_drawing_canvas(); }});
        _add(CtMenuAction{editor_cat, "toggle_drawing_mode", "ct_image_edit", _("Canvas _Editing Mode"), "<shift><alt>w",
            _("Toggle Canvas Editing Mode On/Off"), [pActions](){ pActions->toggle_drawing_mode(); }});
        _add(CtMenuAction{editor_cat, "insert_toc", "ct_index", _("Insert T_OC and Headers Collapsors..."), "",
            _("Insert Table of Contents and Headers Collapsors/Expanders"), [pActions](){ pActions->toc_insert(); }});
        _add(CtMenuAction{editor_cat, "insert_timestamp", "ct_timestamp", _("Insert Timestam_p"), "<shift><alt>m",
            _("Insert Timestamp"), [pActions](){ pActions->timestamp_insert(); }});
        _add(CtMenuAction{editor_cat, "insert_special_char", "ct_insert", _("Insert _Special Character..."), "",
            _("Insert a Special Character"), [pActions](){ pActions->special_char_insert(); }});
        _add(CtMenuAction{editor_cat, "insert_emoji", "ct_smile", _("Insert _Emoji..."), "",
            _("Insert an Emoji"), [pActions](){ pActions->emoji_insert(); }});
        _add(CtMenuAction{editor_cat, "insert_horiz_line", "ct_horiz_rule", _("Insert Horizontal _Line"), "",
            _("Insert Horizontal Line"), [pActions](){ pActions->horiz_line_insert(); }});
        _add(CtMenuAction{editor_cat, "case_down", "ct_case_lower", _("_Lower Case of Selection/Word"), "<control>w",
            _("Lower the Case of the Selection/the Underlying Word"), [pActions](){ pActions->text_selection_lower_case(); }});
        _add(CtMenuAction{editor_cat, "case_up", "ct_case_upper", _("_Upper Case of Selection/Word"), "<control><shift>w",
            _("Upper the Case of the Selection/the Underlying Word"), [pActions](){ pActions->text_selection_upper_case(); }});
        _add(CtMenuAction{editor_cat, "case_tggl", "ct_case_toggle", _("_Toggle Case of Selection/Word"), "<control>g",
            _("Toggle the Case of the Selection/the Underlying Word"), [pActions](){ pActions->text_selection_toggle_case(); }});
        _add(CtMenuAction{editor_cat, "cut_rich", "ct_edit_cut", _("Cu_t"), "",
            _("Cut"), [pActions](){ pActions->cut_rich_text(); }});
        _add(CtMenuAction{editor_cat, "copy_rich", "ct_edit_copy", _("_Copy"), "",
            _("Copy"), [pActions](){ pActions->copy_rich_text(); }});
        _add(CtMenuAction{editor_cat, "paste_rich", "ct_edit_paste", _("_Paste"), "",
            _("Paste"), [pActions](){ pActions->paste_rich_text(); }});
        _add(CtMenuAction{editor_cat, "cut_plain", "ct_edit_cut", _("Cu_t as Plain Text"), "<control><shift>x",
            _("Cut as Plain Text, Discard the Rich Text Formatting"), [pActions](){ pActions->cut_as_plain_text(); }});
        _add(CtMenuAction{editor_cat, "copy_plain", "ct_edit_copy", _("_Copy as Plain Text"), "<control><shift>c",
            _("Copy as Plain Text, Discard the Rich Text Formatting"), [pActions](){ pActions->copy_as_plain_text(); }});
        _add(CtMenuAction{editor_cat, "paste_plain", "ct_edit_paste", _("_Paste as Plain Text"), "<control><shift>v",
            _("Paste as Plain Text, Discard the Rich Text Formatting"), [pActions](){ pActions->paste_as_plain_text(); }});
        _add(CtMenuAction{editor_cat, "cut_row", "ct_edit_cut", _("C_ut Row"), "<shift><alt>x",
            _("Cut the Current Row/Selected Rows"), [pActions](){ pActions->text_row_cut(); }});
        _add(CtMenuAction{editor_cat, "copy_row", "ct_edit_copy", _("C_opy Row"), "<shift><alt>c",
            _("Copy the Current Row/Selected Rows"), [pActions](){ pActions->text_row_copy(); }});
        _add(CtMenuAction{editor_cat, "del_row", "ct_edit_delete", _("De_lete Row"), "<control>k",
            _("Delete the Current Row/Selected Rows"), [pActions](){ pActions->text_row_delete(); }});
        _add(CtMenuAction{editor_cat, "dup_row", "ct_add", _("_Duplicate Row"), "<control>d",
            _("Duplicate the Current Row/Selection"), [pActions](){ pActions->text_row_selection_duplicate(); }});
        _add(CtMenuAction{editor_cat, "mv_up_row", "ct_go-up", _("_Move Up Row"), std::string{"<alt>"} + CtConst::STR_KEY_UP,
            _("Move Up the Current Row/Selected Rows"), [pActions](){ pActions->text_row_up(); }});
        _add(CtMenuAction{editor_cat, "mv_down_row", "ct_go-down", _("Mo_ve Down Row"), std::string{"<alt>"} + CtConst::STR_KEY_DOWN,
            _("Move Down the Current Row/Selected Rows"), [pActions](){ pActions->text_row_down(); }});

        _add(CtMenuAction{editor_cat, "table_cut", "ct_edit_cut", _("C_ut Table"), "",
            _("Cut the Selected Table"), [pActions](){ pActions->table_cut(); }});
        _add(CtMenuAction{editor_cat, "table_copy", "ct_edit_copy", _("_Copy Table"), "",
            _("Copy the Selected Table"), [pActions](){ pActions->table_copy(); }});
        _add(CtMenuAction{editor_cat, "table_delete", "ct_edit_delete", _("_Delete Table"), "",
            _("Delete the Selected Table"), [pActions](){ pActions->table_delete(); }});
        _add(CtMenuAction{editor_cat, "table_column_add", "ct_add", _("_Add Column"), "",
            _("Add a Table Column"), [pActions](){ pActions->table_column_add(); }});
        _add(CtMenuAction{editor_cat, "table_column_cut", "ct_edit_cut", _("Cu_t Column"), "",
            _("Cut a Table Column"), [pActions](){ pActions->table_column_cut(); }});
        _add(CtMenuAction{editor_cat, "table_column_copy", "ct_edit_copy", _("_Copy Column"), "",
            _("Copy a Table Column"), [pActions](){ pActions->table_column_copy(); }});
        _add(CtMenuAction{editor_cat, "table_column_paste", "ct_edit_paste", _("_Paste Column"), "",
            _("Paste a Table Column"), [pActions](){ pActions->table_column_paste(); }});
        _add(CtMenuAction{editor_cat, "table_column_delete", "ct_edit_delete", _("De_lete Column"), "",
            _("Delete the Selected Table Column"), [pActions](){ pActions->table_column_delete(); }});
        _add(CtMenuAction{editor_cat, "table_column_left", "ct_go-back", _("Move Column _Left"), "<control><shift>b",
            _("Move the Selected Column Left"), [pActions](){ pActions->table_column_left(); }});
        _add(CtMenuAction{editor_cat, "table_column_right", "ct_go-forward", _("Move Column _Right"), "<control><shift>m",
            _("Move the Selected Column Right"), [pActions](){ pActions->table_column_right(); }});
        _add(CtMenuAction{editor_cat, "table_column_increase_width", "ct_go-forward",
            _("Increase Column Width"), "<alt>greater",
            _("Increase the Width of the Column"), [pActions](){ pActions->table_column_increase_width(); }});
        _add(CtMenuAction{editor_cat, "table_column_decrease_width", "ct_go-back",
            _("Decrease Column Width"), "<alt>less",
            _("Decrease the Width of the Column"), [pActions](){ pActions->table_column_decrease_width(); }});
        _add(CtMenuAction{editor_cat, "table_row_add", "ct_add", _("_Add Row"), "<control>comma",
            _("Add a Table Row"), [pActions](){ pActions->table_row_add(); }});
        _add(CtMenuAction{editor_cat, "table_row_cut", "ct_edit_cut", _("Cu_t Row"), "",
            _("Cut a Table Row"), [pActions](){ pActions->table_row_cut(); }});
        _add(CtMenuAction{editor_cat, "table_row_copy", "ct_edit_copy", _("_Copy Row"), "",
            _("Copy a Table Row"), [pActions](){ pActions->table_row_copy(); }});
        _add(CtMenuAction{editor_cat, "table_row_paste", "ct_edit_paste", _("_Paste Row"), "",
            _("Paste a Table Row"), [pActions](){ pActions->table_row_paste(); }});
        _add(CtMenuAction{editor_cat, "table_row_delete", "ct_edit_delete", _("De_lete Row"), "<shift><alt>q",
            _("Delete the Selected Table Row"), [pActions](){ pActions->table_row_delete(); }});
        _add(CtMenuAction{editor_cat, "table_row_up", "ct_go-up", _("Move Row _Up"), "<control><shift>j",
            _("Move the Selected Row Up"), [pActions](){ pActions->table_row_up(); }});
        _add(CtMenuAction{editor_cat, "table_row_down", "ct_go-down", _("Move Row _Down"), "<control>j",
            _("Move the Selected Row Down"), [pActions](){ pActions->table_row_down(); }});
        _add(CtMenuAction{editor_cat, "table_rows_sort_descending", "ct_sort-desc", _("Sort Rows De_scending"), "",
            _("Sort all the Rows Descending"), [pActions](){ pActions->table_rows_sort_descending(); }});
        _add(CtMenuAction{editor_cat, "table_rows_sort_ascending", "ct_sort-asc", _("Sort Rows As_cending"), "",
            _("Sort all the Rows Ascending"), [pActions](){ pActions->table_rows_sort_ascending(); }});
        _add(CtMenuAction{editor_cat, "table_cell_align_left", "ct_justify-left", _("Cell Align H. _Left"), "",
            _("Align Current Cell Content Horizontally Left"), [pActions](){ pActions->table_cell_align_left(); }});
        _add(CtMenuAction{editor_cat, "table_cell_align_center", "ct_justify-center", _("Cell Align H. _Center"), "",
            _("Align Current Cell Content Horizontally Center"), [pActions](){ pActions->table_cell_align_center(); }});
        _add(CtMenuAction{editor_cat, "table_cell_align_right", "ct_justify-right", _("Cell Align H. _Right"), "",
            _("Align Current Cell Content Horizontally Right"), [pActions](){ pActions->table_cell_align_right(); }});
        _add(CtMenuAction{editor_cat, "table_edit_properties", "ct_table_edit", _("_Edit Table Properties..."), "",
            _("Edit the Table Properties"), [pActions](){ pActions->table_edit_properties(); }});
        _add(CtMenuAction{editor_cat, "table_export", "ct_table_save", _("Export _to CSV File..."), "",
            _("Export Table as CSV File"), [pActions](){ pActions->table_export(); }});

    }
    {
        const CtString fmt_cat = _("Format");
        _add(CtMenuAction{fmt_cat, "fmt_clone", "ct_fmt-txt-clone", _("Format Clo_ne"), "",
            _("Clone the Text Format Type at Cursor"), [pActions](){ pActions->save_tags_at_cursor_as_latest(); }});
        _add(CtMenuAction{fmt_cat, "fmt_latest", "ct_fmt-txt-latest", _("Repeat _Last Format"), "F7",
            _("Repeat Latest Text Format Type"), [pActions](){ pActions->apply_tags_latest(); }});
        _add(CtMenuAction{fmt_cat, "fmt_rm", "ct_fmt-txt-clear", _("_Remove Formatting"), "<control><shift>r",
            _("Remove the Formatting from the Selected Text"), [pActions](){ pActions->remove_text_formatting(); }});
        _add(CtMenuAction{fmt_cat, "fmt_highlight_code", "ct_code", _("Highlight as _Code..."), "",
            _("Color the Selected Text as Code"), [pActions](){ pActions->highlight_as_code(); }});
        _add(CtMenuAction{fmt_cat, "fmt_color_fg", "ct_color_fg", _("Text _Color Foreground"), "<shift><alt>f",
            _("Change the Color of the Selected Text Foreground"), [pActions](){ pActions->apply_tag_foreground(); }});
        _add(CtMenuAction{fmt_cat, "fmt_color_bg", "ct_color_bg", _("Text C_olor Background"), "<shift><alt>b",
            _("Change the Color of the Selected Text Background"), [pActions](){ pActions->apply_tag_background(); }});
        _add(CtMenuAction{fmt_cat, "fmt_bold", "ct_fmt-txt-bold", _("Toggle _Bold Property"), "<control>b",
            _("Toggle Bold Property of the Selected Text"), [pActions](){ pActions->apply_tag_bold(); }});
        _add(CtMenuAction{fmt_cat, "fmt_italic", "ct_fmt-txt-italic", _("Toggle _Italic Property"), "<control>i",
            _("Toggle Italic Property of the Selected Text"), [pActions](){ pActions->apply_tag_italic(); }});
        _add(CtMenuAction{fmt_cat, "fmt_underline", "ct_fmt-txt-underline", _("Toggle _Underline Property"), "<control>u",
            _("Toggle Underline Property of the Selected Text"), [pActions](){ pActions->apply_tag_underline(); }});
        _add(CtMenuAction{fmt_cat, "fmt_strikethrough", "ct_fmt-txt-strikethrough", _("Toggle Stri_kethrough Property"), "<control>e",
            _("Toggle Strikethrough Property of the Selected Text"), [pActions](){ pActions->apply_tag_strikethrough(); }});
        _add(CtMenuAction{fmt_cat, "fmt_h1", "ct_fmt-txt-h1", _("Toggle h_1 Property"), "<control>1",
            _("Toggle h1 Property of the Selected Text"), [pActions](){ pActions->apply_tag_h1(); }});
        _add(CtMenuAction{fmt_cat, "fmt_h2", "ct_fmt-txt-h2", _("Toggle h_2 Property"), "<control>2",
            _("Toggle h2 Property of the Selected Text"), [pActions](){ pActions->apply_tag_h2(); }});
        _add(CtMenuAction{fmt_cat, "fmt_h3", "ct_fmt-txt-h3", _("Toggle h_3 Property"), "<control>3",
            _("Toggle h3 Property of the Selected Text"), [pActions](){ pActions->apply_tag_h3(); }});
        _add(CtMenuAction{fmt_cat, "fmt_h4", "ct_fmt-txt-h4", _("Toggle h_4 Property"), "<control>4",
            _("Toggle h4 Property of the Selected Text"), [pActions](){ pActions->apply_tag_h4(); }});
        _add(CtMenuAction{fmt_cat, "fmt_h5", "ct_fmt-txt-h5", _("Toggle h_5 Property"), "<control>5",
            _("Toggle h5 Property of the Selected Text"), [pActions](){ pActions->apply_tag_h5(); }});
        _add(CtMenuAction{fmt_cat, "fmt_h6", "ct_fmt-txt-h6", _("Toggle h_6 Property"), "<control>6",
            _("Toggle h6 Property of the Selected Text"), [pActions](){ pActions->apply_tag_h6(); }});
        _add(CtMenuAction{fmt_cat, "fmt_small", "ct_fmt-txt-small", _("Toggle _Small Property"), "<control>7",
            _("Toggle Small Property of the Selected Text"), [pActions](){ pActions->apply_tag_small(); }});
        _add(CtMenuAction{fmt_cat, "fmt_subscript", "ct_fmt-txt-subscript", _("Toggle Su_bscript Property"), "<control>8",
            _("Toggle Subscript Property of the Selected Text"), [pActions](){ pActions->apply_tag_subscript(); }});
        _add(CtMenuAction{fmt_cat, "fmt_superscript", "ct_fmt-txt-superscript", _("Toggle Su_perscript Property"), "<control>9",
            _("Toggle Superscript Property of the Selected Text"), [pActions](){ pActions->apply_tag_superscript(); }});
        _add(CtMenuAction{fmt_cat, "fmt_monospace", "ct_fmt-txt-monospace", _("Toggle _Monospace Property"), "<control>m",
            _("Toggle Monospace Property of the Selected Text"), [pActions](){ pActions->apply_tag_monospace(); }});
        _add(CtMenuAction{fmt_cat, "handle_bull_list", "ct_list_bulleted", _("Set/Unset _Bulleted List"), "<shift><alt>l",
            _("Set/Unset the Current Paragraph/Selection as a Bulleted List"), [pActions](){ pActions->list_bulleted_handler(); }});
        _add(CtMenuAction{fmt_cat, "handle_num_list", "ct_list_numbered", _("Set/Unset _Numbered List"), "<shift><alt>n",
            _("Set/Unset the Current Paragraph/Selection as a Numbered List"), [pActions](){ pActions->list_numbered_handler(); }});
        _add(CtMenuAction{fmt_cat, "handle_todo_list", "ct_list_todo", _("Set/Unset _To-Do List"), "<shift><alt>t",
            _("Set/Unset the Current Paragraph/Selection as a To-Do List"), [pActions](){ pActions->list_todo_handler(); }});
        _add(CtMenuAction{fmt_cat, "fmt_justify_left", "ct_justify-left", _("Justify _Left"), "",
            _("Justify Left the Current Paragraph"), [pActions](){ pActions->apply_tag_justify_left(); }});
        _add(CtMenuAction{fmt_cat, "fmt_justify_center", "ct_justify-center", _("Justify _Center"), "",
            _("Justify Center the Current Paragraph"), [pActions](){ pActions->apply_tag_justify_center(); }});
        _add(CtMenuAction{fmt_cat, "fmt_justify_right", "ct_justify-right", _("Justify _Right"), "",
            _("Justify Right the Current Paragraph"), [pActions](){ pActions->apply_tag_justify_right(); }});
        _add(CtMenuAction{fmt_cat, "fmt_justify_fill", "ct_justify-fill", _("Justify _Fill"), "",
            _("Justify Fill the Current Paragraph"), [pActions](){ pActions->apply_tag_justify_fill(); }});
        _add(CtMenuAction{fmt_cat, "fmt_indent", "ct_fmt-indent", _("_Indent Paragraph"), "<control>greater",
            _("Indent the Current Paragraph"), [pActions](){ pActions->apply_tag_indent(); }});
        _add(CtMenuAction{fmt_cat, "fmt_unindent", "ct_fmt-unindent", _("_Unindent Paragraph"), "<control>less",
            _("Unindent the Current Paragraph"), [pActions](){ pActions->reduce_tag_indent(); }});
        _add(CtMenuAction{fmt_cat, "head_expand", "ct_arrow-down", _("_Expand TOC Headers"), "",
            _("Expand TOC Headers"), [pActions](){ pActions->headers_toc_expand(); }});
        _add(CtMenuAction{fmt_cat, "head_collapse", "ct_arrow-left", _("_Collapse TOC Headers"), "",
            _("Collapse TOC Headers"), [pActions](){ pActions->headers_toc_collapse(); }});
    }
    {
        const CtString tools_cat = _("Tools");
        _add(CtMenuAction{tools_cat, "spellcheck_toggle", "ct_spell-check", _("Enable/Disable _Spell Check"), "<shift><alt>s",
            _("Toggle Enable/Disable Spell Check"), [pActions](){ pActions->toggle_ena_dis_spellcheck(); }});
        _add(CtMenuAction{tools_cat, "command_palette", "ct_execute", _("_Command Palette..."), "<control><shift>p",
            _("Command Palette"), [pActions](){ pActions->command_palette(); }});
        _add(CtMenuAction{tools_cat, "toggle_agent_access", "ct_network", _("Allow/Deny _AI Agent Access"), "",
            _("Toggle Allow/Deny AI Agent (MCP) Access to the Open Document"), [pActions](){ pActions->toggle_agent_access(); }});
#ifdef HAVE_NCNN
        _add(CtMenuAction{tools_cat, "ocr_all_images", "ct_find", _("OCR All _Images"), "",
            _("Run OCR on All Images Without OCR Text"), [pActions](){ pActions->ocr_all_images(); }});
        _add(CtMenuAction{tools_cat, "reocr_all_images", "ct_find", _("_Re-OCR All Images"), "",
            _("Re-run OCR on All Images"), [pActions](){ pActions->reocr_all_images(); }});
#endif
    }
    {
        const CtString tree_cat = _("Tree");
        _add(CtMenuAction{tree_cat, "go_node_prev", "ct_go-back", _("Go _Back"), std::string{"<alt>"} + CtConst::STR_KEY_LEFT,
            _("Go to the Previous Visited Node"), [pActions](){ pActions->node_go_back(); }});
        _add(CtMenuAction{tree_cat, "go_node_next", "ct_go-forward", _("Go _Forward"), std::string{"<alt>"} + CtConst::STR_KEY_RIGHT,
            _("Go to the Next Visited Node"), [pActions](){ pActions->node_go_forward(); }});
        _add(CtMenuAction{tree_cat, "tree_add_node", "ct_tree-node-add", _("Add _Node..."), "<control>n",
            _("Add a Node having the same Parent of the Selected Node"), [pActions](){ pActions->node_add(); }});
        _add(CtMenuAction{tree_cat, "tree_add_subnode", "ct_tree-subnode-add", _("Add _Subnode..."), "<control><shift>n",
            _("Add a Child Node to the Selected Node"), [pActions](){ pActions->node_child_add(); }});
        _add(CtMenuAction{tree_cat, "tree_dup_node", "ct_tree-node-dupl", _("_Duplicate Node"), "<control><shift>d",
            _("Duplicate the Selected Node"), [pActions](){ pActions->node_duplicate(); }});
        _add(CtMenuAction{tree_cat, "tree_dup_node_subnodes", "ct_tree-nodesub-dupl", _("Duplicate Node _and Subnodes"), "",
            _("Duplicate the Selected Node and the Subnodes"), [pActions](){ pActions->node_subnodes_duplicate(); }});
        _add(CtMenuAction{tree_cat, "tree_copy_node_subnodes", "ct_edit_copy", _("Copy Node and S_ubnodes"), "",
            _("Copy the Selected Node and the Subnodes"), [pActions](){ pActions->node_subnodes_copy(); }});
        _add(CtMenuAction{tree_cat, "tree_paste_node_subnodes", "ct_edit_paste", _("_Paste Node and Subnodes"), "",
            _("Paste the Copied Node and Subnodes"), [pActions](){ pActions->node_subnodes_paste(); }});
        _add(CtMenuAction{tree_cat, "tree_node_date_root", "ct_calendar", _("Insert _Today's Node Under Tree Root"), "F8",
            _("Insert a Node with Hierarchy Year/Month/Day for Today Under the Tree Root"), [pActions](){ pActions->node_date_from_root(); }});
        _add(CtMenuAction{tree_cat, "tree_node_date_sel", "ct_calendar", _("Insert Toda_y's Node Under Selected Node"), "<control>F8",
            _("Insert a Node with Hierarchy Year/Month/Day for Today Under the Selected Node"), [pActions](){ pActions->node_date_from_sel(); }});
        _add(CtMenuAction{tree_cat, "tree_node_prop", "ct_cherry_edit", _("C_hange Node Properties..."), "F2",
            _("Edit the Properties of the Selected Node"), [pActions](){ pActions->node_edit(); }});
        _add(CtMenuAction{tree_cat, "tree_node_toggle_ro", "ct_locked", _("Toggle _Read Only"), "<shift><alt>r",
            _("Toggle the Read Only Property of the Selected Node"), [pActions](){ pActions->node_toggle_read_only(); }});
        _add(CtMenuAction{tree_cat, "tree_node_protect", "ct_shield", _("_Password Protect Subtree..."), "",
            _("Encrypt the Selected Node and its Subnodes with a Password"), [pActions](){ pActions->node_protect(); }});
        _add(CtMenuAction{tree_cat, "tree_node_change_password", "ct_keys", _("Chan_ge Subtree Password..."), "",
            _("Change the Password of the Selected Password Protected Area"), [pActions](){ pActions->node_change_password(); }});
        _add(CtMenuAction{tree_cat, "tree_node_unprotect", "ct_unlocked", _("Remo_ve Password Protection..."), "",
            _("Remove the Password Protection from the Selected Area"), [pActions](){ pActions->node_unprotect(); }});
        _add(CtMenuAction{tree_cat, "tree_lock_protected", "ct_shield", _("_Lock Protected Areas"), "<control><shift>L",
            _("Lock Every Unlocked Password Protected Area Now"), [pActions](){ pActions->tree_lock_protected_areas(); }});
        _add(CtMenuAction{tree_cat, "tree_node_link", "ct_node_link", _("Cop_y Link to Node"), "",
            _("Copy Link to the Selected Node to Clipboard"), [pActions](){ pActions->node_link_to_clipboard(); }});
        _add(CtMenuAction{tree_cat, "tree_browse_tags", "ct_find", _("_Browse Tags..."), "",
            _("Browse the Tags and the Nodes That Have Them"), [pActions](){ pActions->tree_browse_tags(); }});
        _add(CtMenuAction{tree_cat, "nodes_all_expand", "ct_zoom-in", _("E_xpand All Nodes"), "<control><shift>e",
            _("Expand All the Tree Nodes"), [pActions](){ pActions->nodes_expand_all(); }});
        _add(CtMenuAction{tree_cat, "nodes_all_collapse", "ct_zoom-out", _("_Collapse All Nodes"), "<control><shift>y",
            _("Collapse All the Tree Nodes"), [pActions](){ pActions->nodes_collapse_all(); }});
        _add(CtMenuAction{tree_cat, "tree_node_up", "ct_go-up", _("Node _Up"), std::string{"<shift><alt>"} + CtConst::STR_KEY_UP,
            _("Move the Selected Node Up"), [pActions](){ pActions->node_up(); }});
        _add(CtMenuAction{tree_cat, "tree_node_down", "ct_go-down", _("Node _Down"), std::string{"<shift><alt>"} + CtConst::STR_KEY_DOWN,
            _("Move the Selected Node Down"), [pActions](){ pActions->node_down(); }});
        _add(CtMenuAction{tree_cat, "tree_node_left", "ct_go-back", _("Node _Left"), std::string{"<shift><alt>"} + CtConst::STR_KEY_LEFT,
            _("Move the Selected Node Left"), [pActions](){ pActions->node_left(); }});
        _add(CtMenuAction{tree_cat, "tree_node_right", "ct_go-forward", _("Node _Right"), std::string{"<shift><alt>"} + CtConst::STR_KEY_RIGHT,
            _("Move the Selected Node Right"), [pActions](){ pActions->node_right(); }});
        _add(CtMenuAction{tree_cat, "tree_node_new_father", "ct_go-jump", _("Node Change _Parent..."), "<shift><alt>j",
            _("Change the Selected Node's Parent"), [pActions](){ pActions->node_change_father(); }});
        _add(CtMenuAction{tree_cat, "tree_all_sort_asc", "ct_sort-asc", _("Sort Tree _Ascending"), "",
            _("Sort the Tree Ascending"), [pActions](){ pActions->tree_sort_ascending(); }});
        _add(CtMenuAction{tree_cat, "tree_all_sort_desc", "ct_sort-desc", _("Sort Tree _Descending"), "",
            _("Sort the Tree Descending"), [pActions](){ pActions->tree_sort_descending(); }});
        _add(CtMenuAction{tree_cat, "tree_sibl_sort_asc", "ct_sort-asc", _("Sort Siblings A_scending"), "",
            _("Sort all the Siblings of the Selected Node Ascending"), [pActions](){ pActions->node_siblings_sort_ascending(); }});
        _add(CtMenuAction{tree_cat, "tree_sibl_sort_desc", "ct_sort-desc", _("Sort Siblings D_escending"), "",
            _("Sort all the Siblings of the Selected Node Descending"), [pActions](){ pActions->node_siblings_sort_descending(); }});
        _add(CtMenuAction{tree_cat, "tree_node_del", "ct_edit_delete", _("De_lete Node"), "",
            _("Delete the Selected Node"), [pActions](){ pActions->node_delete(); }});
    }
    {
        const CtString find_cat = _("Find/Replace");
        _add(CtMenuAction{find_cat, "select_node", "ct_find", _("Find a _Node in the Tree"), "<control><shift>g",
            _("Find a Node by Its Name"), [pActions](){ pActions->find_node_in_tree(CtString{}); }});
        _add(CtMenuAction{find_cat, "find_in_node_names", "ct_find", _("Find in _Nodes Names and Tags..."), "<control>t",
            _("Find in Nodes Names and Tags"), [pActions](){ pActions->find_a_node(); }});
        _add(CtMenuAction{find_cat, "find_in_node", "ct_find_sel", _("_Find in Node Content..."), "<control>f",
            _("Find into the Selected Node Content"), [pActions](){ pActions->find_in_selected_node(); }});
        _add(CtMenuAction{find_cat, "find_in_allnodes", "ct_find_all", _("Find _in Multiple Nodes..."), "<control><shift>f",
            _("Find in Multiple Nodes"), [pActions](){ pActions->find_in_multiple_nodes_act(); }});
        _add(CtMenuAction{find_cat, "find_iter_fw", "ct_find_again", _("Find _Again"), "F3",
            _("Iterate the Last Find Operation"), [pActions](){ pActions->find_again(); }});
        _add(CtMenuAction{find_cat, "find_iter_bw", "ct_find_back", _("Find _Back"), "F4",
            _("Iterate the Last Find Operation in Opposite Direction"), [pActions](){ pActions->find_back(); }});
        _add(CtMenuAction{find_cat, "replace_in_node", "ct_replace_sel", _("_Replace in Node Content..."), "<control>h",
            _("Replace into the Selected Node Content"), [pActions](){ pActions->replace_in_selected_node(); }});
        _add(CtMenuAction{find_cat, "replace_in_allnodes", "ct_replace_all",
            _("Replace in _Multiple Nodes..."), "<control><shift>h",
            _("Replace in Multiple Nodes"), [pActions](){ pActions->replace_in_multiple_nodes(); }});
        _add(CtMenuAction{find_cat, "replace_iter_fw", "ct_replace_again", _("Replace A_gain"), "F6",
            _("Iterate the Last Replace Operation"), [pActions](){ pActions->replace_again(); }});
        _add(CtMenuAction{find_cat, "toggle_show_allmatches_dlg", "ct_find",
            _("Show All Matches _Dialog..."), "<control><shift>a",
            _("Show Search All Matches Dialog"), [pActions](){ pActions->find_allmatchesdialog_restore(); }});
        _add(CtMenuAction{find_cat, "tree_clear_exclude_from_search", "ct_clear", _("_Clear All Exclusions From Search"), "",
            _("Clear All Tree Nodes Properties of Exclusions From Search"), [pActions](){ pActions->tree_clear_property_exclude_from_search(); }});
    }
    {
        const CtString view_cat = _("View");
        _add(CtMenuAction{view_cat, "toggle_show_tree", "ct_cherries", _("Show/Hide _Tree Explorer"), "<control>bracketleft",
            _("Toggle Show/Hide Tree"), [pActions](){ pActions->toggle_show_hide_tree(); }});
        _add(CtMenuAction{view_cat, "toggle_show_timeline_panel", "ct_timestamp", _("Show/Hide _Timeline Panel"), "<control>bracketright",
            _("Toggle Show/Hide Timeline Panel"), [pActions](){ pActions->toggle_show_hide_timeline_panel(); }});
        _add(CtMenuAction{view_cat, "toggle_show_menubar", "ct_menubar", _("Show/Hide _Menubar"), "F12",
            _("Toggle Show/Hide Menubar"), [pActions](){ pActions->toggle_show_hide_menubar(); }});
        _add(CtMenuAction{view_cat, "toggle_show_toolbar", "ct_toolbar", _("Show/Hide Tool_bar"), "",
            _("Toggle Show/Hide Toolbar"), [pActions](){ pActions->toggle_show_hide_tool_strip(); }});
        _add(CtMenuAction{view_cat, "toggle_show_statusbar", "ct_statusbar", _("Show/Hide _Statusbar"), "",
            _("Toggle Show/Hide Statusbar"), [pActions](){ pActions->toggle_show_hide_statusbar(); }});
        _add(CtMenuAction{view_cat, "toggle_show_treelines", "ct_treelines", _("Show/Hide _Lines Node Parent to Children"), "",
            _("Toggle Show/Hide Lines Between Node Parent and Children"), [pActions](){ pActions->toggle_show_hide_tree_lines(); }});
        _add(CtMenuAction{view_cat, "toggle_focus_tree_text", "ct_go-jump", _("Toggle _Focus Tree/Text"), "<control>Tab",
            _("Toggle Focus Between Tree and Text"), [pActions](){ pActions->toggle_focus_tree_text(); }});
        _add(CtMenuAction{view_cat, "toolbar_icons_size_p", "ct_add", _("_Increase Toolbar Icons Size"), "",
            _("Increase the Size of the Toolbar Icons"), [pActions](){ pActions->toolbar_icons_size_increase(); }});
        _add(CtMenuAction{view_cat, "toolbar_icons_size_m", "ct_remove", _("_Decrease Toolbar Icons Size"), "",
            _("Decrease the Size of the Toolbar Icons"), [pActions](){ pActions->toolbar_icons_size_decrease(); }});
        // The page and the tree have the keys, each for its own zoom
        _add(CtMenuAction{view_cat, "zoom_in", "ct_zoom-in", _("Zoom _In"), "",
            _("Make the Page Larger (Ctrl + Mouse Wheel Up)"), [pActions](){ pActions->zoom_in(); }});
        _add(CtMenuAction{view_cat, "zoom_out", "ct_zoom-out", _("Zoom O_ut"), "",
            _("Make the Page Smaller (Ctrl + Mouse Wheel Down)"), [pActions](){ pActions->zoom_out(); }});
        _add(CtMenuAction{view_cat, "zoom_reset", "ct_zoom-in", _("Zoom to _100%"), "",
            _("Show the Page at its Normal Size (Ctrl+0)"), [pActions](){ pActions->zoom_reset(); }});
        _add(CtMenuAction{view_cat, "toggle_fullscreen", "ct_fullscreen", _("Full Screen _On/Off"), "F11",
            _("Toggle Full Screen On/Off"), [pActions](){ pActions->toggle_fullscreen(); }});
    }
    {
        const CtString import_cat = _("Import");
        _add(CtMenuAction{import_cat, "import_ct_file", "ct_from_cherrytree", _("From _Morello File"), "",
            _("Add Nodes of a Morello File to the Current Tree"), [pActions](){ pActions->import_nodes_from_ct_file(); }});
        _add(CtMenuAction{import_cat, "import_txt_file", "ct_from_txt", _("From _Plain Text File"), "",
            _("Add Node from a Plain Text File to the Current Tree"), [pActions](){ pActions->import_node_from_plaintext_file(); }});
        _add(CtMenuAction{import_cat, "import_txt_folder", "ct_from_txt", _("From _Folder of Plain Text Files"), "",
            _("Add Nodes from a Folder of Plain Text Files to the Current Tree"),
            [pActions](){ pActions->import_nodes_from_plaintext_directory(); }});
        _add(CtMenuAction{import_cat, "import_html_file", "ct_from_html", _("From _HTML File"), "",
            _("Add Node from an HTML File to the Current Tree"), [pActions](){ pActions->import_node_from_html_file(); }});
        _add(CtMenuAction{import_cat, "import_html_folder", "ct_from_html", _("From _Folder of HTML Files"), "",
            _("Add Nodes from a Folder of HTML Files to the Current Tree"),
            [pActions](){ pActions->import_node_from_html_directory(); }});
        _add(CtMenuAction{import_cat, "import_md_file",  CtConst::STR_STOCK_CT_IMP, _("From _Markdown File"), "",
            _("Add a node from a Markdown File to the Current Tree"), [pActions](){ pActions->import_node_from_md_file(); }});
        _add(CtMenuAction{import_cat, "import_md_folder",  CtConst::STR_STOCK_CT_IMP, _("From _Folder of Markdown Files"), "",
            _("Add Nodes from a Folder of Markdown Files to the Current Tree"),
            [pActions](){ pActions->import_nodes_from_md_directory(); }});
    }
    {
        const CtString export_cat = _("Export");
        _add(CtMenuAction{export_cat, "export_pdf", "ct_to_pdf", _("Export To _PDF"), "",
            _("Export To PDF"), [pActions](){ pActions->export_to_pdf(); }});
        _add(CtMenuAction{export_cat, "export_html", "ct_to_html", _("Export To _HTML"), "",
            _("Export To HTML"), [pActions](){ pActions->export_to_html(); }});
        _add(CtMenuAction{export_cat, "export_txt", "ct_to_txt", _("Export to Plain _Text"), "",
            _("Export to Plain Text"), [pActions](){ pActions->export_to_txt(); }});
        _add(CtMenuAction{export_cat, "export_ct", "ct_to_cherrytree", _("_Export To Morello"), "",
            _("Export To a Morello File"), [pActions](){ pActions->export_to_ct(); }});
    }
    {
        const CtString help_cat = _("Help");
        _add(CtMenuAction{help_cat, "ct_check_newer", "ct_network", _("_Check Newer Version"), "",
            _("Check for a Newer Version Available Online"), [pActions](){ pActions->check_for_newer_version(); }});
        _add(CtMenuAction{help_cat, "ct_homepage", "ct_globe", _("_Website"), "",
            _("Visit Morello's Website"), [pActions](){ pActions->online_home(); }});
        _add(CtMenuAction{help_cat, "ct_github", "ct_github", _("_Source Code"), "",
            _("Browse Morello's Source Code Online"), [pActions](){ pActions->online_code(); }});
        _add(CtMenuAction{help_cat, "ct_issues", "ct_bug", _("_Report a Bug"), "",
            _("Report a Bug in Morello"), [pActions](){ pActions->online_issues(); }});
        _add(CtMenuAction{help_cat, "ct_help", "ct_help", _("Online _Manual"), "F1",
            _("Morello's Online Manual"), [pActions](){ pActions->online_help(); }});
        _add(CtMenuAction{help_cat, "ct_about", "ct_about", _("_About"), "",
            _("About Morello"), [pActions](){ pActions->dialog_about(); }});
        _add(CtMenuAction{help_cat, "open_cfg_folder", "ct_directory", _("_Open Preferences Directory"), "",
            _("Open the Directory with Preferences Files"), [pActions](){ pActions->folder_cfg_open(); }});

    }
    {
        const char* others_cat = "";
        _add(CtMenuAction{others_cat, "anch_cut", "ct_edit_cut", _("C_ut Anchor"), "",
            _("Cut the Selected Anchor"), [pActions](){ pActions->anchor_cut(); }});
        _add(CtMenuAction{others_cat, "anch_copy", "ct_edit_copy", _("_Copy Anchor"), "",
            _("Copy the Selected Anchor"), [pActions](){ pActions->anchor_copy(); }});
        _add(CtMenuAction{others_cat, "anch_del", "ct_edit_delete", _("_Delete Anchor"), "",
            _("Delete the Selected Anchor"), [pActions](){ pActions->anchor_delete(); }});
        _add(CtMenuAction{others_cat, "anch_edit", "ct_anchor_edit", _("Edit _Anchor..."), "",
            _("Edit the Underlying Anchor"), [pActions](){ pActions->anchor_edit(); }});
        _add(CtMenuAction{others_cat, "anch_link", "ct_anchor_link", _("Copy Anchor Link"), "",
            _("Copy Link to the Underlying Anchor to Clipboard"), [pActions](){ pActions->anchor_link_to_clipboard(); }});
        _add(CtMenuAction{others_cat, "emb_file_cut", "ct_edit_cut", _("C_ut Embedded File"), "",
            _("Cut the Selected Embedded File"), [pActions](){ pActions->embfile_cut(); }});
        _add(CtMenuAction{others_cat, "emb_file_copy", "ct_edit_copy", _("_Copy Embedded File"), "",
            _("Copy the Selected Embedded File"), [pActions](){ pActions->embfile_copy(); }});
        _add(CtMenuAction{others_cat, "emb_file_del", "ct_edit_delete", _("_Delete Embedded File"), "",
            _("Delete the Selected Embedded File"), [pActions](){ pActions->embfile_delete(); }});
        _add(CtMenuAction{others_cat, "emb_file_save", "ct_save-as", _("Save _As..."), "",
            _("Save File As"), [pActions](){ pActions->embfile_save(); }});
        _add(CtMenuAction{others_cat, "emb_file_open", "ct_open", _("_Open File..."), "",
            _("Open Embedded File"), [pActions](){ pActions->embfile_open(); }});
        _add(CtMenuAction{others_cat, "emb_file_rename", "ct_edit", _("_Rename"), "",
            _("Rename Embedded File"), [pActions](){ pActions->embfile_rename(); }});
        _add(CtMenuAction{others_cat, "tex_save", "ct_latex_save", _("_Save LatexBox as PNG..."), "",
            _("Save the Selected LatexBox as a PNG file"), [pActions](){ pActions->latex_save(); }});
        _add(CtMenuAction{others_cat, "tex_edit", "ct_latex_edit", _("_Edit LatexBox..."), "",
            _("Edit the Selected LatexBox"), [pActions](){ pActions->latex_edit(); }});
        _add(CtMenuAction{others_cat, "tex_cut", "ct_edit_cut", _("C_ut LatexBox"), "",
            _("Cut the Selected LatexBox"), [pActions](){ pActions->latex_cut(); }});
        _add(CtMenuAction{others_cat, "tex_copy", "ct_edit_copy", _("_Copy LatexBox"), "",
            _("Copy the Selected LatexBox"), [pActions](){ pActions->latex_copy(); }});
        _add(CtMenuAction{others_cat, "tex_del", "ct_edit_delete", _("_Delete LatexBox"), "",
            _("Delete the Selected LatexBox"), [pActions](){ pActions->latex_delete(); }});
        _add(CtMenuAction{others_cat, "img_save", "ct_image_save", _("_Save Image as PNG..."), "",
            _("Save the Selected Image as a PNG file"), [pActions](){ pActions->image_save(); }});
        _add(CtMenuAction{others_cat, "img_edit", "ct_image_edit", _("Image _Properties..."), "",
            _("Image Properties"), [pActions](){ pActions->image_edit(); }});
        _add(CtMenuAction{others_cat, "img_cut", "ct_edit_cut", _("C_ut Image"), "",
            _("Cut the Selected Image"), [pActions](){ pActions->image_cut(); }});
        _add(CtMenuAction{others_cat, "img_copy", "ct_edit_copy", _("_Copy Image"), "",
            _("Copy the Selected Image"), [pActions](){ pActions->image_copy(); }});
        _add(CtMenuAction{others_cat, "img_del", "ct_edit_delete", _("_Delete Image"), "",
            _("Delete the Selected Image"), [pActions](){ pActions->image_delete(); }});
        _add(CtMenuAction{others_cat, "img_link_edit", "ct_link_handle", _("Edit _Link..."), "",
            _("Edit the Link Associated to the Image"), [pActions](){ pActions->image_link_edit(); }});
        _add(CtMenuAction{others_cat, "img_link_dismiss", "ct_clear", _("D_ismiss Link"), "",
            _("Dismiss the Link Associated to the Image"), [pActions](){ pActions->image_link_dismiss(); }});
#ifdef HAVE_NCNN
        _add(CtMenuAction{others_cat, "img_ocr", "ct_find", _("_OCR This Image"), "",
            _("Run OCR on This Image"), [pActions](){ pActions->image_ocr(); }});
#endif
    }
    {
        const char* link_cat = "";
        _add(CtMenuAction{link_cat, "apply_tag_link", "ct_link_handle", _("Edit _Link..."), "",
            _("Edit the Underlying Link"), [pActions](){ pActions->apply_tag_link(); }});
        _add(CtMenuAction{link_cat, "link_cut", "ct_edit_cut", _("C_ut Link"), "",
            _("Cut the Selected Link"), [pActions](){ pActions->link_cut(); }});
        _add(CtMenuAction{link_cat, "link_copy", "ct_edit_copy", _("_Copy Link"), "",
            _("Copy the Selected Link"), [pActions](){ pActions->link_copy(); }});
        _add(CtMenuAction{link_cat, "link_dismiss", "ct_clear", _("D_ismiss Link"), "",
            _("Dismiss the Selected Link"), [pActions](){ pActions->link_dismiss(); }});
        _add(CtMenuAction{link_cat, "link_delete", "ct_edit_delete", _("_Delete Link"), "",
            _("Delete the Selected Link"), [pActions](){ pActions->link_delete(); }});
    }
}
