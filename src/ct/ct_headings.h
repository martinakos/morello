/*
 * ct_headings.h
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

#include "ct_text_buffer.h"
#include <optional>
#include <string>
#include <vector>

// A line of a page with the format of a heading. Links go to it without any object in the page
struct CtHeading
{
    int      offset{0};
    int      end{0};      // of its line
    int      level{1};    // 1 to 6
    int      number{1};   // among the ones of its level
    CtString text;

    // For a link. The text finds the heading when others are added, and the number when it has another text
    std::string anchor_name() const { return "h" + std::to_string(level) + "-" + std::to_string(number) + " " + text.raw(); }
    // For an exported file
    std::string export_name() const { return "heading-" + std::to_string(level) + "-" + std::to_string(number); }
};

namespace CtHeadings {

std::vector<CtHeading> of_page(const CtTextBufferPtr& pBuffer);

// The heading that the anchor of a link names. None when an anchor of the page has that name
std::optional<CtHeading> find(const CtTextBufferPtr& pBuffer, const std::string& anchorName);

// The lines of a table of contents have a format of their own
bool is_contents_line(CtTextIter iter);

} // namespace CtHeadings
