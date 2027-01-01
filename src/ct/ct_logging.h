/*
 * ct_logging.h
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

#include "ct_string.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// One argument of ct_format()
struct CtFormatArg
{
    enum class Kind { Int, UInt, Double, String, Char, Bool, Pointer };
    Kind        kind{Kind::String};
    int64_t     i{0};
    uint64_t    u{0};
    double      d{0.0};
    std::string s;

    CtFormatArg(const bool v) : kind{Kind::Bool}, i{v} {}
    CtFormatArg(const char v) : kind{Kind::Char}, i{v}, s(1u, v) {}
    template<class T, std::enable_if_t<std::is_integral_v<T> and std::is_signed_v<T>, int> = 0>
    CtFormatArg(const T v) : kind{Kind::Int}, i{static_cast<int64_t>(v)} {}
    template<class T, std::enable_if_t<std::is_integral_v<T> and not std::is_signed_v<T>, int> = 0>
    CtFormatArg(const T v) : kind{Kind::UInt}, u{static_cast<uint64_t>(v)} {}
    CtFormatArg(const float v) : kind{Kind::Double}, d{v} {}
    CtFormatArg(const double v) : kind{Kind::Double}, d{v} {}
    CtFormatArg(const char* v) : s{v ? v : "(null)"} {}
    CtFormatArg(const std::string& v) : s{v} {}
    CtFormatArg(const std::string_view v) : s{v} {}
    CtFormatArg(const QString& v) : s{v.toStdString()} {}
    CtFormatArg(const CtString& v) : s{v.raw()} {}
    CtFormatArg(const CtCStr& v) : s{static_cast<const char*>(v)} {}
    CtFormatArg(const void* v) : kind{Kind::Pointer}, u{reinterpret_cast<uintptr_t>(v)} {}
};

std::string ct_vformat(std::string_view format, const std::vector<CtFormatArg>& args);

// "{}" style formatting: {}, {1}, {:>8}, {:02x}, {:.2f}
template<class ...Args>
std::string ct_format(const std::string_view format, const Args&... args)
{
    return ct_vformat(format, std::vector<CtFormatArg>{CtFormatArg(args)...});
}

namespace ctlog {

enum class Level { trace, debug, info, warn, err, critical, off };

const char* level_to_str(const Level level);
void set_level(const Level level); // of the error output
bool should_log(const Level level);
// The messages from this level on also go to this file, which is limited in size, whatever set_level says. Empty: no file
void set_file(const std::string& filepath, const Level level = Level::trace);
void write(const Level level, const std::string& message);

template<class ...Args> void log(const Level level, const std::string_view f, const Args&... args)
{
    if (should_log(level)) write(level, ct_format(f, args...));
}
template<class ...Args> void trace(const std::string_view f, const Args&... args) { log(Level::trace, f, args...); }
template<class ...Args> void debug(const std::string_view f, const Args&... args) { log(Level::debug, f, args...); }
template<class ...Args> void info(const std::string_view f, const Args&... args) { log(Level::info, f, args...); }
template<class ...Args> void warn(const std::string_view f, const Args&... args) { log(Level::warn, f, args...); }
template<class ...Args> void error(const std::string_view f, const Args&... args) { log(Level::err, f, args...); }
template<class ...Args> void critical(const std::string_view f, const Args&... args) { log(Level::critical, f, args...); }
// Text that is not a format
inline void debug(const std::string& m) { if (should_log(Level::debug)) write(Level::debug, m); }
inline void info(const std::string& m) { if (should_log(Level::info)) write(Level::info, m); }
inline void warn(const std::string& m) { if (should_log(Level::warn)) write(Level::warn, m); }
inline void error(const std::string& m) { if (should_log(Level::err)) write(Level::err, m); }

} // namespace ctlog
