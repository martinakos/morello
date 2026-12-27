/*
 * ct_timeline_grouping.h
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

#pragma once

#include "ct_types.h"
#include <optional>
#include <string>
#include <vector>

// Steps of the same kind that follow each other are one entry of the timeline, from the fifth one on:
// 20 new lines are "Newline × 20". The words that are typed stay as they are, one entry for each
class CtTimelineGrouping
{
public:
    static constexpr size_t MIN_STEPS{5};
    static constexpr int64_t MAX_PAUSE_SECONDS{5 * 60};

    // Only steps of the same kind go together. Empty for a step that is never in a group
    static std::string kind_of(const CtTimelineEntry& entry);

    struct Joined {
        CtTimelineEntry entry;
        size_t          numReplaced{0}; // how many of the newest entries it takes the place of
    };
    // What the new entry makes with the ones before it, the newest first. None when it stays on its own
    static std::optional<Joined> join(const std::vector<CtTimelineEntry>& entries, const CtTimelineEntry& added);
};
