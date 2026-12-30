/*
 * ct_key_file.h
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
#include <optional>
#include <string>
#include <utility>
#include <vector>

// A file of [groups] with key=value lines, in the format of GKeyFile: config.cfg can be
// copied between CherryTree and Morello. QSettings writes text in another way
class CtKeyFile
{
public:
    bool load_from_file(const std::string& filepath);
    void load_from_data(const std::string& data);
    bool save_to_file(const std::string& filepath) const;
    std::string to_data() const;

    bool has_key(const std::string& group, const std::string& key) const { return find_value(group, key) != nullptr; }
    std::vector<std::string> get_keys(const std::string& group) const;

    // nothing when the key is missing or its value has another type
    std::optional<std::string> get_value(const std::string& group, const std::string& key) const;
    std::optional<std::string> get_string(const std::string& group, const std::string& key) const;
    std::optional<bool> get_boolean(const std::string& group, const std::string& key) const;
    std::optional<int> get_integer(const std::string& group, const std::string& key) const;
    std::optional<double> get_double(const std::string& group, const std::string& key) const;

    void set_value(const std::string& group, const std::string& key, const std::string& value);
    void set_string(const std::string& group, const std::string& key, const std::string& value);
    void set_boolean(const std::string& group, const std::string& key, bool value) { set_value(group, key, value ? "true" : "false"); }
    void set_integer(const std::string& group, const std::string& key, int value) { set_value(group, key, std::to_string(value)); }
    void set_double(const std::string& group, const std::string& key, double value);
    // A line for the person that reads the file. Loading does not keep them
    void add_comment(const std::string& group, const std::string& text);

private:
    struct Group {
        std::string name;
        // a comment is a key that starts with #
        std::vector<std::pair<std::string, std::string>> entries;
    };
    const std::string* find_value(const std::string& group, const std::string& key) const;

    std::vector<Group> _groups;
};
