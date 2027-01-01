/*
 * ct_page_context.h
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

#include "ct_config.h"
#include "ct_text_buffer.h"
#include <QPoint>
#include <functional>
#include <optional>

class CtAnchoredWidget;
class CtTextView;
class QMimeData;
class QWidget;

// What the text views and the objects of a page need from the rest of the program.
// The main window implements it. As it is here, it works for a text view on its own
class CtPageContext
{
public:
    CtPageContext(CtConfig* pCtConfig, const CtTextTagTablePtr& pTagTable) : _pCtConfig{pCtConfig}, _pTagTable{pTagTable} {}
    virtual ~CtPageContext() = default;
    CtPageContext(const CtPageContext&) = delete;
    CtPageContext& operator=(const CtPageContext&) = delete;

    CtConfig* get_ct_config() const { return _pCtConfig; }
    const CtTextTagTablePtr& get_text_tag_table() const { return _pTagTable; }
    CtTextBufferPtr get_new_text_buffer(const CtString& text = "") const;

    // 1.0 is the size chosen in the preferences
    double get_rt_zoom_scale_factor() const;
    // Without a value it goes back to the size chosen in the preferences. The line at this place of the screen stays
    // there; without a place, the one of the cursor
    void zoom_text(std::optional<bool> is_increase, std::optional<QPoint> globalPos = std::nullopt);
    // 100 is the size chosen in the preferences. The line of the cursor stays in its place
    void zoom_text_to(int percent);
    // Reads the fonts and the colours of the configuration
    void apply_fonts();
    virtual void on_zoom_changed() {}
    // Called before the zoom changes. What it gives is called after it, and scrolls the pages
    virtual std::function<void()> keep_place_in_zoom(const std::optional<QPoint>& /*globalPos*/) { return {}; }

    virtual bool page_is_read_only() const { return false; }
    // The user wants to change the page. When it is not possible it says why
    virtual bool page_can_change() { return not page_is_read_only(); }

    // The user is about to write in it
    virtual void text_will_change(CtTextView&) {}
    // What was typed until now, and what comes next, are two steps for the undo
    virtual void text_undo_point(CtTextView&) {}
    // Runs a change of the format as one step for the undo
    virtual void format_change(CtTextView&, const char* /*name*/, const std::function<void()>& f_change) { f_change(); }
    // Gives an attribute to the selected text
    virtual void apply_tag_to_selection(CtTextView& view, const std::string& property, const std::string& value);

    virtual int64_t get_node_id_from_name(const CtString& /*name*/) const { return 0; }
    virtual CtString get_link_tooltip(const CtString& link) const;
    virtual void link_clicked(CtTextView&, const CtString& /*link*/, bool /*from_wheel*/) {}

    virtual void cursor_moved(CtTextView&) {}
    virtual void text_context_menu(CtTextView&, const QPoint& /*globalPos*/) {}
    virtual void view_got_focus(CtTextView&) {}
    // The focus is in another part of the window
    virtual void view_lost_focus(CtTextView&) {}

    virtual void clipboard_copy(CtTextView&) {}
    virtual void clipboard_cut(CtTextView&) {}
    virtual void clipboard_paste(CtTextView&) {}
    // For a drag of the selected text
    virtual QMimeData* selection_to_mime(CtTextView& view);
    // Data dropped at the cursor. False when a part of it could not be put there
    virtual bool mime_dropped(CtTextView& view, const QMimeData* pData);
    // Runs a move of text from one place of the page to another as one step for the undo. The places can be in cells
    virtual void text_move(CtTextView& /*from*/, CtTextView& /*to*/, const std::function<void()>& f_move) { f_move(); }

    // An object was clicked. It is already selected
    virtual void object_clicked(CtAnchoredWidget*, Qt::MouseButton, bool /*double_click*/, const QPoint& /*globalPos*/) {}
    // The object itself changed something that is saved
    virtual void object_changed(CtAnchoredWidget*) {}

private:
    void _remember_normal_font_sizes();
    bool _has_monospace_font() const;
    void _set_font_sizes(double size, double monospaceSize, const std::optional<QPoint>& globalPos);

protected:
    CtConfig* const _pCtConfig;
    const CtTextTagTablePtr _pTagTable;
};
