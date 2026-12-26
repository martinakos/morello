/*
 * ct_buffer_converter.h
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
#include "ct_text_buffer.h"
#include <functional>

// Called for each object of the text, with its description in pAnchor->desc, to show it.
// An object that is not shown stays in the text and is not lost
using CtObjectMaker = std::function<void(const CtChildAnchorPtr& pAnchor)>;

// The text, its attributes and its objects, from start to end (-1 is the end of the text)
CtNodeContent buildContentFromBuffer(const CtTextBufferPtr& buffer, int start = 0, int end = -1);

// Replaces what is in the buffer
void buildBufferFromContent(const CtNodeContent& content, const CtTextBufferPtr& buffer, const CtObjectMaker& f_make_object = {});

// The same for a cell of a table
CtCellContent buildCellFromBuffer(const CtTextBufferPtr& buffer);
void buildBufferFromCell(const CtCellContent& cell, const CtTextBufferPtr& buffer, const CtObjectMaker& f_make_object = {});

// Inserts one object
CtChildAnchorPtr insertObject(const CtTextBufferPtr& buffer, const CtTextIter& pos, const CtWidgetDesc& desc, const CtObjectMaker& f_make_object = {});
