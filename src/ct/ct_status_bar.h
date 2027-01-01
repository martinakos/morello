/*
 * ct_status_bar.h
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

#include "ct_string.h"
#include <QFrame>
#include <array>
#include <functional>
#include <vector>

class QLabel;
class QMenu;
class QProgressBar;
class QToolButton;

// What the program is doing or, when it does nothing, the details of the selected node
class CtStatusBar : public QFrame
{
    Q_OBJECT
public:
    explicit CtStatusBar(QWidget* pParent = nullptr);

    // A message until pop() is called. Messages may be one over another
    void push(const CtString& text);
    void pop();
    // A message until the details of a node are shown again
    void update_status(const CtString& text);

    enum Field { Node, Tags, SpellCheck, WordCount, Size, Subnodes, NumFields };
    using Values = std::array<CtString, NumFields>;
    // An empty value is not shown
    void update_node_fields(const Values& values);
    void clear_node_fields();
    void set_restore_callback(std::function<void()> cb) { _restoreFieldsCb = std::move(cb); }

    void new_cursor_pos(int r, int c);
    void update_zoom_level(int zoomPercent);
    // With zoom_out or zoom_in, the commands of the buttons around the zoom
    void set_zoom_callback(std::function<void(const std::string& commandId)> cb) { _zoomCb = std::move(cb); }
    // For the list that the zoom itself opens
    void set_zoom_menu_filler(std::function<void(QMenu*)> f_fill) { _fZoomMenu = std::move(f_fill); }
    void set_canvas_editing(bool on);
    void set_ocr_text(const CtString& text);

    void set_progress_visible(bool visible);
    void set_progress(double fraction, const CtString& text);
    void set_progress_stop(bool stop) { _progressStop = stop; }
    bool is_progress_stop() const { return _progressStop; }
    bool is_stop_button(const QObject* pObject) const;

protected:
    void resizeEvent(QResizeEvent* pEvent) override;
    void paintEvent(QPaintEvent* pEvent) override;
    void changeEvent(QEvent* pEvent) override;

private:
    void _fit_fields();
    QLabel* _add_label(int marginLeft, int marginRight);
    QToolButton* _add_zoom_button(const char* objectName, const CtString& name, const CtString& toolTip);
    QLabel* _pCursorPos;
    std::array<QLabel*, NumFields> _fields;
    std::array<QFrame*, NumFields> _lines; // before each field
    Values _values;
    QLabel* _pMessage;
    QLabel* _pCanvasEdit;
    QWidget* _pZoom;
    QToolButton* _pZoomLevel;
    QLabel* _pOcr;
    QProgressBar* _pProgressBar;
    QToolButton* _pStopButton{nullptr};
    std::vector<CtString> _msgStack;
    std::function<void()> _restoreFieldsCb;
    std::function<void(const std::string& commandId)> _zoomCb;
    std::function<void(QMenu*)> _fZoomMenu;
    int _r{-1};
    int _c{-1};
    bool _progressStop{false};
};
