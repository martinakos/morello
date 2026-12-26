/*
 * ct_base.h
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

#include "ct_string.h"
#include <QRegularExpression>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

// Microseconds since some moment in the past. It never goes back
int64_t ct_monotonic_usec();

// Errors of files and external programs
class CtError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

namespace CtBase64 {
std::string encode(const std::string& data);
std::string decode(const std::string& text);
} // namespace CtBase64

// Result of CtRegex::match(). Positions are QString positions
class CtMatchInfo
{
public:
    bool matches() const { return _match.hasMatch(); }
    explicit operator bool() const { return matches(); }
    // Go to the next match in the same text
    bool next();
    int get_match_count() const { return matches() ? _match.lastCapturedIndex() + 1 : 0; }
    CtString fetch(const int group) const { return _match.captured(group); }
    std::vector<CtString> fetch_all() const;
    bool fetch_pos(const int group, int& start, int& end) const;
private:
    friend class CtRegex;
    QRegularExpressionMatchIterator _iter;
    QRegularExpressionMatch         _match;
};

class CtRegex;
using CtRegexPtr = std::shared_ptr<CtRegex>;

class CtRegex
{
public:
    enum Flags { NONE = 0, CASELESS = 1, DOTALL = 2, MULTILINE = 4 };
    // Throws CtError when the pattern is not valid
    static CtRegexPtr create(const CtString& pattern, const int flags = NONE);
    static CtString escape_string(const CtString& text);
    bool match(const CtString& text) const { return _re.match(text).hasMatch(); }
    bool match(const CtString& text, CtMatchInfo& info) const { return match(text, 0, info); }
    bool match(const CtString& text, const int start_position, CtMatchInfo& info) const;
    // "\\1" in the replacement is the first group
    CtString replace(const CtString& text, const CtString& replacement) const;
    // The text of the groups is also in the result
    std::vector<CtString> split(const CtString& text) const;
    const QRegularExpression& re() const { return _re; }
private:
    explicit CtRegex(QRegularExpression re) : _re{std::move(re)} {}
    QRegularExpression _re;
};

// Red, green, blue and alpha from 0 to 1
class CtColor
{
public:
    CtColor() = default;
    explicit CtColor(const CtString& text) { set(text); }
    CtColor(const double r, const double g, const double b, const double a = 1.0) : _r{r}, _g{g}, _b{b}, _a{a} {}
    // "#rgb", "#rrggbb", "#rrrrggggbbbb", "rgb(1,2,3)", "rgba(1,2,3,0.5)" or a colour name
    bool set(const CtString& text);
    void set_rgba(const double r, const double g, const double b, const double a = 1.0) { _r = r; _g = g; _b = b; _a = a; }
    void set_red(const double v) { _r = v; }
    void set_green(const double v) { _g = v; }
    void set_blue(const double v) { _b = v; }
    void set_alpha(const double v) { _a = v; }
    double get_red() const { return _r; }
    double get_green() const { return _g; }
    double get_blue() const { return _b; }
    double get_alpha() const { return _a; }
    uint16_t get_red_u() const { return _u(_r); }
    uint16_t get_green_u() const { return _u(_g); }
    uint16_t get_blue_u() const { return _u(_b); }
    // "rgb(1,2,3)" or "rgba(1,2,3,0.5)"
    CtString to_string() const;
    friend bool operator==(const CtColor& a, const CtColor& b) { return a._r == b._r and a._g == b._g and a._b == b._b and a._a == b._a; }
    friend bool operator!=(const CtColor& a, const CtColor& b) { return not (a == b); }
private:
    static uint16_t _u(const double v) { return static_cast<uint16_t>(v * 65535.0); }
    double _r{0.0}, _g{0.0}, _b{0.0}, _a{1.0};
};
