/*
 * ct_theme.cc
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

#include "ct_theme.h"
#include "ct_misc_utils.h"
#include <algorithm>
#include <cmath>

const std::vector<CtTheme::Entry>& CtTheme::entries()
{
    static const std::vector<Entry> entries{
        {CtThemeColour::PageText,               "page_text",                "#000000", "#e8e2e4"},
        {CtThemeColour::PageBackground,         "page_background",          "#ffffff", "#1e1b1c"},
        {CtThemeColour::PageSelectedText,       "page_selected_text",       "#ffffff", "#ffffff"},
        {CtThemeColour::PageSelectedBackground, "page_selected_background", "#0088ff", "#2b62a0"},
        {CtThemeColour::TreeText,               "tree_text",                "#231c1f", "#e8e2e4"},
        {CtThemeColour::TreeBackground,         "tree_background",          "#f7f5f6", "#252123"},
        {CtThemeColour::TreeSelectedText,       "tree_selected_text",       "#231c1f", "#ffffff"},
        {CtThemeColour::TreeSelectedBackground, "tree_selected_background", "#f6e1e7", "#5a2c3b"},
        {CtThemeColour::LinkWeb,                "link_web",                 "#0089ff", "#6cb6ff"},
        {CtThemeColour::LinkNode,               "link_node",                "#078307", "#6fcf77"},
        {CtThemeColour::LinkFile,               "link_file",                "#8b6914", "#dcb35c"},
        {CtThemeColour::LinkFolder,             "link_folder",              "#7f7f7f", "#a9a1a4"},
        {CtThemeColour::Text,                   "text",                     "#231c1f", "#e8e2e4"},
        {CtThemeColour::QuietText,              "quiet_text",               "#695e63", "#b5aaaf"},
        {CtThemeColour::Accent,                 "accent",                   "#8e1537", "#f28ca6"},
        {CtThemeColour::TextOnAccent,           "text_on_accent",           "#ffffff", "#2a0c16"},
        {CtThemeColour::WindowBackground,       "window_background",        "#fbfafa", "#2a2628"},
        {CtThemeColour::TabsBackground,         "tabs_background",          "#ebe8e9", "#322d30"},
        {CtThemeColour::PanelBackground,        "panel_background",         "#f7f5f6", "#252123"},
        {CtThemeColour::FieldBackground,        "field_background",         "#ffffff", "#2f2a2d"},
        {CtThemeColour::FieldBorder,            "field_border",             "#cfc7ca", "#5b5156"},
        {CtThemeColour::Line,                   "line",                     "#e4dfe1", "#40383c"},
        {CtThemeColour::Selection,              "selection",                "#f6e1e7", "#5a2c3b"},
        {CtThemeColour::Hover,                  "hover",                    "#ece7e9", "#40393d"},
    };
    return entries;
}

const CtTheme::Entry& CtTheme::entry(const CtThemeColour colour)
{
    const std::vector<Entry>& all = entries();
    return *std::find_if(all.begin(), all.end(), [colour](const Entry& entry) { return entry.colour == colour; });
}

namespace {

double lightness(const CtColor& c)
{
    return (std::max({c.get_red(), c.get_green(), c.get_blue()}) + std::min({c.get_red(), c.get_green(), c.get_blue()})) / 2.0;
}

} // namespace

CtColor CtTheme::turned(const CtColor& colour, const CtColor& pageText, const CtColor& pageBackground)
{
    const double move = 1.0 - 2.0 * lightness(colour);
    // white becomes the background of the page, and black its text
    const auto f_part = [move](const double part, const double text, const double background) {
        return background + (text - background) * std::clamp(part + move, 0.0, 1.0);
    };
    return CtColor{f_part(colour.get_red(), pageText.get_red(), pageBackground.get_red()),
                   f_part(colour.get_green(), pageText.get_green(), pageBackground.get_green()),
                   f_part(colour.get_blue(), pageText.get_blue(), pageBackground.get_blue()), colour.get_alpha()};
}

CtColor CtTheme::on_dark_surface(const CtColor& colour, const CtColor& pageText, const CtColor& pageBackground)
{
    constexpr double LUMINANCE_MAX{0.07}; // the text of the page can be read on it
    CtColor surface = lightness(colour) > 0.5 ? turned(colour, pageText, pageBackground) : colour;
    // yellow is as light as white for the eye
    while (CtRgbUtil::get_relative_luminance(surface) > LUMINANCE_MAX) {
        surface.set_rgba(surface.get_red() * 0.95, surface.get_green() * 0.95, surface.get_blue() * 0.95, surface.get_alpha());
    }
    return surface;
}

CtColor CtTheme::on_dark_ink(const CtColor& colour, const CtColor& pageText, const CtColor& pageBackground, const CtColor& behind)
{
    constexpr double CONTRAST_MIN{4.5};
    if (CtRgbUtil::get_contrast_ratio(colour, behind) >= CONTRAST_MIN) return colour;
    return CtRgbUtil::ensure_contrast(lightness(colour) < 0.5 ? turned(colour, pageText, pageBackground) : colour, behind, CONTRAST_MIN);
}
