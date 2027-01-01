/*
 * ct_actions_table.cc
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


#include "ct_actions.h"
#include "ct_clipboard.h"
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_filesystem.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_table_ops.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"

namespace {

constexpr int COL_WIDTH_STEP{15};
constexpr int COL_WIDTH_MIN{40};

} // namespace

void CtActions::forget_left_table()
{
    if (not curr_table_anchor) return;
    // the one of the window: the application has none while a menu closes
    const QWidget* const pFocus = _pCtMainWin->focusWidget();
    if (pFocus == &_pCtMainWin->get_text_view()) {
        CtTextIter start, end;
        const CtTextBufferPtr pBuffer = _pCtMainWin->curr_buffer();
        if (pBuffer and pBuffer->get_selection_bounds(start, end) and
            end.get_offset() - start.get_offset() == 1 and get_anchored_widget(start) == curr_table_anchor) return;
    }
    else if (pFocus != &_pCtMainWin->get_tree_view()) return;
    curr_table_anchor.clear();
}

bool CtActions::_is_there_table_or_error(const bool to_change/*= true*/)
{
    if (not curr_table_anchor) {
        CtDialogs::warning_dialog(_("No Table is Selected."), *_pCtMainWin);
        return false;
    }
    return not to_change or _is_curr_node_not_read_only_or_error();
}

void CtActions::_table_change(const std::string& description, const std::function<bool(CtWidgetDesc& table, size_t& row, size_t& col)>& f_change, const bool keep_focus)
{
    if (not _is_there_table_or_error()) return;
    const QPointer<CtTableRich> pTable = curr_table_anchor;
    size_t row = pTable->current_row();
    size_t col = pTable->current_column();
    CtCommandBridge* pBridge = _pCtMainWin->get_command_bridge();
    if (pBridge->isTrackingRichCell()) pBridge->endWidgetEdit(); // what was typed in the cell is a step of its own
    CtWidgetDesc desc = pTable->to_widget_desc(pTable->getOffset());
    const bool changed = f_change(desc, row, col);
    if (changed) object_change(pTable, desc, description);
    if (not pTable) return;
    pTable->set_current_row_column(std::min(row, pTable->get_num_rows() - 1u), std::min(col, pTable->get_num_columns() - 1u));
    if (keep_focus) return;
    pTable->grab_focus();
    // it may have the focus already
    _pCtMainWin->view_got_focus(pTable->curr_cell_text_view());
}

void CtActions::table_cut()
{
    if (_is_there_table_or_error()) _object_to_clipboard(curr_table_anchor, true/*cut*/);
}

void CtActions::table_copy()
{
    if (_is_there_table_or_error(false/*to_change*/)) _object_to_clipboard(curr_table_anchor, false/*cut*/);
}

void CtActions::table_delete()
{
    if (_is_there_table_or_error()) _object_delete(curr_table_anchor, "Delete table");
}

void CtActions::table_column_add()
{
    _table_change("Add table column", [](CtWidgetDesc& table, size_t&, size_t& col) { return CtTableOps::col_add(table, col++); });
}

void CtActions::table_column_cut()
{
    if (not _is_there_table_or_error()) return;
    table_column_copy();
    table_column_delete();
}

void CtActions::table_column_copy()
{
    if (not _is_there_table_or_error(false/*to_change*/)) return;
    CtClipboard{_pCtMainWin}.table_part_to_clipboard(
        CtTableOps::col_copy(curr_table_anchor->to_widget_desc(0), curr_table_anchor->current_column()), true/*is_column*/);
}

void CtActions::table_column_paste()
{
    if (not _is_there_table_or_error()) return;
    const std::optional<CtWidgetDesc> part = CtClipboard{_pCtMainWin}.table_part_from_clipboard(true/*is_column*/);
    if (not part or CtTableOps::num_rows(*part) != curr_table_anchor->get_num_rows()) return;
    _table_change("Paste table column", [&part](CtWidgetDesc& table, size_t&, size_t& col) { return CtTableOps::col_paste(table, col++, *part); });
}

void CtActions::table_column_delete()
{
    _table_change("Delete table column", [](CtWidgetDesc& table, size_t&, size_t& col) { return CtTableOps::col_delete(table, col); });
}

void CtActions::table_column_left()
{
    _table_change("Move table column left", [](CtWidgetDesc& table, size_t&, size_t& col) {
        if (not CtTableOps::col_move_left(table, col)) return false;
        --col;
        return true;
    });
}

void CtActions::table_column_right()
{
    _table_change("Move table column right", [](CtWidgetDesc& table, size_t&, size_t& col) {
        if (col + 1u >= CtTableOps::num_cols(table)) return false;
        return CtTableOps::col_move_left(table, ++col);
    });
}

void CtActions::_table_column_width(const int change)
{
    _table_change(change > 0 ? "Increase table column width" : "Decrease table column width", [this, change](CtWidgetDesc& table, size_t&, size_t& col) {
        const int width = curr_table_anchor->get_col_width(static_cast<int>(col));
        const int newWidth = std::max(COL_WIDTH_MIN, width + change);
        if (newWidth == width or (change < 0 and newWidth > width)) return false;
        CtTableOps::set_col_width(table, col, newWidth);
        return true;
    });
}

void CtActions::table_column_increase_width() { _table_column_width(COL_WIDTH_STEP); }
void CtActions::table_column_decrease_width() { _table_column_width(-COL_WIDTH_STEP); }

void CtActions::table_row_add()
{
    _table_change("Add table row", [](CtWidgetDesc& table, size_t& row, size_t&) { return CtTableOps::row_add(table, row++); });
}

void CtActions::table_row_cut()
{
    if (not _is_there_table_or_error()) return;
    table_row_copy();
    table_row_delete();
}

void CtActions::table_row_copy()
{
    if (not _is_there_table_or_error(false/*to_change*/)) return;
    CtClipboard{_pCtMainWin}.table_part_to_clipboard(
        CtTableOps::row_copy(curr_table_anchor->to_widget_desc(0), curr_table_anchor->current_row()), false/*is_column*/);
}

void CtActions::table_row_paste()
{
    if (not _is_there_table_or_error()) return;
    const std::optional<CtWidgetDesc> part = CtClipboard{_pCtMainWin}.table_part_from_clipboard(false/*is_column*/);
    if (not part or CtTableOps::num_cols(*part) != curr_table_anchor->get_num_columns()) return;
    _table_change("Paste table row", [&part](CtWidgetDesc& table, size_t& row, size_t&) { return CtTableOps::row_paste(table, row++, *part); });
}

void CtActions::table_row_delete()
{
    _table_change("Delete table row", [](CtWidgetDesc& table, size_t& row, size_t&) { return CtTableOps::row_delete(table, row); });
}

void CtActions::table_row_up()
{
    _table_change("Move table row up", [](CtWidgetDesc& table, size_t& row, size_t&) {
        if (not CtTableOps::row_move_up(table, row)) return false;
        --row;
        return true;
    });
}

void CtActions::table_row_down()
{
    _table_change("Move table row down", [](CtWidgetDesc& table, size_t& row, size_t&) {
        if (row + 1u >= CtTableOps::num_rows(table)) return false;
        return CtTableOps::row_move_up(table, ++row);
    });
}

void CtActions::table_rows_sort_descending()
{
    _table_change("Sort table rows descending", [](CtWidgetDesc& table, size_t&, size_t&) { return CtTableOps::rows_sort(table, false/*ascending*/); });
}

void CtActions::table_rows_sort_ascending()
{
    _table_change("Sort table rows ascending", [](CtWidgetDesc& table, size_t&, size_t&) { return CtTableOps::rows_sort(table, true/*ascending*/); });
}

void CtActions::_table_cell_align(const std::string& halign)
{
    _table_change("Set cell align " + halign, [&halign](CtWidgetDesc& table, size_t& row, size_t& col) { return CtTableOps::set_cell_halign(table, row, col, halign); });
}

void CtActions::table_cell_align_left()   { _table_cell_align("left"); }
void CtActions::table_cell_align_center() { _table_cell_align("center"); }
void CtActions::table_cell_align_right()  { _table_cell_align("right"); }

void CtActions::table_set_props(const CtTableOps::PropsChange& change, const std::string& description, const bool keep_focus)
{
    _table_change(description, [&change](CtWidgetDesc& table, size_t& row, size_t& col) { return CtTableOps::change_props(table, row, col, change); }, keep_focus);
}

void CtActions::table_export()
{
    if (not _is_there_table_or_error(false/*to_change*/)) return;
    const CtWidgetDesc table = curr_table_anchor->to_widget_desc(0);
    if (not _protected_areas_ask_before_export(CtExporting::CURRENT_NODE)) return;
    const std::map<CtAnchWidgType, int> leftOut = CtTableOps::not_in_csv(table);
    CtString lines;
    for (const auto& [type, name] : std::vector<std::pair<CtAnchWidgType, CtString>>{
             {CtAnchWidgType::ImagePng, _("Image")}, {CtAnchWidgType::ImageLatex, _("LaTeX")}, {CtAnchWidgType::ImageEmbFile, _("Attached File")},
             {CtAnchWidgType::ImageAnchor, _("Anchor")}, {CtAnchWidgType::Link, _("Link Address")}}) {
        if (const auto it = leftOut.find(type); it != leftOut.end()) lines += CtString{QString{"\n%1 × "}.arg(it->second)} + name;
    }
    if (not lines.empty() and not CtDialogs::question_dialog(CtString{_("Only the text of the table goes into a CSV file. These will be left out:")} + "\n" +
                                                             lines + "\n\n" + _("Do you want to Continue?"), *_pCtMainWin)) return;
    const std::string csv = CtTableOps::to_csv(table);
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirCsv;
    args.filter_name = _("CSV File");
    args.filter_pattern = {"*.csv"};
    args.extension = ".csv";
    const std::string filepath = CtDialogs::file_save_as_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtConfig->pickDirCsv = fs::path{filepath}.parent_path().string();
    if (not fs::file_set_contents(filepath, csv)) CtDialogs::error_dialog(str::format(_("Write to %s Failed"), filepath), *_pCtMainWin);
}
