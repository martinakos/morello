/*
 * ct_code_colours.h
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

#include "ct_string.h"
#include <map>
#include <string>
#include <vector>

// The languages and the colours of the command that highlights code
namespace CtCodeColours {

struct Language { std::string name; CtString label; };
// By label
const std::vector<Language>& languages();

struct Part {
    int start;
    int end;
    std::map<std::string, std::string> attributes; // of the document, such as weight and foreground
};
// The parts that look different from the rest of the code. dark is for a dark background.
// Empty when the language is not known
std::vector<Part> colour(const CtString& code, const std::string& language, bool dark);

} // namespace CtCodeColours
