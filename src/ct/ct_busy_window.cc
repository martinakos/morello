/*
 * ct_busy_window.cc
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

#include "ct_busy_window.h"
#include "ct_actions.h"
#include "ct_main_win.h"
#include "ct_status_bar.h"
#include "ct_text_view.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <algorithm>

CtBusyWindow::CtBusyWindow(CtMainWin* pCtMainWin, const int after, const bool withKeyboard)
 : _pCtMainWin{pCtMainWin}
 , _after{after}
 , _withKeyboard{withKeyboard}
{
    _pCtMainWin->get_status_bar().set_progress_stop(false);
    if (not _withKeyboard) {
        CtMainWin::work_started();
        qApp->installEventFilter(this);
    }
    _timer.start();
}

CtBusyWindow::~CtBusyWindow()
{
    if (not _withKeyboard) {
        qApp->removeEventFilter(this);
        CtMainWin::work_ended();
    }
    if (_shown) {
        _set_enabled(true);
        _pCtMainWin->get_status_bar().set_progress_visible(false);
    }
}

bool CtBusyWindow::step(const size_t done, const size_t total, const CtString& text)
{
    CtStatusBar& statusBar = _pCtMainWin->get_status_bar();
    if (_timer.elapsed() < (_shown ? std::min(100, _after) : _after)) return not statusBar.is_progress_stop();
    if (not _shown) {
        _shown = true;
        statusBar.set_progress_visible(true);
        _set_enabled(false);
    }
    statusBar.set_progress(total > 0u ? static_cast<double>(done) / static_cast<double>(total) : 0.0, text);
    QApplication::processEvents();
    _timer.restart();
    return not statusBar.is_progress_stop();
}

void CtBusyWindow::_set_enabled(const bool enabled)
{
    if (not enabled) _pFocus = QApplication::focusWidget();
    _pCtMainWin->get_tree_view().setEnabled(enabled);
    _pCtMainWin->get_text_view().setEnabled(enabled);
    _pCtMainWin->get_tool_strip().setEnabled(enabled);
    if (QDialog* const pDialog = _pCtMainWin->get_ct_actions()->find_state().pDialog) pDialog->setEnabled(enabled);
    if (enabled and _pFocus) _pFocus->setFocus();
}

bool CtBusyWindow::eventFilter(QObject* pObject, QEvent* pEvent)
{
    // a message has to be answered
    if (not pObject->isWidgetType() or QApplication::activeModalWidget()) return false;
    CtStatusBar& statusBar = _pCtMainWin->get_status_bar();
    switch (pEvent->type()) {
        case QEvent::Close: // after the work, the window can be closed
            if (not qobject_cast<CtMainWin*>(pObject)) return false;
            statusBar.set_progress_stop(true);
            pEvent->ignore();
            return true;
        case QEvent::KeyPress:
            if (Qt::Key_Escape == static_cast<QKeyEvent*>(pEvent)->key()) statusBar.set_progress_stop(true);
            return true;
        case QEvent::KeyRelease: case QEvent::Shortcut: case QEvent::ShortcutOverride: case QEvent::InputMethod:
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick: case QEvent::ContextMenu: case QEvent::Wheel:
        case QEvent::DragEnter: case QEvent::DragMove: case QEvent::Drop:
            return not statusBar.is_stop_button(pObject);
        default:
            return false;
    }
}
