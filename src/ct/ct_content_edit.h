/*
 * ct_content_edit.h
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

#include "ct_delta_engine.h"
#include "ct_node_content.h"
#include <optional>
#include <string>
#include <vector>

// What a step changed in a page, or in a cell of a table: the part that is different, as it was
// before and after the step. The rest of the page is not kept
class CtContentEdit
{
public:
    CtContentEdit() = default;
    CtContentEdit(const CtNodeContent& before, const CtNodeContent& after);

    // The same text with the characters that a page can have. Undo finds the places in it
    static CtNodeContent as_in_page(const CtNodeContent& content);
    // A cell as a page, and back
    static CtNodeContent from_cell(const CtCellContent& cell);
    static CtCellContent to_cell(const CtNodeContent& content);

    // They throw a CtTextChangedError, before anything is changed, when the text is not the one
    // that the step left, or found
    CtNodeContent undone(const CtNodeContent& after) const  { return _replaced(after, _change.endAfter, _before, _textAfter); }
    CtNodeContent done(const CtNodeContent& before) const   { return _replaced(before, _change.endBefore, _after, _textBefore); }

    // What the user reads when a step has no description of its own
    static std::string describe(const CtString& oldText, const CtString& newText);

    // Nothing is different: start is -1
    const CtContentChange& change() const { return _change; }
    // The same places in characters, as in files
    const CtContentChange& change_in_file() const { return _changeInFile; }

    // For the timeline: START|NUM|ELEMENT|ELEMENT... with the NUM elements of before, and then the ones of after.
    // The data of an object that is in both is left out: whoever replays the step has it in the page
    std::string serialize() const { return serialize(_changeInFile.start, _before, _after); }
    static std::string serialize(int startInFile, const std::vector<CtContentElement>& before, const std::vector<CtContentElement>& after);
    // True when the data of an object, such as a picture, is in both
    static bool have_same_data(const CtWidgetDesc& before, const CtWidgetDesc& after);
    // parts has the data above from the position first on. False, and the content is as it was, when it does not fit
    static bool replay(CtNodeContent& content, const std::vector<std::string>& parts, size_t first, bool isForward);
    // Two steps that only add, or only delete, and that follow each other, as one. Otherwise nothing
    static std::optional<std::string> join(const std::vector<std::string>& older, const std::vector<std::string>& newer, size_t first);

private:
    CtNodeContent _replaced(const CtNodeContent& content, int end, const std::vector<CtContentElement>& with, size_t text) const;

    CtContentChange               _change, _changeInFile;
    std::vector<CtContentElement> _before, _after;
    size_t                        _textBefore{0}, _textAfter{0}; // hashes of the whole text
};
