/*
 * ct_tree_view.h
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

#include "ct_signal.h"
#include "ct_treestore.h"
#include <QPersistentModelIndex>
#include <QTreeView>
#include <map>
#include <set>

class CtConfig;
class QHBoxLayout;
class QLineEdit;
class QToolButton;

// The tree of the nodes
class CtTreeView : public QTreeView
{
    Q_OBJECT
public:
    explicit CtTreeView(CtConfig* pCtConfig, QWidget* pParent = nullptr);

    void       set_tree_store(CtTreeStore* pTreeStore);
    // Selects the node, and opens the ones above it
    void       set_cursor_safe(const CtTreeIter& treeIter);
    CtTreeIter get_selected() const;
    bool       row_expanded(const CtTreeIter& treeIter) const;
    void       set_row_expanded(const CtTreeIter& treeIter, bool expand);

    // Reads the font and the colours of the configuration
    void apply_config();
    // For a dialog, where the tree looks like the other lists
    void set_theme_colours();
    // The selected row in another colour, to show where something was done
    void set_selection_marked(bool on);

    // Only the nodes with all these words in their name, and the ones above them. With no text the tree is again as
    // it was, with the same branches open
    void set_filter(const CtString& text);
    bool is_filtered() const { return _isFiltered; }
    bool is_match(const QModelIndex& index) const;
    size_t num_matches() const { return _matchesInOrder.size(); }
    // One of the matches is marked: the one that would be opened
    CtTreeIter get_marked_match() const;
    void move_marked_match(int step);
    void show_marked_match(bool on);
    bool is_marked_match(const QModelIndex& index) const { return _isMarkedShown and index.isValid() and index == _marked; }
    // Without what the filter has opened
    bool row_expanded_without_filter(const CtTreeIter& treeIter) const;
    // The tree is whole again, because a node that was not shown has been selected or there is another document
    CtSignal<void()>& signal_filter_ended() { return _signalFilterEnded; }

    enum class DropPlace { Before, After, Into };
    // Shift is held: the node that moves is not selected
    CtSignal<void(const CtTreeIter& /*moved*/, const CtTreeIter& /*target*/, DropPlace, bool /*shift*/)>& signal_node_dropped() { return _signalNodeDropped; }
    CtSignal<void()>& signal_cursor_changed() { return _signalCursorChanged; }
    // A click on the node that was the selected one already
    CtSignal<void()>& signal_current_clicked() { return _signalCurrentClicked; }
    // The program is going to select another node, and the page is still the old one
    CtSignal<void()>& signal_cursor_will_change() { return _signalCursorWillChange; }
    // A function that returns true has done what the key asked for
    CtSignal<bool(QKeyEvent*)>& signal_key_press() { return _signalKeyPress; }
    CtSignal<void(bool /*bigger*/)>& signal_zoom() { return _signalZoom; }
    CtSignal<void(const QPoint& /*globalPos*/)>& signal_context_menu() { return _signalContextMenu; }

protected:
    void currentChanged(const QModelIndex& current, const QModelIndex& previous) override;
    void keyPressEvent(QKeyEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void wheelEvent(QWheelEvent* pEvent) override;
    void contextMenuEvent(QContextMenuEvent* pEvent) override;
    void dragEnterEvent(QDragEnterEvent* pEvent) override;
    void dragMoveEvent(QDragMoveEvent* pEvent) override;
    void dropEvent(QDropEvent* pEvent) override;
    void drawBranches(QPainter* pPainter, const QRect& rect, const QModelIndex& index) const override;
    QItemSelectionModel::SelectionFlags selectionCommand(const QModelIndex& index, const QEvent* pEvent) const override;

private:
    void _end_filter();
    void _forget_filter();
    bool _is_hidden(const CtTreeIter& treeIter) const;
    void _mark(const QModelIndex& index);

    CtConfig* const _pCtConfig;
    CtTreeStore* _pTreeStore{nullptr};
    bool _isFiltered{false};
    bool _isMarkedShown{false};
    std::set<int64_t> _matches;
    std::vector<int64_t> _matchesInOrder;
    QPersistentModelIndex _marked;
    std::map<int64_t, bool> _expandedBefore; // for each node, when the filter started
    int64_t _selectedBefore{0};
    CtSignal<void()> _signalFilterEnded;
    CtSignal<void(const CtTreeIter&, const CtTreeIter&, DropPlace, bool)> _signalNodeDropped;
    CtSignal<void()> _signalCursorChanged;
    CtSignal<void()> _signalCursorWillChange;
    CtSignal<void()> _signalCurrentClicked;
    bool _isPressOnCurrent{false};
    CtSignal<bool(QKeyEvent*)> _signalKeyPress;
    CtSignal<void(bool)> _signalZoom;
    CtSignal<void(const QPoint&)> _signalContextMenu;
};

// The tree in the window. Above it there is a thin row, with a field to find a node by its name and small buttons
class CtTreePanel : public QFrame
{
    Q_OBJECT
public:
    explicit CtTreePanel(CtTreeView* pTreeView, QWidget* pParent = nullptr);

    void add_button(QAction* pAction, const std::string& image);
    // The command that goes to the field, for its tool tip
    void set_find_action(QAction* pAction);
    // Goes to the field, with this text or with the one that it has
    void start_find(const CtString& text);
    void end_find();
    QLineEdit* get_find_field() const { return _pFind; }
    // The field was left with Enter or with Escape
    CtSignal<void()>& signal_find_left() { return _signalFindLeft; }
    // The colours are the ones of the tree
    void apply_config();

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    CtTreeView*  _pTreeView;
    QWidget*     _pRow;
    QHBoxLayout* _pRowLayout;
    QLineEdit*   _pFind;
    QAction*     _pFindIcon;
    QAction*     _pFindClear;
    CtSignal<void()> _signalFindLeft;
    std::vector<std::pair<QToolButton*, std::string /*image*/>> _buttons;
};
