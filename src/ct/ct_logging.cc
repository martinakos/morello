/*
 * ct_logging.cc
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

#include "ct_logging.h"
#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QLocale>
#include <algorithm>
#include <atomic>
#include <cstdio>

namespace {

struct FormatSpec
{
    char fill{' '};
    char align{0};
    bool plus{false};
    bool alt{false};
    bool zero{false};
    int  width{0};
    int  precision{-1};
    char type{0};
};

FormatSpec parse_spec(const std::string_view spec)
{
    FormatSpec f;
    size_t i{0};
    auto is_align = [](const char c) { return '<' == c or '>' == c or '^' == c; };
    if (spec.size() > 1 and is_align(spec[1])) { f.fill = spec[0]; f.align = spec[1]; i = 2; }
    else if (not spec.empty() and is_align(spec[0])) { f.align = spec[0]; i = 1; }
    if (i < spec.size() and ('+' == spec[i] or '-' == spec[i])) f.plus = '+' == spec[i++];
    if (i < spec.size() and '#' == spec[i]) { f.alt = true; ++i; }
    if (i < spec.size() and '0' == spec[i]) { f.zero = true; ++i; }
    while (i < spec.size() and std::isdigit(static_cast<unsigned char>(spec[i]))) f.width = f.width * 10 + (spec[i++] - '0');
    if (i < spec.size() and '.' == spec[i]) {
        ++i;
        f.precision = 0;
        while (i < spec.size() and std::isdigit(static_cast<unsigned char>(spec[i]))) f.precision = f.precision * 10 + (spec[i++] - '0');
    }
    if (i < spec.size()) f.type = spec[i];
    return f;
}

std::string uint_to_str(uint64_t v, const char type, const bool alt)
{
    const unsigned base = ('x' == type or 'X' == type or 'p' == type) ? 16 : 'b' == type ? 2 : 'o' == type ? 8 : 10;
    const char* const digits = 'X' == type ? "0123456789ABCDEF" : "0123456789abcdef";
    std::string out;
    do { out.insert(out.begin(), digits[v % base]); v /= base; } while (v);
    if (alt or 'p' == type) { if (16 == base) out = "0x" + out; else if (2 == base) out = "0b" + out; }
    return out;
}

std::string double_to_str(const double d, const FormatSpec& f)
{
    const char type = f.type ? f.type : 'g';
    // QByteArray::number always writes a dot, whatever the language of the system is
    if (not f.type and f.precision < 0) return QByteArray::number(d, 'g', QLocale::FloatingPointShortest).toStdString();
    return QByteArray::number(d, type, f.precision < 0 ? 6 : f.precision).toStdString();
}

std::string arg_to_str(const CtFormatArg& a, const FormatSpec& f)
{
    using Kind = CtFormatArg::Kind;
    std::string out;
    bool numeric{true};
    switch (a.kind) {
        case Kind::Int:
            if ('c' == f.type) { out = std::string(1u, static_cast<char>(a.i)); numeric = false; break; }
            if (f.type and std::string_view{"eEfFgG"}.find(f.type) != std::string_view::npos) { out = double_to_str(static_cast<double>(a.i), f); break; }
            out = uint_to_str(a.i < 0 ? 0u - static_cast<uint64_t>(a.i) : static_cast<uint64_t>(a.i), f.type, f.alt);
            if (a.i < 0) out = "-" + out; else if (f.plus) out = "+" + out;
            break;
        case Kind::UInt: out = uint_to_str(a.u, f.type, f.alt); break;
        case Kind::Double: out = double_to_str(a.d, f); if (f.plus and a.d >= 0) out = "+" + out; break;
        case Kind::Bool: out = 'd' == f.type ? (a.i ? "1" : "0") : (a.i ? "true" : "false"); numeric = false; break;
        case Kind::Pointer: out = uint_to_str(a.u, 'p', true); break;
        case Kind::Char:
            if ('d' == f.type or 'x' == f.type) { out = uint_to_str(static_cast<unsigned char>(a.i), f.type, f.alt); break; }
            [[fallthrough]];
        case Kind::String:
            out = a.s;
            if (f.precision >= 0 and out.size() > static_cast<size_t>(f.precision)) out.resize(static_cast<size_t>(f.precision));
            numeric = false;
            break;
    }
    const int len = QString::fromStdString(out).size();
    if (f.width > len) {
        const size_t pad = static_cast<size_t>(f.width - len);
        if (f.zero and numeric and not f.align) {
            size_t at{0};
            if (not out.empty() and ('-' == out[0] or '+' == out[0])) at = 1;
            if (out.size() > at + 1 and '0' == out[at] and 'x' == out[at + 1]) at += 2;
            out.insert(at, std::string(pad, '0'));
        }
        else {
            const char align = f.align ? f.align : (numeric ? '>' : '<');
            const size_t left = '>' == align ? pad : '^' == align ? pad / 2 : 0;
            out = std::string(left, f.fill) + out + std::string(pad - left, f.fill);
        }
    }
    return out;
}

std::atomic<ctlog::Level> g_level{ctlog::Level::info};
std::atomic<ctlog::Level> g_fileLevel{ctlog::Level::off}; // off without a file
QMutex g_mutex;
std::unique_ptr<QFile> g_file;
const qint64 MAX_LOG_FILE_SIZE{5 * 1024 * 1024};

} // namespace

std::string ct_vformat(const std::string_view format, const std::vector<CtFormatArg>& args)
{
    std::string out;
    out.reserve(format.size() + args.size() * 8);
    size_t next{0};
    for (size_t i = 0; i < format.size(); ++i) {
        const char c = format[i];
        if (('{' == c or '}' == c) and i + 1 < format.size() and format[i + 1] == c) { out += c; ++i; continue; }
        if ('{' != c) { out += c; continue; }
        const size_t end = format.find('}', i);
        if (std::string_view::npos == end) { out += format.substr(i); break; }
        std::string_view field = format.substr(i + 1, end - i - 1);
        std::string_view spec;
        if (const size_t colon = field.find(':'); colon != std::string_view::npos) {
            spec = field.substr(colon + 1);
            field = field.substr(0, colon);
        }
        size_t idx = next;
        if (field.empty()) ++next;
        else idx = static_cast<size_t>(std::strtoul(std::string{field}.c_str(), nullptr, 10));
        if (idx < args.size()) out += arg_to_str(args[idx], parse_spec(spec));
        else out += format.substr(i, end - i + 1);
        i = end;
    }
    return out;
}

namespace ctlog {

const char* level_to_str(const Level level)
{
    switch (level) {
        case Level::trace:    return "trace";
        case Level::debug:    return "debug";
        case Level::info:     return "info";
        case Level::warn:     return "warning";
        case Level::err:      return "error";
        case Level::critical: return "critical";
        case Level::off:      break;
    }
    return "off";
}

void set_level(const Level level) { g_level = level; }
bool should_log(const Level level) { return Level::off != level and level >= std::min(g_level.load(), g_fileLevel.load()); }

void set_file(const std::string& filepath, const Level level/*= Level::trace*/)
{
    const QMutexLocker lock{&g_mutex};
    g_file.reset();
    g_fileLevel = Level::off;
    if (filepath.empty()) return;
    const QString name = QString::fromStdString(filepath);
    if (QFile::exists(name) and QFile{name}.size() > MAX_LOG_FILE_SIZE) {
        QFile::remove(name + ".1");
        QFile::rename(name, name + ".1");
    }
    auto file = std::make_unique<QFile>(name);
    if (not file->open(QIODevice::WriteOnly | QIODevice::Append)) return;
    g_file = std::move(file);
    g_fileLevel = level;
}

void write(const Level level, const std::string& message)
{
    const std::string line = "[" + QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz").toStdString() + "] [" + level_to_str(level) + "] " + message + "\n";
    const QMutexLocker lock{&g_mutex};
    if (level >= g_level.load()) std::fputs(line.c_str(), stderr); // the standard output is for the answers to a command line
    if (g_file and level >= g_fileLevel.load()) {
        g_file->write(line.c_str(), static_cast<qint64>(line.size()));
        g_file->flush();
    }
}

} // namespace ctlog
