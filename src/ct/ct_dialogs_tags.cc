/*
 * ct_dialogs_tags.cc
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

#include "ct_dialogs.h"
#include "ct_dialogs_tags.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_protected_area.h"
#include "ct_treestore.h"
#include "ct_tree_view.h"
#include <QHeaderView>
#include <QLineEdit>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

static const int KEY_ROLE{Qt::UserRole};

std::map<CtString, std::vector<int64_t>> CtTagsWindow::nodes_of_tags(CtMainWin* pCtMainWin)
{
    std::map<CtString, std::vector<int64_t>> ret;
    const CtProtectedAreas& areas = pCtMainWin->get_protected_areas();
    (void)pCtMainWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
        if (areas.is_locked(treeIter.get_node_id())) return false; // continue
        for (const std::string& tag : str::split(treeIter.get_node_tags().raw(), " ")) {
            if (tag.empty()) continue;
            std::vector<int64_t>& nodes = ret[tag];
            if (nodes.empty() or nodes.back() != treeIter.get_node_id()) nodes.push_back(treeIter.get_node_id());
        }
        return false; // continue
    });
    return ret;
}

CtTagsWindow::CtTagsWindow(CtMainWin* pCtMainWin)
 : QDialog{pCtMainWin}
 , _pCtMainWin{pCtMainWin}
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(_("Browse Tags"));
    resize(620, 400);
    _pFilter = new QLineEdit;
    _pFilter->setPlaceholderText(_("Search Tag"));
    _pFilter->setClearButtonEnabled(true);
    _pTags = new QTreeWidget;
    _pTags->setHeaderLabels(QStringList{_("Tag"), _("Nodes")});
    _pTags->setRootIsDecorated(false);
    _pTags->header()->setStretchLastSection(false);
    _pTags->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    _pTags->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    _pNodes = new QTreeWidget;
    _pNodes->setHeaderLabels(QStringList{_("Node"), _("Path")});
    _pNodes->setRootIsDecorated(false);
    auto pSplitter = new QSplitter;
    pSplitter->addWidget(_pTags);
    pSplitter->addWidget(_pNodes);
    pSplitter->setSizes({200, 420});
    auto pLayout = new QVBoxLayout{this};
    pLayout->addWidget(_pFilter);
    pLayout->addWidget(pSplitter, 1);

    connect(_pFilter, &QLineEdit::textChanged, this, [this]() { _fill_tags(); });
    connect(_pTags, &QTreeWidget::currentItemChanged, this, [this]() { _fill_nodes(); });
    connect(_pNodes, &QTreeWidget::itemClicked, this, [this](const QTreeWidgetItem* pItem) { _open_node(pItem); });
    connect(_pNodes, &QTreeWidget::itemActivated, this, [this](const QTreeWidgetItem* pItem) { _open_node(pItem); });
    // Many nodes may change together
    _timer.setSingleShot(true);
    _timer.setInterval(0);
    connect(&_timer, &QTimer::timeout, this, [this]() { refresh(); });
    _connection = _pCtMainWin->get_tree_store().signal_nodes_changed().connect([this]() { _timer.start(); });
    refresh();
}

CtTagsWindow::~CtTagsWindow()
{
    _connection.disconnect();
}

void CtTagsWindow::refresh()
{
    _nodesOfTags = nodes_of_tags(_pCtMainWin);
    _fill_tags();
}

void CtTagsWindow::select_tag(const CtString& tag)
{
    const QList<QTreeWidgetItem*> found = _pTags->findItems(tag, Qt::MatchExactly);
    if (not found.isEmpty()) _pTags->setCurrentItem(found.front());
}

void CtTagsWindow::_fill_tags()
{
    const QString selected = _pTags->currentItem() ? _pTags->currentItem()->text(0) : QString{};
    std::vector<const std::pair<const CtString, std::vector<int64_t>>*> sorted;
    for (const auto& tag : _nodesOfTags) {
        if (QString{tag.first}.contains(_pFilter->text().trimmed(), Qt::CaseInsensitive)) sorted.push_back(&tag);
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto* pA, const auto* pB) {
        return QString::localeAwareCompare(QString{pA->first}.toLower(), QString{pB->first}.toLower()) < 0;
    });
    {
        const QSignalBlocker blocker{_pTags};
        _pTags->clear();
        QTreeWidgetItem* pSelect{nullptr};
        for (const auto* pTag : sorted) {
            auto pItem = new QTreeWidgetItem{_pTags, QStringList{pTag->first, QString::number(pTag->second.size())}};
            pItem->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            if (not pSelect or pItem->text(0) == selected) pSelect = pItem;
        }
        _pTags->setCurrentItem(pSelect);
    }
    _fill_nodes();
}

void CtTagsWindow::_fill_nodes()
{
    _pNodes->clear();
    const QTreeWidgetItem* pTag = _pTags->currentItem();
    const auto it = pTag ? _nodesOfTags.find(CtString{pTag->text(0)}) : _nodesOfTags.end();
    if (it == _nodesOfTags.end()) return;
    for (const int64_t nodeId : it->second) {
        const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
        if (not treeIter) continue;
        const CtTreeIter parent = treeIter.parent();
        auto pItem = new QTreeWidgetItem{_pNodes, QStringList{treeIter.get_node_name(),
            parent ? QString::fromStdString(CtMiscUtil::get_node_hierarchical_name(parent, " / ", false/*for_filename*/)) : QString{}}};
        pItem->setData(0, KEY_ROLE, static_cast<qlonglong>(nodeId));
    }
    _pNodes->resizeColumnToContents(0);
    _pNodes->setColumnWidth(0, std::min(_pNodes->columnWidth(0), 250));
}

void CtTagsWindow::_open_node(const QTreeWidgetItem* pItem)
{
    const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(pItem->data(0, KEY_ROLE).toLongLong());
    if (treeIter) _pCtMainWin->get_tree_view().set_cursor_safe(treeIter);
}

void CtDialogs::tags_window(CtMainWin* pCtMainWin)
{
    auto pWindow = pCtMainWin->findChild<CtTagsWindow*>(QString{}, Qt::FindDirectChildrenOnly);
    if (not pWindow) pWindow = new CtTagsWindow{pCtMainWin};
    pWindow->show();
    pWindow->raise();
    pWindow->activateWindow();
}
