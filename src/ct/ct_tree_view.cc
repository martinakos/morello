/*
 * ct_tree_view.cc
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

#include "ct_tree_view.h"
#include "ct_config.h"
#include "ct_icons.h"
#include "ct_misc_utils.h"
#include "ct_style.h"
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QPixmapCache>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace {

// Two icons before the name: the one of the node, and the small one that says that it is
// read only, protected or left out of the searches. When only some nodes are shown, the ones that are there for
// the matches below them are paler
class TreeDelegate : public QStyledItemDelegate
{
public:
    explicit TreeDelegate(CtTreeView* pTreeView) : QStyledItemDelegate{pTreeView}, _pTreeView{pTreeView} {}
    void paint(QPainter* pPainter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyledItemDelegate::paint(pPainter, option, index);
        if (not _pTreeView->is_marked_match(index)) return;
        pPainter->save();
        pPainter->setPen(CtStyleColours::get(_pTreeView->palette().color(QPalette::Base).lightness() < 128).accent);
        pPainter->drawRect(option.rect.adjusted(0, 0, -1, -1));
        pPainter->restore();
    }
protected:
    void initStyleOption(QStyleOptionViewItem* pOption, const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(pOption, index);
        if (_pTreeView->is_filtered() and not _pTreeView->is_match(index)) {
            QColor paler = pOption->palette.color(QPalette::Text);
            paler.setAlphaF(0.55f);
            pOption->palette.setColor(QPalette::Text, paler);
        }
        const QString auxName = index.data(CtTreeStore::ROLE_AUX_ICON).toString();
        if (auxName.isEmpty()) return;
        const QSize size = pOption->decorationSize;
        const qreal dpr = pOption->widget ? pOption->widget->devicePixelRatioF() : 1.0;
        const int gap = 2;
        // The locks and the keys of one colour have the colour of the name, to be seen on any background
        const bool isLine = "ct_locked" == auxName or "ct_keys" == auxName;
        const QColor colour = pOption->palette.color(pOption->state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text);
        const QString aux = isLine ? auxName + colour.name() : QString::number(CtIcons::icon(auxName.toStdString()).cacheKey());
        const QString key = QString{"ct_tree_%1_%2_%3_%4"}.arg(pOption->icon.cacheKey()).arg(aux).arg(size.width()).arg(dpr);
        QPixmap both;
        if (not QPixmapCache::find(key, &both)) {
            both = QPixmap{QSizeF{(2 * size.width() + gap) * dpr, size.height() * dpr}.toSize()};
            both.setDevicePixelRatio(dpr);
            both.fill(Qt::transparent);
            QPainter painter{&both};
            pOption->icon.paint(&painter, QRect{QPoint{0, 0}, size});
            const QIcon auxIcon = isLine ? CtIcons::line_icon("", auxName.toStdString(), colour, colour, colour) : CtIcons::icon(auxName.toStdString());
            auxIcon.paint(&painter, QRect{QPoint{size.width() + gap, 0}, size});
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
private:
    CtTreeView* const _pTreeView;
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
    connect(this, &QAbstractItemView::clicked, this, [this](const QModelIndex& index) {
        if (_isPressOnCurrent and index == currentIndex()) _signalCurrentClicked.emit();
    });
    apply_config();
}

void CtTreeView::set_tree_store(CtTreeStore* pTreeStore)
{
    _pTreeStore = pTreeStore;
    setModel(pTreeStore);
    if (pTreeStore) {
        const int size = pTreeStore->get_tree_icon_size();
        setIconSize(QSize{size, size});
        // another document: the tree has forgotten what it did not show
        connect(pTreeStore, &QAbstractItemModel::modelReset, this, [this]() { _forget_filter(); });
    }
}

void CtTreeView::set_filter(const CtString& text)
{
    if (not _pTreeStore) return;
    const auto f_fold = [](const CtString& name) { return QString{str::diacritical_to_ascii(name)}.toLower(); };
    const QString wanted = f_fold(text).simplified();
    if (wanted.isEmpty()) {
        _end_filter();
        return;
    }
    if (not _isFiltered) {
        _isFiltered = true;
        const CtTreeIter selected = get_selected();
        _selectedBefore = selected ? selected.get_node_id() : 0;
        _expandedBefore.clear();
        (void)_pTreeStore->foreach([this](CtTreeIter& treeIter) {
            _expandedBefore[treeIter.get_node_id()] = isExpanded(_pTreeStore->to_index(treeIter));
            return false;
        });
    }
    _matches.clear();
    _matchesInOrder.clear();
    const QStringList words = wanted.split(' ');
    // The one that is marked: the name itself, or that starts with it, or the first one
    int bestScore{3};
    CtTreeIter best;
    const std::function<bool(CtTreeIter)> f_show = [&](CtTreeIter treeIter) {
        bool anyShown{false};
        for (; treeIter; ++treeIter) {
            const QString name = f_fold(treeIter.get_node_name());
            const bool isMatch = std::all_of(words.begin(), words.end(), [&name](const QString& word) { return name.contains(word); });
            if (isMatch) {
                _matches.insert(treeIter.get_node_id());
                _matchesInOrder.push_back(treeIter.get_node_id());
                const int score = name == wanted ? 0 : name.startsWith(wanted) ? 1 : 2;
                if (score < bestScore) {
                    bestScore = score;
                    best = treeIter;
                }
            }
            const bool isAbove = f_show(treeIter.first_child());
            const QModelIndex index = _pTreeStore->to_index(treeIter);
            setRowHidden(index.row(), index.parent(), not isMatch and not isAbove);
            setExpanded(index, isAbove);
            anyShown = anyShown or isMatch or isAbove;
        }
        return anyShown;
    };
    (void)f_show(_pTreeStore->get_iter_first());
    _mark(best ? _pTreeStore->to_index(best) : QModelIndex{});
}

void CtTreeView::_end_filter()
{
    if (not _isFiltered) return;
    _isFiltered = false;
    (void)_pTreeStore->foreach([this](CtTreeIter& treeIter) {
        const QModelIndex index = _pTreeStore->to_index(treeIter);
        setRowHidden(index.row(), index.parent(), false);
        const auto it = _expandedBefore.find(treeIter.get_node_id());
        if (it != _expandedBefore.end()) setExpanded(index, it->second);
        return false;
    });
    // the node that was opened meanwhile can be seen
    if (const CtTreeIter selected = get_selected()) {
        if (selected.get_node_id() != _selectedBefore) {
            for (CtTreeIter parent = selected.parent(); parent; parent = parent.parent()) setExpanded(_pTreeStore->to_index(parent), true);
        }
        scrollTo(_pTreeStore->to_index(selected));
    }
    _forget_filter();
}

void CtTreeView::_forget_filter()
{
    _isFiltered = false;
    _matches.clear();
    _matchesInOrder.clear();
    _expandedBefore.clear();
    _marked = QModelIndex{};
    viewport()->update();
    _signalFilterEnded.emit();
}

bool CtTreeView::_is_hidden(const CtTreeIter& treeIter) const
{
    for (CtTreeIter iter = treeIter; iter; iter = iter.parent()) {
        const QModelIndex index = _pTreeStore->to_index(iter);
        if (isRowHidden(index.row(), index.parent())) return true;
    }
    return false;
}

bool CtTreeView::is_match(const QModelIndex& index) const
{
    const CtTreeIter treeIter = _pTreeStore ? _pTreeStore->to_iter(index) : CtTreeIter{};
    return treeIter and _matches.count(treeIter.get_node_id()) > 0;
}

void CtTreeView::_mark(const QModelIndex& index)
{
    _marked = index;
    if (index.isValid()) scrollTo(index);
    viewport()->update();
}

CtTreeIter CtTreeView::get_marked_match() const
{
    return _pTreeStore and _marked.isValid() ? _pTreeStore->to_iter(_marked) : CtTreeIter{};
}

void CtTreeView::move_marked_match(const int step)
{
    // some may have been deleted meanwhile
    _matchesInOrder.erase(std::remove_if(_matchesInOrder.begin(), _matchesInOrder.end(), [this](const int64_t nodeId) { return not _pTreeStore->get_node_from_node_id(nodeId); }), _matchesInOrder.end());
    if (_matchesInOrder.empty()) return;
    const CtTreeIter marked = get_marked_match();
    const auto it = marked ? std::find(_matchesInOrder.begin(), _matchesInOrder.end(), marked.get_node_id()) : _matchesInOrder.end();
    const int place = it != _matchesInOrder.end() ? static_cast<int>(it - _matchesInOrder.begin()) + step : 0;
    const CtTreeIter next = _pTreeStore->get_node_from_node_id(_matchesInOrder[static_cast<size_t>(std::clamp(place, 0, static_cast<int>(_matchesInOrder.size()) - 1))]);
    // it may be in a branch that was closed by hand
    for (CtTreeIter parent = next.parent(); parent; parent = parent.parent()) setExpanded(_pTreeStore->to_index(parent), true);
    _mark(_pTreeStore->to_index(next));
}

void CtTreeView::show_marked_match(const bool on)
{
    _isMarkedShown = on;
    viewport()->update();
}

bool CtTreeView::row_expanded_without_filter(const CtTreeIter& treeIter) const
{
    if (_isFiltered) {
        const auto it = _expandedBefore.find(treeIter.get_node_id());
        if (it != _expandedBefore.end()) return it->second;
    }
    return row_expanded(treeIter);
}

void CtTreeView::apply_config()
{
    QPalette colours = palette();
    const auto f_set = [&](const QPalette::ColorRole role, const std::string& text) {
        const QColor color = to_qcolor(text);
        if (color.isValid()) colours.setColor(role, color);
    };
    f_set(QPalette::Text, _pCtConfig->get_colour(CtThemeColour::TreeText));
    f_set(QPalette::Base, _pCtConfig->get_colour(CtThemeColour::TreeBackground));
    f_set(QPalette::HighlightedText, _pCtConfig->get_colour(CtThemeColour::TreeSelectedText));
    f_set(QPalette::Highlight, _pCtConfig->get_colour(CtThemeColour::TreeSelectedBackground));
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
    if (_isFiltered and _is_hidden(treeIter)) _end_filter();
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
    _isPressOnCurrent = currentIndex().isValid() and indexAt(pEvent->pos()) == currentIndex();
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
        const auto f_has_next = [this](const QModelIndex& level) {
            for (QModelIndex next = level.siblingAtRow(level.row() + 1); next.isValid(); next = next.siblingAtRow(next.row() + 1)) {
                if (not _isFiltered or not isRowHidden(next.row(), next.parent())) return true;
            }
            return false;
        };
        bool own{true};
        for (QModelIndex level = index; level.isValid(); level = level.parent(), x -= step, own = false) {
            const bool nextSibling = f_has_next(level);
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
 , _pFind{new QLineEdit}
{
    // One line around both
    setFrameStyle(_pTreeView->frameStyle());
    _pTreeView->setFrameShape(QFrame::NoFrame);
    _pRow->setAutoFillBackground(true);
    _pRowLayout->setContentsMargins(4, 3, 2, 3);
    _pRowLayout->setSpacing(0);
    _pFind->setObjectName("tree_find");
    _pFind->setPlaceholderText(_("Find a node"));
    _pFind->setFocusPolicy(Qt::ClickFocus);
    _pFind->setFixedHeight(24);
    _pFind->setMinimumWidth(40);
    _pFindIcon = _pFind->addAction(QIcon{}, QLineEdit::LeadingPosition);
    _pFindClear = _pFind->addAction(QIcon{}, QLineEdit::TrailingPosition);
    _pFindClear->setObjectName("tree_find_clear");
    _pFindClear->setVisible(false);
    connect(_pFindClear, &QAction::triggered, this, [this]() { end_find(); });
    _pFind->installEventFilter(this);
    connect(_pFind, &QLineEdit::textChanged, this, [this](const QString& text) {
        _pFindClear->setVisible(not text.isEmpty());
        _pTreeView->set_filter(text);
    });
    connect(_pFind, &QLineEdit::returnPressed, this, [this]() {
        const CtTreeIter marked = _pTreeView->get_marked_match();
        if (not marked) return;
        _pTreeView->set_cursor_safe(marked);
        _signalFindLeft.emit();
    });
    _pTreeView->signal_filter_ended().connect([this]() {
        const QSignalBlocker blocker{_pFind};
        _pFind->clear();
        _pFindClear->setVisible(false);
    });
    _pRowLayout->addWidget(_pFind, 1);
    _pRowLayout->addSpacing(2);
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

void CtTreePanel::set_find_action(QAction* pAction)
{
    const auto f_update = [this, pAction]() { _pFind->setToolTip(pAction->toolTip()); };
    f_update();
    connect(pAction, &QAction::changed, _pFind, f_update);
}

void CtTreePanel::start_find(const CtString& text)
{
    _pFind->setFocus();
    if (text.empty()) _pFind->selectAll();
    else _pFind->setText(text);
}

void CtTreePanel::end_find()
{
    _pFind->clear();
}

bool CtTreePanel::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (pObject != _pFind) return QFrame::eventFilter(pObject, pEvent);
    if (QEvent::FocusIn == pEvent->type() or QEvent::FocusOut == pEvent->type()) _pTreeView->show_marked_match(QEvent::FocusIn == pEvent->type());
    if (QEvent::KeyPress == pEvent->type()) {
        switch (static_cast<QKeyEvent*>(pEvent)->key()) {
            case Qt::Key_Up:       _pTreeView->move_marked_match(-1); return true;
            case Qt::Key_Down:     _pTreeView->move_marked_match(1); return true;
            case Qt::Key_PageUp:   _pTreeView->move_marked_match(-10); return true;
            case Qt::Key_PageDown: _pTreeView->move_marked_match(10); return true;
            case Qt::Key_Escape:
                end_find();
                _signalFindLeft.emit();
                return true;
            default: break;
        }
    }
    return QFrame::eventFilter(pObject, pEvent);
}

void CtTreePanel::apply_config()
{
    QPalette colours = palette();
    const QPalette& ofTree = _pTreeView->palette();
    colours.setColor(QPalette::Window, ofTree.color(QPalette::Base));
    colours.setColor(QPalette::Mid, ofTree.color(QPalette::Mid)); // the line around
    setPalette(colours);
    const QColor text = ofTree.color(QPalette::Text);
    const CtStyleColours& styleColours = CtStyleColours::get(ofTree.color(QPalette::Base).lightness() < 128);
    QColor paler = text;
    paler.setAlphaF(0.6f);
    colours.setColor(QPalette::Base, styleColours.field);
    colours.setColor(QPalette::Text, text);
    colours.setColor(QPalette::Mid, styleColours.fieldLine);
    colours.setColor(QPalette::PlaceholderText, paler);
    _pFind->setPalette(colours);
    _pFindIcon->setIcon(CtIcons::line_icon("", "ct_find", text, text, text));
    _pFindClear->setIcon(CtIcons::line_icon("", "strip_close", text, text, text));
    for (const auto& [pButton, image] : _buttons) pButton->setIcon(CtIcons::line_icon("", image, text, text, text));
}
