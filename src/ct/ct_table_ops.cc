/*
 * ct_table_ops.cc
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


#include "ct_table_ops.h"
#include "ct_misc_utils.h"
#include <algorithm>
#include <functional>
#include <numeric>
#include <set>

namespace {

using CellKey = std::pair<size_t, size_t>;

template<typename F>
void for_each_cell_map(CtTableStyle& style, F&& f)
{
    f(style.cellBgColors);
    f(style.cellBorderWidths);
    f(style.cellBorderColors);
    f(style.cellBorderSeq);
    f(style.cellHAlign);
    f(style.cellVAlign);
    f(style.cellWrap);
}

// The look of the only row or column of a part goes to the new cells
template<typename F>
void put_style_part(CtTableStyle& style, const CtTableStyle& part, F&& f_new_key)
{
    const auto f_put = [&](auto& cells, const auto& partCells) {
        for (const auto& [key, value] : partCells) cells[f_new_key(key)] = value;
    };
    f_put(style.cellBgColors, part.cellBgColors);
    f_put(style.cellBorderWidths, part.cellBorderWidths);
    f_put(style.cellBorderColors, part.cellBorderColors);
    f_put(style.cellHAlign, part.cellHAlign);
    f_put(style.cellVAlign, part.cellVAlign);
    f_put(style.cellWrap, part.cellWrap);
    // the borders that were made last win
    for (const auto& [key, value] : part.cellBorderSeq) style.cellBorderSeq[f_new_key(key)] = ++style.borderSeqCounter;
}

// newPos[old] is where a row or a column goes
void move_rows(CtTableStyle& style, const std::vector<size_t>& newPos)
{
    const auto f_new = [&newPos](const size_t row) { return row < newPos.size() ? newPos[row] : row; };
    for_each_cell_map(style, [&](auto& cells) {
        std::decay_t<decltype(cells)> moved;
        for (const auto& [key, value] : cells) moved[{f_new(key.first), key.second}] = value;
        cells = std::move(moved);
    });
    std::map<size_t, int> heights;
    for (const auto& [row, height] : style.rowMinHeights) heights[f_new(row)] = height;
    style.rowMinHeights = std::move(heights);
}

// Only the style of a row or a column, that becomes the first one
template<typename F>
CtTableStyle style_part(const CtTableStyle& style, F&& f_new_key)
{
    CtTableStyle part = style;
    for_each_cell_map(part, [&](auto& cells) {
        std::decay_t<decltype(cells)> kept;
        for (const auto& [key, value] : cells) {
            CellKey newKey;
            if (f_new_key(key, newKey)) kept[newKey] = value;
        }
        cells = std::move(kept);
    });
    part.rowMinHeights.clear();
    return part;
}

} // namespace

namespace CtTableOps {

size_t num_rows(const CtWidgetDesc& table) { return table.richTableData.size(); }
size_t num_cols(const CtWidgetDesc& table)
{
    size_t cols{0};
    for (const auto& row : table.richTableData) cols = std::max(cols, row.size());
    return cols;
}

void make_regular(CtWidgetDesc& table)
{
    if (table.richTableData.empty()) table.richTableData.resize(1);
    const size_t cols = std::max<size_t>(1u, num_cols(table));
    for (auto& row : table.richTableData) row.resize(cols);
}

std::vector<int> col_widths(const CtWidgetDesc& table)
{
    std::vector<int> widths;
    for (const std::string& width : str::split(table.getColWidthsStr(), ",")) {
        const QString text = QString::fromStdString(width).trimmed();
        if (not text.isEmpty()) widths.push_back(std::clamp(text.toInt(), 0, CtWidgetDesc::MAX_SIZE));
    }
    widths.resize(num_cols(table), 0);
    return widths;
}

void set_col_widths(CtWidgetDesc& table, const std::vector<int>& widths)
{
    std::string text;
    for (const int width : widths) {
        if (not text.empty()) text += ",";
        text += std::to_string(width);
    }
    table.setProperty("col_widths", text);
}

int col_width(const CtWidgetDesc& table, const size_t col)
{
    const std::vector<int> widths = col_widths(table);
    return col < widths.size() and widths[col] > 0 ? widths[col] : table.getColWidthDefault();
}

void set_col_width(CtWidgetDesc& table, const size_t col, const int width)
{
    std::vector<int> widths = col_widths(table);
    if (col >= widths.size()) return;
    widths[col] = width;
    set_col_widths(table, widths);
}

void set_col_width_default(CtWidgetDesc& table, const int width, const bool clear_overrides)
{
    table.setProperty("col_max", std::to_string(width));
    table.setProperty("col_min", std::to_string(width));
    if (clear_overrides) set_col_widths(table, std::vector<int>(num_cols(table), 0));
}

bool row_add(CtWidgetDesc& table, const size_t after_row, const std::vector<CtCellContent>& cells/*= {}*/)
{
    make_regular(table);
    if (after_row >= num_rows(table)) return false;
    const size_t cols = num_cols(table);
    std::vector<CtCellContent> newRow = cells;
    newRow.resize(cols);
    table.richTableData.insert(table.richTableData.begin() + after_row + 1, std::move(newRow));
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    style.remapAfterRowInsert(after_row);
    style.cloneRowStyle(after_row, after_row + 1, cols);
    style.toWidgetDesc(table);
    return true;
}

bool col_add(CtWidgetDesc& table, const size_t after_col, const std::vector<CtCellContent>& cells/*= {}*/)
{
    make_regular(table);
    if (after_col >= num_cols(table)) return false;
    std::vector<int> widths = col_widths(table);
    widths.insert(widths.begin() + after_col + 1, widths[after_col]);
    for (size_t r = 0; r < num_rows(table); ++r) {
        auto& row = table.richTableData[r];
        row.insert(row.begin() + after_col + 1, r < cells.size() ? cells[r] : CtCellContent{});
    }
    set_col_widths(table, widths);
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    style.remapAfterColInsert(after_col);
    style.cloneColStyle(after_col, after_col + 1, num_rows(table));
    style.toWidgetDesc(table);
    return true;
}

bool row_paste(CtWidgetDesc& table, const size_t after_row, const CtWidgetDesc& part)
{
    make_regular(table);
    if (after_row >= num_rows(table) or 1u != num_rows(part) or num_cols(part) != num_cols(table)) return false;
    table.richTableData.insert(table.richTableData.begin() + after_row + 1, part.richTableData.front());
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    style.remapAfterRowInsert(after_row);
    put_style_part(style, CtTableStyle::fromWidgetDesc(part), [after_row](const CellKey& key) { return CellKey{after_row + 1, key.second}; });
    style.toWidgetDesc(table);
    return true;
}

bool col_paste(CtWidgetDesc& table, const size_t after_col, const CtWidgetDesc& part)
{
    make_regular(table);
    if (after_col >= num_cols(table) or 1u != num_cols(part) or num_rows(part) != num_rows(table)) return false;
    std::vector<int> widths = col_widths(table);
    widths.insert(widths.begin() + after_col + 1, col_width(part, 0));
    for (size_t r = 0; r < num_rows(table); ++r) {
        table.richTableData[r].insert(table.richTableData[r].begin() + after_col + 1, part.richTableData[r].front());
    }
    set_col_widths(table, widths);
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    style.remapAfterColInsert(after_col);
    put_style_part(style, CtTableStyle::fromWidgetDesc(part), [after_col](const CellKey& key) { return CellKey{key.first, after_col + 1}; });
    style.toWidgetDesc(table);
    return true;
}

bool row_delete(CtWidgetDesc& table, const size_t row)
{
    if (num_rows(table) <= 1 or row >= num_rows(table)) return false;
    table.richTableData.erase(table.richTableData.begin() + row);
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    style.remapAfterRowDelete(row);
    style.toWidgetDesc(table);
    return true;
}

bool col_delete(CtWidgetDesc& table, const size_t col)
{
    make_regular(table);
    if (num_cols(table) <= 1 or col >= num_cols(table)) return false;
    std::vector<int> widths = col_widths(table);
    widths.erase(widths.begin() + col);
    for (auto& row : table.richTableData) row.erase(row.begin() + col);
    set_col_widths(table, widths);
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    style.remapAfterColDelete(col);
    style.toWidgetDesc(table);
    return true;
}

bool row_move_up(CtWidgetDesc& table, const size_t row)
{
    if (0 == row or row >= num_rows(table)) return false;
    std::swap(table.richTableData[row - 1], table.richTableData[row]);
    std::vector<size_t> newPos(num_rows(table));
    std::iota(newPos.begin(), newPos.end(), 0u);
    std::swap(newPos[row - 1], newPos[row]);
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    move_rows(style, newPos);
    style.toWidgetDesc(table);
    return true;
}

bool col_move_left(CtWidgetDesc& table, const size_t col)
{
    make_regular(table);
    if (0 == col or col >= num_cols(table)) return false;
    std::vector<int> widths = col_widths(table);
    std::swap(widths[col - 1], widths[col]);
    set_col_widths(table, widths);
    for (auto& row : table.richTableData) std::swap(row[col - 1], row[col]);
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    for_each_cell_map(style, [&](auto& cells) {
        std::decay_t<decltype(cells)> moved;
        for (const auto& [key, value] : cells) {
            const size_t newCol = key.second == col ? col - 1 : (key.second == col - 1 ? col : key.second);
            moved[{key.first, newCol}] = value;
        }
        cells = std::move(moved);
    });
    style.toWidgetDesc(table);
    return true;
}

bool rows_sort(CtWidgetDesc& table, const bool ascending)
{
    make_regular(table);
    const size_t rows = num_rows(table);
    if (rows < 3) return false;
    std::vector<std::vector<CtString>> texts(rows);
    for (size_t r = 1; r < rows; ++r) {
        for (const CtCellContent& cell : table.richTableData[r]) texts[r].push_back(cell.getPlainText());
    }
    std::vector<size_t> order(rows); // order[new] is the old place
    std::iota(order.begin(), order.end(), 0u);
    std::stable_sort(order.begin() + 1, order.end(), [&](const size_t a, const size_t b) {
        for (size_t c = 0; c < texts[a].size(); ++c) {
            const int cmp = CtStrUtil::natural_compare(texts[a][c], texts[b][c]);
            if (0 != cmp) return ascending ? cmp < 0 : cmp > 0;
        }
        return false;
    });
    if (std::is_sorted(order.begin(), order.end())) return false;
    std::vector<std::vector<CtCellContent>> sorted(rows);
    std::vector<size_t> newPos(rows);
    for (size_t r = 0; r < rows; ++r) {
        sorted[r] = std::move(table.richTableData[order[r]]);
        newPos[order[r]] = r;
    }
    table.richTableData = std::move(sorted);
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    move_rows(style, newPos);
    style.toWidgetDesc(table);
    return true;
}

void set_style(CtWidgetDesc& table, const CtTableStyle& style)
{
    const CtTableStyle before = CtTableStyle::fromWidgetDesc(table);
    for (size_t r = 0; r < table.richTableData.size(); ++r) {
        for (size_t c = 0; c < table.richTableData[r].size(); ++c) {
            const std::string halign = get_cell_halign(before, r, c);
            if (get_cell_halign(style, r, c) == halign) continue;
            for (CtWidgetDesc& object : table.richTableData[r][c].embeddedWidgets) {
                if (object.getJustification() == halign) object.setProperty(CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_LEFT);
            }
        }
    }
    style.toWidgetDesc(table);
}

bool set_cell_halign(CtWidgetDesc& table, const size_t row, const size_t col, const std::string& halign)
{
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    if (get_cell_halign(style, row, col) == halign) return false;
    style.cellHAlign[{row, col}] = halign;
    set_style(table, style);
    return true;
}

int cell_border_width(const CtTableStyle& style, const size_t row, const size_t col)
{
    const auto it = style.cellBorderWidths.find({row, col});
    return it != style.cellBorderWidths.end() ? it->second : style.borderWidth;
}

std::string cell_border_color(const CtTableStyle& style, const size_t row, const size_t col)
{
    const auto it = style.cellBorderColors.find({row, col});
    return it != style.cellBorderColors.end() ? it->second : style.borderColor;
}

bool change_props(CtWidgetDesc& table, const size_t row, const size_t col, const PropsChange& change)
{
    using Scope = PropsChange::Scope;
    const CtWidgetDesc before = table;
    CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    const auto f_for_cells = [&](const Scope scope, const std::function<void(const CellKey&)>& f_cell) {
        if (Scope::Cell == scope) f_cell({row, col});
        else if (Scope::Row == scope) for (size_t c = 0; c < num_cols(table); ++c) f_cell({row, c});
        else if (Scope::Column == scope) for (size_t r = 0; r < num_rows(table); ++r) f_cell({r, col});
    };

    if (Scope::Table == change.rowHeightScope) {
        style.rowMinHeightDefault = change.rowHeight;
        style.rowMinHeights.clear();
    }
    else if (Scope::Row == change.rowHeightScope) style.rowMinHeights[row] = change.rowHeight;

    if (Scope::Table == change.hAlignScope) {
        style.tableHAlignDefault = "left" == change.hAlign ? "" : change.hAlign;
        style.cellHAlign.clear();
    }
    f_for_cells(change.hAlignScope, [&](const CellKey& cell) { style.cellHAlign[cell] = change.hAlign; });
    if (Scope::Table == change.vAlignScope) {
        style.tableVAlignDefault = "top" == change.vAlign ? "" : change.vAlign;
        style.cellVAlign.clear();
    }
    f_for_cells(change.vAlignScope, [&](const CellKey& cell) { style.cellVAlign[cell] = change.vAlign; });

    if (Scope::Table == change.wrapScope) {
        style.tableWrapDefault = change.wrap;
        style.tableWrapDefaultSet = true;
        style.cellWrap.clear();
    }
    f_for_cells(change.wrapScope, [&](const CellKey& cell) { style.cellWrap[cell] = change.wrap; });

    if (Scope::Table == change.borderWidthScope) {
        style.borderWidth = change.borderWidth;
        style.cellBorderWidths.clear();
    }
    if (Scope::Table == change.borderColorScope) {
        style.borderColor = change.borderColor;
        style.cellBorderColors.clear();
    }
    if (style.cellBorderWidths.empty() and style.cellBorderColors.empty()) style.cellBorderSeq.clear();
    // The cells that get a border of their own now are over the ones that got it before
    std::set<CellKey> newBorders;
    f_for_cells(change.borderWidthScope, [&](const CellKey& cell) {
        if (cell_border_width(style, cell.first, cell.second) != change.borderWidth) newBorders.insert(cell);
    });
    f_for_cells(change.borderColorScope, [&](const CellKey& cell) {
        if (cell_border_color(style, cell.first, cell.second) != change.borderColor) newBorders.insert(cell);
    });
    if (not newBorders.empty()) {
        ++style.borderSeqCounter;
        const auto f_border = [&](const CellKey& cell) { style.cellBorderSeq[cell] = style.borderSeqCounter; };
        f_for_cells(change.borderWidthScope, [&](const CellKey& cell) { style.cellBorderWidths[cell] = change.borderWidth; f_border(cell); });
        f_for_cells(change.borderColorScope, [&](const CellKey& cell) { style.cellBorderColors[cell] = change.borderColor; f_border(cell); });
    }

    if (Scope::Table == change.bgScope) {
        style.tableBgColor = change.bgColor;
        style.cellBgColors.clear();
    }
    f_for_cells(change.bgScope, [&](const CellKey& cell) {
        if (change.bgColor.empty()) style.cellBgColors.erase(cell);
        else style.cellBgColors[cell] = change.bgColor;
    });
    set_style(table, style);

    if (Scope::Table == change.colWidthScope) set_col_width_default(table, change.colWidth, true/*clear_overrides*/);
    else if (Scope::Column == change.colWidthScope) set_col_width(table, col, change.colWidth);
    return not (before == table);
}

CtWidgetDesc row_copy(const CtWidgetDesc& table, const size_t row)
{
    CtWidgetDesc copy = table;
    copy.richTableData.clear();
    if (row < num_rows(table)) copy.richTableData.push_back(table.richTableData[row]);
    make_regular(copy);
    copy.properties.erase("ts_creation");
    copy.properties.erase("ts_lastsave");
    style_part(CtTableStyle::fromWidgetDesc(table), [row](const CellKey& key, CellKey& newKey) {
        newKey = {0, key.second};
        return key.first == row;
    }).toWidgetDesc(copy);
    return copy;
}

CtWidgetDesc col_copy(const CtWidgetDesc& table, const size_t col)
{
    CtWidgetDesc copy = table;
    copy.richTableData.clear();
    for (const auto& row : table.richTableData) copy.richTableData.push_back({col < row.size() ? row[col] : CtCellContent{}});
    make_regular(copy);
    const std::vector<int> widths = col_widths(table);
    set_col_widths(copy, {col < widths.size() ? widths[col] : 0});
    copy.properties.erase("ts_creation");
    copy.properties.erase("ts_lastsave");
    style_part(CtTableStyle::fromWidgetDesc(table), [col](const CellKey& key, CellKey& newKey) {
        newKey = {key.first, 0};
        return key.second == col;
    }).toWidgetDesc(copy);
    return copy;
}

CtWidgetDesc make_table(const std::vector<std::vector<CtCellContent>>& cells, const int col_width_default, const std::vector<int>& widths/*= {}*/)
{
    CtWidgetDesc table{CtAnchWidgType::TableRich};
    table.richTableData = cells;
    make_regular(table);
    table.setProperty("char_offset", "0");
    table.setProperty("justification", "left");
    set_col_width_default(table, col_width_default, false/*clear_overrides*/);
    std::vector<int> allWidths = widths;
    allWidths.resize(num_cols(table), 0);
    set_col_widths(table, allWidths);
    CtTableStyle{}.toWidgetDesc(table);
    return table;
}

CtWidgetDesc make_table(const size_t rows, const size_t cols, const int col_width_default)
{
    return make_table(std::vector<std::vector<CtCellContent>>(rows, std::vector<CtCellContent>(cols)), col_width_default);
}

std::string to_csv(const CtWidgetDesc& table)
{
    CtCSV::CtStringTable texts;
    for (const auto& row : table.richTableData) {
        texts.emplace_back();
        for (const CtCellContent& cell : row) texts.back().push_back(cell.getPlainText().raw());
    }
    return CtCSV::table_to_csv(texts);
}

std::map<CtAnchWidgType, int> not_in_csv(const CtWidgetDesc& table)
{
    std::map<CtAnchWidgType, int> numbers;
    for (const auto& row : table.richTableData) {
        for (const CtCellContent& cell : row) {
            for (const CtWidgetDesc& object : cell.embeddedWidgets) ++numbers[object.type];
            // a link with more than one format has more than one piece
            std::string before;
            for (const CtTextSpan& span : cell.textSpans) {
                const std::string link = span.getAttribute(CtConst::TAG_LINK);
                if (not link.empty() and link != before) ++numbers[CtAnchWidgType::Link];
                before = link;
            }
        }
    }
    return numbers;
}

std::vector<std::vector<CtCellContent>> cells_from_csv(const std::string& filepath)
{
    std::vector<std::vector<CtCellContent>> cells;
    const CtCSV::CtStringTable texts = CtCSV::table_from_csv(filepath);
    if (texts.empty()) return cells;
    size_t cols{0u};
    for (const auto& textRow : texts) cols = std::max(cols, textRow.size());
    for (const auto& textRow : texts) {
        std::vector<CtCellContent> row(cols);
        for (size_t c = 0; c < std::min(cols, textRow.size()); ++c) {
            if (not textRow[c].empty()) row[c].textSpans.emplace_back(CtString{textRow[c]});
        }
        cells.push_back(std::move(row));
    }
    return cells;
}

} // namespace CtTableOps

CtCellBorders get_cell_borders(const CtTableStyle& style, const size_t row, const size_t col, const size_t num_rows, const size_t num_cols)
{
    const auto f_own = [&style](const CellKey& cell) {
        return style.cellBorderWidths.count(cell) > 0 or style.cellBorderColors.count(cell) > 0;
    };
    const auto f_border = [&style](const CellKey& cell) {
        CtTableBorder border{style.borderWidth, style.borderColor, 0};
        if (const auto it = style.cellBorderWidths.find(cell); it != style.cellBorderWidths.end()) border.width = it->second;
        if (const auto it = style.cellBorderColors.find(cell); it != style.cellBorderColors.end()) border.color = it->second;
        if (const auto it = style.cellBorderSeq.find(cell); it != style.cellBorderSeq.end()) border.seq = it->second;
        return border;
    };
    const CellKey cell{row, col};
    const CtTableBorder own = f_border(cell);
    const auto f_shared = [&](const CellKey& neighbour) {
        CtTableBorder border = own;
        if (f_own(neighbour)) {
            const CtTableBorder other = f_border(neighbour);
            if (not f_own(cell) or other.seq > own.seq) return other;
        }
        else if (not f_own(cell)) {
            border.seq = 0;
        }
        return border;
    };
    CtCellBorders borders;
    if (0 == row) borders.top = own;
    if (0 == col) borders.left = own;
    borders.right = col + 1 < num_cols ? f_shared({row, col + 1}) : own;
    borders.bottom = row + 1 < num_rows ? f_shared({row + 1, col}) : own;
    const auto f_corner = [](const CtTableBorder& a, const CtTableBorder& b) -> std::string {
        if (a.width > 0 and b.width > 0) return a.seq >= b.seq ? a.color : b.color;
        return a.width > 0 ? a.color : (b.width > 0 ? b.color : std::string{});
    };
    borders.cornerTL = f_corner(borders.top, borders.left);
    borders.cornerTR = f_corner(borders.top, borders.right);
    borders.cornerBL = f_corner(borders.bottom, borders.left);
    borders.cornerBR = f_corner(borders.bottom, borders.right);
    return borders;
}

std::string get_cell_bg_color(const CtTableStyle& style, const size_t row, const size_t col)
{
    const auto it = style.cellBgColors.find({row, col});
    return it != style.cellBgColors.end() ? it->second : style.tableBgColor;
}

std::string get_cell_halign(const CtTableStyle& style, const size_t row, const size_t col)
{
    const auto it = style.cellHAlign.find({row, col});
    const std::string& halign = it != style.cellHAlign.end() ? it->second : style.tableHAlignDefault;
    return halign.empty() ? "left" : halign;
}

std::string get_cell_valign(const CtTableStyle& style, const size_t row, const size_t col)
{
    const auto it = style.cellVAlign.find({row, col});
    const std::string& valign = it != style.cellVAlign.end() ? it->second : style.tableVAlignDefault;
    return valign.empty() ? "top" : valign;
}

bool get_cell_wrap(const CtTableStyle& style, const size_t row, const size_t col, const bool wrap_default)
{
    const auto it = style.cellWrap.find({row, col});
    if (it != style.cellWrap.end()) return it->second;
    return style.tableWrapDefaultSet ? style.tableWrapDefault : wrap_default;
}

int get_row_min_height(const CtTableStyle& style, const size_t row)
{
    const auto it = style.rowMinHeights.find(row);
    return it != style.rowMinHeights.end() ? it->second : style.rowMinHeightDefault;
}
