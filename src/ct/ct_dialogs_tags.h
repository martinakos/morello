/*
 * ct_dialogs_tags.h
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
#include "ct_string.h"
#include <QDialog>
#include <QTimer>
#include <map>
#include <vector>

class CtMainWin;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

// All the tags of the document, and the nodes of each one. It may stay open while the document is
// being changed
class CtTagsWindow : public QDialog
{
    Q_OBJECT
public:
    explicit CtTagsWindow(CtMainWin* pCtMainWin);
    ~CtTagsWindow() override;

    // In the order of the tree, and without the locked protected areas
    static std::map<CtString, std::vector<int64_t>> nodes_of_tags(CtMainWin* pCtMainWin);

    void refresh();
    void select_tag(const CtString& tag);
    QTreeWidget* get_tags_list() const { return _pTags; }
    QTreeWidget* get_nodes_list() const { return _pNodes; }
    QLineEdit*   get_filter() const { return _pFilter; }

private:
    void _fill_tags();
    void _fill_nodes();
    void _open_node(const QTreeWidgetItem* pItem);

    CtMainWin* const _pCtMainWin;
    QLineEdit*       _pFilter{nullptr};
    QTreeWidget*     _pTags{nullptr};
    QTreeWidget*     _pNodes{nullptr};
    QTimer           _timer;
    CtConnection     _connection;
    std::map<CtString, std::vector<int64_t>> _nodesOfTags;
};
