/*
 * tests_gui_common.h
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

#pragma once

#include "ct_actions.h"
#include "ct_app.h"
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"
#include "ct_text_iter_util.h"
#include "ct_treestore.h"
#include "ct_widgets.h"
#include "tests_common.h"
#include <QApplication>
#include <QKeyEvent>
#include <QTest>

// Tests with the window of the program. Its dialogs are not shown and count as cancelled
class GuiTest : public ::testing::Test
{
protected:
    CtMainWin* new_window() { return _app.create_window(true/*no_gui*/); }
    CtMainWin* open_document(const fs::path& filepath)
    {
        CtMainWin* pWin = new_window();
        EXPECT_TRUE(pWin->file_open(filepath, "", ""));
        return pWin;
    }
    // Also gives the window its size, so that the texts have a layout
    CtMainWin* open_shown(const fs::path& filepath)
    {
        CtMainWin* pWin = open_document(filepath);
        pWin->show();
        QApplication::processEvents();
        return pWin;
    }
    void close_window(CtMainWin* pWin)
    {
        pWin->force_exit() = true;
        _app.remove_window(pWin);
    }
    CtApp _app{CtConfig::GetCtConfig()};
};

struct PlacedObject { int offset; CtWidgetDesc desc; };

// The objects of a page, in the order of the text
inline std::vector<PlacedObject> objects_of(const CtTreeIter& treeIter)
{
    std::vector<PlacedObject> ret;
    const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
    if (not pBuffer) return ret;
    for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
        const int offset = pBuffer->get_iter_at_child_anchor(pAnchor).get_offset();
        ret.push_back(PlacedObject{offset, pAnchor->widget_desc(offset)});
    }
    return ret;
}

// The keyboard and the mouse
class GuiEventSimulator
{
public:
    static void process_pending_events() { QApplication::processEvents(); }

    static bool simulate_key_press(QWidget* pWidget, const int key, const Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        QString text;
        if (not (modifiers & (Qt::ControlModifier | Qt::AltModifier))) {
            if (Qt::Key_Return == key) text = "\r";
            else if (Qt::Key_Tab == key) text = "\t";
            else if (Qt::Key_Backspace == key) text = "\b";
            else if (key < 0x10000) text = QChar(key);
        }
        return _send(pWidget, QEvent::KeyPress, key, modifiers, text);
    }
    static bool simulate_key_release(QWidget* pWidget, const int key, const Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        return _send(pWidget, QEvent::KeyRelease, key, modifiers, QString{});
    }
    // Every key handler runs, as with a real keyboard
    static void simulate_char_typed(QWidget* pWidget, const char32_t c)
    {
        if ('\n' == c or '\t' == c) {
            simulate_key_press(pWidget, '\n' == c ? Qt::Key_Return : Qt::Key_Tab);
            return;
        }
        const char32_t upper = CtChar::to_upper(c);
        _send(pWidget, QEvent::KeyPress, static_cast<int>(upper), CtChar::is_upper(c) ? Qt::ShiftModifier : Qt::NoModifier, QString::fromUcs4(&c, 1));
    }
    static void simulate_text_typed(QWidget* pWidget, const CtString& text)
    {
        for (const uint c : text.toUcs4()) simulate_char_typed(pWidget, c);
    }
    static bool simulate_shortcut(QWidget* pWidget, const int key, const Qt::KeyboardModifiers modifiers)
    {
        QTest::keyClick(pWidget, static_cast<Qt::Key>(key), modifiers);
        process_pending_events();
        return true;
    }

private:
    static bool _send(QWidget* pWidget, const QEvent::Type type, const int key, const Qt::KeyboardModifiers modifiers, const QString& text)
    {
        if (not pWidget->hasFocus()) pWidget->setFocus();
        QKeyEvent event{type, key, modifiers, text};
        QApplication::sendEvent(pWidget, &event);
        process_pending_events();
        return event.isAccepted();
    }
};
