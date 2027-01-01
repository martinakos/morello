/*
 * ct_page_frame.cc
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

#include "ct_page_frame.h"
#include "ct_style.h"
#include "ct_text_view.h"
#include <QEvent>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {

constexpr int RADIUS{CtTextView::CORNER_SIZE};
constexpr int GAP{8};    // from the sheet to what is around it
constexpr int SHADOW{7}; // its first two steps can hardly be seen: they look like a free space around it

QPainterPath round_rect(const QRectF& rect, const qreal radius)
{
    QPainterPath path;
    path.addRoundedRect(rect, radius, radius);
    return path;
}

// What is around the sheet, the line of its border, and how dark the shadow is: its first step has this opacity, and
// each one nearer to the sheet adds more
struct Colours { QColor desk, line; int shadow; };

Colours colours_of(const QPalette& palette)
{
    const CtStyleColours& colours = CtStyleColours::get(palette);
    const auto f_mix = [](const QColor& a, const QColor& b, const double part) {
        const auto f_one = [part](const int x, const int y) { return static_cast<int>(std::lround(x + (y - x) * part)); };
        return QColor{f_one(a.red(), b.red()), f_one(a.green(), b.green()), f_one(a.blue(), b.blue())};
    };
    // on a dark desk a shadow cannot be seen: the desk is lighter than the rest of the window
    if (colours.strip.lightness() < 128) return Colours{f_mix(colours.tabs, colours.text, 0.1), f_mix(colours.tabs, colours.text, 0.25), 5};
    // the line is where the shadow is darkest
    return Colours{f_mix(colours.strip, colours.tabs, 0.7), f_mix(colours.line, Qt::black, 0.17), 2};
}

} // namespace

CtPageFrame::CtPageFrame(CtTextView* pTextView)
 : _pTextView{pTextView}
{
    auto pLayout = new QHBoxLayout{this};
    pLayout->addWidget(pTextView);
    _apply_margins();
    pTextView->set_corner_painter([this](QPainter& painter) {
        if (not _hasBorder) return;
        painter.drawImage(QPoint{0, 0}, _corner_image(painter.device()->devicePixelRatio()));
    });
}

void CtPageFrame::set_border(const bool on)
{
    _hasBorder = on;
    _apply_margins();
    // also when only the colours have changed
    update();
    _pTextView->viewport()->update();
    if (_pHandle) _pHandle->update();
}

void CtPageFrame::set_handle(QWidget* pHandle)
{
    _pHandle = pHandle;
    _pHandle->installEventFilter(this);
    _apply_margins();
}

bool CtPageFrame::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (pObject != _pHandle) return QWidget::eventFilter(pObject, pEvent);
    switch (pEvent->type()) {
        case QEvent::ShowToParent: case QEvent::HideToParent: case QEvent::Resize:
            _apply_margins();
            break;
        case QEvent::Paint: {
            if (not _hasBorder) break;
            QPainter painter{_pHandle};
            const QPoint place = _pHandle->mapTo(window(), QPoint{0, 0}) - mapTo(window(), QPoint{0, 0});
            painter.translate(-place);
            _paint_sheet(painter, QRect{place, _pHandle->size()});
            return true;
        }
        default: break;
    }
    return QWidget::eventFilter(pObject, pEvent);
}

void CtPageFrame::_apply_margins()
{
    if (not _hasBorder) return layout()->setContentsMargins(0, 0, 0, 0);
    const int side = _pHandle and not _pHandle->isHidden() ? std::max(1, GAP - _pHandle->width()) : GAP;
    layout()->setContentsMargins(_is_mirrored() ? 0 : side, GAP, _is_mirrored() ? side : 0, 0);
}

void CtPageFrame::_paint_sheet(QPainter& painter, const QRect& area) const
{
    const Colours colours = colours_of(palette());
    painter.fillRect(area, colours.desk);
    painter.setRenderHint(QPainter::Antialiasing);
    // the other sides are outside the window
    const int beyond = 2 * (RADIUS + SHADOW);
    const QRectF sheet = QRectF{_pTextView->geometry()}.adjusted(_is_mirrored() ? -beyond : 0, 0, _is_mirrored() ? 0 : beyond, beyond);
    for (int i = SHADOW; i > 0; --i) painter.fillPath(round_rect(sheet.adjusted(-i, 1 - i, i, i), RADIUS + i), QColor{0, 0, 0, colours.shadow * (SHADOW + 1 - i)});
    painter.fillPath(round_rect(sheet.adjusted(-1, -1, 1, 1), RADIUS + 1), colours.line);
    painter.fillPath(round_rect(sheet, RADIUS), _pTextView->palette().color(QPalette::Base));
}

QImage CtPageFrame::_corner_image(const qreal pixelRatio) const
{
    QImage image{QSize{RADIUS, RADIUS} * pixelRatio, QImage::Format_ARGB32_Premultiplied};
    image.setDevicePixelRatio(pixelRatio);
    image.fill(Qt::transparent);
    QPainter painter{&image};
    const QRect place = _pTextView->geometry();
    const QPointF corner = _is_mirrored() ? QPointF(place.right() + 1 - RADIUS, place.top()) : QPointF(place.topLeft());
    painter.translate(-corner);
    _paint_sheet(painter, place);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    const int beyond = 2 * RADIUS;
    painter.fillPath(round_rect(QRectF{place}.adjusted(_is_mirrored() ? -beyond : 0, 0, _is_mirrored() ? 0 : beyond, beyond), RADIUS), Qt::black);
    return image;
}

void CtPageFrame::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    _paint_sheet(painter, rect());
}

void CtPageFrame::changeEvent(QEvent* pEvent)
{
    if (QEvent::LayoutDirectionChange == pEvent->type()) _apply_margins();
    QWidget::changeEvent(pEvent);
}
