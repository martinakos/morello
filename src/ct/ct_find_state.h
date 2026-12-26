/*
 * ct_find_state.h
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

#include "ct_find.h"
#include <QPointer>
#include <optional>

class QDialog;
class CtTextBuffer;

// The last search of a window
struct CtFindState
{
    enum class Type { None, SingleNode, MultipleNodes };
    Type    type{Type::None};
    bool    replace{false};
    int64_t rangeRoot{0};              // the search stays in this node and the ones below it. 0: all the tree

    // The last match that was shown, and the selection that it left. When the user moves the cursor,
    // the search goes on from the cursor
    std::optional<CtFindMatch> last;
    bool    lastIsReplaced{false};
    const CtTextBuffer* pLastBuffer{nullptr};
    std::pair<int, int> lastSelection{0, 0};

    // The list of all the matches
    std::vector<CtFindMatch> matches;
    int     selectedRow{-1};

    // Nodes that were not searched, or not changed
    bool    skippedLocked{false};
    bool    skippedExcluded{false};
    bool    skippedReadOnly{false};

    QPointer<QDialog> pSearchDialog;
    QPointer<QDialog> pIteratedDialog;
    QPointer<QDialog> pMatchesDialog;
};
