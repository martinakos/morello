/*
 * ct_busy_window.h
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

#include "ct_string.h"
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QWidget>

class CtMainWin;

// Thrown when the user stops an export. It is no error
struct CtExportStopped {};

// While it exists, a long work goes on. After a moment the status bar shows how far it is, with a Stop button, and the
// window does not answer to the rest of what the user does
class CtBusyWindow : public QObject
{
public:
    // For the exports. The tests make it shorter: a fast computer would end before something is shown
    static inline int s_exportAfter{300};

    // after: in milliseconds. Without the keyboard nothing but the Stop button and Escape arrives in any window:
    // for a work that reads the whole document, which must not change meanwhile
    CtBusyWindow(CtMainWin* pCtMainWin, int after, bool withKeyboard);
    ~CtBusyWindow() override;

    // To call often. False when the user wants to stop
    bool step(size_t done, size_t total, const CtString& text);

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    void _set_enabled(bool enabled);

    CtMainWin* const  _pCtMainWin;
    const int         _after;
    const bool        _withKeyboard;
    QElapsedTimer     _timer;
    QPointer<QWidget> _pFocus;
    bool              _shown{false};
};
