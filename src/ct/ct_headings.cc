/*
 * ct_headings.cc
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

#include "ct_headings.h"
#include "ct_buffer_converter.h"
#include "ct_const.h"
#include "ct_misc_utils.h"
#include <QRegularExpression>
#include <array>
#include <cstdlib>
#include <tuple>

bool CtHeadings::is_contents_line(CtTextIter iter)
{
    iter.set_line_offset(0);
    const auto attributes = iter.get_attributes();
    const auto it = attributes.find(CtConst::TAG_UNDERLINE);
    return attributes.end() != it and CtConst::TAG_PROP_VAL_NONE == it->second;
}

std::vector<CtHeading> CtHeadings::of_page(const CtTextBufferPtr& pBuffer)
{
    std::vector<CtHeading> headings;
    if (not pBuffer) return headings;
    std::array<int, 7> count{};
    CtTextIter iter = pBuffer->begin();
    do {
        const auto attributes = iter.get_attributes();
        const auto it = attributes.find(CtConst::TAG_SCALE);
        if (attributes.end() == it or 2u != it->second.size() or 'h' != it->second[0] or it->second[1] < '1' or it->second[1] > '6') continue;
        if (is_contents_line(iter)) continue; // its title
        CtHeading heading;
        heading.level = it->second[1] - '0';
        heading.number = ++count[static_cast<size_t>(heading.level)];
        CtTextIter end{iter};
        if (not end.ends_line()) (void)end.forward_to_line_end();
        heading.offset = iter.get_offset();
        heading.end = end.get_offset();
        heading.text = str::trim(pBuffer->get_text(iter, end));
        if (not heading.text.empty()) headings.push_back(heading);
    } while (iter.forward_line());
    return headings;
}

std::optional<CtHeading> CtHeadings::find(const CtTextBufferPtr& pBuffer, const std::string& anchorName)
{
    static const QRegularExpression pattern{"^h([1-6])-(\\d+)(?: (.+))?$"};
    const QRegularExpressionMatch match = pattern.match(CtString{anchorName});
    if (not pBuffer or not match.hasMatch()) return std::nullopt;
    const int level = match.captured(1).toInt();
    const int number = match.captured(2).toInt();
    const CtString text{match.captured(3)};
    for (const CtWidgetDesc& desc : get_objects(pBuffer, 0, pBuffer->get_char_count())) {
        if (CtAnchWidgType::ImageAnchor == desc.type and anchorName == desc.getAnchorName()) return std::nullopt;
    }
    std::optional<CtHeading> best;
    const auto f_distance = [&](const CtHeading& heading) { return std::tuple{heading.text != text, heading.level != level, std::abs(heading.number - number)}; };
    for (const CtHeading& heading : of_page(pBuffer)) {
        const bool isPlace = heading.level == level and heading.number == number;
        if (not isPlace and (text.empty() or heading.text != text)) continue;
        if (not best or f_distance(heading) < f_distance(*best)) best = heading;
    }
    return best;
}
