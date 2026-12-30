/*
 * ct_buffer_converter.h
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

#pragma once

#include "ct_node_content.h"
#include "ct_text_buffer.h"
#include <vector>

// The text, its attributes and its objects, from start to end (-1 is the end of the text)
CtNodeContent buildContentFromBuffer(const CtTextBufferPtr& buffer, int start = 0, int end = -1);

// Replaces what is in the buffer
void buildBufferFromContent(const CtNodeContent& content, const CtTextBufferPtr& buffer);

// The same result, but only what is different in the buffer changes: the widgets of the other objects
// stay. current is what the buffer has now
void updateBufferFromContent(const CtNodeContent& current, const CtNodeContent& content, const CtTextBufferPtr& buffer);
// Whether two objects are equal, wherever they are
bool isSameObject(const CtWidgetDesc& a, const CtWidgetDesc& b);

// The same for a cell of a table
CtCellContent buildCellFromBuffer(const CtTextBufferPtr& buffer);
void buildBufferFromCell(const CtCellContent& cell, const CtTextBufferPtr& buffer);

// Inserts one object
CtChildAnchorPtr insertObject(const CtTextBufferPtr& buffer, const CtTextIter& pos, const CtWidgetDesc& desc);

// Inserts a content, for example a pasted one, and returns the position after it.
// The last characters of it do not give their format to what comes next
int insertContent(const CtTextBufferPtr& buffer, int offset, const CtNodeContent& content);

// The objects from start to end (-1 is the end of the text), with their offsets in the text
std::vector<CtWidgetDesc> get_objects(const CtTextBufferPtr& buffer, int start = 0, int end = -1);
