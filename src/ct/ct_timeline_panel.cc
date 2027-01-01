/*
 * ct_timeline_panel.cc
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

#include "ct_table_style.h"
#include "ct_timeline_panel.h"
#include "ct_buffer_converter.h"
#include "ct_command_bridge.h"
#include "ct_delta_engine.h"
#include "ct_drawing.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_object_host.h"
#include "ct_storage_control.h"
#include "ct_table.h"
#include "ct_text_view.h"
#include "ct_timeline_grouping.h"
#include "ct_tree_view.h"
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QFontInfo>
#include <QHeaderView>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPointer>
#include <QScrollBar>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <limits>
#include <utility>

static constexpr int REPLAY_CYCLE_MS{700};
static constexpr int HIGHLIGHT_MS{2000};

// What the user does with the keyboard, the mouse or a pen, other than to scroll
static bool is_input(const QWidget* pWidget, const QEvent* pEvent)
{
    if (qobject_cast<const QScrollBar*>(pWidget)) return false;
    switch (pEvent->type()) {
        case QEvent::KeyPress:
        case QEvent::ShortcutOverride: {
            const int key = static_cast<const QKeyEvent*>(pEvent)->key();
            return key != Qt::Key_Shift and key != Qt::Key_Control and key != Qt::Key_Alt and key != Qt::Key_AltGr and key != Qt::Key_Meta;
        }
        case QEvent::InputMethod: {
            const auto pInput = static_cast<const QInputMethodEvent*>(pEvent);
            return not pInput->commitString().isEmpty() or not pInput->preeditString().isEmpty();
        }
        case QEvent::Wheel: // there it takes another value, such as the style of the text
            return qobject_cast<const QComboBox*>(pWidget) or qobject_cast<const QAbstractSpinBox*>(pWidget);
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::TabletPress:
        case QEvent::TouchBegin:
        case QEvent::Drop:
            return true;
        default:
            return false;
    }
}

// ---- the list ----

QModelIndex CtTimelineModel::index(const int row, const int column, const QModelIndex& parent/*= {}*/) const
{
    if (row < 0 or column < 0 or column >= NUM_COLUMNS) return {};
    if (not parent.isValid()) {
        return row < static_cast<int>(_groups.size()) ? createIndex(row, column, nullptr) : QModelIndex{};
    }
    // an action has its group in the index: the groups of a deque stay where they are when one is added at an end
    if (parent.internalPointer() or parent.row() >= static_cast<int>(_groups.size())) return {};
    const Group& group = _groups[static_cast<size_t>(parent.row())];
    return row < static_cast<int>(group.actions.size()) ? createIndex(row, column, &group) : QModelIndex{};
}

QModelIndex CtTimelineModel::parent(const QModelIndex& index) const
{
    const auto pGroup = static_cast<const Group*>(index.internalPointer());
    if (not index.isValid() or not pGroup or _groups.empty()) return {};
    return createIndex(static_cast<int>(pGroup->serial - _groups.front().serial), 0, nullptr);
}

int CtTimelineModel::rowCount(const QModelIndex& parent/*= {}*/) const
{
    if (not parent.isValid()) return static_cast<int>(_groups.size());
    if (parent.internalPointer() or 0 != parent.column() or parent.row() >= static_cast<int>(_groups.size())) return 0;
    return static_cast<int>(_groups[static_cast<size_t>(parent.row())].actions.size());
}

const CtTimelineModel::Group* CtTimelineModel::group_at(const QModelIndex& index) const
{
    if (not index.isValid()) return nullptr;
    if (index.internalPointer()) return static_cast<const Group*>(index.internalPointer());
    return index.row() < static_cast<int>(_groups.size()) ? &_groups[static_cast<size_t>(index.row())] : nullptr;
}

const CtTimelineEntry* CtTimelineModel::action_at(const QModelIndex& index) const
{
    if (not index.isValid() or not index.internalPointer()) return nullptr;
    const auto& actions = static_cast<const Group*>(index.internalPointer())->actions;
    return index.row() < static_cast<int>(actions.size()) ? &actions[static_cast<size_t>(index.row())] : nullptr;
}

QString CtTimelineModel::_time_text(const int64_t timestamp) const
{
    return str::time_format(_pCtMainWin->get_ct_config()->timestampFormat, static_cast<time_t>(timestamp));
}

QString CtTimelineModel::_operation_of(const Group& group) const
{
    if (group.actions.empty() and group.visit) return _("Visited");
    if (1u == group.actions.size()) {
        const CtTimelineEntry& action = group.actions.front();
        return CtTimelinePanel::PROTECTED_ACTION_TYPE == action.actionType ? CtString{action.actionDescription} : CtString{_("1 action")};
    }
    return CtString{str::format(_("%s actions"), std::to_string(group.actions.size()))};
}

QVariant CtTimelineModel::data(const QModelIndex& index, const int role) const
{
    const Group* const pGroup = group_at(index);
    if (not pGroup) return {};
    if (const CtTimelineEntry* const pAction = action_at(index)) {
        if (Qt::DisplayRole != role) return {};
        if (ColOperation == index.column()) return QString::fromStdString(pAction->actionDescription);
        if (ColTime == index.column()) return _time_text(pAction->timestamp);
        return {};
    }

    const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(pGroup->nodeId);
    switch (role) {
        case Qt::DisplayRole:
            if (ColNode == index.column()) {
                if (treeIter) return QString::fromStdString(treeIter.get_node_name());
                // the name stored with its newest action that has one
                std::string name, path;
                (void)find_node_name(pGroup->nodeId, name, path);
                const CtString deleted = CtString{"("} + _("deleted") + ")";
                return static_cast<const QString&>(name.empty() ? deleted : CtString{name} + " " + deleted);
            }
            if (ColOperation == index.column()) return _operation_of(*pGroup);
            // the time of the newest action
            if (ColTime == index.column() and not pGroup->actions.empty()) return _time_text(pGroup->actions.front().timestamp);
            if (ColTime == index.column() and pGroup->visit) return _time_text(pGroup->visit->timestamp);
            return {};
        case Qt::DecorationRole:
            return ColIcon == index.column() and treeIter ? QVariant{CtIcons::icon(treeIter.get_node_icon())} : QVariant{};
        case Qt::FontRole:
            if (ColNode == index.column()) {
                QFont font;
                font.setBold(true);
                return font;
            }
            return {};
        case Qt::ToolTipRole: {
            std::string name, path;
            if (treeIter) path = CtMiscUtil::get_node_hierarchical_name(treeIter, " / ", false/*for_filename*/);
            else (void)find_node_name(pGroup->nodeId, name, path);
            // Qt takes a text with something like a tag as HTML
            return path.empty() ? QVariant{} : QVariant{"<span>" + QString::fromStdString(path).toHtmlEscaped() + "</span>"};
        }
        default:
            return {};
    }
}

QVariant CtTimelineModel::headerData(const int section, const Qt::Orientation orientation, const int role) const
{
    if (Qt::Horizontal != orientation) return {};
    if (Qt::TextAlignmentRole == role) return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    if (Qt::DisplayRole != role) return {};
    switch (section) {
        case ColNode: return static_cast<const QString&>(CtString{_("Node")});
        case ColOperation: return static_cast<const QString&>(CtString{_("Operation")});
        case ColTime: return static_cast<const QString&>(CtString{_("Time")});
        default: return {};
    }
}

void CtTimelineModel::add_group(const int64_t nodeId, const std::optional<CtTimelineEntry>& visit)
{
    beginInsertRows({}, 0, 0);
    _groups.push_front(Group{nodeId, {}, visit, _groups.empty() ? 0 : _groups.front().serial - 1});
    endInsertRows();
}

void CtTimelineModel::add_action(const CtTimelineEntry& entry)
{
    const QModelIndex groupIndex = index(0, 0);
    beginInsertRows(groupIndex, 0, 0);
    std::vector<CtTimelineEntry>& actions = _groups.front().actions;
    actions.insert(actions.begin(), entry);
    endInsertRows();
    dataChanged(groupIndex, index(0, NUM_COLUMNS - 1));
}

void CtTimelineModel::replace_newest_action(const CtTimelineEntry& entry)
{
    _groups.front().actions.front() = entry;
    const QModelIndex groupIndex = index(0, 0);
    dataChanged(groupIndex, index(0, NUM_COLUMNS - 1));
    dataChanged(index(0, 0, groupIndex), index(0, NUM_COLUMNS - 1, groupIndex));
}

void CtTimelineModel::join_newest_actions(const CtTimelineEntry& entry, const size_t numReplaced)
{
    if (numReplaced > 1u) {
        std::vector<CtTimelineEntry>& actions = _groups.front().actions;
        beginRemoveRows(index(0, 0), 1, static_cast<int>(numReplaced) - 1);
        actions.erase(actions.begin() + 1, actions.begin() + static_cast<std::ptrdiff_t>(numReplaced));
        endRemoveRows();
    }
    replace_newest_action(entry);
}

void CtTimelineModel::set_groups(std::deque<Group>&& groups)
{
    beginResetModel();
    _groups = std::move(groups);
    int64_t serial{0};
    for (Group& group : _groups) group.serial = serial++;
    endResetModel();
}

void CtTimelineModel::update_all_rows()
{
    if (not _groups.empty()) dataChanged(index(0, 0), index(static_cast<int>(_groups.size()) - 1, NUM_COLUMNS - 1));
}

bool CtTimelineModel::find_node_name(const int64_t nodeId, std::string& name, std::string& path) const
{
    for (const Group& group : _groups) {
        if (group.nodeId != nodeId) continue;
        const auto f_found = [&](const CtTimelineEntry& entry) {
            if (entry.nodeName.empty()) return false;
            name = entry.nodeName;
            path = entry.nodePath;
            return true;
        };
        for (const CtTimelineEntry& entry : group.actions) if (f_found(entry)) return true;
        if (group.visit and f_found(*group.visit)) return true;
    }
    return false;
}

// ---- the panel ----

CtTimelinePanel::CtTimelinePanel(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
{
    _pModel = new CtTimelineModel{pCtMainWin, this};
    _pTreeView = new QTreeView{this};
    _pTreeView->setModel(_pModel);
    // no fold arrows: a click on an entry unfolds it
    _pTreeView->setRootIsDecorated(false);
    _pTreeView->setIndentation(0);
    _pTreeView->setExpandsOnDoubleClick(false);
    _pTreeView->setItemsExpandable(false);
    _pTreeView->setUniformRowHeights(true);
    _pTreeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    _pTreeView->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    _pTreeView->setIconSize(QSize{20, 20});
    QHeaderView* const pHeader = _pTreeView->header();
    pHeader->setSectionsMovable(false);
    pHeader->setMinimumSectionSize(30);
    pHeader->setSectionResizeMode(CtTimelineModel::ColIcon, QHeaderView::Fixed);
    pHeader->resizeSection(CtTimelineModel::ColIcon, 32);
    pHeader->resizeSection(CtTimelineModel::ColNode, 150);
    pHeader->resizeSection(CtTimelineModel::ColOperation, 160);
    pHeader->setStretchLastSection(true);
    connect(_pTreeView, &QTreeView::clicked, this, &CtTimelinePanel::activate_row);
    _pTreeView->installEventFilter(this);
    _pTreeView->viewport()->installEventFilter(this);
    update_show_icons();
    apply_zoom();

    auto pLayout = new QVBoxLayout{this};
    pLayout->setContentsMargins(0, 0, 0, 0);
    pLayout->addWidget(_pTreeView);
    setMinimumWidth(150);

    connect(&_timer, &QTimer::timeout, this, &CtTimelinePanel::_on_timer);
}

bool CtTimelinePanel::eventFilter(QObject* pObject, QEvent* pEvent)
{
    const auto pWidget = qobject_cast<QWidget*>(pObject);
    if (_isWatchingInput and pWidget and is_input(pWidget, pEvent) and pWidget != this and not isAncestorOf(pWidget)) {
        const QPointer<QWidget> pGuard{pWidget};
        const QWidget* const pWindow = pWidget->window();
        stop_replay();
        // It may have been in an object of the past content
        if (not pGuard or pGuard->window() != pWindow) return true;
    }
    if (pObject == _pTreeView->viewport() and QEvent::Wheel == pEvent->type()) {
        const auto pWheel = static_cast<QWheelEvent*>(pEvent);
        if (pWheel->modifiers() & Qt::ControlModifier) {
            if (0 != pWheel->angleDelta().y()) _pCtMainWin->zoom_timeline(pWheel->angleDelta().y() > 0);
            return true;
        }
    }
    if (pObject == _pTreeView and (QEvent::KeyPress == pEvent->type() or QEvent::ShortcutOverride == pEvent->type())) {
        // the same keys change the size of the page, when the cursor is there
        const auto pKey = static_cast<QKeyEvent*>(pEvent);
        if (Qt::ControlModifier == (pKey->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            const bool isPress = QEvent::KeyPress == pEvent->type();
            switch (pKey->key()) {
                case Qt::Key_Plus: case Qt::Key_Equal: if (isPress) _pCtMainWin->zoom_timeline(true); pEvent->accept(); return true;
                case Qt::Key_Minus: if (isPress) _pCtMainWin->zoom_timeline(false); pEvent->accept(); return true;
                case Qt::Key_0: if (isPress) _pCtMainWin->zoom_timeline(std::nullopt); pEvent->accept(); return true;
                default: break;
            }
        }
    }
    if (pObject == _pTreeView and QEvent::KeyPress == pEvent->type()) {
        const int key = static_cast<QKeyEvent*>(pEvent)->key();
        if (Qt::Key_Return == key or Qt::Key_Enter == key or Qt::Key_Space == key) {
            activate_row(_pTreeView->currentIndex());
            return true;
        }
    }
    return QWidget::eventFilter(pObject, pEvent);
}

void CtTimelinePanel::update_show_icons()
{
    _pTreeView->setColumnHidden(CtTimelineModel::ColIcon, not _pCtMainWin->get_ct_config()->timelineShowIcons);
}

/*static*/int CtTimelinePanel::normal_font_size()
{
    return static_cast<int>(std::lround(QFontInfo{QApplication::font()}.pointSizeF()));
}

void CtTimelinePanel::apply_zoom()
{
    const int size = _pCtMainWin->get_ct_config()->timelineFontSize;
    const double before = std::exchange(_zoom, size > 0 ? static_cast<double>(size) / normal_font_size() : 1.0);
    QFont font = QApplication::font();
    if (size > 0) font.setPointSize(size);
    _pTreeView->setFont(font);
    const auto f_zoomed = [this](const int length) { return static_cast<int>(std::lround(length * _zoom)); };
    _pTreeView->setIconSize(QSize{f_zoomed(20), f_zoomed(20)});
    QHeaderView* const pHeader = _pTreeView->header();
    pHeader->setFont(font);
    pHeader->resizeSection(CtTimelineModel::ColIcon, f_zoomed(32));
    // the user may have changed these
    for (const int column : {CtTimelineModel::ColNode, CtTimelineModel::ColOperation}) {
        pHeader->resizeSection(column, static_cast<int>(std::lround(pHeader->sectionSize(column) * _zoom / before)));
    }
}

void CtTimelinePanel::_changed()
{
    if (auto* pStorage = _pCtMainWin->get_ct_storage()) pStorage->pending_edit_db_timeline();
}

void CtTimelinePanel::_unfold_only(const int groupRow)
{
    // one entry at a time shows its actions
    for (int row = 0; row < _pModel->rowCount(); ++row) {
        const QModelIndex index = _pModel->index(row, 0);
        if (_pTreeView->isExpanded(index) != (row == groupRow)) _pTreeView->setExpanded(index, row == groupRow);
    }
}

void CtTimelinePanel::add_entry(const CtTimelineEntry& entry)
{
    // newest on top; the action joins the newest entry when that is on the same node,
    // otherwise it starts a new entry
    const auto& groups = _pModel->groups();
    if (groups.empty() or groups.front().nodeId != entry.nodeId) _pModel->add_group(entry.nodeId, {});
    if (const auto joined = CtTimelineGrouping::join(groups.front().actions, entry)) {
        _pModel->join_newest_actions(joined->entry, joined->numReplaced);
        _changed();
        return;
    }
    _pModel->add_action(entry);
    // also an entry started by a visit, which had nothing to unfold
    if (1u == groups.front().actions.size()) _unfold_only(0);
    _changed();
}

void CtTimelinePanel::add_visit(const CtTreeIter& visitedIter)
{
    const CtConfig* pConfig = _pCtMainWin->get_ct_config();
    if (not pConfig->timelineEnabled or not pConfig->timelineShowVisits or _selectingNode or not visitedIter) return;
    // inside a password protected area the visit is to its root: the names below it are protected
    const int64_t areaId = _pCtMainWin->get_protected_areas().enclosing_area_id(visitedIter);
    const CtTreeIter treeIter = 0 == areaId ? visitedIter : _pCtMainWin->get_tree_store().get_node_from_node_id(areaId);
    if (not _pModel->groups().empty() and _pModel->groups().front().nodeId == treeIter.get_node_id()) return;

    CtTimelineEntry visit;
    visit.nodeId = treeIter.get_node_id();
    visit.timestamp = std::time(nullptr);
    visit.useDay = pConfig->timelineUseDay;
    visit.actionType = VISIT_ACTION_TYPE;
    visit.actionDescription = _("Visited");
    visit.nodeName = treeIter.get_node_name();
    visit.nodePath = CtMiscUtil::get_node_hierarchical_name(treeIter, " / ", false/*for_filename*/);
    _pModel->add_group(visit.nodeId, visit);
    // nothing to unfold yet: the others fold as when an entry unfolds
    _unfold_only(-1);
    _changed();
}

void CtTimelinePanel::updateCursorScroll(const int64_t nodeId, const CtFileOffset cursorPos, const int scrollPos)
{
    // the newest entry of the node is the one navigation returns to
    for (CtTimelineModel::Group& group : _pModel->groups_mut()) {
        if (group.nodeId == nodeId and not group.actions.empty()) {
            group.actions.front().cursorPos = cursorPos;
            group.actions.front().scrollPos = scrollPos;
            return;
        }
    }
}

void CtTimelinePanel::add_protected_entry(const int64_t areaId)
{
    CtTimelineEntry entry = _pCtMainWin->get_protected_areas().protected_timeline_entry(areaId);
    entry.timestamp = std::time(nullptr);
    entry.useDay = _pCtMainWin->get_ct_config()->timelineUseDay;
    if (entry.nodeName.empty()) (void)find_node_name(areaId, entry.nodeName, entry.nodePath);

    const auto& groups = _pModel->groups();
    if (not groups.empty() and groups.front().nodeId == areaId and not groups.front().actions.empty() and
        PROTECTED_ACTION_TYPE == groups.front().actions.front().actionType)
    {
        _pModel->replace_newest_action(entry); // the time of the last change
        _changed();
        return;
    }
    add_entry(entry);
}

void CtTimelinePanel::hide_protected_content()
{
    std::vector<CtTimelineEntry> entries = get_all_entries();
    if (not _pCtMainWin->get_protected_areas().hide_timeline_content(entries)) return;
    _fill_groups(entries);
    _changed();
}

void CtTimelinePanel::clear()
{
    stop_replay();
    _pModel->set_groups({});
    _changed();
}

std::vector<CtTimelineEntry> CtTimelinePanel::get_all_entries() const
{
    // newest first: the actions of each entry, then the visit that started it
    std::vector<CtTimelineEntry> entries;
    for (const CtTimelineModel::Group& group : _pModel->groups()) {
        entries.insert(entries.end(), group.actions.begin(), group.actions.end());
        if (group.visit) entries.push_back(*group.visit);
    }
    return entries;
}

void CtTimelinePanel::load_entries(const std::vector<CtTimelineEntry>& entries)
{
    // Prune by use-day if configured
    const int currentUseDay = _pCtMainWin->get_ct_config()->timelineUseDay;
    const int maxUseDays = _pCtMainWin->get_ct_config()->timelineMaxUseDays;

    // newest first; files written when entries were grouped by node are not in time order
    std::vector<CtTimelineEntry> sorted = entries;
    std::stable_sort(sorted.begin(), sorted.end(), [](const CtTimelineEntry& a, const CtTimelineEntry& b) {
        return a.timestamp > b.timestamp;
    });
    // Each computer counts its own days of use: an entry of another one can look old, and is not older than its real age
    const int64_t oldest = static_cast<int64_t>(std::time(nullptr)) - maxUseDays * 24 * 60 * 60;
    std::vector<CtTimelineEntry> kept;
    for (const CtTimelineEntry& entry : sorted) {
        if (maxUseDays > 0 and static_cast<int64_t>(currentUseDay) - entry.useDay > maxUseDays and entry.timestamp < oldest) continue;
        kept.push_back(entry);
    }
    _fill_groups(kept);
}

void CtTimelinePanel::_fill_groups(const std::vector<CtTimelineEntry>& entries)
{
    std::deque<CtTimelineModel::Group> groups;
    // newest first, so the visit that started an entry comes after its actions:
    // older entries go in another entry
    for (const CtTimelineEntry& entry : entries) {
        if (groups.empty() or groups.back().visit or groups.back().nodeId != entry.nodeId) {
            groups.push_back(CtTimelineModel::Group{entry.nodeId, {}, {}, 0});
        }
        if (VISIT_ACTION_TYPE == entry.actionType) groups.back().visit = entry;
        else groups.back().actions.push_back(entry);
    }
    _pModel->set_groups(std::move(groups));
    if (_pModel->rowCount() > 0) _pTreeView->expand(_pModel->index(0, 0));
}

void CtTimelinePanel::refresh_names()
{
    for (CtTimelineModel::Group& group : _pModel->groups_mut()) {
        // the actions of a node still there keep its current name and path, which then
        // show if it is deleted
        const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(group.nodeId);
        if (not treeIter) continue;
        const std::string name = treeIter.get_node_name();
        const std::string path = CtMiscUtil::get_node_hierarchical_name(treeIter, " / ", false/*for_filename*/);
        const auto f_set = [&](CtTimelineEntry& entry) { entry.nodeName = name; entry.nodePath = path; };
        for (CtTimelineEntry& entry : group.actions) f_set(entry);
        if (group.visit) f_set(*group.visit);
    }
    _pModel->update_all_rows();
}

void CtTimelinePanel::adjustOffsetsForNode(const int64_t nodeId, const std::vector<CtCommand::OffsetShift>& shifts)
{
    if (shifts.empty()) return;
    for (CtTimelineModel::Group& group : _pModel->groups_mut()) {
        if (group.nodeId != nodeId) continue;
        for (CtTimelineEntry& entry : group.actions) {
            entry.regionOffset = CtFileOffset{CtCommand::applyOffsetShifts(entry.regionOffset.value, shifts)};
        }
    }
}

// ---- clicks ----

void CtTimelinePanel::activate_row(const QModelIndex& clickedIndex)
{
    const QModelIndex index = clickedIndex.siblingAtColumn(0);
    const CtTimelineModel::Group* const pGroup = _pModel->group_at(index);
    if (not pGroup) return;
    const int64_t nodeId = pGroup->nodeId;
    const CtTimelineEntry* const pAction = _pModel->action_at(index);
    if (not pAction) {
        // a click on an entry unfolds or folds its actions and opens its node; only a click
        // on an action replays
        _unfold_only(_pTreeView->isExpanded(index) ? -1 : index.row());
        _open_node(nodeId);
        return;
    }
    if (PROTECTED_ACTION_TYPE == pAction->actionType) {
        _open_node(nodeId); // nothing to replay
        return;
    }
    // a copy: opening the node may change the list
    _navigate_to_entry(CtTimelineEntry{*pAction});
}

void CtTimelinePanel::_open_node(const int64_t nodeId)
{
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (currIter and currIter.get_node_id() == nodeId) {
        // no node switch to stop a replay running on this node
        stop_replay();
        return;
    }
    (void)_select_node(nodeId);
}

bool CtTimelinePanel::_select_node(const int64_t nodeId)
{
    const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (not treeIter) {
        ctlog::warn("Timeline: node {} not found", nodeId);
        return false;
    }
    {
        _pCtMainWin->_navigatingHistory = true;
        _selectingNode = true;
        const auto on_scope_exit = scope_guard([this](void*) { _pCtMainWin->_navigatingHistory = false; _selectingNode = false; });
        _pCtMainWin->get_tree_view().set_cursor_safe(treeIter);
    }
    // a locked area, or a page that cannot be read, leaves the node that was open
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    return currIter and currIter.get_node_id() == nodeId;
}

void CtTimelinePanel::_navigate_to_entry(const CtTimelineEntry& entry)
{
    stop_replay();
    if (not _select_node(entry.nodeId)) return;
    const CtTextBufferPtr pBuffer = _pCtMainWin->curr_buffer();
    if (not pBuffer) return;

    // the replay centres the view on the change; entries without a place in the
    // node go back to where the cursor and scroll were
    const bool hasPlace = entry.regionOffset.value >= 0 or entry.canvasIdx >= 0;
    const double scrollPos = hasPlace ? _pCtMainWin->text_scroll_pos() : static_cast<double>(entry.scrollPos);
    const CtFileOffset cursorPos = entry.regionOffset.value >= 0 ? entry.regionOffset : entry.cursorPos;
    pBuffer->place_cursor(pBuffer->get_iter_at_offset(std::min(pBuffer->from_file_offset(cursorPos), pBuffer->get_char_count())));
    _pCtMainWin->text_scroll_to(scrollPos);
    _replay_entry(entry);
}

// ---- replay ----

void CtTimelinePanel::_replay_entry(const CtTimelineEntry& entry)
{
    static const std::set<std::string> nodeTypes{"NPr", "NAd", "NMv"};
    if (entry.canvasIdx >= 0) {
        if (not _replay_drawing(entry)) _flash_canvas(entry.canvasIdx);
    }
    else if (nodeTypes.count(entry.actionType) > 0) {
        _flash_tree_row();
    }
    else if (not _replay_text(entry)) {
        _highlight_place(entry);
    }
}

std::vector<const CtTimelineEntry*> CtTimelinePanel::_actions_until(const CtTimelineEntry& entry, const std::set<std::string>& actionTypes) const
{
    std::vector<const CtTimelineEntry*> actions;
    for (const CtTimelineModel::Group& group : _pModel->groups()) {
        if (group.nodeId != entry.nodeId) continue;
        for (const CtTimelineEntry& action : group.actions) {
            if (0u == actionTypes.count(action.actionType)) continue;
            actions.push_back(&action);
            // timestamps have one second resolution, so a node can have several entries with the same one
            if (action.timestamp == entry.timestamp and action.actionType == entry.actionType and action.deltaData == entry.deltaData) return actions;
        }
    }
    return {};
}

bool CtTimelinePanel::_replay_text(const CtTimelineEntry& entry)
{
    // Drawing and node-level entries don't produce content deltas and would break the chain
    static const std::set<std::string> contentTypes{"INS", "DEL", "FMT", "RFM", "TED", "WIns", "WMod", "WPrp", "TCel", "RCel", "CBed"};
    CtCommandBridge* const pBridge = _pCtMainWin->get_command_bridge();
    if (not pBridge->getDocumentModel()->getNodeById(entry.nodeId)) return false;
    const std::vector<const CtTimelineEntry*> actions = _actions_until(entry, contentTypes);
    if (actions.empty() or not CtDeltaEngine::isReplayable(actions.back()->deltaData)) return false;

    // Start from what the buffer shows, not from the model: the model of a node not
    // yet synced in this session can be empty, and restoring that would blank the node
    const CtTextBufferPtr pBuffer = _pCtMainWin->curr_buffer();
    ReplayState replay;
    replay.restoreContent = buildContentFromBuffer(pBuffer);

    // Back from the newest action to the one clicked
    CtNodeContent content = replay.restoreContent;
    for (const CtTimelineEntry* const pAction : actions) {
        if (pAction == actions.back()) replay.afterContent = content;
        // the ones without data did not change the text
        if (not CtDeltaEngine::isReplayable(pAction->deltaData)) continue;
        if (not CtDeltaEngine::applyReverse(content, pAction->deltaData)) {
            ctlog::warn("Timeline: a change of node {} cannot be taken back", pAction->nodeId);
            return false;
        }
    }
    replay.beforeContent = std::move(content);
    // entries of cherrytree-docmodel can bring back a code box or a plain table
    convertOldObjects(replay.beforeContent);
    convertOldObjects(replay.afterContent);
    replay.kind = ReplayState::Kind::Text;
    replay.nodeId = entry.nodeId;
    replay.pBuffer = pBuffer;
    replay.bufferWasModified = pBuffer->get_modified();
    replay.cursorPos = pBuffer->from_file_offset(entry.cursorPos);
    // the view stays where it is while the states are laid out, then goes to the change
    replay.scrollPos = _pCtMainWin->text_scroll_pos();
    _replay = std::move(replay);

    pBridge->endTextEditSession();
    pBridge->beginReplay();

    // Lay out both states, ending on "before" which shows first: a state shorter than the displayed
    // one cannot scroll as far, so use a position both allow and the view does not move on every
    // cycle. Nothing is painted until this function returns
    const QScrollBar* const pScrollBar = _pCtMainWin->get_text_view().verticalScrollBar();
    _show_content(_replay.afterContent, nullptr);
    const double maxAfter = pScrollBar->maximum();
    _show_content(_replay.beforeContent, nullptr);
    // Where the change is in these states: the entry's offset follows the node as it is
    // now, where later edits may have moved the changed text
    const CtContentChange change = CtDeltaEngine::changedRange(_replay.afterContent, _replay.beforeContent);
    if (change.start >= 0) _scroll_to_text(change.start, std::max(change.endAfter - change.start, 1));
    else _scroll_to_text(pBuffer->from_file_offset(entry.regionOffset), entry.regionLength);
    _replay.scrollPos = std::min(_pCtMainWin->text_scroll_pos(), maxAfter);
    _pCtMainWin->text_scroll_to(_replay.scrollPos);
    _replay.shownScrollPos = _pCtMainWin->text_scroll_pos();
    _highlight_content_change(_replay.beforeContent, _replay.afterContent);
    _watch_input(true);
    _timer.start(REPLAY_CYCLE_MS);
    return true;
}

bool CtTimelinePanel::_replay_drawing(const CtTimelineEntry& entry)
{
    static const std::set<std::string> drawingTypes{"DSt", "ESt", "RSt", "MSt", "SPr", "ACv", "DCv", "MCv", "RCv", "PCv"};
    CtCommandBridge* const pBridge = _pCtMainWin->get_command_bridge();
    const auto pNode = pBridge->getDocumentModel()->getNodeById(entry.nodeId);
    const std::vector<const CtTimelineEntry*> actions = _actions_until(entry, drawingTypes);
    if (not pNode or actions.empty() or not CtDeltaEngine::isDrawingDelta(actions.back()->deltaData)) return false;

    ReplayState replay;
    replay.restoreCanvases = pNode->getDrawingCanvases();
    std::vector<CtDrawingCanvas> canvases = replay.restoreCanvases;
    for (const CtTimelineEntry* const pAction : actions) {
        if (pAction == actions.back()) replay.afterCanvases = canvases;
        if (not CtDeltaEngine::isDrawingDelta(pAction->deltaData)) continue;
        if (not CtDeltaEngine::applyReverseDrawing(canvases, pAction->deltaData)) {
            ctlog::warn("Timeline: a change of node {} cannot be taken back", pAction->nodeId);
            return false;
        }
    }
    replay.beforeCanvases = std::move(canvases);
    replay.kind = ReplayState::Kind::Drawing;
    replay.nodeId = entry.nodeId;
    replay.canvasIdx = entry.canvasIdx;
    _replay = std::move(replay);

    pBridge->beginReplay();
    // the canvas where it is before and after the change (a deleted or added canvas only has one)
    const size_t canvasIdx = static_cast<size_t>(entry.canvasIdx);
    const CtDrawingCanvas* const pAfter = canvasIdx < _replay.afterCanvases.size() ? &_replay.afterCanvases[canvasIdx] : nullptr;
    const CtDrawingCanvas* const pBefore = canvasIdx < _replay.beforeCanvases.size() ? &_replay.beforeCanvases[canvasIdx] : nullptr;
    _show_canvases(_replay.beforeCanvases, &_replay.afterCanvases);
    if (pAfter) _scroll_to_canvas(*pAfter, pBefore);
    else if (pBefore) _scroll_to_canvas(*pBefore, nullptr);
    _watch_input(true);
    _timer.start(REPLAY_CYCLE_MS);
    return true;
}

// An action without the data to replay it: its place, for a moment
void CtTimelinePanel::_highlight_place(const CtTimelineEntry& entry)
{
    const CtTextBufferPtr pBuffer = _pCtMainWin->curr_buffer();
    if (entry.regionLength <= 0 or entry.regionOffset.value < 0) return;
    const int start = std::min(pBuffer->from_file_offset(entry.regionOffset), pBuffer->get_char_count());
    const int end = std::min(pBuffer->from_file_offset(CtFileOffset{entry.regionOffset.value + entry.regionLength}), pBuffer->get_char_count());
    if (start >= end) return;
    _replay.kind = ReplayState::Kind::Highlight;
    _scroll_to_text(start, end - start);
    _highlight_page_rects(_text_range_page_rects(_pCtMainWin->get_text_view(), start, end));
    _timer.start(HIGHLIGHT_MS);
}

void CtTimelinePanel::_flash_canvas(const int canvasIdx)
{
    const auto pNode = _pCtMainWin->get_command_bridge()->getDocumentModel()->getNodeById(_pCtMainWin->curr_tree_iter().get_node_id());
    if (pNode and static_cast<size_t>(canvasIdx) < pNode->getDrawingCanvases().size()) {
        _scroll_to_canvas(pNode->getDrawingCanvases()[static_cast<size_t>(canvasIdx)], nullptr);
    }
    _replay.kind = ReplayState::Kind::Canvas;
    _pCtMainWin->get_drawing_overlay()->setFlashColor(_pCtMainWin->get_ct_config()->timelineHighlightColor);
    _pCtMainWin->get_drawing_overlay()->setFlashCanvasIdx(canvasIdx);
    _timer.start(HIGHLIGHT_MS);
}

void CtTimelinePanel::_flash_tree_row()
{
    _replay.kind = ReplayState::Kind::TreeRow;
    _pCtMainWin->get_tree_view().set_selection_marked(true);
    _timer.start(HIGHLIGHT_MS);
}

// One switch between the states, or the end
void CtTimelinePanel::_on_timer()
{
    const bool isText = ReplayState::Kind::Text == _replay.kind;
    const bool isDrawing = ReplayState::Kind::Drawing == _replay.kind;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (not (isText or isDrawing) or not currIter or currIter.get_node_id() != _replay.nodeId) {
        stop_replay();
        return;
    }
    if (not _replay.showingBefore and ++_replay.cycle >= _pCtMainWin->get_ct_config()->timelineReplayCycles) {
        stop_replay();
        return;
    }
    _replay.showingBefore = not _replay.showingBefore;
    if (isText) {
        if (_replay.showingBefore) _show_content(_replay.beforeContent, &_replay.afterContent);
        else _show_content(_replay.afterContent, &_replay.beforeContent);
    }
    else {
        if (_replay.showingBefore) _show_canvases(_replay.beforeCanvases, &_replay.afterCanvases);
        else _show_canvases(_replay.afterCanvases, &_replay.beforeCanvases);
    }
}

// The first key or click of the user, other than on a scroll bar, ends a replay, before it does what it is for: the page has past content
void CtTimelinePanel::_watch_input(const bool isWatching)
{
    if (isWatching == _isWatchingInput) return;
    _isWatchingInput = isWatching;
    if (isWatching) qApp->installEventFilter(this);
    else qApp->removeEventFilter(this);
}

void CtTimelinePanel::stop_replay()
{
    _timer.stop();
    _watch_input(false);
    const ReplayState::Kind kind = _replay.kind;
    if (ReplayState::Kind::None == kind) return;
    CtCommandBridge* const pBridge = _pCtMainWin->get_command_bridge();
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    const bool isShown = currIter and currIter.get_node_id() == _replay.nodeId;
    const auto pDocModel = pBridge->getDocumentModel();
    const bool nodeExists = nullptr != pDocModel->getNodeById(_replay.nodeId);

    if (ReplayState::Kind::Text == kind) {
        if (nodeExists) {
            // a node no longer on display has no cursor or scroll to keep
            if (isShown) _show_content(_replay.restoreContent, nullptr);
            else pDocModel->setNodeContent(_replay.nodeId, _replay.restoreContent, true);
        }
        pBridge->endReplay();
        _replay.pBuffer->set_modified(_replay.bufferWasModified);
        // as after undo/redo, so that typing in the node is tracked again
        if (isShown) pBridge->beginTextEditSession(_replay.nodeId);
    }
    else if (ReplayState::Kind::Drawing == kind) {
        if (nodeExists) _show_canvases(_replay.restoreCanvases, nullptr);
        pBridge->endReplay();
    }
    else if (ReplayState::Kind::Canvas == kind) {
        _pCtMainWin->get_drawing_overlay()->setFlashCanvasIdx(-1);
    }
    else if (ReplayState::Kind::TreeRow == kind) {
        _pCtMainWin->get_tree_view().set_selection_marked(false);
    }
    _pCtMainWin->get_drawing_overlay()->clearHighlightRegion();
    _replay = ReplayState{};
}

void CtTimelinePanel::on_node_leaving()
{
    if (_replay.pBuffer) _replay.pBuffer->set_modified(_replay.bufferWasModified);
}

void CtTimelinePanel::on_node_switched()
{
    // the node replayed is no longer on display, so it is not rebuilt in view
    stop_replay();
}

void CtTimelinePanel::_show_content(const CtNodeContent& content, const CtNodeContent* pOtherState)
{
    // The user has scrolled since the last state: the page stays there. A shorter state can have it
    // less far down, and this is no scroll of the user
    const double scrollPos = _pCtMainWin->text_scroll_pos();
    if (scrollPos != _replay.shownScrollPos) _replay.scrollPos = scrollPos;
    CtCommandBridge* const pBridge = _pCtMainWin->get_command_bridge();
    pBridge->setPendingCursorPos(_replay.cursorPos);
    pBridge->setPendingScrollPos(_replay.scrollPos);
    pBridge->getDocumentModel()->setNodeContent(_replay.nodeId, content, true);
    _pCtMainWin->get_text_view().finish_layout();
    _pCtMainWin->text_scroll_to(_replay.scrollPos);
    _replay.shownScrollPos = _pCtMainWin->text_scroll_pos();
    if (pOtherState) _highlight_content_change(content, *pOtherState);
    else _pCtMainWin->get_drawing_overlay()->clearHighlightRegion();
}

void CtTimelinePanel::_show_canvases(const std::vector<CtDrawingCanvas>& canvases, const std::vector<CtDrawingCanvas>* pOtherState)
{
    const auto pDocModel = _pCtMainWin->get_command_bridge()->getDocumentModel();
    const auto pNode = pDocModel->getNodeById(_replay.nodeId);
    if (not pNode) return;
    pNode->getDrawingCanvasesMut() = canvases;
    pDocModel->notifyNodeDrawingChanged(_replay.nodeId);
    if (pOtherState) _highlight_canvas_change(canvases, *pOtherState, _replay.canvasIdx);
    else _pCtMainWin->get_drawing_overlay()->clearHighlightRegion();
}

// ---- where the change is ----

void CtTimelinePanel::_scroll_to_span(const double top, const double height)
{
    const double pageSize = _pCtMainWin->get_text_view().viewport()->height();
    const double scrollPos = _pCtMainWin->text_scroll_pos();
    const double margin = pageSize / 10.0;
    // already in view, away from the edges: no need to scroll
    if (height <= pageSize - 2 * margin and top >= scrollPos + margin and top + height <= scrollPos + pageSize - margin) return;
    // a span taller than the view starts a little below the top edge
    _pCtMainWin->text_scroll_to(height < pageSize ? top + height / 2.0 - pageSize / 2.0 : top - margin);
}

void CtTimelinePanel::_scroll_to_text(const int offset, const int length)
{
    if (offset < 0) return;
    CtTextView& view = _pCtMainWin->get_text_view();
    view.finish_layout();
    const CtTextBufferPtr& pBuffer = view.get_buffer();
    const int charCount = pBuffer->get_char_count();
    const QRect rectStart = view.get_iter_rect(pBuffer->get_iter_at_offset(std::min(offset, charCount)));
    const QRect rectEnd = view.get_iter_rect(pBuffer->get_iter_at_offset(std::min(offset + std::max(length, 0), charCount)));
    const int top = rectStart.top();
    const int bottom = std::max(rectStart.bottom(), rectEnd.bottom()) + 1;
    _scroll_to_span(_pCtMainWin->text_scroll_pos() + top, bottom - top);
}

void CtTimelinePanel::_scroll_to_canvas(const CtDrawingCanvas& canvas, const CtDrawingCanvas* pOtherCanvas)
{
    const double zoom = _pCtMainWin->get_rt_zoom_scale_factor();
    double top = canvas.y;
    double bottom = canvas.y + canvas.height;
    if (pOtherCanvas) {
        top = std::min(top, pOtherCanvas->y);
        bottom = std::max(bottom, pOtherCanvas->y + pOtherCanvas->height);
    }
    _scroll_to_span(top * zoom, (bottom - top) * zoom);
}

void CtTimelinePanel::_highlight_content_change(const CtNodeContent& shown, const CtNodeContent& other)
{
    const CtContentChange change = CtDeltaEngine::changedRange(other, shown);
    if (change.start < 0) {
        _pCtMainWin->get_drawing_overlay()->clearHighlightRegion();
        return;
    }
    const CtTextView& view = _pCtMainWin->get_text_view();
    const int start = change.start;
    const int end = change.endAfter; // end of the change in the shown state
    std::vector<QRect> rects;
    const CtTextIter iter = view.get_buffer()->get_iter_at_offset(start);
    if (end == start + 1 and iter.get_child_anchor()) {
        // a single changed object: inside a table, the changed text of its cells
        const CtWidgetDesc shownDesc = shown.getWidgetDescAt(start);
        const CtWidgetDesc otherDesc = other.getWidgetDescAt(start);
        const auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(iter));
        if (pTable and CtAnchWidgType::TableRich == shownDesc.type and CtAnchWidgType::TableRich == otherDesc.type and
            shownDesc.richTableData.size() == otherDesc.richTableData.size())
        {
            for (size_t row = 0; row < shownDesc.richTableData.size(); ++row) {
                const auto& shownRow = shownDesc.richTableData[row];
                const auto& otherRow = otherDesc.richTableData[row];
                for (size_t col = 0; col < shownRow.size() and col < otherRow.size(); ++col) {
                    const CtContentChange cellChange = CtDeltaEngine::changedCellRange(otherRow[col], shownRow[col]);
                    if (cellChange.start < 0 or row >= pTable->get_num_rows() or col >= pTable->get_num_columns()) continue;
                    const std::vector<QRect> cellRects = _text_range_page_rects(*pTable->get_cell_view(row, col), cellChange.start, cellChange.endAfter);
                    rects.insert(rects.end(), cellRects.begin(), cellRects.end());
                }
            }
        }
        if (rects.empty()) rects.push_back(view.get_object_host()->anchor_rect(iter).translated(view.scroll_offset().toPoint()));
    }
    else {
        rects = _text_range_page_rects(view, start, end);
    }
    _highlight_page_rects(std::move(rects));
}

void CtTimelinePanel::_highlight_canvas_change(const std::vector<CtDrawingCanvas>& shown, const std::vector<CtDrawingCanvas>& other, const int canvasIdx)
{
    const size_t idx = static_cast<size_t>(canvasIdx);
    const CtDrawingCanvas* const pShown = idx < shown.size() ? &shown[idx] : nullptr;
    const CtDrawingCanvas* const pOther = idx < other.size() ? &other[idx] : nullptr;
    const CtDrawingCanvas* const pCanvas = pShown ? pShown : pOther;
    if (not pCanvas) {
        _pCtMainWin->get_drawing_overlay()->clearHighlightRegion();
        return;
    }
    const double zoom = _pCtMainWin->get_rt_zoom_scale_factor();
    const auto f_rect = [zoom](const double x, const double y, const double width, const double height) {
        return QRect{static_cast<int>(x * zoom), static_cast<int>(y * zoom), static_cast<int>(width * zoom), static_cast<int>(height * zoom)};
    };
    // where a stroke lies, in page coordinates, drawn on canvas
    const auto f_stroke_rect = [&f_rect](const CtDrawingCanvas& canvas, const CtDrawingStroke& stroke) {
        double minX{0}, minY{0}, maxX{0}, maxY{0};
        for (size_t i = 0; i < stroke.points.size(); ++i) {
            const auto& pt = stroke.points[i];
            if (i == 0 or pt.x < minX) minX = pt.x;
            if (i == 0 or pt.y < minY) minY = pt.y;
            if (i == 0 or pt.x > maxX) maxX = pt.x;
            if (i == 0 or pt.y > maxY) maxY = pt.y;
        }
        if (stroke.type == CtDrawingElementType::Text) {
            maxX += stroke.fontSize * 0.6 * static_cast<double>(std::max<size_t>(1, stroke.textContent.size()));
            maxY += stroke.fontSize * 1.3;
        }
        const double pad = std::max(stroke.lineWidth, 2.0);
        return f_rect(canvas.x + minX - pad, canvas.y + minY - pad, maxX - minX + 2 * pad, maxY - minY + 2 * pad);
    };

    std::vector<QRect> rects;
    const bool sameCanvasPlace = pShown and pOther and pShown->x == pOther->x and pShown->y == pOther->y and
                                 pShown->width == pOther->width and pShown->height == pOther->height;
    if (sameCanvasPlace) {
        // strokes that are in one state and not in the other: those on display, or else
        // the place of those the other state has
        const auto f_differing = [](const CtDrawingCanvas& a, const CtDrawingCanvas& b) {
            std::set<std::string> otherStrokes;
            for (const CtDrawingStroke& stroke : b.strokes) otherStrokes.insert(CtDeltaEngine::serializeStroke(stroke));
            std::vector<const CtDrawingStroke*> strokes;
            for (const CtDrawingStroke& stroke : a.strokes) {
                if (0u == otherStrokes.count(CtDeltaEngine::serializeStroke(stroke))) strokes.push_back(&stroke);
            }
            return strokes;
        };
        std::vector<const CtDrawingStroke*> strokes = f_differing(*pShown, *pOther);
        if (strokes.empty()) strokes = f_differing(*pOther, *pShown);
        for (const CtDrawingStroke* const pStroke : strokes) rects.push_back(f_stroke_rect(*pShown, *pStroke));
    }
    if (rects.empty()) rects.push_back(f_rect(pCanvas->x, pCanvas->y, pCanvas->width, pCanvas->height));
    _highlight_page_rects(std::move(rects));
}

std::vector<QRect> CtTimelinePanel::_text_range_page_rects(const CtTextView& view, const int start, const int end) const
{
    std::vector<QRect> rects;
    if (start < end) {
        rects = view.get_range_rects(start, end);
    }
    else {
        // removed in this state: where it was
        const CtTextBufferPtr& pBuffer = view.get_buffer();
        const QRect rect = view.get_iter_rect(pBuffer->get_iter_at_offset(std::min(start, pBuffer->get_char_count())));
        rects.push_back(QRect{rect.x() - 1, rect.y(), 3, rect.height()});
    }
    const CtTextView& pageView = _pCtMainWin->get_text_view();
    const QPoint offset = view.viewport()->mapTo(pageView.viewport(), QPoint{0, 0}) + pageView.scroll_offset().toPoint();
    for (QRect& rect : rects) rect.translate(offset);
    return rects;
}

void CtTimelinePanel::_highlight_page_rects(std::vector<QRect> pageRects)
{
    CtDrawingOverlay* const pOverlay = _pCtMainWin->get_drawing_overlay();
    if (pageRects.empty()) {
        pOverlay->clearHighlightRegion();
        return;
    }
    // a margin around the whole change, as a percentage of its size
    constexpr double marginPercent{20.0};
    QRect whole;
    for (const QRect& rect : pageRects) whole |= rect;
    const int margin = static_cast<int>(std::clamp(std::max(whole.width(), whole.height()) * marginPercent / 100.0, 6.0, 30.0));
    for (QRect& rect : pageRects) rect.adjust(-margin, -margin, margin, margin);
    pOverlay->setHighlightRegion(std::move(pageRects), _pCtMainWin->get_ct_config()->timelineHighlightColor);
}
