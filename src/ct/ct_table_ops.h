/*
 * ct_table_ops.h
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

#include "ct_node_content.h"
#include "ct_table_style.h"
#include <map>
#include <string>
#include <vector>

// Changes of a table, made on its description. They do not need a window: the actions of the
// menu and the agent server use the same ones. Row 0 is the header.
// Functions that return bool return false when there was nothing to change
namespace CtTableOps {

size_t num_rows(const CtWidgetDesc& table);
size_t num_cols(const CtWidgetDesc& table);
// Every row gets the same number of cells
void make_regular(CtWidgetDesc& table);

// One width for each column. 0 is the default width
std::vector<int> col_widths(const CtWidgetDesc& table);
void set_col_widths(CtWidgetDesc& table, const std::vector<int>& widths);
int  col_width(const CtWidgetDesc& table, size_t col);
void set_col_width(CtWidgetDesc& table, size_t col, int width);
void set_col_width_default(CtWidgetDesc& table, int width, bool clear_overrides);

// The new row or column looks like the one before it
bool row_add(CtWidgetDesc& table, size_t after_row, const std::vector<CtCellContent>& cells = {});
bool col_add(CtWidgetDesc& table, size_t after_col, const std::vector<CtCellContent>& cells = {});
// part is a table with only one row, or only one column, of the right length: see row_copy and col_copy
bool row_paste(CtWidgetDesc& table, size_t after_row, const CtWidgetDesc& part);
bool col_paste(CtWidgetDesc& table, size_t after_col, const CtWidgetDesc& part);
bool row_delete(CtWidgetDesc& table, size_t row);  // never the last one
bool col_delete(CtWidgetDesc& table, size_t col);
// The look of the cells goes with them
bool row_move_up(CtWidgetDesc& table, size_t row);
bool col_move_left(CtWidgetDesc& table, size_t col);
bool rows_sort(CtWidgetDesc& table, bool ascending);

// Of one cell
int         cell_border_width(const CtTableStyle& style, size_t row, size_t col);
std::string cell_border_color(const CtTableStyle& style, size_t row, size_t col);
// Objects on the left have the alignment of their cell. Files can have that alignment in the object itself: then it follows
// the cell too when its alignment changes
void set_style(CtWidgetDesc& table, const CtTableStyle& style);
bool set_cell_halign(CtWidgetDesc& table, size_t row, size_t col, const std::string& halign);

// What the properties of a table become, and for which cells. A scope None changes nothing
struct PropsChange {
    enum class Scope { None, Cell, Row, Column, Table };
    Scope       colWidthScope{Scope::None};   // Column or Table
    int         colWidth{0};
    Scope       rowHeightScope{Scope::None};  // Row or Table
    int         rowHeight{0};
    Scope       hAlignScope{Scope::None};
    std::string hAlign{"left"};
    Scope       vAlignScope{Scope::None};
    std::string vAlign{"top"};
    Scope       wrapScope{Scope::None};
    bool        wrap{false};
    Scope       borderWidthScope{Scope::None};
    int         borderWidth{1};
    Scope       borderColorScope{Scope::None};
    std::string borderColor{"#000000"};
    Scope       bgScope{Scope::None};
    std::string bgColor;                      // empty takes the colour away
};
// row and col are the current cell. False when there was nothing to change
bool change_props(CtWidgetDesc& table, size_t row, size_t col, const PropsChange& change);

// A table with only that row or that column
CtWidgetDesc row_copy(const CtWidgetDesc& table, size_t row);
CtWidgetDesc col_copy(const CtWidgetDesc& table, size_t col);

CtWidgetDesc make_table(const std::vector<std::vector<CtCellContent>>& cells, int col_width_default, const std::vector<int>& col_widths = {});
CtWidgetDesc make_table(size_t rows, size_t cols, int col_width_default);

std::string to_csv(const CtWidgetDesc& table);
// How many objects of each type are in the cells, and links, that have an address. A CSV file has no place for them
std::map<CtAnchWidgType, int> not_in_csv(const CtWidgetDesc& table);
// Throws std::runtime_error if the file cannot be read
std::vector<std::vector<CtCellContent>> cells_from_csv(const std::string& filepath);

} // namespace CtTableOps

// How the borders of a table are drawn. A border between two cells is shared: it belongs to the
// cell on the left or above, and the cell that got its own border last decides how it looks
struct CtTableBorder {
    int width{0};
    std::string color;
    size_t seq{0};       // the higher one is in front in a corner
};

struct CtCellBorders {
    CtTableBorder top, right, bottom, left;  // top only in the first row, left only in the first column
    std::string cornerTL, cornerTR, cornerBL, cornerBR;
};

CtCellBorders get_cell_borders(const CtTableStyle& style, size_t row, size_t col, size_t num_rows, size_t num_cols);

// What is not chosen for the cell comes from the table
std::string get_cell_bg_color(const CtTableStyle& style, size_t row, size_t col);
std::string get_cell_halign(const CtTableStyle& style, size_t row, size_t col);
std::string get_cell_valign(const CtTableStyle& style, size_t row, size_t col);
bool get_cell_wrap(const CtTableStyle& style, size_t row, size_t col, bool wrap_default);
int  get_row_min_height(const CtTableStyle& style, size_t row);
