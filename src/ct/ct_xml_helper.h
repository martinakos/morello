/*
 * ct_xml_helper.h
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

#include "ct_drawing_types.h"
#include "ct_node_content.h"
#include "ct_string.h"
#include "ct_xml.h"
#include <vector>

// Offsets of objects are positions, as everywhere in memory
namespace CtXmlHelper {

// A rich table with plain cells, the header first
void table_to_xml(CtXmlElement* parent,
                  const std::vector<std::vector<CtString>>& rows,
                  const int char_offset,
                  const CtString& justification,
                  const int defaultWidth,
                  const CtString& colWidths);

// A rich table with one cell of monospace text
void code_to_xml(CtXmlElement* parent,
                 const CtString& code,
                 const int char_offset,
                 const CtString& justification,
                 const int width);

// An object as it is in memory. Its offset is the one of files
void object_to_xml(CtXmlElement* parent, const CtWidgetDesc& desc, const CtFileOffset offset);
// Style and rows of a rich table, for the text of a table in SQLite files
void rich_table_to_xml(CtXmlElement* pTable, const CtWidgetDesc& desc);
// The text and the objects of a page
void content_to_xml(CtXmlElement* parent, const CtNodeContent& content, const bool with_objects = true);

void horizontal_line_to_xml(CtXmlElement* parent, const int char_offset);

// Tries again without the characters that XML does not allow. False when there is no root element
bool safe_parse_memory(CtXmlParser& parser, const CtString& xml_content);

void drawing_canvases_to_xml(CtXmlElement* p_node_node, const std::vector<CtDrawingCanvas>& canvases);
std::vector<CtDrawingCanvas> drawing_canvases_from_xml(const CtXmlElement* p_node_node);

} // namespace CtXmlHelper
