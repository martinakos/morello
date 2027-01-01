/*
 * program_scenario.h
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

// Editing steps for a whole program, cherrytree-docmodel or Morello: keys, formats, lists, lines,
// clipboard, undo and redo. After each step there is a line with the cursor, the selection and the
// page. See program_gtk.cpp.
//
// Not here, because Morello is better:
// - Moving and duplicating lines, copying from the middle of a page, and copying an object with text
//   of the same format on both sides: cherrytree-docmodel loses the format that the first character
//   (also the first one after an object) has in common with the one before it. It duplicates in two
//   undo steps, and adds a line end to the copy of a part of a line.
// - Pasting into formatted text whose format the copied text has too, with another value: there
//   cherrytree-docmodel keeps both values.
// - Pasting over a selection: in cherrytree-docmodel it is two undo steps.
// - Lists, formats of lines and deleting lines, when the selection begins with an empty line or ends
//   at the start of a line: cherrytree-docmodel leaves out the empty one, and takes the line after
//   the selection.
// - Tab in a list item whose line begins with a format: cherrytree-docmodel takes away the heading,
//   the alignment and the indent of the line.
// - What is put at the start of a line that begins with a heading, an alignment or an indent: a typed
//   text, the sign of a list, the spaces of Tab over a selection, and the sign or the spaces that
//   Enter puts before the rest of a line. In cherrytree-docmodel the line loses them.
// - Typing beside an object with text of the same format on both sides: in cherrytree-docmodel the
//   object may have lost it, and then the new text does not get it. To set a format
//   again that all the text has adds it there, and takes it away in Morello.
// - Enter in the place of one selected character, with the cursor behind it: cherrytree-docmodel does
//   not go on with the list.
// - The alignment of a line with an object, and taking the formats away from an object: in
//   cherrytree-docmodel the undo leaves the new alignment in the object.
// The tests of Morello for them are its own.

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <ostream>
#include <string>
#include <vector>

enum class ScenarioKey { Enter, Tab, Backspace, Delete };

template<class ACTIONS> void scenario_format(ACTIONS* pActions, const int action)
{
    switch (action) {
        case 0: pActions->apply_tag_bold(); break;
        case 1: pActions->apply_tag_italic(); break;
        case 2: pActions->apply_tag_underline(); break;
        case 3: pActions->apply_tag_strikethrough(); break;
        case 4: pActions->apply_tag_h1(); break;
        case 5: pActions->apply_tag_h3(); break;
        case 6: pActions->apply_tag_small(); break;
        case 7: pActions->apply_tag_superscript(); break;
        case 8: pActions->apply_tag_subscript(); break;
        case 9: pActions->apply_tag_monospace(); break;
        case 10: pActions->apply_tag_justify_center(); break;
        case 11: pActions->apply_tag_justify_right(); break;
        case 12: pActions->apply_tag_indent(); break;
        case 13: pActions->remove_text_formatting(); break;
    }
}
template<class ACTIONS> void scenario_lines(ACTIONS* pActions, const int action)
{
    switch (action) {
        case 0: pActions->list_bulleted_handler(); break;
        case 1: pActions->list_numbered_handler(); break;
        case 2: pActions->list_todo_handler(); break;
        case 3: pActions->text_row_delete(); break;
    }
}
template<class ACTIONS> void scenario_clipboard(ACTIONS* pActions, const int action)
{
    switch (action) {
        case 0: pActions->cut_rich_text(); break;
        case 1: pActions->copy_rich_text(); break;
        default: pActions->paste_rich_text(); break;
    }
}

// The page as one line, with the neighbours of the same format as one text
inline std::string in_one_line(const std::string& page)
{
    static const std::string kOpen{"<rich_text"}, kClose{"</rich_text>"};
    std::string ret, format;
    for (size_t i = 0; i < page.size();) {
        if (0 == page.compare(i, kClose.size(), kClose)) {
            const size_t next = i + kClose.size();
            if (0 == page.compare(next, format.size(), format)) i = next + format.size();
            else { ret += kClose; i = next; }
            continue;
        }
        if (0 == page.compare(i, kOpen.size(), kOpen)) {
            format = page.substr(i, page.find('>', i) + 1 - i);
            ret += format;
            i += format.size();
            continue;
        }
        if ('\n' == page[i]) ret += "\\n";
        else ret += page[i];
        ++i;
    }
    return ret;
}

// Whether an object has text of a common format on both sides
inline bool object_inside_format(const std::string& page)
{
    static const std::string kOpen{"<rich_text"}, kClose{"</rich_text>"};
    for (size_t end = page.find(kClose); end != std::string::npos; end = page.find(kClose, end + 1)) {
        const size_t next = page.find(kOpen, end);
        if (next == std::string::npos) return false;
        if (next == end + kClose.size()) continue; // no object between them
        const std::string before = page.substr(page.rfind(kOpen, end), page.find('>', page.rfind(kOpen, end)) - page.rfind(kOpen, end));
        const std::string after = page.substr(next, page.find('>', next) - next);
        for (size_t quote = before.find("=\""); quote != std::string::npos; quote = before.find("=\"", quote + 2)) {
            const size_t from = before.rfind(' ', quote);
            if (after.find(before.substr(from, before.find('"', quote + 2) + 1 - from)) != std::string::npos) return true;
        }
    }
    return false;
}

// The characters of a page with their formats. An object is one character
struct ScenarioChar {
    std::string text, format;
    std::vector<std::string> line; // heading, alignment and indent
};
// An object always says an alignment, which is the one on the left when nobody chose one
inline std::vector<std::string> line_formats(const std::string& tag, const bool isObject)
{
    std::vector<std::string> ret;
    for (const std::string start : {" scale=\"h", " justification=\"", " indent=\""}) {
        const size_t from = tag.find(start);
        if (from == std::string::npos) continue;
        const std::string found = tag.substr(from, tag.find('"', from + start.size()) - from);
        if (not isObject or (" justification=\"" == start and found != start + "left")) ret.push_back(found);
    }
    return ret;
}
inline std::vector<ScenarioChar> scenario_chars(const std::string& page)
{
    static const std::string kOpen{"<rich_text"}, kClose{"</rich_text>"};
    std::vector<ScenarioChar> ret;
    // from one element of the page to the next
    for (size_t i = 0; i < page.size();) {
        const size_t open_end = page.find('>', i);
        if ('<' != page[i] or open_end == std::string::npos) { ++i; continue; }
        if (0 != page.compare(i, kOpen.size(), kOpen)) {
            const std::string name = page.substr(i + 1, page.find_first_of(" />", i + 1) - i - 1);
            const size_t close = page.find("</" + name + ">", i);
            ret.push_back(ScenarioChar{"", "", line_formats(page.substr(i, open_end - i), true)});
            i = close == std::string::npos ? open_end + 1 : close + name.size() + 3;
            continue;
        }
        const std::string format = page.substr(i, open_end - i);
        const std::vector<std::string> line = line_formats(format, false);
        const size_t close = page.find(kClose, open_end);
        for (i = open_end + 1; i < close;) {
            size_t length{1};
            if ('&' == page[i]) length = page.find(';', i) + 1 - i;
            else while (0x80 == (static_cast<uint8_t>(page[i + length]) & 0xC0)) ++length;
            ret.push_back(ScenarioChar{page.substr(i, length), format, line});
            i += length;
        }
        i = close + kClose.size();
    }
    return ret;
}
inline bool starts_line(const std::vector<ScenarioChar>& chars, const int offset)
{
    return 0 == offset or "\n" == chars.at(static_cast<size_t>(offset - 1)).text;
}

// A selection without an empty line at its start, and that does not end at the start of a line
inline void whole_lines_selection(const std::vector<ScenarioChar>& chars, int& a, int& b)
{
    while (a < b and starts_line(chars, a) and starts_line(chars, a + 1)) ++a;
    while (a < b and starts_line(chars, b)) --b;
}

// Whether the text that begins at next has a format of a line that the text before place does not have
inline bool has_own_line_format(const std::vector<ScenarioChar>& chars, const int place, const int next)
{
    if (next >= static_cast<int>(chars.size())) return false;
    const std::vector<std::string> before = place > 0 ? chars[static_cast<size_t>(place - 1)].line : std::vector<std::string>{};
    const std::vector<std::string>& line = chars[static_cast<size_t>(next)].line;
    return std::any_of(line.begin(), line.end(), [&](const std::string& format) { return before.end() == std::find(before.begin(), before.end(), format); });
}
// Whether there is an object before a or behind b, and the text on both sides of it has a common format
inline bool is_beside_object(const std::vector<ScenarioChar>& chars, const int a, const int b)
{
    const int count = static_cast<int>(chars.size());
    const bool isBefore = a > 0 and chars[static_cast<size_t>(a - 1)].text.empty();
    const bool isBehind = b < count and chars[static_cast<size_t>(b)].text.empty();
    int first{a - 1}, last{b};
    while (first >= 0 and chars[static_cast<size_t>(first)].text.empty()) --first;
    while (last < count and chars[static_cast<size_t>(last)].text.empty()) ++last;
    if (not (isBefore or isBehind) or first < 0 or last == count) return false;
    const std::string& before = chars[static_cast<size_t>(first)].format;
    const std::string& after = chars[static_cast<size_t>(last)].format;
    for (size_t quote = before.find("=\""); quote != std::string::npos; quote = before.find("=\"", quote + 2)) {
        const size_t from = before.rfind(' ', quote);
        if (after.find(before.substr(from, before.find('"', quote + 2) + 1 - from)) != std::string::npos) return true;
    }
    return false;
}
// Whether there is such an object from a to b, and all the text there has a format, which is taken away when it is set again
inline bool format_is_different(const std::vector<ScenarioChar>& chars, int a, int b, const bool ofLines)
{
    const int count = static_cast<int>(chars.size());
    while (ofLines and not starts_line(chars, a)) --a;
    while (ofLines and b < count and "\n" != chars[static_cast<size_t>(b)].text) ++b;
    bool isObject{false}, isFirst{true};
    std::vector<std::string> common;
    for (int i = a; i < b; ++i) {
        const ScenarioChar& c = chars[static_cast<size_t>(i)];
        if (c.text.empty()) { isObject = isObject or is_beside_object(chars, i, i); continue; }
        if (ofLines and "\n" == c.text) continue;
        std::vector<std::string> formats;
        for (size_t from = c.format.find(' '); from != std::string::npos; from = c.format.find(' ', from + 1)) formats.push_back(c.format.substr(from, c.format.find('"', c.format.find('"', from) + 1) - from));
        if (isFirst) common = formats;
        else common.erase(std::remove_if(common.begin(), common.end(), [&](const std::string& f) { return formats.end() == std::find(formats.begin(), formats.end(), f); }), common.end());
        isFirst = false;
    }
    return isObject and not common.empty();
}
// Whether there is an object from a to b, or in their lines
inline bool has_object(const std::vector<ScenarioChar>& chars, int a, int b, const bool ofLines)
{
    const int count = static_cast<int>(chars.size());
    while (ofLines and not starts_line(chars, a)) --a;
    while (ofLines and b < count and "\n" != chars[static_cast<size_t>(b)].text) ++b;
    return std::any_of(chars.begin() + a, chars.begin() + b, [](const ScenarioChar& c) { return c.text.empty(); });
}
inline bool typing_is_different(const std::vector<ScenarioChar>& chars, const int a, const int b)
{
    return (starts_line(chars, a) and has_own_line_format(chars, a, b)) or is_beside_object(chars, a, b);
}
// The rest of a line gets the sign of a list or the spaces of the line before it. At the start of a line there is none
inline bool enter_is_different(const std::vector<ScenarioChar>& chars, const int a, const int b, const int cursor)
{
    return (not starts_line(chars, a) and has_own_line_format(chars, a, b)) or is_beside_object(chars, a, b) or (b == a + 1 and cursor == b);
}

// Whether something is put before a line from a to b that begins with a format. Behind the sign of a list there can be another one
inline bool start_of_lines_is_different(const std::vector<ScenarioChar>& chars, int a, const int b)
{
    const int count = static_cast<int>(chars.size());
    while (not starts_line(chars, a)) --a;
    for (; a <= b; ++a) {
        if (not starts_line(chars, a)) continue;
        for (int i = a; i < count; ++i) {
            if (has_own_line_format(chars, a, i)) return true;
            const std::string& text = chars[static_cast<size_t>(i)].text;
            const bool isSign = text.size() > 2 or (1u == text.size() and std::string::npos != std::string{" 0123456789.)->"}.find(text));
            if (not isSign) break;
        }
    }
    return false;
}

// The selection, or the next line for which there is no difference. Returns false when there is none
inline bool same_lines_selection(const std::vector<ScenarioChar>& chars, int& a, int& b)
{
    if (not start_of_lines_is_different(chars, a, b)) return true;
    const int count = static_cast<int>(chars.size());
    for (int i = 1; i < count; ++i) {
        const int line = (a + i) % count;
        if (not starts_line(chars, line) or starts_line(chars, line + 1) or start_of_lines_is_different(chars, line, line)) continue;
        a = b = line;
        return true;
    }
    return false;
}

// Whether a line from a to b is a list item that begins with a format, or b is at the start of a line
inline bool tab_is_different(const std::vector<ScenarioChar>& chars, int a, const int b)
{
    if (a < b and starts_line(chars, b)) return true;
    if (a < b ? start_of_lines_is_different(chars, a, b) : typing_is_different(chars, a, b)) return true;
    const int count = static_cast<int>(chars.size());
    while (not starts_line(chars, a)) --a;
    for (; a <= b; ++a) {
        if (not starts_line(chars, a)) continue;
        int bullet{a};
        while (bullet < count and " " == chars[static_cast<size_t>(bullet)].text) ++bullet;
        if (bullet == count) return false;
        const std::string& text = chars[static_cast<size_t>(bullet)].text;
        const bool isList = text.size() > 2 or (not text.empty() and text[0] >= '0' and text[0] <= '9');
        // up to the space after the bullet or the number
        for (int i = std::max(1, a); isList and i < count and i < bullet + 4; ++i) {
            if (chars[static_cast<size_t>(i)].format != chars[static_cast<size_t>(i - 1)].format) return true;
        }
    }
    return false;
}

template<class E> void run_program_scenario(std::ostream& os, E& e, const uint32_t seed, const int steps)
{
    static const char* const words[] = {"one", " ", "two words", "A", "x -> y ", "1.5", "(c) ", "\xC3\xA9", " end. ", "abc def"};
    const bool isFull = nullptr != std::getenv("MORELLO_SCENARIO_FULL");
    uint32_t state{seed};
    const auto rnd = [&state](const int limit) {
        state = state * 1664525u + 1013904223u;
        return static_cast<int>((state >> 8) % static_cast<uint32_t>(limit));
    };
    os << "seed " << seed << "\n";
    std::string page = e.page();
    for (int step = 0; step < steps; ++step) {
        const int count = e.count();
        const int a = rnd(count + 1);
        const int b = std::min(count, a + rnd(16));
        const std::vector<ScenarioChar> chars = scenario_chars(page);
        int lines_a{a}, lines_b{b};
        whole_lines_selection(chars, lines_a, lines_b);
        std::string what;
        // the selection, or the cursor
        const auto f_start = [&e]() { const std::string sel = e.selection(); return std::min(std::stoi(sel), std::stoi(sel.substr(sel.find(' ')))); };
        const auto f_end = [&e]() { const std::string sel = e.selection(); return std::max(std::stoi(sel), std::stoi(sel.substr(sel.find(' ')))); };
        switch (rnd(20)) {
            case 0: case 1: e.select(a, a); [[fallthrough]];
            case 2: case 3: case 4: {
                const int word = rnd(10);
                what = std::string{"type "} + words[word];
                if (typing_is_different(chars, f_start(), f_end())) what = "no " + what;
                else e.type(words[word]);
            } break;
            case 5: what = "select"; e.select(a, b); break;
            case 6: what = "Backspace"; e.key(ScenarioKey::Backspace); break;
            case 7: what = "Delete"; e.key(ScenarioKey::Delete); break;
            case 8:
                if (enter_is_different(chars, f_start(), f_end(), std::stoi(e.selection()))) what = "no Enter";
                else { what = "Enter"; e.key(ScenarioKey::Enter); }
                break;
            case 9:
                if (tab_is_different(chars, f_start(), f_end())) what = "no Tab";
                else { what = "Tab"; e.key(ScenarioKey::Tab); }
                break;
            case 10: case 11: case 12: case 13: { const int action = rnd(14); what = "format " + std::to_string(action);
                const bool ofLines = 4 == action or 5 == action or (action >= 10 and action <= 12);
                e.select(ofLines ? lines_a : a, ofLines ? lines_b : b);
                const bool ofAlignment = 10 == action or 11 == action or 13 == action;
                if (13 != action and format_is_different(chars, f_start(), f_end(), ofLines)) what = "no " + what;
                else if (ofAlignment and has_object(chars, f_start(), f_end(), ofLines)) what = "no " + what;
                else scenario_format(e.actions(), action); } break;
            case 14: case 15: { const int action = rnd(4); what = "lines " + std::to_string(action);
                if (action < 3 and not same_lines_selection(chars, lines_a, lines_b)) { what = "no " + what; break; }
                e.select(lines_a, lines_b);
                scenario_lines(e.actions(), action); } break;
            case 16: { what = "undo"; for (int times = 1 + rnd(4); times > 0; --times) e.actions()->requested_step_back(); } break;
            case 17: { what = "redo"; for (int times = 1 + rnd(3); times > 0; --times) e.actions()->requested_step_ahead(); } break;
            default: {
                int action = rnd(4);
                if (action < 2 and object_inside_format(e.page())) action = 2;
                what = "clipboard " + std::to_string(action);
                if (action < 2) e.select(0, b);
                else e.select(e.count(), e.count());
                scenario_clipboard(e.actions(), action);
            } break;
        }
        e.settle();
        page = e.page();
        const std::string line = in_one_line(page);
        uint32_t checksum{2166136261u};
        for (const char c : line) checksum = (checksum ^ static_cast<uint8_t>(c)) * 16777619u;
        os << step << " " << what << " | " << e.selection() << " | " << checksum;
        if (isFull or 24 == step % 25) os << " | " << line;
        os << "\n";
    }
    // all the steps backwards, and forwards again
    e.undo_all();
    os << "all undone | " << in_one_line(e.page()) << "\n";
    e.redo_all();
    os << "all redone | " << in_one_line(e.page()) << "\n";
}
