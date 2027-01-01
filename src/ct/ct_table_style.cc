/*
 * ct_table_style.cc
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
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

#include "ct_table_style.h"
#include "ct_const.h"
#include "ct_filesystem.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include <vector>

// ─── CtTableStyle ────────────────────────────────────────────────────────────

// Helper: remap a single-key (row-only) map after row delete/insert
static void _remapRowDeleteSimple(std::map<size_t, int>& m, size_t row) {
    std::map<size_t, int> updated;
    for (auto& [key, val] : m) {
        if (key == row) continue;
        updated[key > row ? key - 1 : key] = val;
    }
    m = std::move(updated);
}
static void _remapRowInsertSimple(std::map<size_t, int>& m, size_t afterRow) {
    std::map<size_t, int> updated;
    for (auto& [key, val] : m) {
        updated[key > afterRow ? key + 1 : key] = val;
    }
    m = std::move(updated);
}

// Helper: remap row keys in a sparse cell map after row delete/insert
template<typename V>
static void _remapRowDelete(std::map<std::pair<size_t,size_t>, V>& m, size_t row) {
    std::map<std::pair<size_t,size_t>, V> updated;
    for (auto& [key, val] : m) {
        if (key.first == row) continue;
        updated[{key.first > row ? key.first - 1 : key.first, key.second}] = std::move(val);
    }
    m = std::move(updated);
}
template<typename V>
static void _remapRowInsert(std::map<std::pair<size_t,size_t>, V>& m, size_t afterRow) {
    std::map<std::pair<size_t,size_t>, V> updated;
    for (auto& [key, val] : m) {
        updated[{key.first > afterRow ? key.first + 1 : key.first, key.second}] = std::move(val);
    }
    m = std::move(updated);
}
template<typename V>
static void _remapColDelete(std::map<std::pair<size_t,size_t>, V>& m, size_t col) {
    std::map<std::pair<size_t,size_t>, V> updated;
    for (auto& [key, val] : m) {
        if (key.second == col) continue;
        updated[{key.first, key.second > col ? key.second - 1 : key.second}] = std::move(val);
    }
    m = std::move(updated);
}
template<typename V>
static void _remapColInsert(std::map<std::pair<size_t,size_t>, V>& m, size_t afterCol) {
    std::map<std::pair<size_t,size_t>, V> updated;
    for (auto& [key, val] : m) {
        updated[{key.first, key.second > afterCol ? key.second + 1 : key.second}] = std::move(val);
    }
    m = std::move(updated);
}

template<typename V>
static void _cloneRowEntries(std::map<std::pair<size_t,size_t>, V>& m,
                             size_t srcRow, size_t dstRow, size_t numCols) {
    std::vector<std::pair<size_t, V>> toAdd;
    for (size_t c = 0; c < numCols; ++c) {
        auto it = m.find({srcRow, c});
        if (it != m.end()) toAdd.emplace_back(c, it->second);
    }
    for (auto& [c, v] : toAdd) m[{dstRow, c}] = v;
}
template<typename V>
static void _cloneColEntries(std::map<std::pair<size_t,size_t>, V>& m,
                             size_t srcCol, size_t dstCol, size_t numRows) {
    std::vector<std::pair<size_t, V>> toAdd;
    for (size_t r = 0; r < numRows; ++r) {
        auto it = m.find({r, srcCol});
        if (it != m.end()) toAdd.emplace_back(r, it->second);
    }
    for (auto& [r, v] : toAdd) m[{r, dstCol}] = v;
}

void CtTableStyle::remapAfterRowDelete(size_t row)
{
    _remapRowDelete(cellBgColors, row);
    _remapRowDelete(cellBorderWidths, row);
    _remapRowDelete(cellBorderColors, row);
    _remapRowDelete(cellBorderSeq, row);
    _remapRowDelete(cellHAlign, row);
    _remapRowDelete(cellVAlign, row);
    _remapRowDelete(cellWrap, row);
    _remapRowDeleteSimple(rowMinHeights, row);
}

void CtTableStyle::remapAfterRowInsert(size_t afterRow)
{
    _remapRowInsert(cellBgColors, afterRow);
    _remapRowInsert(cellBorderWidths, afterRow);
    _remapRowInsert(cellBorderColors, afterRow);
    _remapRowInsert(cellBorderSeq, afterRow);
    _remapRowInsert(cellHAlign, afterRow);
    _remapRowInsert(cellVAlign, afterRow);
    _remapRowInsert(cellWrap, afterRow);
    _remapRowInsertSimple(rowMinHeights, afterRow);
}

void CtTableStyle::remapAfterColDelete(size_t col)
{
    _remapColDelete(cellBgColors, col);
    _remapColDelete(cellBorderWidths, col);
    _remapColDelete(cellBorderColors, col);
    _remapColDelete(cellBorderSeq, col);
    _remapColDelete(cellHAlign, col);
    _remapColDelete(cellVAlign, col);
    _remapColDelete(cellWrap, col);
}

void CtTableStyle::remapAfterColInsert(size_t afterCol)
{
    _remapColInsert(cellBgColors, afterCol);
    _remapColInsert(cellBorderWidths, afterCol);
    _remapColInsert(cellBorderColors, afterCol);
    _remapColInsert(cellBorderSeq, afterCol);
    _remapColInsert(cellHAlign, afterCol);
    _remapColInsert(cellVAlign, afterCol);
    _remapColInsert(cellWrap, afterCol);
}

void CtTableStyle::cloneRowStyle(size_t srcRow, size_t dstRow, size_t numCols)
{
    if (srcRow == dstRow) return;
    _cloneRowEntries(cellBgColors, srcRow, dstRow, numCols);
    _cloneRowEntries(cellBorderWidths, srcRow, dstRow, numCols);
    _cloneRowEntries(cellBorderColors, srcRow, dstRow, numCols);
    _cloneRowEntries(cellBorderSeq, srcRow, dstRow, numCols);
    _cloneRowEntries(cellHAlign, srcRow, dstRow, numCols);
    _cloneRowEntries(cellVAlign, srcRow, dstRow, numCols);
    _cloneRowEntries(cellWrap, srcRow, dstRow, numCols);
    auto it = rowMinHeights.find(srcRow);
    if (it != rowMinHeights.end()) rowMinHeights[dstRow] = it->second;
}

void CtTableStyle::cloneColStyle(size_t srcCol, size_t dstCol, size_t numRows)
{
    if (srcCol == dstCol) return;
    _cloneColEntries(cellBgColors, srcCol, dstCol, numRows);
    _cloneColEntries(cellBorderWidths, srcCol, dstCol, numRows);
    _cloneColEntries(cellBorderColors, srcCol, dstCol, numRows);
    _cloneColEntries(cellBorderSeq, srcCol, dstCol, numRows);
    _cloneColEntries(cellHAlign, srcCol, dstCol, numRows);
    _cloneColEntries(cellVAlign, srcCol, dstCol, numRows);
    _cloneColEntries(cellWrap, srcCol, dstCol, numRows);
}

// ─── The attributes of the <table> element ───────────────────────────────────

using CtCellKey = std::pair<size_t, size_t>;

static std::string _key_str(const size_t row) { return std::to_string(row); }
static std::string _key_str(const CtCellKey& cell) { return std::to_string(cell.first) + "," + std::to_string(cell.second); }
static std::string _value_str(const std::string& value) { return value; }
static std::string _value_str(const bool value) { return value ? "1" : "0"; }
static std::string _value_str(const int value) { return std::to_string(value); }
static std::string _value_str(const size_t value) { return std::to_string(value); }

static void _parse_key(const std::string& text, size_t& row) { row = std::stoul(text); }
static void _parse_key(const std::string& text, CtCellKey& cell)
{
    const size_t comma = text.find(',');
    if (std::string::npos == comma) throw std::invalid_argument{text};
    cell = {std::stoul(text.substr(0, comma)), std::stoul(text.substr(comma + 1))};
}
static void _parse_value(const std::string& text, std::string& value) { value = text; }
static void _parse_value(const std::string& text, bool& value) { value = text != "0"; }
static void _parse_value(const std::string& text, int& value) { value = std::clamp(std::stoi(text), 0, CtWidgetDesc::MAX_SIZE); }
static void _parse_value(const std::string& text, size_t& value) { value = std::stoul(text); }

// "row,col:value;row,col:value" or "row:value;row:value"
template<class Key, class Value>
static void _write_map(CtWidgetDesc& desc, const char* name, const std::map<Key, Value>& values)
{
    if (values.empty()) return;
    std::string text;
    for (const auto& [key, value] : values) {
        if (not text.empty()) text += ";";
        text += _key_str(key) + ":" + _value_str(value);
    }
    desc.setProperty(name, text);
}

template<class Key, class Value>
static void _read_map(const CtWidgetDesc& desc, const char* name, std::map<Key, Value>& values)
{
    for (const std::string& entry : str::split(desc.getProperty(name), ";")) {
        const size_t colon = entry.find(':');
        if (std::string::npos == colon) continue;
        try {
            Key key;
            Value value;
            _parse_key(entry.substr(0, colon), key);
            _parse_value(entry.substr(colon + 1), value);
            values[key] = value;
        }
        catch (const std::exception&) {
            ctlog::warn("table {}: unexpected {}", name, entry);
        }
    }
}

/*static*/CtTableStyle CtTableStyle::fromWidgetDesc(const CtWidgetDesc& desc)
{
    CtTableStyle style;
    auto text = [&](const char* name, std::string& value) { if (const std::string v = desc.getProperty(name); not v.empty()) value = v; };
    style.borderWidth = std::clamp(CtStrUtil::stoi_or_default(desc.getProperty("border_width"), style.borderWidth), 0, CtWidgetDesc::MAX_SIZE);
    text("border_color", style.borderColor);
    text("table_bg_color", style.tableBgColor);
    _read_map(desc, "cell_bg_colors", style.cellBgColors);
    _read_map(desc, "cell_border_widths", style.cellBorderWidths);
    _read_map(desc, "cell_border_colors", style.cellBorderColors);
    _read_map(desc, "cell_border_seq", style.cellBorderSeq);
    style.borderSeqCounter = static_cast<size_t>(std::max<int64_t>(0, CtStrUtil::stoll_or_default(desc.getProperty("border_seq_counter"), 0)));
    style.rowMinHeightDefault = std::clamp(CtStrUtil::stoi_or_default(desc.getProperty("row_height_default"), 0), 0, CtWidgetDesc::MAX_SIZE);
    _read_map(desc, "row_heights", style.rowMinHeights);
    text("halign_default", style.tableHAlignDefault);
    text("valign_default", style.tableVAlignDefault);
    _read_map(desc, "cell_halign", style.cellHAlign);
    _read_map(desc, "cell_valign", style.cellVAlign);
    if (const std::string wrap = desc.getProperty("wrap_default"); not wrap.empty()) {
        style.tableWrapDefaultSet = true;
        style.tableWrapDefault = wrap != "0";
    }
    _read_map(desc, "cell_wrap", style.cellWrap);
    return style;
}

// Only what is not the default
void CtTableStyle::toWidgetDesc(CtWidgetDesc& desc) const
{
    for (const char* name : {"border_width", "border_color", "table_bg_color", "cell_bg_colors", "cell_border_widths", "cell_border_colors",
                             "cell_border_seq", "border_seq_counter", "row_height_default", "row_heights", "halign_default", "valign_default",
                             "cell_halign", "cell_valign", "wrap_default", "cell_wrap"}) {
        desc.properties.erase(name);
    }
    if (borderWidth != 1) desc.setProperty("border_width", std::to_string(borderWidth));
    if (borderColor != "#000000") desc.setProperty("border_color", borderColor);
    if (not tableBgColor.empty()) desc.setProperty("table_bg_color", tableBgColor);
    _write_map(desc, "cell_bg_colors", cellBgColors);
    _write_map(desc, "cell_border_widths", cellBorderWidths);
    _write_map(desc, "cell_border_colors", cellBorderColors);
    _write_map(desc, "cell_border_seq", cellBorderSeq);
    if (not cellBorderSeq.empty()) desc.setProperty("border_seq_counter", std::to_string(borderSeqCounter));
    if (rowMinHeightDefault != 0) desc.setProperty("row_height_default", std::to_string(rowMinHeightDefault));
    _write_map(desc, "row_heights", rowMinHeights);
    if (not tableHAlignDefault.empty()) desc.setProperty("halign_default", tableHAlignDefault);
    if (not tableVAlignDefault.empty()) desc.setProperty("valign_default", tableVAlignDefault);
    _write_map(desc, "cell_halign", cellHAlign);
    _write_map(desc, "cell_valign", cellVAlign);
    if (tableWrapDefaultSet) desc.setProperty("wrap_default", tableWrapDefault ? "1" : "0");
    _write_map(desc, "cell_wrap", cellWrap);
}

// ─── Objects of older documents ──────────────────────────────────────────────

// The text of a code box inside a cell takes the place of the box
static void _embedded_code_to_text(CtCellContent& cell)
{
    for (size_t i = cell.embeddedWidgets.size(); i > 0; --i) {
        const CtWidgetDesc box = cell.embeddedWidgets[i - 1];
        if (CtAnchWidgType::CodeBox != box.type) continue;
        cell.embeddedWidgets.erase(cell.embeddedWidgets.begin() + (i - 1));
        const CtString code{box.getContent()};
        const int offset = box.getCharOffset();
        // each widget before it takes one position that the text spans do not have
        int textPos = offset - static_cast<int>(i - 1);
        size_t s{0};
        while (s < cell.textSpans.size() and textPos > static_cast<int>(cell.textSpans[s].length())) {
            textPos -= static_cast<int>(cell.textSpans[s].length());
            ++s;
        }
        const CtTextSpan codeSpan{code, {{CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE}}};
        if (s >= cell.textSpans.size()) {
            cell.textSpans.push_back(codeSpan);
        }
        else {
            CtTextSpan after = cell.textSpans[s];
            after.text = after.text.substr(static_cast<size_t>(std::max(0, textPos)));
            cell.textSpans[s].text = cell.textSpans[s].text.substr(0, static_cast<size_t>(std::max(0, textPos)));
            cell.textSpans.insert(cell.textSpans.begin() + s + 1, codeSpan);
            if (not after.text.empty()) cell.textSpans.insert(cell.textSpans.begin() + s + 2, after);
        }
        const int shift = static_cast<int>(code.size()) - 1;
        for (size_t w = i - 1; w < cell.embeddedWidgets.size(); ++w) {
            cell.embeddedWidgets[w].setProperty("char_offset", std::to_string(cell.embeddedWidgets[w].getCharOffset() + shift));
        }
    }
}

CtWidgetDesc convertedToRichTable(CtWidgetDesc desc)
{
    if (CtAnchWidgType::CodeBox == desc.type) {
        CtWidgetDesc table{CtAnchWidgType::TableRich};
        for (const char* name : {"char_offset", CtConst::TAG_JUSTIFICATION, "ts_creation", "ts_lastsave"}) {
            if (desc.properties.count(name)) table.setProperty(name, desc.getProperty(name));
        }
        // a width in percent is of the page, which has no fixed width
        const int PAGE_WIDTH{800};
        int width = CtStrUtil::stoi_or_default(desc.getProperty("frame_width"), 0);
        if (width <= 0) width = 700;
        else if (not desc.isWidthInPixels()) width = PAGE_WIDTH * std::min(width, 100) / 100;
        table.setProperty("col_min", std::to_string(width));
        table.setProperty("col_max", std::to_string(width));
        table.setProperty("col_widths", std::to_string(width));
        table.setProperty("is_rich", "1");
        CtCellContent cell;
        cell.textSpans.emplace_back(CtString{desc.getContent()},
                                    std::map<std::string, std::string>{{CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE}});
        table.richTableData.push_back({cell});
        return table;
    }
    if (CtAnchWidgType::TableHeavy == desc.type or CtAnchWidgType::TableLight == desc.type) {
        desc.type = CtAnchWidgType::TableRich;
        desc.properties.erase("is_light");
        desc.setProperty("is_rich", "1");
        for (const auto& row : desc.tableData) {
            std::vector<CtCellContent> richRow;
            for (const CtString& text : row) {
                CtCellContent cell;
                cell.textSpans.emplace_back(text);
                richRow.push_back(std::move(cell));
            }
            desc.richTableData.push_back(std::move(richRow));
        }
        desc.tableData.clear();
        return desc;
    }
    if (CtAnchWidgType::TableRich == desc.type) {
        for (auto& row : desc.richTableData) {
            for (CtCellContent& cell : row) _embedded_code_to_text(cell);
        }
    }
    return desc;
}

bool convertOldObjects(CtNodeContent& content)
{
    std::vector<std::pair<int, CtWidgetDesc>> converted;
    int position{0};
    for (const CtContentElement& elem : content.getElements()) {
        const CtAnchWidgType type = elem.isWidget() ? elem.widget.type : CtAnchWidgType::None;
        if (CtAnchWidgType::CodeBox == type or CtAnchWidgType::TableHeavy == type or CtAnchWidgType::TableLight == type or CtAnchWidgType::TableRich == type) {
            CtWidgetDesc desc = convertedToRichTable(elem.widget);
            if (not (desc == elem.widget)) converted.emplace_back(position, std::move(desc));
        }
        position += static_cast<int>(elem.length());
    }
    for (const auto& [offset, desc] : converted) content.replaceWidget(offset, desc);
    return not converted.empty();
}
