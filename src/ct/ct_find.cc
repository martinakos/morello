/*
 * ct_find.cc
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

#include "ct_find.h"
#include "ct_base.h"
#include "ct_const.h"
#include "ct_misc_utils.h"
#include <QHash>
#include <algorithm>
#include <tuple>

namespace {

constexpr QChar OBJECT_CHAR{0xFFFC};
constexpr int MAX_LINE{300};

struct Line { CtString text; int start{0}; int end{0}; };

// The line of the text where the match is, without the objects, and the place of the match in it
Line line_of(const QString& text, const int start, const int end)
{
    int from = start > 0 ? static_cast<int>(text.lastIndexOf('\n', start - 1)) + 1 : 0;
    int to = static_cast<int>(text.indexOf('\n', end));
    if (to < 0) to = static_cast<int>(text.size());
    bool cutStart{false}, cutEnd{false};
    if (to - from > MAX_LINE) {
        if (start - from > MAX_LINE / 3) {
            from = start - MAX_LINE / 3;
            cutStart = true;
        }
        if (to - from > MAX_LINE) {
            to = from + MAX_LINE;
            cutEnd = true;
        }
    }
    if (cutStart and text.at(from).isLowSurrogate()) ++from;
    if (cutEnd and text.at(to).isLowSurrogate()) --to;
    QString line = text.mid(from, to - from);
    const int objectsBefore = static_cast<int>(QStringView{line}.left(start - from).count(OBJECT_CHAR));
    const int objectsIn = static_cast<int>(QStringView{line}.mid(start - from, end - start).count(OBJECT_CHAR));
    line.remove(OBJECT_CHAR);
    line.replace('\n', ' ');
    int spaces{0};
    while (spaces < line.size() and line.at(spaces).isSpace()) ++spaces;
    const QString ellipsis = QStringLiteral("…");
    const int toLine = (cutStart ? 1 : 0) - from - spaces - objectsBefore; // from a position of the text
    line = (cutStart ? ellipsis : QString{}) + line.trimmed() + (cutEnd ? ellipsis : QString{});
    const int size = static_cast<int>(line.size());
    Line ret{CtString{line}, std::clamp(start + toLine, 0, size), 0};
    ret.end = std::clamp(end + toLine - objectsIn, ret.start, size);
    return ret;
}

QString without_accents(const QChar c)
{
    static QHash<char16_t, QString> cache;
    const char16_t key = c.unicode();
    const auto it = cache.constFind(key);
    if (it != cache.constEnd()) return it.value();
    QString plain = str::diacritical_to_ascii(CtString{QString{c}});
    // Letters that are not in that list: the letter without its marks
    if (plain == QString{c}) {
        plain = c.isMark() ? QString{} : QString{c};
        if (QChar::Canonical == c.decompositionTag()) {
            const QString parts = plain.normalized(QString::NormalizationForm_D);
            plain.clear();
            for (const QChar part : parts) if (not part.isMark()) plain += part;
        }
    }
    cache.insert(key, plain);
    return plain;
}

// A word starts or ends there only when the character is one of a word: C++ and #tag have such a side and another one
QString with_word_borders(const QString& text, const bool atStart, const bool atEnd)
{
    const QList<uint> characters = text.toUcs4();
    const auto f_border = [](const uint c) { return QChar::isLetterOrNumber(c) or '_' == c ? QString{"\\b"} : QString{}; };
    if (characters.isEmpty()) return {};
    return (atStart ? f_border(characters.front()) : QString{}) + QRegularExpression::escape(text) + (atEnd ? f_border(characters.back()) : QString{});
}

} // namespace

bool operator<(const CtFindMatch& a, const CtFindMatch& b)
{
    const auto key = [](const CtFindMatch& m) { return std::make_tuple(m.page_start(), m.row, m.col, m.start, static_cast<int>(m.kind), m.in_start); };
    return key(a) < key(b);
}

bool operator==(const CtFindMatch& a, const CtFindMatch& b)
{
    const auto key = [](const CtFindMatch& m) {
        return std::tie(m.kind, m.node_id, m.start, m.end, m.table, m.row, m.col, m.in_start, m.in_end, m.line_num, m.line, m.line_start, m.line_end);
    };
    return key(a) == key(b);
}

CtNodeContent content_from_cell(const CtCellContent& cell)
{
    CtNodeContent content;
    for (const CtTextSpan& span : cell.textSpans) content.append(span.text, span.attributes);
    std::vector<CtWidgetDesc> objects = cell.embeddedWidgets;
    std::stable_sort(objects.begin(), objects.end(), [](const CtWidgetDesc& a, const CtWidgetDesc& b) { return a.getCharOffset() < b.getCharOffset(); });
    for (const CtWidgetDesc& desc : objects) content.insertWidget(std::max(0, desc.getCharOffset()), desc);
    return content;
}

CtCellContent cell_from_content(const CtNodeContent& content)
{
    CtCellContent cell;
    int offset{0};
    for (const CtContentElement& element : content.getElements()) {
        if (element.isWidget()) {
            cell.embeddedWidgets.push_back(element.widget);
            cell.embeddedWidgets.back().setProperty("char_offset", std::to_string(offset));
        }
        else if (not cell.textSpans.empty() and cell.textSpans.back().attributes == element.textSpan.attributes) {
            cell.textSpans.back().text += element.textSpan.text; // an object was between them
        }
        else cell.textSpans.push_back(element.textSpan);
        offset += static_cast<int>(element.length());
    }
    return cell;
}

std::pair<int, int> attribute_range(const CtNodeContent& content, const int position, const std::string& attribute)
{
    int offset{0}, start{0};
    std::string value;
    for (const CtContentElement& element : content.getElements()) {
        const std::string thisValue = element.isTextSpan() ? element.textSpan.getAttribute(attribute) : "";
        if (thisValue != value) {
            if (position < offset) return {start, offset};
            start = offset;
            value = thisValue;
        }
        offset += static_cast<int>(element.length());
    }
    return {start, offset};
}

CtFinder::CtFinder(const CtSearchOptions& options, const CtString& pattern)
 : _isRegExp{options.reg_exp}
 , _accentInsensitive{options.accent_insensitive}
{
    QString text = pattern;
    if (_accentInsensitive) text = _fold(text).text;
    const int moreWords = options.multiple_words;
    QStringList words = text.split(' ', Qt::SkipEmptyParts);
    const auto f_borders = [&options](const QString& part) { return with_word_borders(part, options.whole_word or options.start_word, options.whole_word); };
    if (options.reg_exp) {
        // as it is
    }
    else if (0 != moreWords and words.size() > 1) {
        // of two that start in the same place, the longer one
        std::stable_sort(words.begin(), words.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
        QStringList escaped;
        for (const QString& word : words) escaped.push_back(f_borders(word));
        if (1 == moreWords) { // all of them, in any order, in the same line
            text = "^(?=.*" + escaped.join(")(?=.*") + ").*";
            _findsLines = true;
        }
        else {                // any of them
            text = "(?:" + escaped.join("|") + ")";
        }
    }
    else {
        text = f_borders(text);
    }
    QRegularExpression::PatternOptions flags = QRegularExpression::MultilineOption | QRegularExpression::UseUnicodePropertiesOption;
    if (not options.match_case) flags |= QRegularExpression::CaseInsensitiveOption;
    _re = QRegularExpression{text, flags};
    if (not _re.isValid()) {
        throw CtError{ct_format("{} ({})", CtString{_re.errorString()}.raw(), _re.patternErrorOffset())};
    }
}

CtFinder::Folded CtFinder::_fold(const QString& text) const
{
    Folded folded;
    if (not _accentInsensitive or std::all_of(text.begin(), text.end(), [](const QChar c) { return c.unicode() < 128; })) {
        folded.text = text;
        return folded;
    }
    folded.text.reserve(text.size());
    folded.positions.reserve(static_cast<size_t>(text.size()) + 1u);
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        const QString plain = c.unicode() < 128 or c.isSurrogate() ? QString{c} : without_accents(c);
        folded.text += plain;
        for (int n = 0; n < plain.size(); ++n) folded.positions.push_back(i);
    }
    folded.positions.push_back(static_cast<int>(text.size()));
    return folded;
}

std::vector<std::pair<int, int>> CtFinder::in_text(const CtString& text) const
{
    std::vector<std::pair<int, int>> found;
    const Folded folded = _fold(text);
    QRegularExpressionMatchIterator it = _re.globalMatch(folded.text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        if (0 == match.capturedLength()) continue;
        const int start = folded.to_original(static_cast<int>(match.capturedStart()));
        // The end is after the last letter, with the marks that follow it
        const int end = folded.to_original(static_cast<int>(match.capturedEnd()));
        found.emplace_back(start, std::max(end, start + 1));
    }
    return found;
}

std::vector<CtFindMatch> CtFinder::in_content(const CtNodeContent& content, const Where& where) const
{
    std::vector<CtFindMatch> matches;
    _in_container(content, where, CtFindMatch{}, matches);
    std::stable_sort(matches.begin(), matches.end());
    return matches;
}

void CtFinder::_in_container(const CtNodeContent& content, const Where& where, const CtFindMatch& base, std::vector<CtFindMatch>& matches) const
{
    const QString text = content.getText();
    int line_num{1}, line_pos{0};
    const auto f_add = [&](const CtFindMatch::Kind kind, const int start, const int end, const int in_start, const int in_end, const Line& line) {
        CtFindMatch match = base;
        match.kind = kind;
        match.start = start;
        match.end = end;
        match.in_start = in_start;
        match.in_end = in_end;
        match.line = line.text;
        match.line_start = line.start;
        match.line_end = line.end;
        if (not base.in_cell()) {
            // They are not in order: the objects come after the text
            if (start < line_pos) { line_num = 1; line_pos = 0; }
            line_num += static_cast<int>(QStringView{text}.mid(line_pos, start - line_pos).count('\n'));
            line_pos = start;
            match.line_num = line_num;
        }
        matches.push_back(match);
    };
    if (where.content) {
        for (const auto& [start, end] : in_text(content.getText())) f_add(CtFindMatch::Kind::Text, start, end, -1, -1, line_of(text, start, end));
    }
    const auto f_target = [&](const CtFindMatch::Kind kind, const int start, const int end, const std::string& property) {
        const CtLinkEntry link = CtMiscUtil::get_link_entry_from_property(property);
        if (CtLinkType::None == link.type) return;
        const CtString& target = link.get_target_searchable();
        for (const auto& [in_start, in_end] : in_text(target)) f_add(kind, start, end, in_start, in_end, Line{target, in_start, in_end});
    };

    int offset{0}, link_start{0};
    std::string link;
    const auto f_link_ends = [&]() { if (where.link_targets and not link.empty()) f_target(CtFindMatch::Kind::LinkTarget, link_start, offset, link); };
    for (const CtContentElement& element : content.getElements()) {
        const std::string this_link = element.isTextSpan() ? element.textSpan.getAttribute(CtConst::TAG_LINK) : "";
        if (this_link != link) {
            f_link_ends();
            link = this_link;
            link_start = offset;
        }
        if (element.isWidget()) {
            const CtWidgetDesc& desc = element.widget;
            const auto f_name = [&](const CtFindMatch::Kind kind, const CtString& name) {
                if (not where.content) return;
                if (const auto found = in_text(name); not found.empty()) f_add(kind, offset, offset + 1, -1, -1, Line{name, found.front().first, found.front().second});
            };
            switch (desc.type) {
                case CtAnchWidgType::ImageEmbFile: f_name(CtFindMatch::Kind::FileName, desc.getFileName()); break;
                case CtAnchWidgType::ImageAnchor: if (0 == CtStrUtil::is_header_anchor_name(desc.getAnchorName())) f_name(CtFindMatch::Kind::AnchorName, desc.getAnchorName()); break;
                case CtAnchWidgType::ImagePng: {
                    if (where.link_targets) f_target(CtFindMatch::Kind::ImageLink, offset, offset + 1, desc.getLink());
                    if (where.image_texts) {
                        const CtString image_text = desc.getProperty("ocr_text");
                        for (const auto& [in_start, in_end] : in_text(image_text)) {
                            f_add(CtFindMatch::Kind::ImageText, offset, offset + 1, in_start, in_end, line_of(image_text, in_start, in_end));
                        }
                    }
                } break;
                case CtAnchWidgType::TableRich: {
                    CtFindMatch cell_base = base;
                    cell_base.table = offset;
                    cell_base.line_num = 1 + static_cast<int>(QStringView{text}.left(offset).count('\n'));
                    for (size_t row = 0; row < desc.richTableData.size(); ++row) {
                        for (size_t col = 0; col < desc.richTableData[row].size(); ++col) {
                            cell_base.row = static_cast<int>(row);
                            cell_base.col = static_cast<int>(col);
                            _in_container(content_from_cell(desc.richTableData[row][col]), where, cell_base, matches);
                        }
                    }
                } break;
                default: break;
            }
        }
        offset += static_cast<int>(element.length());
    }
    f_link_ends();
}

CtFinder::RegExpMatches CtFinder::_reg_exp_matches(const Folded& folded) const
{
    RegExpMatches found;
    if (not _isRegExp) return found;
    QRegularExpressionMatchIterator it = _re.globalMatch(folded.text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        if (match.capturedLength() > 0) found.emplace(folded.to_original(static_cast<int>(match.capturedStart())), match);
    }
    return found;
}

CtString CtFinder::replacement(const CtString& text, const int start, const int end, const CtString& with) const
{
    if (not _isRegExp) return with;
    const Folded folded = _fold(text);
    return _replacement(text, folded, _reg_exp_matches(folded), start, end, with);
}

CtString CtFinder::_replacement(const QString& text, const Folded& folded, const RegExpMatches& found, const int start, const int end, const CtString& with) const
{
    if (not _isRegExp) return with;
    // The groups of the match, in the text with its accents
    const auto itMatch = found.find(start);
    const QRegularExpressionMatch match = itMatch != found.end() ? itMatch->second : QRegularExpressionMatch{};
    const auto f_group = [&](const int group) -> QString {
        if (0 == group) return text.mid(start, end - start);
        if (not match.hasMatch() or group > match.lastCapturedIndex() or match.capturedStart(group) < 0) return QString{};
        const int from = folded.to_original(static_cast<int>(match.capturedStart(group)));
        return text.mid(from, folded.to_original(static_cast<int>(match.capturedEnd(group))) - from);
    };
    enum class Case { None, Upper, Lower };
    Case next{Case::None}, all{Case::None};
    QString out;
    const auto f_add = [&](QString part) {
        if (part.isEmpty()) return;
        if (Case::Upper == all) part = part.toUpper();
        else if (Case::Lower == all) part = part.toLower();
        if (Case::None != next) {
            const int first = part.at(0).isHighSurrogate() and part.size() > 1 ? 2 : 1;
            part = (Case::Upper == next ? part.left(first).toUpper() : part.left(first).toLower()) + part.mid(first);
            next = Case::None;
        }
        out += part;
    };
    const QString model = with;
    for (int i = 0; i < model.size(); ++i) {
        if ('\\' != model.at(i) or i + 1 >= model.size()) {
            f_add(model.at(i));
            continue;
        }
        const QChar c = model.at(++i);
        if (c >= '0' and c <= '9') f_add(f_group(c.digitValue()));
        else if ('n' == c) f_add("\n");
        else if ('t' == c) f_add("\t");
        else if ('u' == c) next = Case::Upper;
        else if ('l' == c) next = Case::Lower;
        else if ('U' == c) all = Case::Upper;
        else if ('L' == c) all = Case::Lower;
        else if ('E' == c) all = Case::None;
        else if ('g' == c and i + 1 < model.size() and '<' == model.at(i + 1) and model.indexOf('>', i) > 0) {
            const int close = static_cast<int>(model.indexOf('>', i));
            const QString name = model.mid(i + 2, close - i - 2);
            bool isNumber{false};
            const int number = name.toInt(&isNumber);
            f_add(f_group(isNumber ? number : std::max(0, static_cast<int>(_re.namedCaptureGroups().indexOf(name)))));
            i = close;
        }
        else f_add(c);
    }
    return CtString{out};
}

CtString CtFinder::replace_in_text(const CtString& text, const CtString& with) const
{
    const QString original = text;
    QString out = original;
    const auto found = in_text(text);
    const Folded folded = _fold(original);
    const RegExpMatches regExpMatches = _reg_exp_matches(folded);
    for (auto it = found.rbegin(); it != found.rend(); ++it) {
        out.replace(it->first, it->second - it->first, _replacement(original, folded, regExpMatches, it->first, it->second, with));
    }
    return CtString{out};
}

CtNodeContent CtFinder::replace(const CtNodeContent& content, std::vector<CtFindMatch>& matches, const CtString& with) const
{
    // The cells first: they do not change the positions of the page
    std::map<std::tuple<int, int, int>, std::vector<CtFindMatch*>> cells;
    std::vector<CtFindMatch*> page;
    for (CtFindMatch& match : matches) {
        if (match.in_cell()) cells[{match.table, match.row, match.col}].push_back(&match);
        else page.push_back(&match);
    }
    CtNodeContent changed = content;
    for (const auto& [place, cell_matches] : cells) {
        const auto [table, row, col] = place;
        const CtWidgetDesc desc = changed.getWidgetDescAt(table);
        if (static_cast<size_t>(row) >= desc.richTableData.size() or static_cast<size_t>(col) >= desc.richTableData[row].size()) continue;
        const CtNodeContent cell = _replace_in_container(content_from_cell(desc.richTableData[row][col]), cell_matches, with);
        (void)changed.setWidgetRichTableCell(table, static_cast<size_t>(row), static_cast<size_t>(col), cell_from_content(cell));
    }
    // Also the tables have to move with the text of the page
    std::map<int, CtFindMatch> tables;
    for (const auto& item : cells) {
        CtFindMatch table;
        table.kind = CtFindMatch::Kind::FileName;
        table.start = std::get<0>(item.first);
        table.end = table.start + 1;
        tables[table.start] = table;
    }
    for (auto& item : tables) page.push_back(&item.second);
    changed = _replace_in_container(changed, page, with);
    for (const auto& [place, cell_matches] : cells) {
        for (CtFindMatch* pMatch : cell_matches) pMatch->table = tables.at(std::get<0>(place)).start;
    }
    return changed;
}

CtNodeContent CtFinder::_replace_in_container(const CtNodeContent& content, const std::vector<CtFindMatch*>& matches, const CtString& with) const
{
    CtNodeContent changed = content;
    const QString text = content.getText();
    const Folded folded = _fold(text);
    const RegExpMatches regExpMatches = _reg_exp_matches(folded);
    std::vector<CtFindMatch*> sorted = matches;
    std::stable_sort(sorted.begin(), sorted.end(), [](const CtFindMatch* a, const CtFindMatch* b) { return *a < *b; });

    // Where the links go, first: it does not change the positions. From the last one, for two in the same link
    for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
        CtFindMatch& match = **it;
        const bool is_image = CtFindMatch::Kind::ImageLink == match.kind;
        if (not is_image and CtFindMatch::Kind::LinkTarget != match.kind) continue;
        CtWidgetDesc desc;
        std::string property;
        if (is_image) {
            desc = changed.getWidgetDescAt(match.start);
            property = desc.getLink();
        }
        else {
            const auto element = changed.getElementAtOffset(match.start);
            if (element.valid) property = changed.getElements()[element.elementIndex].textSpan.getAttribute(CtConst::TAG_LINK);
        }
        CtLinkEntry link = CtMiscUtil::get_link_entry_from_property(property);
        if (CtLinkType::None == link.type) continue;
        QString target = link.get_target_searchable();
        // The groups come from the target as it was: the part before this match has not changed
        const QString new_part = replacement(match.line, match.in_start, match.in_end, with);
        target.replace(match.in_start, match.in_end - match.in_start, new_part);
        link.set_target_searchable(CtString{target});
        const std::string new_property = CtMiscUtil::get_link_property_from_entry(link);
        if (is_image) {
            desc.setProperty("link", new_property);
            (void)changed.replaceWidget(match.start, desc);
        }
        else (void)changed.applyFormat(match.start, match.end - match.start, CtConst::TAG_LINK, new_property);
        match.line = CtString{target};
        match.in_end = match.in_start + static_cast<int>(new_part.size());
    }

    // The text, from the last match
    struct Change { int start; int end; int delta; };
    std::vector<Change> changes;
    for (size_t i = sorted.size(); i > 0u; --i) {
        const CtFindMatch& match = *sorted[i - 1];
        if (CtFindMatch::Kind::Text != match.kind) continue;
        const CtString new_text = _replacement(text, folded, regExpMatches, match.start, match.end, with);
        const CtDeletedContent old = changed.deleteRange(match.start, match.end - match.start);
        std::map<std::string, std::string> attributes;
        std::vector<CtWidgetDesc> objects;
        for (const CtContentElement& element : old.elements) {
            if (element.isWidget()) objects.push_back(element.widget);
            else attributes.insert(element.textSpan.attributes.begin(), element.textSpan.attributes.end());
        }
        int pos = match.start;
        if (not new_text.empty()) pos = changed.insertText(pos, new_text, attributes);
        for (const CtWidgetDesc& desc : objects) changed.insertWidget(pos++, desc);
        changes.insert(changes.begin(), Change{match.start, match.end, pos - match.end});
    }
    if (changes.empty()) return changed;

    // The new positions
    std::vector<int> deltas{0}; // of the first n changes
    for (const Change& change : changes) deltas.push_back(deltas.back() + change.delta);
    const auto f_moved = [&](const int pos) {
        const auto it = std::upper_bound(changes.begin(), changes.end(), pos, [](const int p, const Change& change) { return p < change.end; });
        return pos + deltas[static_cast<size_t>(it - changes.begin())];
    };
    const QString new_text = changed.getText();
    int line_num{1}, line_pos{0};
    for (CtFindMatch* pMatch : sorted) {
        pMatch->start = f_moved(pMatch->start);
        pMatch->end = std::max(pMatch->start, f_moved(pMatch->end));
        if (CtFindMatch::Kind::Text != pMatch->kind) continue;
        const Line line = line_of(new_text, pMatch->start, pMatch->end);
        pMatch->line = line.text;
        pMatch->line_start = line.start;
        pMatch->line_end = line.end;
        if (pMatch->in_cell()) continue;
        line_num += static_cast<int>(QStringView{new_text}.mid(line_pos, pMatch->start - line_pos).count('\n'));
        line_pos = pMatch->start;
        pMatch->line_num = line_num;
    }
    return changed;
}
