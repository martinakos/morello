/*
 * ct_tree_view.cc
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

#include "ct_tree_view.h"
#include "ct_config.h"
#include "ct_icons.h"
#include "ct_style.h"
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMimeData>
#include <QPainter>
#include <QPixmapCache>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// Two icons before the name: the one of the node, and the small one that says that it is
// read only, protected or left out of the searches
class TreeDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
protected:
    void initStyleOption(QStyleOptionViewItem* pOption, const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(pOption, index);
        const QString auxName = index.data(CtTreeStore::ROLE_AUX_ICON).toString();
        if (auxName.isEmpty()) return;
        const QSize size = pOption->decorationSize;
        const qreal dpr = pOption->widget ? pOption->widget->devicePixelRatioF() : 1.0;
        const int gap = 2;
        const QString key = QString{"ct_tree_%1_%2_%3_%4"}.arg(pOption->icon.cacheKey()).arg(auxName).arg(size.width()).arg(dpr);
        QPixmap both;
        if (not QPixmapCache::find(key, &both)) {
            both = QPixmap{QSizeF{(2 * size.width() + gap) * dpr, size.height() * dpr}.toSize()};
            both.setDevicePixelRatio(dpr);
            both.fill(Qt::transparent);
            QPainter painter{&both};
            pOption->icon.paint(&painter, QRect{QPoint{0, 0}, size});
            CtIcons::icon(auxName.toStdString()).paint(&painter, QRect{QPoint{size.width() + gap, 0}, size});
            painter.end();
            QPixmapCache::insert(key, both);
        }
        QIcon icon;
        // the same picture in the selected row
        icon.addPixmap(both, QIcon::Normal);
        icon.addPixmap(both, QIcon::Selected);
        pOption->icon = icon;
        pOption->decorationSize = QSize{2 * size.width() + gap, size.height()};
    }
};

} // namespace

CtTreeView::CtTreeView(CtConfig* pCtConfig, QWidget* pParent/*= nullptr*/)
 : QTreeView{pParent}
 , _pCtConfig{pCtConfig}
{
    setItemDelegate(new TreeDelegate{this});
    setHeaderHidden(true);
    setUniformRowHeights(true);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDefaultDropAction(Qt::MoveAction);
    setAutoScroll(true);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    // a long name goes on to the right, with a scroll bar
    header()->setStretchLastSection(true);
    header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    apply_config();
}

void CtTreeView::set_tree_store(CtTreeStore* pTreeStore)
{
    _pTreeStore = pTreeStore;
    setModel(pTreeStore);
    if (pTreeStore) {
        const int size = pTreeStore->get_tree_icon_size();
        setIconSize(QSize{size, size});
    }
}

void CtTreeView::apply_config()
{
    QPalette colours = palette();
    const auto f_set = [&](const QPalette::ColorRole role, const std::string& text) {
        const QColor color = to_qcolor(text);
        if (color.isValid()) colours.setColor(role, color);
    };
    f_set(QPalette::Text, _pCtConfig->ttDefFg);
    f_set(QPalette::Base, _pCtConfig->ttDefBg);
    f_set(QPalette::HighlightedText, _pCtConfig->ttSelFg);
    f_set(QPalette::Highlight, _pCtConfig->ttSelBg);
    colours.setColor(QPalette::Mid, CtStyleColours::get(colours.color(QPalette::Base).lightness() < 128).line); // the line around
    setPalette(colours);
    if (_pTreeStore) {
        const int size = _pTreeStore->get_tree_icon_size();
        setIconSize(QSize{size, size});
    }
    scheduleDelayedItemsLayout();
}

void CtTreeView::set_theme_colours()
{
    setPalette(QApplication::palette());
    setFrameShape(QFrame::NoFrame);
}

void CtTreeView::set_selection_marked(const bool on)
{
    if (not on) {
        apply_config();
        return;
    }
    QPalette colours = palette();
    const bool isDark = colours.color(QPalette::Base).lightness() < 128;
    colours.setColor(QPalette::Highlight, isDark ? QColor{0x55, 0x44, 0x00} : QColor{0xff, 0xff, 0xaa});
    colours.setColor(QPalette::HighlightedText, colours.color(QPalette::Text));
    setPalette(colours);
}

void CtTreeView::set_cursor_safe(const CtTreeIter& treeIter)
{
    if (not _pTreeStore or not treeIter) return;
    _signalCursorWillChange.emit();
    for (CtTreeIter parent = treeIter.parent(); parent; parent = parent.parent()) {
        setExpanded(_pTreeStore->to_index(parent), true);
    }
    const QModelIndex index = _pTreeStore->to_index(treeIter);
    setCurrentIndex(index);
    scrollTo(index);
}

CtTreeIter CtTreeView::get_selected() const
{
    return _pTreeStore ? _pTreeStore->to_iter(currentIndex()) : CtTreeIter{};
}

bool CtTreeView::row_expanded(const CtTreeIter& treeIter) const
{
    return _pTreeStore and isExpanded(_pTreeStore->to_index(treeIter));
}

void CtTreeView::set_row_expanded(const CtTreeIter& treeIter, const bool expand)
{
    if (_pTreeStore and treeIter) setExpanded(_pTreeStore->to_index(treeIter), expand);
}

void CtTreeView::currentChanged(const QModelIndex& current, const QModelIndex& previous)
{
    QTreeView::currentChanged(current, previous);
    _signalCursorChanged.emit();
}

void CtTreeView::keyPressEvent(QKeyEvent* pEvent)
{
    if (_signalKeyPress.emit(pEvent)) {
        pEvent->accept();
        return;
    }
    QTreeView::keyPressEvent(pEvent);
}

void CtTreeView::mousePressEvent(QMouseEvent* pEvent)
{
    if (Qt::MiddleButton == pEvent->button()) {
        const QModelIndex index = indexAt(pEvent->pos());
        if (index.isValid()) {
            setCurrentIndex(index);
            if (isExpanded(index)) collapse(index);
            else expandRecursively(index);
        }
        pEvent->accept();
        return;
    }
    QTreeView::mousePressEvent(pEvent);
}

void CtTreeView::wheelEvent(QWheelEvent* pEvent)
{
    if (pEvent->modifiers() & Qt::ControlModifier) {
        if (0 != pEvent->angleDelta().y()) _signalZoom.emit(pEvent->angleDelta().y() > 0);
        pEvent->accept();
        return;
    }
    QTreeView::wheelEvent(pEvent);
}

void CtTreeView::contextMenuEvent(QContextMenuEvent* pEvent)
{
    QPoint globalPos = pEvent->globalPos();
    if (QContextMenuEvent::Keyboard == pEvent->reason()) {
        globalPos = viewport()->mapToGlobal(visualRect(currentIndex()).bottomLeft());
    }
    _signalContextMenu.emit(globalPos);
    pEvent->accept();
}

void CtTreeView::dragEnterEvent(QDragEnterEvent* pEvent)
{
    if (pEvent->source() == this) QTreeView::dragEnterEvent(pEvent);
    else pEvent->ignore();
}

void CtTreeView::dragMoveEvent(QDragMoveEvent* pEvent)
{
    if (pEvent->source() == this) QTreeView::dragMoveEvent(pEvent);
    else pEvent->ignore();
}

void CtTreeView::dropEvent(QDropEvent* pEvent)
{
    const QModelIndex index = indexAt(pEvent->position().toPoint());
    if (pEvent->source() != this or not _pTreeStore or not index.isValid()) {
        pEvent->ignore();
        return;
    }
    const DropPlace place = AboveItem == dropIndicatorPosition() ? DropPlace::Before :
                            (BelowItem == dropIndicatorPosition() ? DropPlace::After : DropPlace::Into);
    const CtTreeIter movedIter = _pTreeStore->get_node_from_node_id(pEvent->mimeData()->data(CtTreeStore::DRAG_MIME).toLongLong());
    const CtTreeIter targetIter = _pTreeStore->to_iter(index);
    // the move is done here: Qt must not remove the row afterwards
    pEvent->setDropAction(Qt::CopyAction);
    pEvent->accept();
    stopAutoScroll();
    setState(NoState);
    viewport()->update();
    if (movedIter and movedIter != targetIter) {
        _signalNodeDropped.emit(movedIter, targetIter, place, pEvent->modifiers() & Qt::ShiftModifier);
    }
}

void CtTreeView::drawBranches(QPainter* pPainter, const QRect& rect, const QModelIndex& index) const
{
    if (_pCtConfig->treeLinesVisible) {
        pPainter->save();
        QPen pen{palette().color(QPalette::Disabled, QPalette::Text)};
        pen.setStyle(Qt::DotLine);
        pPainter->setPen(pen);
        const int step = indentation();
        int x = rect.right() - step / 2;
        const int middle = rect.center().y();
        bool own{true};
        for (QModelIndex level = index; level.isValid(); level = level.parent(), x -= step, own = false) {
            const bool nextSibling = level.siblingAtRow(level.row() + 1).isValid();
            if (own) {
                pPainter->drawLine(x, rect.top(), x, nextSibling ? rect.bottom() : middle);
                pPainter->drawLine(x, middle, rect.right(), middle);
            }
            else if (nextSibling) {
                pPainter->drawLine(x, rect.top(), x, rect.bottom());
            }
        }
        pPainter->restore();
    }
    QTreeView::drawBranches(pPainter, rect, index);
}

QItemSelectionModel::SelectionFlags CtTreeView::selectionCommand(const QModelIndex& index, const QEvent*) const
{
    // the current node is always the selected one, also with Ctrl or Shift
    return index.isValid() ? QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows
                           : QItemSelectionModel::SelectionFlags{QItemSelectionModel::NoUpdate};
}

// ---- CtTreePanel

CtTreePanel::CtTreePanel(CtTreeView* pTreeView, QWidget* pParent/*= nullptr*/)
 : QFrame{pParent}
 , _pTreeView{pTreeView}
 , _pRow{new QWidget}
 , _pRowLayout{new QHBoxLayout{_pRow}}
{
    // One line around both
    setFrameStyle(_pTreeView->frameStyle());
    _pTreeView->setFrameShape(QFrame::NoFrame);
    _pRow->setAutoFillBackground(true);
    _pRowLayout->setContentsMargins(2, 1, 2, 1);
    _pRowLayout->setSpacing(0);
    _pRowLayout->addStretch(1);
    auto pLayout = new QVBoxLayout{this};
    pLayout->setContentsMargins(0, 0, 0, 0);
    pLayout->setSpacing(0);
    pLayout->addWidget(_pRow);
    pLayout->addWidget(_pTreeView, 1);
}

void CtTreePanel::add_button(QAction* pAction, const std::string& image)
{
    auto pButton = new QToolButton;
    pButton->setObjectName("tree_" + pAction->objectName());
    pButton->setAutoRaise(true);
    pButton->setFocusPolicy(Qt::NoFocus); // the text or the tree keeps it
    pButton->setIconSize(QSize{14, 14});
    pButton->setFixedSize(24, 20);
    const auto f_update = [pButton, pAction]() {
        pButton->setEnabled(pAction->isEnabled());
        pButton->setToolTip(pAction->toolTip()); // with its shortcut
        pButton->setAccessibleName(CtString{pAction->text()});
    };
    f_update();
    connect(pAction, &QAction::changed, pButton, f_update);
    connect(pButton, &QToolButton::clicked, pAction, &QAction::trigger);
    _pRowLayout->addWidget(pButton);
    _buttons.emplace_back(pButton, image);
}

void CtTreePanel::apply_config()
{
    QPalette colours = palette();
    const QPalette& ofTree = _pTreeView->palette();
    colours.setColor(QPalette::Window, ofTree.color(QPalette::Base));
    colours.setColor(QPalette::Mid, ofTree.color(QPalette::Mid)); // the line around
    setPalette(colours);
    const QColor text = ofTree.color(QPalette::Text);
    for (const auto& [pButton, image] : _buttons) pButton->setIcon(CtIcons::line_icon("", image, text, text, text));
}
