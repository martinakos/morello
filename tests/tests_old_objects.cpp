/*
 * tests_old_objects.cpp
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

// Code boxes, plain tables and light tables of older documents become rich tables

#include "ct_table_style.h"
#include "tests_common.h"

TEST(OldObjectsTest, CodeBox)
{
    CtNodeContent content = CtNodeContent::fromXml(
        "<node><rich_text>a</rich_text><rich_text>b</rich_text>"
        "<codebox char_offset=\"1\" justification=\"right\" frame_width=\"450\" frame_height=\"60\" width_in_pixels=\"1\" syntax_highlighting=\"cpp\""
        " highlight_brackets=\"1\" show_line_numbers=\"0\" ts_creation=\"7\" ts_lastsave=\"8\">if (a &lt; b)\n    c;</codebox></node>");
    ASSERT_EQ(3u, content.length());
    ASSERT_TRUE(convertOldObjects(content));
    EXPECT_EQ(3u, content.length());
    const CtWidgetDesc table = content.getWidgetDescAt(1);
    ASSERT_EQ(CtAnchWidgType::TableRich, table.type);
    EXPECT_EQ("450", table.getColWidthsStr());
    EXPECT_EQ("right", table.getJustification());
    EXPECT_EQ(7, table.getTsCreation());
    EXPECT_EQ(8, table.getTsLastSave());
    ASSERT_EQ(1u, table.richTableData.size());
    ASSERT_EQ(1u, table.richTableData[0].size());
    EXPECT_EQ("if (a < b)\n    c;", table.richTableData[0][0].getPlainText());
    EXPECT_EQ("monospace", table.richTableData[0][0].textSpans[0].getAttribute("family"));
    EXPECT_EQ(std::string::npos, content.toXml().raw().find("codebox"));
    EXPECT_FALSE(convertOldObjects(content));
}

TEST(OldObjectsTest, CodeBoxWidthInPercent)
{
    CtWidgetDesc box{CtAnchWidgType::CodeBox, {{"frame_width", "50"}, {"width_in_pixels", "0"}}};
    EXPECT_EQ("400", convertedToRichTable(box).getColWidthsStr());
}

TEST(OldObjectsTest, PlainAndLightTables)
{
    for (const std::string light : {"0", "1"}) {
        CtNodeContent content = CtNodeContent::fromXml(
            "<node><table char_offset=\"0\" justification=\"left\" col_min=\"60\" col_max=\"60\" col_widths=\"40,0\" is_light=\"" + light + "\" border_width=\"3\""
            " cell_bg_colors=\"1,0:#ff0000\" ts_creation=\"1\" ts_lastsave=\"2\">"
            "<row><cell>c &amp; d</cell><cell></cell></row><row><cell>head</cell><cell>b</cell></row></table></node>");
        ASSERT_TRUE(convertOldObjects(content));
        const CtWidgetDesc table = content.getWidgetDescAt(0);
        ASSERT_EQ(CtAnchWidgType::TableRich, table.type);
        EXPECT_EQ("40,0", table.getColWidthsStr());
        ASSERT_EQ(2u, table.richTableData.size());
        EXPECT_EQ("head", table.richTableData[0][0].getPlainText());
        EXPECT_EQ("c & d", table.richTableData[1][0].getPlainText());
        EXPECT_EQ("", table.richTableData[1][1].getPlainText());
        const CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
        EXPECT_EQ(3, style.borderWidth);
        EXPECT_EQ("#ff0000", (style.cellBgColors.at({1, 0})));
        const CtString xml = table.toXml(0);
        EXPECT_NE(std::string::npos, xml.raw().find("is_rich=\"1\""));
        EXPECT_EQ(std::string::npos, xml.raw().find("is_light"));
        EXPECT_EQ(table.richTableData, CtWidgetDesc::fromXml(xml).richTableData);
    }
}

TEST(OldObjectsTest, CodeBoxInsideACell)
{
    CtWidgetDesc table{CtAnchWidgType::TableRich};
    CtCellContent cell;
    cell.textSpans.emplace_back("abcd");
    cell.embeddedWidgets.emplace_back(CtAnchWidgType::CodeBox, std::map<std::string, std::string>{{"char_offset", "2"}});
    cell.embeddedWidgets.back().contentData = "XYZ";
    cell.embeddedWidgets.emplace_back(CtAnchWidgType::ImagePng, std::map<std::string, std::string>{{"char_offset", "5"}});
    table.richTableData = {{cell}};
    const CtCellContent converted = convertedToRichTable(table).richTableData[0][0];
    EXPECT_EQ("abXYZcd", converted.getPlainText());
    ASSERT_EQ(1u, converted.embeddedWidgets.size());
    EXPECT_EQ(7, converted.embeddedWidgets[0].getCharOffset());
}

TEST(OldObjectsTest, TableStyleRoundTrip)
{
    CtTableStyle style;
    style.borderWidth = 0;
    style.borderColor = "#112233";
    style.tableBgColor = "#445566";
    style.cellBorderWidths[{0, 1}] = 2;
    style.cellBorderColors[{2, 1}] = "#abcdef";
    style.cellBorderSeq[{2, 1}] = 4;
    style.borderSeqCounter = 5;
    style.rowMinHeightDefault = 25;
    style.rowMinHeights[3] = 70;
    style.tableHAlignDefault = "center";
    style.cellVAlign[{1, 1}] = "bottom";
    style.tableWrapDefaultSet = true;
    style.tableWrapDefault = true;
    style.cellWrap[{0, 0}] = false;
    CtWidgetDesc desc{CtAnchWidgType::TableRich};
    style.toWidgetDesc(desc);
    CtWidgetDesc again{CtAnchWidgType::TableRich};
    CtTableStyle::fromWidgetDesc(desc).toWidgetDesc(again);
    EXPECT_EQ(desc.properties, again.properties);
    EXPECT_EQ("3:70", desc.getProperty("row_heights"));
    EXPECT_EQ("0,0:0", desc.getProperty("cell_wrap"));
}
