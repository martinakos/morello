/*
 * ct_icons.h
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

#include "ct_pixbuf.h"
#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <string>

// The icons of the program
namespace CtIcons {

// The set of the menus and the toolbar: "light", "dark" or empty for the first ones of CherryTree
void set_icon_set(const std::string& iconSet);
// Whether it is the light or the dark one, with icons of one colour
bool is_set_of_one_colour();

// One of the icons in one colour, for the tool strip: the one of the command, or the one that it shares with others.
// It has no pictures when there is none
QIcon line_icon(const std::string& command, const std::string& image, const QColor& colour, const QColor& checkedColour, const QColor& disabledColour);
bool  has_line_icon(const std::string& command, const std::string& image);

bool        exists(const std::string& name);
QIcon       icon(const std::string& name);
QPixmap     pixmap(const std::string& name, int size, qreal devicePixelRatio = 1.0);
CtPixbufPtr pixbuf(const std::string& name, int size);
// The file of the icon
std::string svg(const std::string& name);

// The one that the system shows for files with this name
QIcon file_icon(const std::string& filename);

} // namespace CtIcons
