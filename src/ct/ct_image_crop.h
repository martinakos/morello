/*
 * ct_image_crop.h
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

#include "ct_signal.h"
#include <QPointer>
#include <QWidget>

class CtImagePng;
class QLabel;

// The frame over a picture of the page that says which part of it stays. Enter, the button Crop or the command again cut the picture, and Escape,
// the button Cancel or a click somewhere else leave it as it is. It goes away with the picture
class CtImageCrop : public QWidget
{
    Q_OBJECT
public:
    // The buttons are shown over pPage, below the picture
    CtImageCrop(CtImagePng* pImage, QWidget* pPage);
    ~CtImageCrop() override;

    // Null when the picture is not being cut
    static CtImageCrop* of(const QWidget* pImage);

    // In the pixels of the picture itself
    QRect get_crop() const;
    void  apply();
    void  cancel();
    CtSignal<void(QRect)>& signal_apply() { return _signalApply; }
    CtSignal<void()>&      signal_end() { return _signalEnd; }

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    enum Part { New = 0, Left = 1, Right = 2, Top = 4, Bottom = 8, Inside = 16 };

    QRectF _frame_rect() const;                 // on the screen
    int    _part_at(const QPointF& pos) const;  // sides of the frame, or one of the others
    void   _show_cursor(const QPointF& pos);
    void   _set_frame(const QRectF& rect);
    void   _place();
    void   _end();
    bool   _key_pressed(const QKeyEvent* pEvent);

    CtImagePng* const _pImage;
    QWidget* const    _pPage;
    QPointer<QWidget> _pBar;
    QLabel*           _pSize{nullptr};
    QRectF            _frame{0., 0., 1., 1.};   // in parts of the picture, so that the zoom does not change it
    int               _dragged{-1};
    QPointF           _dragStart;
    QRectF            _dragFrame;
    bool              _hasEnded{false};
    CtSignal<void(QRect)> _signalApply;
    CtSignal<void()>      _signalEnd;
};
