/*
 * ct_theme.h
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

#include <string>
#include <vector>

class CtColor;

// What has a colour in each theme
enum class CtThemeColour {
    PageText, PageBackground, PageSelectedText, PageSelectedBackground,
    TreeText, TreeBackground, TreeSelectedText, TreeSelectedBackground,
    LinkWeb, LinkNode, LinkFile, LinkFolder,
    Text, QuietText, Accent, TextOnAccent,
    WindowBackground, TabsBackground, PanelBackground, FieldBackground, FieldBorder,
    Line, Selection, Hover
};

namespace CtTheme {

constexpr const char* LIGHT{"light"};
constexpr const char* DARK{"dark"};

struct Entry
{
    CtThemeColour colour;
    const char*   key;   // in config.cfg
    const char*   light;
    const char*   dark;
};
const std::vector<Entry>& entries();
const Entry& entry(CtThemeColour colour);

// The colours of a document are made for a light page. These are the ones that a dark page shows in their place:
// a background, that becomes dark, and a text or a line, that can be read on that background
CtColor on_dark_surface(const CtColor& colour, const CtColor& pageText, const CtColor& pageBackground);
CtColor on_dark_ink(const CtColor& colour, const CtColor& pageText, const CtColor& pageBackground, const CtColor& behind);
// Light becomes dark and dark becomes light, and red stays red
CtColor turned(const CtColor& colour, const CtColor& pageText, const CtColor& pageBackground);

} // namespace CtTheme
