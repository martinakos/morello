/*
 * ct_storage_xml.h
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
#include "ct_treestore.h"
#include "ct_xml.h"

class CtMainWin;

// A node as XML, in the format of the XML documents of cherrytree. The clipboard and the
// password protected areas use it
namespace CtStorageXmlHelper {

// Only this node, without the ones below it
CtXmlElement* node_to_xml(CtMainWin* pCtMainWin,
                          const CtTreeIter& tree_iter,
                          CtXmlElement* p_node_parent,
                          const int start_offset = 0,
                          const int end_offset = -1);

// The text and the objects of a node. Pages and objects of older versions are converted
CtNodeContent content_from_xml(CtXmlElement* p_node);

// Everything but the number of the node
CtNodeProps props_from_xml(const CtXmlElement* p_node);

// Adds this node, without the ones below it. p_page is the element with the page
// when it is another one: the shared nodes of older versions
CtTreeIter node_from_xml(CtMainWin* pCtMainWin,
                         CtXmlElement* p_node,
                         const int64_t sequence,
                         const CtTreeIter& parent_iter,
                         const int64_t new_id,
                         const CtXmlElement* p_page = nullptr);

// The clipboard: a part of a page, as cherrytree writes it there
CtString      clip_to_xml(const CtNodeContent& content);
// Throws std::invalid_argument when it is something else
CtNodeContent clip_from_xml(const CtString& xml);

} // namespace CtStorageXmlHelper
