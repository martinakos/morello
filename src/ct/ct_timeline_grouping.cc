/*
 * ct_timeline_grouping.cc
 *
 * Copyright 2009-2025
 * Giuseppe Penone <giuspen@gmail.com>
 * Evgenii Gurianov <https://github.com/txe>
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

#include "ct_timeline_grouping.h"
#include "ct_base.h"
#include "ct_delta_engine.h"
#include <algorithm>
#include <regex>
#include <set>

namespace {

const std::regex& regex_times()   { static const std::regex regex{"^([^]*) × ([0-9]+)$"};       return regex; }
const std::regex& regex_deleted() { static const std::regex regex{"^(.*)Delete ([0-9]+) chars$"}; return regex; }

// A description without its number, such as "Newline" for "Newline × 3", and the number
struct Counted { std::string text; long number; bool isDelete; };

Counted counted(const std::string& description)
{
    std::smatch match;
    if (description.size() < 200u) {
        if (std::regex_match(description, match, regex_deleted())) return {match[1], std::atol(match[2].str().c_str()), true};
        if (std::regex_match(description, match, regex_times())) return {match[1], std::atol(match[2].str().c_str()), false};
    }
    return {description, 1, false};
}

std::string with_number(const Counted& c, const long number)
{
    if (c.isDelete) return c.text + "Delete " + std::to_string(number) + " chars";
    return c.text + " × " + std::to_string(number);
}

std::vector<std::string> lines_of(const std::string& deltaData)
{
    static const std::string undone = CtDeltaEngine::markUndone(" ").substr(0, CtDeltaEngine::markUndone(" ").size() - 1u);
    size_t pos = 0 == deltaData.compare(0, undone.size(), undone) ? undone.size() : 0u;
    std::vector<std::string> lines;
    while (pos < deltaData.size()) {
        const size_t end = std::min(deltaData.find('\n', pos), deltaData.size());
        if (end > pos) lines.push_back(deltaData.substr(pos, end - pos));
        pos = end + 1u;
    }
    return lines;
}

// Those of which the steps are kept one after the other in the entry. The others become one step
bool is_kept_as_steps(const std::string& type)
{
    static const std::set<std::string> types{"FMT", "RFM", "DSt", "ESt", "RSt", "MSt", "SPr", "ACv", "DCv", "MCv", "RCv", "PCv"};
    return types.count(type) > 0;
}

bool is_only_space(const std::string& insertLine)
{
    const size_t start = insertLine.find('|', 4u);
    if (std::string::npos == start) return false;
    const std::string text = CtBase64::decode(insertLine.substr(start + 1u, insertLine.find('|', start + 1u) - start - 1u));
    return not text.empty() and std::string::npos != std::string{"\n\t "}.find(text.front()) and
           std::all_of(text.begin(), text.end(), [&text](const char c) { return c == text.front(); });
}

} // namespace

/*static*/std::string CtTimelineGrouping::kind_of(const CtTimelineEntry& entry)
{
    const Counted description = counted(entry.actionDescription);
    const std::string base = "|" + std::to_string(entry.canvasIdx) + "|" + (description.isDelete ? description.text + "Delete" : description.text);
    const std::vector<std::string> lines = lines_of(entry.deltaData);
    if (lines.empty()) return "NMv" == entry.actionType or "NPr" == entry.actionType ? entry.actionType + base : "";
    const std::string type = lines.front().substr(0, lines.front().find('|'));
    if (is_kept_as_steps(type)) {
        for (const std::string& line : lines) {
            if (not is_kept_as_steps(line.substr(0, line.find('|')))) return "";
        }
        return type + base;
    }
    if (lines.size() > 1u) return "";
    if ("INS" == type) return is_only_space(lines.front()) ? type + base : "";
    if ("DEL" == type or "WMod" == type or "WPrp" == type) return type + base;
    // what is typed in a cell has the whole cell: only the description says what it was
    static const std::string newline{"newline"};
    const bool isNewline = description.text.size() >= newline.size() and 0 == description.text.compare(description.text.size() - newline.size(), newline.size(), newline);
    if ("RCel" == type and (description.isDelete or isNewline)) return type + base;
    return "";
}

/*static*/std::optional<CtTimelineGrouping::Joined> CtTimelineGrouping::join(const std::vector<CtTimelineEntry>& entries, const CtTimelineEntry& added)
{
    if (added.kind.empty()) return std::nullopt;
    Joined joined{added, 0u};
    CtTimelineEntry& entry = joined.entry;
    size_t numLines = lines_of(added.deltaData).size();
    for (const CtTimelineEntry& older : entries) {
        const bool isGroup = older.count > 1;
        if (older.nodeId != added.nodeId or older.kind != added.kind) break;
        // the time of an entry is the one of its last step
        const int64_t next = 0u == joined.numReplaced ? added.timestamp : entries[joined.numReplaced - 1u].timestamp;
        if (next - older.timestamp > MAX_PAUSE_SECONDS) break;
        const std::string deltaData = CtDeltaEngine::join(older.deltaData, entry.deltaData);
        const size_t numLinesOlder = lines_of(older.deltaData).size(), numLinesJoined = lines_of(deltaData).size();
        // in another place, or another object
        if (numLinesJoined > 1u and numLinesJoined == numLinesOlder + numLines and not is_kept_as_steps(deltaData.substr(deltaData.compare(0, 4, "UNDO") ? 0u : 5u, 3u))) break;
        const Counted newer = counted(entry.actionDescription);
        entry.actionDescription = with_number(newer, newer.number + counted(older.actionDescription).number);
        entry.deltaData = deltaData;
        entry.count += older.count;
        if (older.regionOffset.value >= 0 and entry.regionOffset.value >= 0) {
            const int end = std::max(older.regionOffset.value + older.regionLength, entry.regionOffset.value + entry.regionLength);
            entry.regionOffset = CtFileOffset{std::min(older.regionOffset.value, entry.regionOffset.value)};
            entry.regionLength = end - entry.regionOffset.value;
        }
        numLines = numLinesJoined;
        ++joined.numReplaced;
        if (isGroup) break;
    }
    if (0u == joined.numReplaced or static_cast<size_t>(entry.count) < MIN_STEPS) return std::nullopt;
    return joined;
}
