/*
 * tests_table_ops.cpp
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


#include "ct_table_ops.h"
#include "tests_common.h"
#include <QDir>

static CtCellContent cell(const char* text)
{
    CtCellContent content;
    if (*text) content.textSpans.emplace_back(CtString{text});
    return content;
}

static CtWidgetDesc table(const std::vector<std::vector<const char*>>& texts)
{
    std::vector<std::vector<CtCellContent>> cells;
    for (const auto& row : texts) {
        cells.emplace_back();
        for (const char* text : row) cells.back().push_back(cell(text));
    }
    return CtTableOps::make_table(cells, 60);
}

static std::string texts(const CtWidgetDesc& table)
{
    std::string all;
    for (const auto& row : table.richTableData) {
        for (const CtCellContent& content : row) all += content.getPlainText().raw() + ",";
        all += "/";
    }
    return all;
}

TEST(TableOps, NewTableHasEqualRows)
{
    CtWidgetDesc desc = table({{"a", "b", "c"}, {"d"}});
    EXPECT_EQ("a,b,c,/d,,,/", texts(desc));
    EXPECT_EQ(3u, CtTableOps::num_cols(desc));
    EXPECT_EQ(60, CtTableOps::col_width(desc, 1));
    CtTableOps::set_col_width(desc, 1, 200);
    EXPECT_EQ(200, CtTableOps::col_width(desc, 1));
    EXPECT_EQ("0,200,0", desc.getColWidthsStr());
    CtTableOps::set_col_width_default(desc, 80, false);
    EXPECT_EQ(80, CtTableOps::col_width(desc, 0));
    EXPECT_EQ(200, CtTableOps::col_width(desc, 1));
    CtTableOps::set_col_width_default(desc, 80, true);
    EXPECT_EQ(80, CtTableOps::col_width(desc, 1));
}

TEST(TableOps, RowsAndColumnsAddedAndDeleted)
{
    CtWidgetDesc desc = table({{"a", "b"}, {"c", "d"}});
    CtTableStyle style;
    style.cellBgColors[{1, 1}] = "#ff0000";
    style.rowMinHeights[1] = 50;
    style.toWidgetDesc(desc);
    CtTableOps::set_col_width(desc, 1, 150);
    const CtWidgetDesc before = desc;

    EXPECT_TRUE(CtTableOps::row_add(desc, 1));
    EXPECT_EQ("a,b,/c,d,/,,/", texts(desc));
    style = CtTableStyle::fromWidgetDesc(desc);
    EXPECT_EQ("#ff0000", get_cell_bg_color(style, 2, 1));
    EXPECT_EQ(50, get_row_min_height(style, 2));

    EXPECT_TRUE(CtTableOps::col_add(desc, 1, {cell("x"), cell("y")}));
    EXPECT_EQ("a,b,x,/c,d,y,/,,,/", texts(desc));
    EXPECT_EQ(150, CtTableOps::col_width(desc, 2));
    EXPECT_EQ("#ff0000", get_cell_bg_color(CtTableStyle::fromWidgetDesc(desc), 1, 2));

    EXPECT_TRUE(CtTableOps::col_delete(desc, 2));
    EXPECT_TRUE(CtTableOps::row_delete(desc, 2));
    EXPECT_TRUE(before == desc);

    EXPECT_TRUE(CtTableOps::row_delete(desc, 1));
    EXPECT_TRUE(CtTableStyle::fromWidgetDesc(desc).cellBgColors.empty());
    EXPECT_FALSE(CtTableOps::row_delete(desc, 0));
    EXPECT_TRUE(CtTableOps::col_delete(desc, 0));
    EXPECT_FALSE(CtTableOps::col_delete(desc, 0));
    EXPECT_EQ("b,/", texts(desc));
}

TEST(TableOps, TheLookGoesWithTheCell)
{
    CtWidgetDesc desc = table({{"h", "i"}, {"b", "2"}, {"a", "1"}, {"a", "10"}, {"a", "9"}});
    CtTableStyle style;
    style.cellBgColors[{1, 1}] = "#ff0000";
    style.toWidgetDesc(desc);
    const CtWidgetDesc before = desc;

    EXPECT_FALSE(CtTableOps::row_move_up(desc, 0));
    EXPECT_TRUE(CtTableOps::row_move_up(desc, 2));
    EXPECT_EQ("h,i,/a,1,/b,2,/a,10,/a,9,/", texts(desc));
    EXPECT_EQ("#ff0000", get_cell_bg_color(CtTableStyle::fromWidgetDesc(desc), 2, 1));
    EXPECT_TRUE(CtTableOps::row_move_up(desc, 2));
    EXPECT_TRUE(before == desc);

    EXPECT_TRUE(CtTableOps::col_move_left(desc, 1));
    EXPECT_EQ("i,h,/2,b,/1,a,/10,a,/9,a,/", texts(desc));
    EXPECT_EQ("#ff0000", get_cell_bg_color(CtTableStyle::fromWidgetDesc(desc), 1, 0));
    EXPECT_TRUE(CtTableOps::col_move_left(desc, 1));
    EXPECT_TRUE(before == desc);

    // numbers inside the text are compared as numbers, and the header stays
    EXPECT_TRUE(CtTableOps::rows_sort(desc, true));
    EXPECT_EQ("h,i,/a,1,/a,9,/a,10,/b,2,/", texts(desc));
    EXPECT_EQ("#ff0000", get_cell_bg_color(CtTableStyle::fromWidgetDesc(desc), 4, 1));
    EXPECT_FALSE(CtTableOps::rows_sort(desc, true));
    EXPECT_TRUE(CtTableOps::rows_sort(desc, false));
    EXPECT_EQ("h,i,/b,2,/a,10,/a,9,/a,1,/", texts(desc));
}

TEST(TableOps, CopyOfARowOrAColumn)
{
    CtWidgetDesc desc = table({{"a", "b"}, {"c", "d"}});
    CtTableStyle style;
    style.cellBgColors[{1, 0}] = "#ff0000";
    style.cellHAlign[{0, 1}] = "center";
    style.tableBgColor = "#00ff00";
    style.toWidgetDesc(desc);
    CtTableOps::set_col_width(desc, 1, 150);
    const CtWidgetDesc row = CtTableOps::row_copy(desc, 1);
    EXPECT_EQ("c,d,/", texts(row));
    EXPECT_EQ("#ff0000", get_cell_bg_color(CtTableStyle::fromWidgetDesc(row), 0, 0));
    EXPECT_EQ("left", get_cell_halign(CtTableStyle::fromWidgetDesc(row), 0, 1));
    const CtWidgetDesc col = CtTableOps::col_copy(desc, 1);
    EXPECT_EQ("b,/d,/", texts(col));
    EXPECT_EQ("center", get_cell_halign(CtTableStyle::fromWidgetDesc(col), 0, 0));
    EXPECT_EQ("#00ff00", get_cell_bg_color(CtTableStyle::fromWidgetDesc(col), 0, 0));
    EXPECT_EQ(150, CtTableOps::col_width(col, 0));
}

TEST(TableOps, SharedBorders)
{
    CtTableStyle style;
    style.borderWidth = 1;
    style.borderColor = "#000000";
    CtCellBorders borders = get_cell_borders(style, 0, 0, 2, 2);
    EXPECT_EQ(1, borders.top.width);
    EXPECT_EQ(1, borders.left.width);
    borders = get_cell_borders(style, 1, 1, 2, 2);
    EXPECT_EQ(0, borders.top.width);
    EXPECT_EQ(0, borders.left.width);
    EXPECT_EQ(1, borders.right.width);

    // the only one with its own border decides, on both sides
    style.cellBorderWidths[{1, 1}] = 5;
    style.cellBorderColors[{1, 1}] = "#ff0000";
    style.cellBorderSeq[{1, 1}] = 1;
    EXPECT_EQ(5, get_cell_borders(style, 0, 1, 2, 2).bottom.width);
    EXPECT_EQ(5, get_cell_borders(style, 1, 0, 2, 2).right.width);
    EXPECT_EQ(1, get_cell_borders(style, 1, 0, 2, 2).bottom.width);
    EXPECT_EQ("#ff0000", get_cell_borders(style, 1, 0, 2, 2).cornerBR);

    // between two, the last one
    style.cellBorderWidths[{1, 0}] = 3;
    style.cellBorderSeq[{1, 0}] = 2;
    EXPECT_EQ(3, get_cell_borders(style, 1, 0, 2, 2).right.width);
    style.cellBorderSeq[{1, 1}] = 3;
    EXPECT_EQ(5, get_cell_borders(style, 1, 0, 2, 2).right.width);
}

TEST(TableOps, StyleGoesBackToTheDefault)
{
    CtWidgetDesc desc = table({{"a"}});
    const CtWidgetDesc before = desc;
    CtTableStyle style;
    style.borderWidth = 4;
    style.cellBgColors[{0, 0}] = "#ff0000";
    style.toWidgetDesc(desc);
    EXPECT_FALSE(before == desc);
    CtTableStyle{}.toWidgetDesc(desc);
    EXPECT_TRUE(before == desc);
}

TEST(TableOps, Csv)
{
    const CtWidgetDesc desc = table({{"a", "b \"q\""}, {"c, d", "ñ😀"}});
    const fs::path path = fs::path{QDir::tempPath().toStdString()} / "morello_table_ops.csv";
    fs::file_set_contents(path.string(), CtTableOps::to_csv(desc));
    const CtWidgetDesc again = CtTableOps::make_table(CtTableOps::cells_from_csv(path.string()), 60);
    EXPECT_EQ(texts(desc), texts(again));
    fs::remove(path);
}

TEST(TableOps, WhatACsvFileLeavesOut)
{
    CtWidgetDesc desc = table({{"a", "b"}, {"c", "d"}});
    EXPECT_TRUE(CtTableOps::not_in_csv(desc).empty());
    const auto f_object = [&desc](const size_t row, const size_t col, const CtAnchWidgType type) {
        desc.richTableData[row][col].embeddedWidgets.push_back(CtWidgetDesc{type});
    };
    f_object(0, 0, CtAnchWidgType::ImagePng);
    f_object(1, 1, CtAnchWidgType::ImagePng);
    f_object(1, 1, CtAnchWidgType::ImageLatex);
    // one link with a bold part, and another one after it
    auto& spans = desc.richTableData[1][0].textSpans;
    spans = {CtTextSpan{CtString{"one "}, {{CtConst::TAG_LINK, "webs http://a"}}},
             CtTextSpan{CtString{"link"}, {{CtConst::TAG_LINK, "webs http://a"}, {CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY}}},
             CtTextSpan{CtString{"other"}, {{CtConst::TAG_LINK, "webs http://b"}}}, CtTextSpan{CtString{" text"}}};
    EXPECT_EQ((std::map<CtAnchWidgType, int>{{CtAnchWidgType::ImagePng, 2}, {CtAnchWidgType::ImageLatex, 1}, {CtAnchWidgType::Link, 2}}),
              CtTableOps::not_in_csv(desc));
}

TEST(TableOps, PasteOfARowOrAColumn)
{
    CtWidgetDesc desc = table({{"a", "b"}, {"c", "d"}});
    ASSERT_TRUE(CtTableOps::set_cell_halign(desc, 1, 1, "right"));
    ASSERT_TRUE(CtTableOps::row_paste(desc, 0, CtTableOps::row_copy(desc, 1)));
    EXPECT_EQ("a,b,/c,d,/c,d,/", texts(desc));
    EXPECT_EQ("right", get_cell_halign(CtTableStyle::fromWidgetDesc(desc), 1, 1));
    EXPECT_EQ("right", get_cell_halign(CtTableStyle::fromWidgetDesc(desc), 2, 1));
    EXPECT_EQ("left", get_cell_halign(CtTableStyle::fromWidgetDesc(desc), 1, 0));

    CtTableOps::set_col_width(desc, 0, 90);
    ASSERT_TRUE(CtTableOps::col_paste(desc, 1, CtTableOps::col_copy(desc, 0)));
    EXPECT_EQ("a,b,a,/c,d,c,/c,d,c,/", texts(desc));
    EXPECT_EQ(90, CtTableOps::col_width(desc, 2));

    // A part of another size
    const CtWidgetDesc before = desc;
    EXPECT_FALSE(CtTableOps::row_paste(desc, 0, table({{"x", "y"}})));
    EXPECT_FALSE(CtTableOps::col_paste(desc, 0, table({{"x"}, {"y"}})));
    EXPECT_EQ(texts(before), texts(desc));
}

// The objects that have the alignment of their cell get the new one too. Others keep their own
TEST(TableOps, ObjectsFollowTheAlignmentOfTheirCell)
{
    using Scope = CtTableOps::PropsChange::Scope;
    for (const Scope scope : {Scope::None, Scope::Cell, Scope::Row, Scope::Column, Scope::Table}) {
        SCOPED_TRACE(static_cast<int>(scope));
        CtWidgetDesc desc = table({{"a", "b"}, {"c", "d"}});
        ASSERT_TRUE(CtTableOps::set_cell_halign(desc, 0, 0, "center"));
        auto& objects = desc.richTableData[0][0].embeddedWidgets;
        for (const char* alignment : {"left", "center", "right"}) objects.push_back(CtWidgetDesc{CtAnchWidgType::HorizLine, {{"justification", alignment}}});
        desc.richTableData[1][1].embeddedWidgets = objects;
        CtTableOps::PropsChange change;
        change.borderWidthScope = Scope::Table; // without an alignment nothing follows
        change.borderWidth = 3;
        change.hAlignScope = scope;
        change.hAlign = "right";
        ASSERT_TRUE(CtTableOps::change_props(desc, 0, 0, change));
        const auto f_alignments = [&desc](const size_t row, const size_t col) {
            std::string ret;
            for (const CtWidgetDesc& object : desc.richTableData[row][col].embeddedWidgets) ret += object.getJustification() + ",";
            return ret;
        };
        EXPECT_EQ(Scope::None == scope ? "left,center,right," : "left,left,right,", f_alignments(0, 0));
        EXPECT_EQ("left,center,right,", f_alignments(1, 1));
    }
}

TEST(TableOps, PropertiesForTheirScope)
{
    using Scope = CtTableOps::PropsChange::Scope;
    CtWidgetDesc desc = table({{"a", "b"}, {"c", "d"}, {"e", "f"}});
    EXPECT_FALSE(CtTableOps::change_props(desc, 0, 0, CtTableOps::PropsChange{}));

    CtTableOps::PropsChange change;
    change.colWidthScope = Scope::Column;
    change.colWidth = 120;
    change.rowHeightScope = Scope::Row;
    change.rowHeight = 44;
    change.hAlignScope = change.vAlignScope = Scope::Row;
    change.hAlign = "center";
    change.vAlign = "bottom";
    change.wrapScope = Scope::Column;
    change.wrap = true;
    change.bgScope = Scope::Cell;
    change.bgColor = "#ff0000";
    ASSERT_TRUE(CtTableOps::change_props(desc, 1, 1, change));
    CtTableStyle style = CtTableStyle::fromWidgetDesc(desc);
    EXPECT_EQ(60, CtTableOps::col_width(desc, 0));
    EXPECT_EQ(120, CtTableOps::col_width(desc, 1));
    EXPECT_EQ(44, get_row_min_height(style, 1));
    EXPECT_NE(44, get_row_min_height(style, 0));
    EXPECT_EQ("center", get_cell_halign(style, 1, 0));
    EXPECT_EQ("bottom", get_cell_valign(style, 1, 1));
    EXPECT_EQ("left", get_cell_halign(style, 2, 1));
    EXPECT_TRUE(get_cell_wrap(style, 2, 1, false));
    EXPECT_FALSE(get_cell_wrap(style, 2, 0, false));
    EXPECT_EQ("#ff0000", get_cell_bg_color(style, 1, 1));
    EXPECT_EQ("", get_cell_bg_color(style, 1, 0));

    // For the whole table
    change = {};
    change.bgScope = Scope::Table;
    change.bgColor = "#00ff00";
    ASSERT_TRUE(CtTableOps::change_props(desc, 0, 0, change));
    style = CtTableStyle::fromWidgetDesc(desc);
    EXPECT_EQ("#00ff00", get_cell_bg_color(style, 1, 1));
    EXPECT_EQ("#00ff00", get_cell_bg_color(style, 2, 0));
}

// Each property alone, for each scope: the others stay as they are
TEST(TableOps, OnePropertyDoesNotChangeAnother)
{
    using Scope = CtTableOps::PropsChange::Scope;
    for (const Scope scope : {Scope::Cell, Scope::Row, Scope::Column, Scope::Table}) {
        CtWidgetDesc desc = CtTableOps::make_table(3, 3, 100);
        CtTableOps::PropsChange change;
        change.vAlignScope = change.borderColorScope = Scope::Cell;
        change.vAlign = "bottom";
        change.borderColor = "#ff0000";
        ASSERT_TRUE(CtTableOps::change_props(desc, 1, 1, change));

        change = {};
        change.hAlignScope = scope;
        change.hAlign = "center";
        ASSERT_TRUE(CtTableOps::change_props(desc, 1, 1, change));
        change = {};
        change.borderWidthScope = scope;
        change.borderWidth = 3;
        ASSERT_TRUE(CtTableOps::change_props(desc, 1, 1, change));
        const CtTableStyle style = CtTableStyle::fromWidgetDesc(desc);
        EXPECT_EQ("center", get_cell_halign(style, 1, 1));
        EXPECT_EQ("bottom", get_cell_valign(style, 1, 1));
        EXPECT_EQ(3, CtTableOps::cell_border_width(style, 1, 1));
        EXPECT_EQ("#ff0000", CtTableOps::cell_border_color(style, 1, 1));
        EXPECT_EQ(Scope::Table == scope ? 3 : style.borderWidth, CtTableOps::cell_border_width(style, 0, 0));
        const CtCellBorders borders = get_cell_borders(style, 1, 1, 3, 3);
        EXPECT_EQ(3, borders.right.width);
        EXPECT_EQ("#ff0000", borders.right.color);
        // the same again is not a change
        EXPECT_FALSE(CtTableOps::change_props(desc, 1, 1, change));
    }
}

// How other programs write the files, and how the older versions did
TEST(TableOps, CsvOfOtherPrograms)
{
    const fs::path path = fs::path{QDir::tempPath().toStdString()} / "morello_table_ops_other.csv";
    const auto f_read = [&path](const std::string& text) {
        fs::file_set_contents(path.string(), text);
        return texts(CtTableOps::make_table(CtTableOps::cells_from_csv(path.string()), 60));
    };
    EXPECT_EQ("a,b,/c,d,/", f_read("a,b\nc,d")) << "without a new line at the end";
    EXPECT_EQ("a,b,/c,d,/", f_read("a,b\r\nc,d\r\n")) << "the lines of Windows";
    EXPECT_EQ("a,b,/c,d,/", f_read("\xEF\xBB\xBF" "a,b\nc,d\n")) << "with a mark at the start";
    EXPECT_EQ("say \"hi\",b,/", f_read("\"say \"\"hi\"\"\",b\n"));
    EXPECT_EQ("a,,/,,/", f_read("a,\n\"\",\"\""));
    EXPECT_EQ("a\nb,c,/", f_read("\"a\nb\",c\n"));
    EXPECT_EQ("a,,/b,c,/", f_read("a\nb,c\n")) << "a longer row after the first one";
    EXPECT_EQ("C:\\new\\,b,/", f_read("C:\\new\\,b\n"));
    EXPECT_EQ("5\" pipe,b,/", f_read("5\" pipe,b\n"));
    // the older versions
    EXPECT_EQ("say \"hi\",C:\\new,/", f_read("\"say \\\"hi\\\"\",\"C:\\new\"\n"));
    EXPECT_EQ("a\",b,\"\",/", f_read("\"a\\\",b\",\"\\\"\\\"\"\n"));
    EXPECT_EQ(",/", f_read("")) << "an empty file";
    // and what is written here
    const CtWidgetDesc desc = table({{"C:\\new\\", "\\\"", "\"\""}, {"a\nb", "", "\\\\"}});
    EXPECT_EQ("\"C:\\new\\\",\"\\\"\"\",\"\"\"\"\"\"\n\"a\nb\",\"\",\"\\\\\"\n", CtTableOps::to_csv(desc));
    EXPECT_EQ(texts(desc), f_read(CtTableOps::to_csv(desc)));
    fs::remove(path);
}
