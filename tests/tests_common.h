/*
 * tests_common.h
 *
 * Copyright 2009-2025 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2025 Evgenii Gurianov <https://github.com/txe>
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 * Changed for CherryTree DocModel and Morello in 2026
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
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

#include "gtest/gtest.h"
#include "gmock/gmock.h"
#include "config.h"

#include <string>
#include <list>
#include "ct_filesystem.h"
#include "ct_node_content.h"
#include "ct_string.h"
#include <ostream>

#define _NL "\n"

namespace UT {

const std::string unitTestsDataDir{fs::build_filename(_CMAKE_SOURCE_DIR, "tests", "data")};
const std::string testCtbDocPath{fs::build_filename(unitTestsDataDir, "test_document.ctb")};
const std::string testCtdDocPath{fs::build_filename(unitTestsDataDir, "test_document.ctd")};
const std::string testRichTableDocPath{fs::build_filename(unitTestsDataDir, "test_rich_table.ctdx")};
const std::string testCtxDocPath{fs::build_filename(unitTestsDataDir, "test_document.ctx")};
const std::string testCtzDocPath{fs::build_filename(unitTestsDataDir, "test_document.ctz")};
const std::string testBomUtf8Path{fs::build_filename(unitTestsDataDir, "bom_utf8.txt")};
const std::string testBomUtf32BEPath{fs::build_filename(unitTestsDataDir, "bom_utf32be.txt")};
const std::string testBomUtf32LEPath{fs::build_filename(unitTestsDataDir, "bom_utf32le.txt")};
const std::string testBomUtf16BEPath{fs::build_filename(unitTestsDataDir, "bom_utf16be.txt")};
const std::string testBomUtf16LEPath{fs::build_filename(unitTestsDataDir, "bom_utf16le.txt")};
const std::string testImagePng{fs::build_filename(unitTestsDataDir, "testimage.png")};
const std::string testImageJpg{fs::build_filename(unitTestsDataDir, "testimage.jpg")};
const std::string testImageBmp{fs::build_filename(unitTestsDataDir, "testimage.bmp")};
const std::string testImageGif{fs::build_filename(unitTestsDataDir, "testimage.gif")};
const std::string testImageWebp{fs::build_filename(unitTestsDataDir, "testimage.webp")};
const std::string testImageSvg{fs::build_filename(_CMAKE_SOURCE_DIR, "icons", "morello.svg")};

// A page in short: *bold*, `code`, {link}, a table as [[a|b//c|d]], a picture as [img]
inline std::string in_short(const CtTextSpan& span)
{
    std::string text = span.text.raw();
    if (span.hasAttribute("family")) text = "`" + text + "`";
    if (span.hasAttribute("weight")) text = "*" + text + "*";
    if (span.hasAttribute("link")) text += "{" + span.getAttribute("link") + "}";
    return text;
}
inline std::string in_short(const CtWidgetDesc& desc)
{
    if (CtAnchWidgType::ImagePng == desc.type) return "[img]";
    if (CtAnchWidgType::HorizLine == desc.type) return "[---]";
    if (CtAnchWidgType::TableRich != desc.type) return "[?]";
    std::string ret;
    for (const auto& row : desc.richTableData) {
        if (not ret.empty()) ret += "//";
        bool first{true};
        for (const CtCellContent& cell : row) {
            if (not first) ret += "|";
            first = false;
            int pos{0};
            size_t object{0};
            const auto f_objects = [&]() {
                for (; object < cell.embeddedWidgets.size() and cell.embeddedWidgets[object].getCharOffset() <= pos; ++object, ++pos) ret += in_short(cell.embeddedWidgets[object]);
            };
            f_objects();
            for (const CtTextSpan& span : cell.spansBetweenObjects()) {
                ret += in_short(span);
                pos += static_cast<int>(span.length());
                f_objects();
            }
        }
    }
    return "[[" + ret + "]]";
}
inline std::string in_short(const CtNodeContent& content)
{
    std::string ret;
    for (const CtContentElement& element : content.getElements()) ret += element.isTextSpan() ? in_short(element.textSpan) : in_short(element.widget);
    return ret;
}

} // namespace UT
