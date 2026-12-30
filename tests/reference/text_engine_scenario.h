/*
 * text_engine_scenario.h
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

// The same operations on a text buffer of GTK and on one of Morello, written as text. The
// program text_engine_gtk.cpp makes text_engine_gtk.txt with it, and tests_text_buffer.cpp
// compares. E is a class with the few things that are different. All offsets are characters

#include <algorithm>
#include <cstdint>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

struct ScenarioText { const char* text; std::vector<int> objects; struct { int start, end; const char* tag; } tags[4]; };

inline const std::vector<ScenarioText>& scenario_texts()
{
    static const std::vector<ScenarioText> texts{
        {"", {}, {}},
        {"a", {}, {{0, 1, "weight_heavy"}}},
        {"\n", {}, {{0, 1, "weight_heavy"}}},
        {"\n\n", {}, {{1, 2, "style_italic"}}},
        {"no final newline", {}, {{3, 8, "weight_heavy"}, {5, 12, "style_italic"}}},
        {"one\ntwo three\n\nfour\n", {}, {{0, 4, "weight_heavy"}, {4, 7, "weight_heavy"}, {2, 16, "style_italic"}, {13, 15, "foreground_#ff0000"}}},
        {"a\xF0\x9F\x98\x80" "b\n\xF0\x9F\x98\x80\xF0\x9F\x98\x80\n", {}, {{1, 2, "weight_heavy"}, {4, 6, "style_italic"}}},
        {"x\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7 e\xCC\x81 caf\xC3\xA9\ny", {}, {{1, 4, "weight_heavy"}}},
        {"\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D abc\n\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7\n", {}, {{2, 6, "weight_heavy"}}},
        {"ab\ncd\n", {0, 3, 4, 9}, {{1, 5, "weight_heavy"}, {4, 9, "style_italic"}}},
        {"end", {3}, {{2, 4, "weight_heavy"}}},
    };
    return texts;
}

template<class E> void dump_iterators(std::ostream& os)
{
    int textNum{0};
    for (const ScenarioText& t : scenario_texts()) {
        E e;
        e.insert(0, t.text);
        for (const int offset : t.objects) e.insert_object(offset);
        for (const auto& tag : t.tags) if (tag.tag) e.apply(tag.tag, tag.start, tag.end);
        const int count = e.count();
        os << "text " << textNum++ << " chars " << count << " lines " << e.lines() << "\n";
        for (int offset = 0; offset <= count; ++offset) {
            const auto iter = e.iter(offset);
            os << offset << " c" << static_cast<uint32_t>(iter.get_char()) << " l" << iter.get_line() << "," << e.line_offset(iter)
               << (iter.starts_line() ? " start" : "") << (iter.ends_line() ? " end" : "") << (iter.is_end() ? " END" : "") << (iter ? " ok" : "");
            auto move = [&](const char* name, auto f) { auto i = iter; const bool ret = f(i); os << " " << name << (ret ? "+" : "-") << e.offset(i); };
            move("fc", [](auto& i) { return i.forward_char(); });
            move("bc", [](auto& i) { return i.backward_char(); });
            move("fl", [](auto& i) { return i.forward_line(); });
            move("bl", [](auto& i) { return i.backward_line(); });
            move("fe", [](auto& i) { return i.forward_to_line_end(); });
            move("l0", [](auto& i) { i.set_line_offset(0); return true; });
            move("ft", [&](auto& i) { return e.forward_toggle(i, nullptr); });
            move("bt", [&](auto& i) { return e.backward_toggle(i, nullptr); });
            move("fw", [&](auto& i) { return e.forward_toggle(i, "weight_heavy"); });
            move("bw", [&](auto& i) { return e.backward_toggle(i, "weight_heavy"); });
            os << " tags" << e.tags(iter) << " on" << e.toggled(iter, true) << " off" << e.toggled(iter, false) << (e.has_object(iter) ? " object" : "") << "\n";
        }
    }
}

// Random edits. The numbers come from here, so they are the same everywhere
template<class E> void dump_edits(std::ostream& os, const uint32_t seed, const int steps)
{
    static const char* const pieces[] = {"a", "bc", " ", "\n", "x\ny", "\xF0\x9F\x98\x80", "\xC3\xA9", "\n\n", "word word", "\xD7\xA9", "\t", "3. "};
    static const char* const tags[] = {"weight_heavy", "style_italic", "foreground_#ff0000", "scale_h1", "justification_center", "link_webs http://a.b", "family_monospace"};
    uint32_t state{seed};
    auto rnd = [&state](const int limit) { state = state * 1664525u + 1013904223u; return static_cast<int>((state >> 8) % static_cast<uint32_t>(limit)); };
    E e;
    for (int step = 0; step < steps; ++step) {
        const int count = e.count();
        const int a = rnd(count + 1);
        const int b = std::min(count, a + rnd(12));
        switch (rnd(10)) {
            case 0: case 1: case 2: case 3: e.insert(a, pieces[rnd(12)]); break;
            case 4: if (count > 60 or 0 == rnd(4)) e.erase(a, b); break;
            case 5: case 6: e.apply(tags[rnd(7)], a, b); break;
            case 7: e.remove(tags[rnd(7)], a, b); break;
            case 8: e.insert_object(a); break;
            case 9: {
                // in steps: the order in which the arguments of a call are worked out depends on the compiler
                const char* const tag = tags[rnd(7)];
                e.insert_tagged(a, pieces[rnd(12)], tag);
            } break;
        }
        // the whole text now and then, and a checksum of it at every step
        const std::string content = e.content();
        uint32_t checksum{2166136261u};
        for (const char c : content) checksum = (checksum ^ static_cast<uint8_t>(c)) * 16777619u;
        os << step << " " << checksum << " " << (0 == step % 50 ? content : "") << "\n";
    }
}
