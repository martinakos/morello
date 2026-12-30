/*
 * program_gtk.cpp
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

// Makes program_gtk.txt, what cherrytree-docmodel does with program_scenario.h. program_gtk.sh
// builds it with the libraries of a build of cherrytree-docmodel, and runs it.

#include "program_scenario.h"
#include "ct_app.h"
#include "ct_actions.h"
#include "ct_command_bridge.h"
#include "ct_document_model.h"
#include "ct_main_win.h"
#include <cstring>
#include <iostream>

class GtkProgram
{
public:
    explicit GtkProgram(CtMainWin* pWin) : _pWin{pWin} {}

    CtActions* actions() { return _pWin->get_ct_actions(); }
    void settle() { while (gtk_events_pending()) gtk_main_iteration(); }
    int count() { return _buffer()->get_char_count(); }
    void select(const int a, const int b) { _buffer()->select_range(_buffer()->get_iter_at_offset(b), _buffer()->get_iter_at_offset(a)); (void)page(); }
    void type(const char* text) { for (const gunichar c : Glib::ustring{text}) _press(gdk_unicode_to_keyval(c)); }
    void key(const ScenarioKey key) {
        _press(ScenarioKey::Enter == key ? GDK_KEY_Return : ScenarioKey::Tab == key ? GDK_KEY_Tab : ScenarioKey::Delete == key ? GDK_KEY_Delete : GDK_KEY_BackSpace);
    }
    std::string selection() {
        return std::to_string(_buffer()->get_iter_at_mark(_buffer()->get_insert()).get_offset()) + " " +
               std::to_string(_buffer()->get_iter_at_mark(_buffer()->get_selection_bound()).get_offset());
    }
    std::string page() {
        CtCommandBridge* const pBridge = _pWin->get_command_bridge();
        const auto nodeId = _pWin->curr_tree_iter().get_node_id();
        pBridge->endTextEditSession();
        const std::string page = pBridge->getDocumentModel()->getNodeById(nodeId)->getContent().toXml();
        pBridge->beginTextEditSession(nodeId);
        return page;
    }
    void undo_all() { for (int i = 0; i < 600 and _pWin->get_command_bridge()->canUndo(); ++i) { actions()->requested_step_back(); settle(); } }
    void redo_all() { for (int i = 0; i < 600 and _pWin->get_command_bridge()->canRedo(); ++i) { actions()->requested_step_ahead(); settle(); } }

private:
    Glib::RefPtr<Gtk::TextBuffer> _buffer() { return _pWin->get_text_view().get_buffer(); }
    void _press(const guint keyval) {
        Gtk::Widget& view = _pWin->get_text_view().mm();
        g_object_set(view.gobj(), "im-module", "gtk-im-context-simple", nullptr);
        for (const GdkEventType type : {GDK_KEY_PRESS, GDK_KEY_RELEASE}) {
            _focus(view);
            GdkEvent* event = gdk_event_new(type);
            event->key.window = GDK_WINDOW(g_object_ref(view.get_window()->gobj()));
            event->key.time = GDK_CURRENT_TIME;
            event->key.keyval = keyval;
            GdkKeymapKey* keys = nullptr;
            gint numKeys = 0;
            if (gdk_keymap_get_entries_for_keyval(gdk_keymap_get_for_display(gdk_display_get_default()), keyval, &keys, &numKeys)) {
                event->key.hardware_keycode = keys[0].keycode;
                event->key.group = keys[0].group;
                g_free(keys);
            }
            gdk_event_set_device(event, gdk_seat_get_keyboard(gdk_display_get_default_seat(gdk_display_get_default())));
            gtk_widget_event(GTK_WIDGET(view.gobj()), event);
            gdk_event_free(event);
            settle();
        }
    }
    void _focus(Gtk::Widget& widget) {
        if (not widget.is_focus()) widget.grab_focus();
        if (_pWin->has_toplevel_focus()) return;
        GdkEvent* event = gdk_event_new(GDK_FOCUS_CHANGE);
        event->focus_change.window = GDK_WINDOW(g_object_ref(_pWin->get_window()->gobj()));
        event->focus_change.in = TRUE;
        gtk_widget_event(GTK_WIDGET(_pWin->gobj()), event);
        gdk_event_free(event);
        settle();
    }
    CtMainWin* const _pWin;
};

class ScenarioApp : public CtApp
{
public:
    ScenarioApp(const char* document, const uint32_t seed) : CtApp{"_program_scenario", Gio::APPLICATION_NON_UNIQUE}, _document{document}, _seed{seed} { _no_gui = true; }

private:
    void on_activate() final {
        _on_startup();
        // the messages are closed at once
        Glib::signal_timeout().connect([]() {
            for (Gtk::Window* pWindow : Gtk::Window::list_toplevels()) {
                if (auto pDialog = dynamic_cast<Gtk::Dialog*>(pWindow); pDialog and pDialog->get_visible()) pDialog->response(Gtk::RESPONSE_CANCEL);
            }
            return true;
        }, 5);
        CtMainWin* pWin = _create_window(true/*start_hidden*/);
        if (not pWin->file_open(_document, "", "", "")) std::exit(1);
        pWin->show_all();
        GtkProgram program{pWin};
        program.settle();
        auto iter = pWin->get_tree_store().get_node_from_node_name("b");
        pWin->get_tree_view().set_cursor_safe(static_cast<Gtk::TreeModel::iterator>(iter));
        program.settle();
        run_program_scenario(std::cout, program, _seed, 200);
        pWin->force_exit() = true;
        remove_window(*pWin);
        quit();
    }
    const char* const _document;
    const uint32_t    _seed;
};

int main(int argc, char** argv)
{
    if (3 != argc) return 2; // DOCUMENT SEED
    // the messages of the program go somewhere else
    spdlog::set_level(spdlog::level::off);
    fs::register_exe_path_detect_if_portable(argv[0]);
    std::cout << std::unitbuf;
    ScenarioApp app{argv[1], static_cast<uint32_t>(std::atoi(argv[2]))};
    return app.run();
}
