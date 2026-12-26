/*
 * ct_table_style.h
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

#include "ct_node_content.h"
#include <map>
#include <string>
#include <utility>

struct CtTableStyle {
    int borderWidth{1};
    std::string borderColor{"#000000"};
    std::string tableBgColor;
    // sparse map: (row,col) -> hex color string. Missing key = use tableBgColor/default.
    std::map<std::pair<size_t,size_t>, std::string> cellBgColors;
    // sparse maps: per-cell border overrides. Missing key = use table-level borderWidth/borderColor.
    std::map<std::pair<size_t,size_t>, int> cellBorderWidths;
    std::map<std::pair<size_t,size_t>, std::string> cellBorderColors;
    // Per-cell sequence numbers for border override ordering.
    // Higher sequence = more recent operation; used to resolve shared-edge priority.
    std::map<std::pair<size_t,size_t>, size_t> cellBorderSeq;
    size_t borderSeqCounter{0};

    // Row minimum height (unzoomed). 0 means no minimum.
    int rowMinHeightDefault{0};
    std::map<size_t, int> rowMinHeights;

    // Horizontal / vertical text alignment (empty = "left" / "top").
    std::string tableHAlignDefault;
    std::string tableVAlignDefault;
    std::map<std::pair<size_t,size_t>, std::string> cellHAlign;
    std::map<std::pair<size_t,size_t>, std::string> cellVAlign;

    // Word-wrap per cell. tableWrapDefaultSet == false means "use global lineWrapping".
    bool tableWrapDefault{false};
    bool tableWrapDefaultSet{false};
    std::map<std::pair<size_t,size_t>, bool> cellWrap;

    // The attributes of the <table> element
    static CtTableStyle fromWidgetDesc(const CtWidgetDesc& desc);
    void toWidgetDesc(CtWidgetDesc& desc) const;

    // Transient pending column-width change from the properties dialog (not serialized).
    int  pendingColWidthVal{-1};
    bool pendingColWidthTable{false};
    size_t pendingColWidthIdx{0};

    void remapAfterRowDelete(size_t row);
    void remapAfterRowInsert(size_t afterRow);
    void remapAfterColDelete(size_t col);
    void remapAfterColInsert(size_t afterCol);

    // Copy per-cell style from srcRow into dstRow (for all columns < numCols).
    // Used after row insert so a new row inherits the format of the source row.
    void cloneRowStyle(size_t srcRow, size_t dstRow, size_t numCols);
    // Copy per-cell style from srcCol into dstCol (for all rows < numRows).
    void cloneColStyle(size_t srcCol, size_t dstCol, size_t numRows);
};

// Code boxes, plain tables and light tables become rich tables. Others are returned as they are
CtWidgetDesc convertedToRichTable(CtWidgetDesc desc);

// The same for every object of a page. The positions do not change. False when there was nothing to convert
bool convertOldObjects(CtNodeContent& content);
