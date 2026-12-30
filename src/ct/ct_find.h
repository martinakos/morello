/*
 * ct_find.h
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
#include "ct_types.h"
#include <QRegularExpression>
#include <map>
#include <vector>

// One place where the searched text is
struct CtFindMatch
{
    // In: the text, where a link goes, where the link of an image goes, the name of an attached file, the name of
    // an anchor, the text of an image. The name of the node, its tags and the canvases are not in the page
    enum class Kind { Text, LinkTarget, ImageLink, FileName, AnchorName, ImageText, Name, Tags, Canvas };
    Kind     kind{Kind::Text};
    int64_t  node_id{0};
    int      start{0};      // position in the page, or in the text of the cell
    int      end{0};
    int      table{-1};     // the position in the page of the table, when it is in a cell
    int      row{-1};
    int      col{-1};
    int      in_start{-1};  // position in the target of the link, or in the text of the image
    int      in_end{-1};
    int      line_num{0};   // the first one is 1
    CtString line;
    int      line_start{0}; // where the match is in the line
    int      line_end{0};

    bool in_cell() const { return table >= 0; }
    int  page_start() const { return in_cell() ? table : start; }
    // The order of the page
    friend bool operator<(const CtFindMatch& a, const CtFindMatch& b);
    friend bool operator==(const CtFindMatch& a, const CtFindMatch& b);
};

// Looks for a text, or for a regular expression, in the content of a page. It does not need a window
class CtFinder
{
public:
    // Throws CtError when the regular expression is not valid
    CtFinder(const CtSearchOptions& options, const CtString& pattern);

    struct Where {
        bool content{true};      // the text, and the names of the attached files and of the anchors
        bool link_targets{true};
        bool image_texts{false};
    };
    // In the order of the page
    std::vector<CtFindMatch> in_content(const CtNodeContent& content, const Where& where) const;
    // Start and end of each match. An empty match, for example of "x*", does not count
    std::vector<std::pair<int, int>> in_text(const CtString& text) const;
    // False when a match is a whole line that has all the words
    bool can_replace() const { return not _findsLines; }
    bool is_in(const CtString& text) const { return not in_text(text).empty(); }

    // What goes in the place of a match. In a regular expression \1 is the first group, \0 is all the match,
    // \n is a new line, and \u \l \U \L \E change the case
    CtString replacement(const CtString& text, int start, int end, const CtString& with) const;
    // All the matches of a text
    CtString replace_in_text(const CtString& text, const CtString& with) const;
    // The matches must come from in_content. They get their new positions. The new text keeps the formats and the
    // objects of the old one. A name of a file or of an anchor, and the text of an image, do not change
    CtNodeContent replace(const CtNodeContent& content, std::vector<CtFindMatch>& matches, const CtString& with) const;

private:
    // Without accents. A letter may become two, so positions go with it. Empty positions: they are the same
    struct Folded {
        QString text;
        std::vector<int> positions;
        int to_original(const int pos) const { return positions.empty() ? pos : positions[static_cast<size_t>(pos)]; }
    };
    Folded _fold(const QString& text) const;
    // The matches of a regular expression, for their groups, by the place where they start
    using RegExpMatches = std::map<int, QRegularExpressionMatch>;
    RegExpMatches _reg_exp_matches(const Folded& folded) const;
    CtString _replacement(const QString& text, const Folded& folded, const RegExpMatches& found, int start, int end, const CtString& with) const;
    void _in_container(const CtNodeContent& content, const Where& where, const CtFindMatch& base, std::vector<CtFindMatch>& matches) const;
    CtNodeContent _replace_in_container(const CtNodeContent& content, const std::vector<CtFindMatch*>& matches, const CtString& with) const;

    QRegularExpression _re;
    bool _isRegExp;
    bool _findsLines{false};
    bool _accentInsensitive;
};

// A cell as a small page, where the objects are in their place
CtNodeContent content_from_cell(const CtCellContent& cell);
CtCellContent cell_from_content(const CtNodeContent& content);

// Start and end of the part of the text around a position that has the same value of an attribute
std::pair<int, int> attribute_range(const CtNodeContent& content, int position, const std::string& attribute);
