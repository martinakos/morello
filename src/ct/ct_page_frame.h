/*
 * ct_page_frame.h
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

#include <QImage>
#include <QWidget>

class CtTextView;

// The page of a window, as a sheet that lies on a desk: its top and its side at the tree have a border and a shadow, and
// it goes on below the other sides. It does not move when the page scrolls
class CtPageFrame : public QWidget
{
public:
    explicit CtPageFrame(CtTextView* pTextView);

    // Without the border, the page has all the place
    void set_border(bool on);

    // What is between the tree and the page, when the tree is shown. The shadow goes on over it
    void set_handle(QWidget* pHandle);

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;
    void paintEvent(QPaintEvent* pEvent) override;
    void changeEvent(QEvent* pEvent) override;

private:
    bool   _is_mirrored() const { return Qt::RightToLeft == layoutDirection(); }
    void   _apply_margins();
    void   _paint_sheet(QPainter& painter, const QRect& area) const;
    // What is outside the round corner, to paint it over the page
    QImage _corner_image(qreal pixelRatio) const;

    CtTextView* const _pTextView;
    QWidget*          _pHandle{nullptr};
    bool              _hasBorder{true};
};
