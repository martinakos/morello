/*
 * ct_base.cc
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

#include "ct_base.h"
#include "ct_i18n.h"
#include "ct_logging.h"
#include <QByteArray>
#include <QCoreApplication>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_map>

int64_t ct_monotonic_usec()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

CtString _(const char* text)
{
    // an empty text is the header of the translation files
    return text and *text ? CtString{QCoreApplication::translate("", text)} : CtString{};
}

std::string CtBase64::encode(const std::string& data)
{
    return QByteArray::fromRawData(data.data(), static_cast<qsizetype>(data.size())).toBase64().toStdString();
}

std::string CtBase64::decode(const std::string& text)
{
    return QByteArray::fromBase64(QByteArray::fromRawData(text.data(), static_cast<qsizetype>(text.size()))).toStdString();
}

bool CtMatchInfo::next()
{
    if (not _iter.hasNext()) {
        _match = QRegularExpressionMatch{};
        return false;
    }
    _match = _iter.next();
    return true;
}

std::vector<CtString> CtMatchInfo::fetch_all() const
{
    std::vector<CtString> ret;
    for (int i = 0; i < get_match_count(); ++i) ret.push_back(fetch(i));
    return ret;
}

bool CtMatchInfo::fetch_pos(const int group, int& start, int& end) const
{
    if (not matches() or group >= get_match_count()) return false;
    start = static_cast<int>(_match.capturedStart(group));
    end = static_cast<int>(_match.capturedEnd(group));
    return true;
}

CtRegexPtr CtRegex::create(const CtString& pattern, const int flags)
{
    QRegularExpression::PatternOptions options{QRegularExpression::UseUnicodePropertiesOption};
    if (flags & CASELESS) options |= QRegularExpression::CaseInsensitiveOption;
    if (flags & DOTALL) options |= QRegularExpression::DotMatchesEverythingOption;
    if (flags & MULTILINE) options |= QRegularExpression::MultilineOption;
    QRegularExpression re{pattern, options};
    if (not re.isValid()) {
        throw CtError{re.errorString().toStdString() + " (" + std::to_string(re.patternErrorOffset()) + ")"};
    }
    return CtRegexPtr{new CtRegex{std::move(re)}};
}

CtString CtRegex::escape_string(const CtString& text)
{
    CtString ret;
    for (const char32_t c : text) {
        if (0 == c) { ret += "\\0"; continue; }
        if (c < 0x80 and CtString{"\\|()[]{}^$*+?.#-"}.find(c) != CtString::npos) ret += '\\';
        static_cast<QString&>(ret).append(QChar{static_cast<char16_t>(c)});
    }
    return ret;
}

bool CtRegex::match(const CtString& text, const int start_position, CtMatchInfo& info) const
{
    info._iter = _re.globalMatch(text, start_position);
    return info.next();
}

CtString CtRegex::replace(const CtString& text, const CtString& replacement) const
{
    QString ret{text};
    ret.replace(_re, replacement);
    return ret;
}

std::vector<CtString> CtRegex::split(const CtString& text) const
{
    std::vector<CtString> ret;
    if (text.empty()) return ret;
    qsizetype last{0};
    auto iter = _re.globalMatch(text);
    while (iter.hasNext()) {
        const QRegularExpressionMatch m = iter.next();
        if (0 == m.capturedLength()) continue;
        ret.push_back(text.mid(last, m.capturedStart() - last));
        for (int i = 1; i <= m.lastCapturedIndex(); ++i) ret.push_back(m.captured(i));
        last = m.capturedEnd();
    }
    ret.push_back(text.mid(last));
    return ret;
}

bool CtColor::set(const CtString& text)
{
    // the names of CSS that are used in documents and settings
    static const std::unordered_map<std::string, const char*> names{
        {"black", "#000000"}, {"white", "#ffffff"}, {"red", "#ff0000"}, {"green", "#008000"}, {"blue", "#0000ff"},
        {"yellow", "#ffff00"}, {"orange", "#ffa500"}, {"purple", "#800080"}, {"gray", "#808080"}, {"grey", "#808080"},
        {"cyan", "#00ffff"}, {"aqua", "#00ffff"}, {"magenta", "#ff00ff"}, {"fuchsia", "#ff00ff"}, {"lime", "#00ff00"},
        {"maroon", "#800000"}, {"navy", "#000080"}, {"olive", "#808000"}, {"silver", "#c0c0c0"}, {"teal", "#008080"},
        {"brown", "#a52a2a"}, {"pink", "#ffc0cb"}, {"gold", "#ffd700"}, {"violet", "#ee82ee"}, {"indigo", "#4b0082"},
        {"darkblue", "#00008b"}, {"darkgreen", "#006400"}, {"darkred", "#8b0000"}, {"lightblue", "#add8e6"},
        {"lightgreen", "#90ee90"}, {"lightyellow", "#ffffe0"}, {"lightgray", "#d3d3d3"}, {"lightgrey", "#d3d3d3"},
        {"darkgray", "#a9a9a9"}, {"darkgrey", "#a9a9a9"}, {"beige", "#f5f5dc"}, {"coral", "#ff7f50"}, {"crimson", "#dc143c"},
        {"khaki", "#f0e68c"}, {"lavender", "#e6e6fa"}, {"salmon", "#fa8072"}, {"tan", "#d2b48c"}, {"tomato", "#ff6347"},
        {"turquoise", "#40e0d0"}, {"wheat", "#f5deb3"},
    };
    const QString in = text.trimmed().toLower();
    if (const auto it = names.find(in.toStdString()); it != names.end()) return set(it->second);
    if ("transparent" == in) { set_rgba(0, 0, 0, 0); return true; }
    if (in.startsWith('#')) {
        const QString hex = in.mid(1);
        const int digits = static_cast<int>(hex.size()) / 3;
        const bool has_alpha = 4 == hex.size() or 8 == hex.size() or 16 == hex.size();
        const int n = has_alpha ? static_cast<int>(hex.size()) / 4 : digits;
        if (0 == n or (not has_alpha and hex.size() != digits * 3) or n > 4) return false;
        double v[4]{0, 0, 0, 1.0};
        for (int i = 0; i < (has_alpha ? 4 : 3); ++i) {
            bool ok{false};
            const uint value = hex.mid(i * n, n).toUInt(&ok, 16);
            if (not ok) return false;
            v[i] = value / static_cast<double>((1u << (4 * n)) - 1u);
        }
        set_rgba(v[0], v[1], v[2], v[3]);
        return true;
    }
    if (in.startsWith("rgb")) {
        const int open = static_cast<int>(in.indexOf('(')), close = static_cast<int>(in.indexOf(')'));
        if (open < 0 or close < open) return false;
        const QStringList parts = in.mid(open + 1, close - open - 1).split(',');
        if (parts.size() < 3) return false;
        double v[4]{0, 0, 0, 1.0};
        for (int i = 0; i < std::min(4, static_cast<int>(parts.size())); ++i) {
            QString part = parts.at(i).trimmed();
            const bool percent = part.endsWith('%');
            if (percent) part.chop(1);
            bool ok{false};
            const double value = part.toDouble(&ok);
            if (not ok) return false;
            v[i] = std::clamp(percent ? value / 100.0 : 3 == i ? value : value / 255.0, 0.0, 1.0);
        }
        set_rgba(v[0], v[1], v[2], v[3]);
        return true;
    }
    return false;
}

CtString CtColor::to_string() const
{
    auto u8 = [](const double v) { return static_cast<int>(0.5 + std::clamp(v, 0.0, 1.0) * 255.0); };
    if (_a > 0.999) return ct_format("rgb({},{},{})", u8(_r), u8(_g), u8(_b));
    return ct_format("rgba({},{},{},{})", u8(_r), u8(_g), u8(_b), _a);
}
