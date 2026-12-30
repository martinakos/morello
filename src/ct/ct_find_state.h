/*
 * ct_find_state.h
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

#include "ct_find.h"
#include <QPointer>

class QDialog;

// The last search of a window
struct CtFindState
{
    enum class Type { None, SingleNode, MultipleNodes };
    Type            type{Type::None};    // of the next search
    Type            lastType{Type::None};
    CtSearchOptions lastOptions;         // of the matches below

    std::vector<CtFindMatch> matches;    // the ones of a node are together

    CtString shownText;                  // of the match that was shown, and is selected in its page

    // Nodes that were not searched
    bool    skippedLocked{false};
    bool    skippedExcluded{false};

    // A long search handles the events of the window, so the document may change or be closed meanwhile
    bool    isRunning{false};
    bool    isAbandoned{false};
    int     busyAfter{400};              // milliseconds until the window shows how a search goes

    QPointer<QDialog> pDialog;           // once made it stays, and may be hidden
};
