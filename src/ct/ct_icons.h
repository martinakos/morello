/*
 * ct_icons.h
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

#include "ct_pixbuf.h"
#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <string>

// The icons of the program
namespace CtIcons {

// The set of the menus: for a light background or for a dark one
void set_dark(bool isDark);

// One of the icons in one colour: the one of the command, or the one that it shares with others.
// It has no pictures when there is none
QIcon line_icon(const std::string& command, const std::string& image, const QColor& colour, const QColor& checkedColour, const QColor& disabledColour);
bool  has_line_icon(const std::string& command, const std::string& image);

// The one of the menus, the lists of commands and the windows: a line icon in the colour of the text. Two have
// a colour, to be noticed: the red bin of what deletes, and the blue shield of the protected areas
QIcon   command_icon(const std::string& image, const std::string& command = "");
QPixmap command_pixmap(const std::string& image, int size, qreal devicePixelRatio = 1.0);

// ---- the ones that have their own colours, such as the ones of the nodes
bool        exists(const std::string& name);
QIcon       icon(const std::string& name);
QPixmap     pixmap(const std::string& name, int size, qreal devicePixelRatio = 1.0);
CtPixbufPtr pixbuf(const std::string& name, int size);
// What is exported has the ones for a light background
CtPixbufPtr export_pixbuf(const std::string& name, int size);
std::string export_svg(const std::string& name);

// The one that the system shows for files with this name
QIcon file_icon(const std::string& filename);

} // namespace CtIcons
