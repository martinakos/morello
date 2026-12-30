/*
 * text_engine_gtk.cpp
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

// Makes text_engine_gtk.txt, what the text buffer of GTK does with text_engine_scenario.h:
// g++ -std=c++17 text_engine_gtk.cpp -o /tmp/text_engine_gtk $(pkg-config --cflags --libs gtkmm-3.0)
// xvfb-run -a env GDK_BACKEND=x11 /tmp/text_engine_gtk > text_engine_gtk.txt

#include "text_engine_scenario.h"
#include <gtkmm.h>
#include <iostream>
#include <set>

struct GtkEngine
{
    Glib::RefPtr<Gtk::TextBuffer> buf{Gtk::TextBuffer::create()};
    Glib::RefPtr<Gtk::TextTag> tag(const char* name) { auto t = buf->get_tag_table()->lookup(name); return t ? t : buf->create_tag(name); }
    Gtk::TextIter iter(const int offset) { return buf->get_iter_at_offset(offset); }
    int count() { return buf->get_char_count(); }
    int lines() { return buf->get_line_count(); }
    int offset(const Gtk::TextIter& i) { return i.get_offset(); }
    int line_offset(const Gtk::TextIter& i) { return i.get_line_offset(); }
    void insert(const int offset, const char* text) { buf->insert(iter(offset), text); }
    void insert_tagged(const int offset, const char* text, const char* name) { buf->insert_with_tag(iter(offset), text, tag(name)); }
    void erase(const int a, const int b) { buf->erase(iter(a), iter(b)); }
    void insert_object(const int offset) { buf->create_child_anchor(iter(offset)); }
    void apply(const char* name, const int a, const int b) { buf->apply_tag(tag(name), iter(a), iter(b)); }
    void remove(const char* name, const int a, const int b) { buf->remove_tag(tag(name), iter(a), iter(b)); }
    bool forward_toggle(Gtk::TextIter& i, const char* name) { return gtk_text_iter_forward_to_tag_toggle(i.gobj(), name ? tag(name)->gobj() : nullptr); }
    bool backward_toggle(Gtk::TextIter& i, const char* name) { return gtk_text_iter_backward_to_tag_toggle(i.gobj(), name ? tag(name)->gobj() : nullptr); }
    template<class T> std::string names(const T& list) { std::set<std::string> s; for (auto& t : list) s.insert(t->property_name().get_value()); std::string r; for (auto& n : s) r += "[" + n + "]"; return r; }
    std::string tags(const Gtk::TextIter& i) { return names(i.get_tags()); }
    std::string toggled(const Gtk::TextIter& i, const bool on) { return names(i.get_toggled_tags(on)); }
    bool has_object(const Gtk::TextIter& i) { return static_cast<bool>(i.get_child_anchor()); }
    std::string content() {
        std::string out, last;
        for (Gtk::TextIter i = buf->begin(); not i.is_end(); i.forward_char()) {
            const std::string t = tags(i);
            if (t != last) out += "{" + t + "}";
            last = t;
            if (has_object(i)) out += "<O>";
            else if ('\n' == i.get_char()) out += "\\n";
            else out += Glib::ustring(1, i.get_char());
        }
        return out;
    }
};

int main(int argc, char** argv)
{
    Gtk::Main kit{argc, argv};
    dump_iterators<GtkEngine>(std::cout);
    for (const uint32_t seed : {1u, 2u, 3u}) dump_edits<GtkEngine>(std::cout, seed, 400);
}
