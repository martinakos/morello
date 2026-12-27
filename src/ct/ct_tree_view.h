/*
 * ct_tree_view.h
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

#pragma once

#include "ct_signal.h"
#include "ct_treestore.h"
#include <QTreeView>

class CtConfig;
class QHBoxLayout;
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

    enum class DropPlace { Before, After, Into };
    // Shift is held: the node that moves is not selected
    CtSignal<void(const CtTreeIter& /*moved*/, const CtTreeIter& /*target*/, DropPlace, bool /*shift*/)>& signal_node_dropped() { return _signalNodeDropped; }
    CtSignal<void()>& signal_cursor_changed() { return _signalCursorChanged; }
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
    CtConfig* const _pCtConfig;
    CtTreeStore* _pTreeStore{nullptr};
    CtSignal<void(const CtTreeIter&, const CtTreeIter&, DropPlace, bool)> _signalNodeDropped;
    CtSignal<void()> _signalCursorChanged;
    CtSignal<void()> _signalCursorWillChange;
    CtSignal<bool(QKeyEvent*)> _signalKeyPress;
    CtSignal<void(bool)> _signalZoom;
    CtSignal<void(const QPoint&)> _signalContextMenu;
};

// The tree in the window, with a thin row of small buttons above it
class CtTreePanel : public QFrame
{
    Q_OBJECT
public:
    explicit CtTreePanel(CtTreeView* pTreeView, QWidget* pParent = nullptr);

    void add_button(QAction* pAction, const std::string& image);
    // The colours are the ones of the tree
    void apply_config();

private:
    CtTreeView*  _pTreeView;
    QWidget*     _pRow;
    QHBoxLayout* _pRowLayout;
    std::vector<std::pair<QToolButton*, std::string /*image*/>> _buttons;
};
