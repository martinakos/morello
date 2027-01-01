/*
 * ct_key_file.cc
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

#include "ct_key_file.h"
#include "ct_filesystem.h"
#include <QByteArray>
#include <cstring>

bool CtKeyFile::load_from_file(const std::string& filepath)
{
    if (not fs::is_regular_file(filepath)) return false;
    try {
        load_from_data(fs::file_get_contents(filepath));
        return true;
    }
    catch (const CtError& e) {
        ctlog::error("{}: {}", __FUNCTION__, e.what());
        return false;
    }
}

void CtKeyFile::load_from_data(const std::string& data)
{
    _groups.clear();
    size_t start{0};
    while (start < data.size()) {
        size_t end = data.find('\n', start);
        if (std::string::npos == end) end = data.size();
        std::string line = data.substr(start, end - start);
        start = end + 1;
        if (not line.empty() and '\r' == line.back()) line.pop_back();
        const size_t first = line.find_first_not_of(" \t");
        if (std::string::npos == first or '#' == line[first]) continue;
        if ('[' == line[first]) {
            const size_t close = line.find(']', first);
            if (std::string::npos == close) continue;
            _groups.push_back(Group{line.substr(first + 1, close - first - 1), {}});
            continue;
        }
        const size_t equal = line.find('=', first);
        if (std::string::npos == equal or equal == first or _groups.empty()) continue;
        std::string key = line.substr(first, equal - first);
        key.erase(key.find_last_not_of(" \t") + 1);
        const size_t valueStart = line.find_first_not_of(" \t", equal + 1);
        set_value(_groups.back().name, key, std::string::npos == valueStart ? "" : line.substr(valueStart));
    }
}

std::string CtKeyFile::to_data() const
{
    std::string data;
    for (const Group& group : _groups) {
        if (not data.empty()) data += '\n';
        data += "[" + group.name + "]\n";
        for (const auto& [key, value] : group.entries) data += '#' == key.front() ? key + "\n" : key + "=" + value + "\n";
    }
    return data;
}

bool CtKeyFile::save_to_file(const std::string& filepath) const
{
    return fs::file_set_contents(filepath, to_data());
}

const std::string* CtKeyFile::find_value(const std::string& groupName, const std::string& key) const
{
    for (const Group& group : _groups) {
        if (group.name != groupName) continue;
        for (const auto& entry : group.entries) {
            if (entry.first == key) return &entry.second;
        }
    }
    return nullptr;
}

std::vector<std::string> CtKeyFile::get_keys(const std::string& groupName) const
{
    std::vector<std::string> keys;
    for (const Group& group : _groups) {
        if (group.name != groupName) continue;
        for (const auto& entry : group.entries) {
            if ('#' != entry.first.front()) keys.push_back(entry.first);
        }
    }
    return keys;
}

std::optional<std::string> CtKeyFile::get_value(const std::string& group, const std::string& key) const
{
    if (const std::string* pValue = find_value(group, key)) return *pValue;
    return std::nullopt;
}

std::optional<std::string> CtKeyFile::get_string(const std::string& group, const std::string& key) const
{
    const std::string* pValue = find_value(group, key);
    if (not pValue) return std::nullopt;
    std::string text;
    for (size_t i = 0; i < pValue->size(); ++i) {
        const char c = (*pValue)[i];
        if ('\\' != c or i + 1 == pValue->size()) {
            text += c;
            continue;
        }
        const char escaped = (*pValue)[++i];
        switch (escaped) {
            case 's': text += ' '; break;
            case 'n': text += '\n'; break;
            case 't': text += '\t'; break;
            case 'r': text += '\r'; break;
            case '\\': text += '\\'; break;
            default: text += c; text += escaped; break;
        }
    }
    return text;
}

std::optional<bool> CtKeyFile::get_boolean(const std::string& group, const std::string& key) const
{
    const std::string* pValue = find_value(group, key);
    if (not pValue) return std::nullopt;
    if ("true" == *pValue or "1" == *pValue) return true;
    if ("false" == *pValue or "0" == *pValue) return false;
    return std::nullopt;
}

std::optional<int> CtKeyFile::get_integer(const std::string& group, const std::string& key) const
{
    const std::string* pValue = find_value(group, key);
    if (not pValue) return std::nullopt;
    bool ok{false};
    const int value = QByteArray::fromStdString(*pValue).trimmed().toInt(&ok);
    return ok ? std::optional<int>{value} : std::nullopt;
}

std::optional<double> CtKeyFile::get_double(const std::string& group, const std::string& key) const
{
    const std::string* pValue = find_value(group, key);
    if (not pValue) return std::nullopt;
    bool ok{false};
    const double value = QByteArray::fromStdString(*pValue).trimmed().toDouble(&ok); // not affected by the locale
    return ok ? std::optional<double>{value} : std::nullopt;
}

void CtKeyFile::set_value(const std::string& groupName, const std::string& key, const std::string& value)
{
    Group* pGroup{nullptr};
    for (Group& group : _groups) {
        if (group.name == groupName) pGroup = &group;
    }
    if (not pGroup) {
        _groups.push_back(Group{groupName, {}});
        pGroup = &_groups.back();
    }
    for (auto& entry : pGroup->entries) {
        if (entry.first == key) {
            entry.second = value;
            return;
        }
    }
    pGroup->entries.emplace_back(key, value);
}

void CtKeyFile::add_comment(const std::string& groupName, const std::string& text)
{
    for (Group& group : _groups) {
        if (group.name != groupName) continue;
        group.entries.emplace_back("#" + text, "");
        return;
    }
    _groups.push_back(Group{groupName, {{"#" + text, ""}}});
}

void CtKeyFile::set_string(const std::string& group, const std::string& key, const std::string& text)
{
    std::string value;
    bool leading{true};
    for (const char c : text) {
        const bool isSpace = ' ' == c or '\t' == c;
        switch (c) {
            case ' ': value += leading ? "\\s" : " "; break;
            case '\t': value += leading ? "\\t" : "\t"; break;
            case '\n': value += "\\n"; break;
            case '\r': value += "\\r"; break;
            case '\\': value += "\\\\"; break;
            default: value += c; break;
        }
        if (not isSpace) leading = false;
    }
    set_value(group, key, value);
}

void CtKeyFile::set_double(const std::string& group, const std::string& key, const double value)
{
    set_value(group, key, QByteArray::number(value, 'g', 17).toStdString());
}
