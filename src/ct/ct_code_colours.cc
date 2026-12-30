/*
 * ct_code_colours.cc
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

#include "ct_code_colours.h"
#include "ct_const.h"
#include "abstracthighlighter.h"
#include "definition.h"
#include "format.h"
#include "repository.h"
#include "state.h"
#include "theme.h"
#include <QColor>
#include <algorithm>

namespace {

KSyntaxHighlighting::Repository& repository()
{
    static KSyntaxHighlighting::Repository repository;
    return repository;
}

// Writes down what the library finds
class Collector : public KSyntaxHighlighting::AbstractHighlighter
{
public:
    std::vector<CtCodeColours::Part> parts;

    void colour(const QString& code) {
        KSyntaxHighlighting::State state;
        const QStringView text{code};
        for (qsizetype start = 0; start <= text.size();) {
            qsizetype end = text.indexOf(QLatin1Char{'\n'}, start);
            if (end < 0) end = text.size();
            _lineStart = static_cast<int>(start);
            state = highlightLine(text.mid(start, end - start), state);
            start = end + 1;
        }
    }

protected:
    void applyFormat(const int offset, const int length, const KSyntaxHighlighting::Format& format) override {
        if (length <= 0) return;
        std::map<std::string, std::string> attributes;
        const KSyntaxHighlighting::Theme now = theme();
        if (format.hasTextColor(now)) attributes[CtConst::TAG_FOREGROUND] = format.textColor(now).name().toStdString();
        if (format.isBold(now)) attributes[CtConst::TAG_WEIGHT] = CtConst::TAG_PROP_VAL_HEAVY;
        if (format.isItalic(now)) attributes[CtConst::TAG_STYLE] = CtConst::TAG_PROP_VAL_ITALIC;
        if (format.isUnderline(now)) attributes[CtConst::TAG_UNDERLINE] = CtConst::TAG_PROP_VAL_SINGLE;
        if (attributes.empty()) return;
        const int start = _lineStart + offset;
        if (not parts.empty() and parts.back().end == start and parts.back().attributes == attributes) parts.back().end = start + length;
        else parts.push_back({start, start + length, std::move(attributes)});
    }
private:
    int _lineStart{0};
};

} // namespace

const std::vector<CtCodeColours::Language>& CtCodeColours::languages()
{
    static const std::vector<Language> languages = []() {
        std::vector<Language> all;
        for (const KSyntaxHighlighting::Definition& definition : repository().definitions()) {
            if (not definition.isHidden() and QLatin1String{"None"} != definition.name()) all.push_back({definition.name().toStdString(), CtString{definition.translatedName()}});
        }
        std::sort(all.begin(), all.end(), [](const Language& a, const Language& b) { return QString::compare(a.label, b.label, Qt::CaseInsensitive) < 0; });
        return all;
    }();
    return languages;
}

std::vector<CtCodeColours::Part> CtCodeColours::colour(const CtString& code, const std::string& language, const bool dark)
{
    const KSyntaxHighlighting::Definition definition = repository().definitionForName(QString::fromStdString(language));
    if (not definition.isValid()) return {};
    Collector collector;
    collector.setDefinition(definition);
    collector.setTheme(repository().defaultTheme(dark ? KSyntaxHighlighting::Repository::DarkTheme : KSyntaxHighlighting::Repository::LightTheme));
    collector.colour(code);
    return std::move(collector.parts);
}
