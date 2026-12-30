/*
 * ct_image_crop.cc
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

#include "ct_image_crop.h"
#include "ct_image.h"
#include "ct_misc_utils.h"
#include "ct_style.h"
#include "ct_text_view.h"
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>

namespace {

constexpr double HANDLE_SIZE{12.};
constexpr double GRAB_MARGIN{9.};   // from a side of the frame
constexpr double MIN_SIZE{4.};
constexpr int    BAR_GAP{8};

// Below the picture, over the page
class CropBar : public QWidget
{
public:
    explicit CropBar(QWidget* pParent) : QWidget{pParent} {
        setObjectName("image_crop_bar");
        setAttribute(Qt::WA_NoMousePropagation);
        setCursor(Qt::ArrowCursor);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const CtStyleColours& colours = CtStyleColours::get(palette());
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(colours.fieldLine);
        painter.setBrush(colours.strip);
        painter.drawRoundedRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5), 8., 8.);
    }
};

} // namespace

CtImageCrop::CtImageCrop(CtImagePng* pImage, QWidget* pPage)
 : QWidget{pImage}
 , _pImage{pImage}
 , _pPage{pPage}
 , _pBar{new CropBar{pPage}}
{
    setMouseTracking(true);
    setAttribute(Qt::WA_NoMousePropagation); // a click on the picture would follow its link
    auto pLayout = new QHBoxLayout{_pBar};
    pLayout->setContentsMargins(8, 7, 14, 7);
    pLayout->setSpacing(12);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel};
    pButtons->button(QDialogButtonBox::Ok)->setText(_("Crop"));
    pButtons->button(QDialogButtonBox::Ok)->setProperty(MAIN_BUTTON_PROPERTY, true);
    // The cell or the page of the picture keeps the focus, and with it the picture stays selected. Without the proxy, a click on
    // the bar gives the focus to the page, and a cell without the focus selects nothing
    _pBar->setFocusProxy(pImage->get_parent_view());
    for (QAbstractButton* pButton : pButtons->buttons()) pButton->setFocusPolicy(Qt::NoFocus);
    connect(pButtons, &QDialogButtonBox::accepted, this, [this]() { apply(); });
    connect(pButtons, &QDialogButtonBox::rejected, this, [this]() { cancel(); });
    pLayout->addWidget(pButtons);
    _pSize = new QLabel;
    _pSize->setObjectName("image_crop_size");
    pLayout->addWidget(_pSize);
    auto pHelp = new QLabel{_("Enter crops, Esc cancels")};
    QPalette quiet = pHelp->palette();
    quiet.setColor(QPalette::WindowText, CtStyleColours::get(palette()).quiet);
    pHelp->setPalette(quiet);
    pLayout->addWidget(pHelp);

    // The picture moves when any of these does
    for (QWidget* pWidget = pImage; pWidget; pWidget = pWidget->parentWidget()) {
        pWidget->installEventFilter(this);
        if (pWidget == pPage) break;
    }
    if (CtTextView* const pView = pImage->get_parent_view()) pView->installEventFilter(this); // its keys
    _place();
    show();
    pImage->update(); // without the colour of the selection
}

CtImageCrop::~CtImageCrop()
{
    if (_pBar) _pBar->deleteLater();
}

/*static*/ CtImageCrop* CtImageCrop::of(const QWidget* pImage)
{
    auto pCrop = pImage ? pImage->findChild<CtImageCrop*>(QString{}, Qt::FindDirectChildrenOnly) : nullptr;
    return pCrop and not pCrop->_hasEnded ? pCrop : nullptr;
}

QRect CtImageCrop::get_crop() const
{
    const QSize size = _pImage->get_orig_size();
    const QPoint start{std::clamp(qRound(_frame.left() * size.width()), 0, size.width() - 1), std::clamp(qRound(_frame.top() * size.height()), 0, size.height() - 1)};
    const QPoint end{std::clamp(qRound(_frame.right() * size.width()), start.x() + 1, size.width()), std::clamp(qRound(_frame.bottom() * size.height()), start.y() + 1, size.height())};
    return QRect{start, QSize{end.x() - start.x(), end.y() - start.y()}};
}

void CtImageCrop::apply()
{
    if (_hasEnded) return;
    const QRect crop = get_crop();
    const bool isAll = crop == QRect{QPoint{0, 0}, _pImage->get_orig_size()};
    _end();
    // This object goes away with the old picture
    if (not isAll) _signalApply.emit(crop);
}

void CtImageCrop::cancel()
{
    if (not _hasEnded) _end();
}

void CtImageCrop::_end()
{
    _hasEnded = true;
    hide();
    if (_pBar) _pBar->hide();
    _pImage->update();
    deleteLater();
    _signalEnd.emit();
}

// ---- The frame

QRectF CtImageCrop::_frame_rect() const
{
    return QRectF{_frame.x() * width(), _frame.y() * height(), _frame.width() * width(), _frame.height() * height()};
}

void CtImageCrop::_set_frame(const QRectF& rect)
{
    _frame = QRectF{rect.x() / width(), rect.y() / height(), rect.width() / width(), rect.height() / height()};
    update();
    _place();
}

int CtImageCrop::_part_at(const QPointF& pos) const
{
    const QRectF frame = _frame_rect();
    const double marginX = std::min(GRAB_MARGIN, frame.width() / 3.), marginY = std::min(GRAB_MARGIN, frame.height() / 3.);
    if (not frame.adjusted(-GRAB_MARGIN, -GRAB_MARGIN, GRAB_MARGIN, GRAB_MARGIN).contains(pos)) return Part::New;
    int sides{0};
    if (pos.x() < frame.left() + marginX) sides |= Part::Left;
    else if (pos.x() > frame.right() - marginX) sides |= Part::Right;
    if (pos.y() < frame.top() + marginY) sides |= Part::Top;
    else if (pos.y() > frame.bottom() - marginY) sides |= Part::Bottom;
    if (0 != sides) return sides;
    // all the picture cannot be moved
    return frame.width() > width() - 1. and frame.height() > height() - 1. ? Part::New : Part::Inside;
}

void CtImageCrop::_show_cursor(const QPointF& pos)
{
    switch (_part_at(pos)) {
        case Part::Left: case Part::Right: setCursor(Qt::SizeHorCursor); break;
        case Part::Top: case Part::Bottom: setCursor(Qt::SizeVerCursor); break;
        case Part::Left | Part::Top: case Part::Right | Part::Bottom: setCursor(Qt::SizeFDiagCursor); break;
        case Part::Right | Part::Top: case Part::Left | Part::Bottom: setCursor(Qt::SizeBDiagCursor); break;
        case Part::Inside: setCursor(Qt::SizeAllCursor); break;
        default: setCursor(Qt::CrossCursor); break;
    }
}

void CtImageCrop::mousePressEvent(QMouseEvent* pEvent)
{
    if (Qt::LeftButton != pEvent->button()) return;
    _dragged = _part_at(pEvent->position());
    _dragStart = pEvent->position();
    _dragFrame = _frame_rect();
}

void CtImageCrop::mouseMoveEvent(QMouseEvent* pEvent)
{
    if (_dragged < 0) return _show_cursor(pEvent->position());
    const QPointF pos{std::clamp(pEvent->position().x(), 0., static_cast<double>(width())), std::clamp(pEvent->position().y(), 0., static_cast<double>(height()))};
    if (Part::New == _dragged) {
        const QRectF rect = QRectF{_dragStart, pos}.normalized();
        _set_frame(rect.width() < MIN_SIZE or rect.height() < MIN_SIZE ? _dragFrame : rect);
        return;
    }
    const QPointF moved = pEvent->position() - _dragStart;
    QRectF rect = _dragFrame;
    if (Part::Inside == _dragged) {
        rect.moveTo(std::clamp(rect.x() + moved.x(), 0., std::max(0., width() - rect.width())), std::clamp(rect.y() + moved.y(), 0., std::max(0., height() - rect.height())));
    }
    if (_dragged & Part::Left) rect.setLeft(std::clamp(rect.left() + moved.x(), 0., std::max(0., rect.right() - MIN_SIZE)));
    if (_dragged & Part::Right) rect.setRight(std::clamp(rect.right() + moved.x(), std::min(rect.left() + MIN_SIZE, static_cast<double>(width())), static_cast<double>(width())));
    if (_dragged & Part::Top) rect.setTop(std::clamp(rect.top() + moved.y(), 0., std::max(0., rect.bottom() - MIN_SIZE)));
    if (_dragged & Part::Bottom) rect.setBottom(std::clamp(rect.bottom() + moved.y(), std::min(rect.top() + MIN_SIZE, static_cast<double>(height())), static_cast<double>(height())));
    _set_frame(rect);
}

void CtImageCrop::mouseReleaseEvent(QMouseEvent* pEvent)
{
    if (Qt::LeftButton != pEvent->button()) return;
    _dragged = -1;
    _show_cursor(pEvent->position());
}

void CtImageCrop::mouseDoubleClickEvent(QMouseEvent* pEvent)
{
    mousePressEvent(pEvent);
}

void CtImageCrop::paintEvent(QPaintEvent*)
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    const QRectF frame = _frame_rect();
    QPainter painter{this};
    QPainterPath outside;
    outside.addRect(QRectF{rect()});
    outside.addRect(frame);
    QColor veil = colours.page;
    veil.setAlpha(175);
    painter.fillPath(outside, veil);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen{colours.accent, 1.5});
    painter.drawRect(frame.adjusted(0.75, 0.75, -0.75, -0.75));
    // inside the picture, because a cell of a table shows nothing out of it
    const double size = std::min({HANDLE_SIZE, frame.width() / 4., frame.height() / 4.});
    painter.setPen(QPen{colours.accent, 2.});
    painter.setBrush(colours.field);
    for (const double x : {0., 0.5, 1.}) {
        for (const double y : {0., 0.5, 1.}) {
            if (0.5 == x and 0.5 == y) continue;
            const QPointF middle{std::clamp(frame.left() + x * frame.width(), size / 2., width() - size / 2.), std::clamp(frame.top() + y * frame.height(), size / 2., height() - size / 2.)};
            painter.drawRoundedRect(QRectF{middle - QPointF{size / 2., size / 2.}, QSizeF{size, size}}.adjusted(1., 1., -1., -1.), 2., 2.);
        }
    }
}

// ---- Where it is, and the keys

void CtImageCrop::_place()
{
    if (_hasEnded) return;
    const QRect picture = _pImage->get_picture_rect();
    if (geometry() != picture) setGeometry(picture);
    if (not _pBar) return;
    // The page shows another node, and the picture is not in it any more
    if (not _pPage->isAncestorOf(_pImage)) {
        _pBar->hide();
        return;
    }
    const QSize shown = _pImage->get_display_size();
    _pSize->setText(QString{"%1 × %2"}.arg(std::max(1, qRound(_frame.width() * shown.width()))).arg(std::max(1, qRound(_frame.height() * shown.height()))));
    _pBar->adjustSize();
    // Below the picture, and always where it can be seen
    const QPoint below = _pImage->mapTo(_pPage, picture.bottomLeft()) + QPoint{0, BAR_GAP};
    _pBar->move(std::clamp(below.x(), 4, std::max(4, _pPage->width() - _pBar->width() - 20)), std::clamp(below.y(), 4, std::max(4, _pPage->height() - _pBar->height() - BAR_GAP)));
    const bool isShown = _pImage->isVisibleTo(_pPage);
    if (isShown == _pBar->isHidden()) _pBar->setVisible(isShown);
    if (isShown) _pBar->raise();
}

// True for the keys that the page must not see: what is typed would take the place of the picture
bool CtImageCrop::_key_pressed(const QKeyEvent* pEvent)
{
    if (pEvent->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    if (Qt::Key_Return == pEvent->key() or Qt::Key_Enter == pEvent->key()) apply();
    else if (Qt::Key_Escape == pEvent->key()) cancel();
    else return pEvent->key() < Qt::Key_F1 or pEvent->key() > Qt::Key_F35;
    return true;
}

bool CtImageCrop::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (_hasEnded) return false;
    const bool isOfView = pObject == _pImage->get_parent_view();
    switch (pEvent->type()) {
        case QEvent::Move: case QEvent::Resize: case QEvent::Show: case QEvent::Hide:
            // after all of them have moved
            QMetaObject::invokeMethod(this, [this]() { _place(); }, Qt::QueuedConnection);
            break;
        case QEvent::ShortcutOverride: {
            const auto pKey = static_cast<QKeyEvent*>(pEvent);
            const bool isOfFrame = Qt::Key_Return == pKey->key() or Qt::Key_Enter == pKey->key() or Qt::Key_Escape == pKey->key();
            if (not isOfView or not isOfFrame or pKey->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) break;
            pEvent->accept();
            return true;
        }
        case QEvent::KeyPress: return isOfView and _key_pressed(static_cast<QKeyEvent*>(pEvent));
        case QEvent::InputMethod: return isOfView;
        default: break;
    }
    return false;
}
