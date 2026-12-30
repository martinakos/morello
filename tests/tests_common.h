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

} // namespace UT
