/*
 * ct_treestore.cc
 *
 * Copyright 2009-2026
 * Giuseppe Penone <giuspen@gmail.com>
 * Evgenii Gurianov <https://github.com/txe>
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

#include "ct_treestore.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_ocr.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"
#include <QColor>
#include <QFont>
#include <QMimeData>
#include <algorithm>

struct CtTreeRow : public std::enable_shared_from_this<CtTreeRow>
{
    CtNodeData data;
    std::string icon;
    std::string auxIcon;
    CtTreeRow* pParent{nullptr};
    std::vector<std::shared_ptr<CtTreeRow>> children;

    int position() const {
        const auto& siblings = pParent->children;
        // Rows seldom move, so the last position is nearly always right
        if (_position < siblings.size() and siblings[_position].get() == this) return static_cast<int>(_position);
        for (_position = 0; _position < siblings.size(); ++_position) {
            if (siblings[_position].get() == this) break;
        }
        return static_cast<int>(_position);
    }
    int depth() const {
        int ret{-1};
        for (const CtTreeRow* pRow = pParent; pRow; pRow = pRow->pParent) ++ret;
        return ret;
    }
private:
    mutable size_t _position{0};
};

/*static*/bool CtTreeIter::_hitExclusionFromSearch{false};

std::shared_ptr<CtTreeRow> CtTreeIter::_row(const char* func) const
{
    auto pRow = _pRow.lock();
    if (not pRow) ctlog::error("!! {}", func);
    return pRow;
}

CtTreeIter& CtTreeIter::operator++()
{
    if (const auto pRow = _row(__FUNCTION__)) {
        const size_t next = static_cast<size_t>(pRow->position()) + 1;
        const auto& siblings = pRow->pParent->children;
        if (next < siblings.size()) _pRow = siblings[next];
        else _pRow.reset();
    }
    return *this;
}

CtTreeIter& CtTreeIter::operator--()
{
    if (const auto pRow = _row(__FUNCTION__)) {
        const int position = pRow->position();
        if (position > 0) _pRow = pRow->pParent->children[static_cast<size_t>(position) - 1];
        else _pRow.reset();
    }
    return *this;
}

CtTreeIter CtTreeIter::parent() const
{
    const auto pRow = _row(__FUNCTION__);
    // The row above the ones at the top is not a node
    if (not pRow or not pRow->pParent->pParent) return CtTreeIter{};
    return CtTreeIter{pRow->pParent->shared_from_this(), _pCtMainWin};
}

CtTreeIter CtTreeIter::first_child() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow and not pRow->children.empty() ? CtTreeIter{pRow->children.front(), _pCtMainWin} : CtTreeIter{};
}

CtTreeIter CtTreeIter::last_child() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow and not pRow->children.empty() ? CtTreeIter{pRow->children.back(), _pCtMainWin} : CtTreeIter{};
}

int CtTreeIter::get_position() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->position() : -1;
}

int CtTreeIter::get_depth() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->depth() : -1;
}

std::string CtTreeIter::get_path() const
{
    std::string ret;
    const auto pStart = _row(__FUNCTION__);
    for (const CtTreeRow* pRow = pStart.get(); pRow and pRow->pParent; pRow = pRow->pParent) {
        ret = std::to_string(pRow->position()) + (ret.empty() ? "" : ":") + ret;
    }
    return ret;
}

bool CtTreeIter::get_node_is_excluded_from_search() const
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow or not pRow->data.excludeMeFromSearch) return false;
    _hitExclusionFromSearch = true;
    return true;
}

bool CtTreeIter::get_node_children_are_excluded_from_search() const
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow or not pRow->data.excludeChildrenFromSearch) return false;
    _hitExclusionFromSearch = true;
    return true;
}

void CtTreeIter::set_node_is_excluded_from_search(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.excludeMeFromSearch = val;
    pRow->auxIcon = _pCtMainWin->get_tree_store()._aux_icon(*pRow);
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

void CtTreeIter::set_node_children_are_excluded_from_search(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.excludeChildrenFromSearch = val;
    pRow->auxIcon = _pCtMainWin->get_tree_store()._aux_icon(*pRow);
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_line_wrap() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.lineWrap : false;
}

void CtTreeIter::set_node_line_wrap(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.lineWrap = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_is_hidden_from_agent() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.hideMeFromAgent : false;
}

void CtTreeIter::set_node_is_hidden_from_agent(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.hideMeFromAgent = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_children_are_hidden_from_agent() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.hideChildrenFromAgent : false;
}

void CtTreeIter::set_node_children_are_hidden_from_agent(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.hideChildrenFromAgent = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_is_bold() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.isBold : false;
}

void CtTreeIter::set_node_is_bold(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.isBold = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_is_italic() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.isItalic : false;
}

void CtTreeIter::set_node_is_italic(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.isItalic = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_is_underline() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.isUnderline : false;
}

void CtTreeIter::set_node_is_underline(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.isUnderline = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_is_strikethrough() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.isStrikethrough : false;
}

void CtTreeIter::set_node_is_strikethrough(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.isStrikethrough = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

bool CtTreeIter::get_node_read_only() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.isReadOnly : false;
}

void CtTreeIter::set_node_read_only(const bool val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.isReadOnly = val;
    pRow->auxIcon = _pCtMainWin->get_tree_store()._aux_icon(*pRow);
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

int64_t CtTreeIter::get_node_sequence() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.sequence : -1;
}

void CtTreeIter::set_node_sequence(const int64_t num)
{
    if (const auto pRow = _row(__FUNCTION__)) pRow->data.sequence = num;
}

int64_t CtTreeIter::get_node_id() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.nodeId : -1;
}

std::vector<int64_t> CtTreeIter::get_children_node_ids() const
{
    std::vector<int64_t> ret;
    const std::function<void(const CtTreeRow&)> add_children = [&](const CtTreeRow& row) {
        for (const auto& pChild : row.children) {
            ret.push_back(pChild->data.nodeId);
            add_children(*pChild);
        }
    };
    if (const auto pRow = _row(__FUNCTION__)) add_children(*pRow);
    return ret;
}

uint32_t CtTreeIter::get_node_custom_icon_id() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.customIconId : 0u;
}

std::string CtTreeIter::get_node_icon() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->icon : "";
}

std::string CtTreeIter::get_node_aux_icon() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->auxIcon : "";
}

CtString CtTreeIter::get_node_name() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.name : CtString{};
}

void CtTreeIter::set_node_name(const CtString& val)
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return;
    pRow->data.name = val;
    _pCtMainWin->get_tree_store()._changed(pRow.get());
}

CtString CtTreeIter::get_node_tags() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.tags : CtString{};
}

std::string CtTreeIter::get_node_foreground() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.foregroundRgb24 : std::string{};
}

int64_t CtTreeIter::get_node_creating_time() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.tsCreation : 0;
}

int64_t CtTreeIter::get_node_modification_time() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.tsLastSave : 0;
}

void CtTreeIter::set_node_modification_time(const int64_t modification_time)
{
    if (const auto pRow = _row(__FUNCTION__)) pRow->data.tsLastSave = modification_time;
}

void CtTreeIter::set_node_text_buffer(const CtTextBufferPtr& new_buffer)
{
    if (const auto pRow = _row(__FUNCTION__)) {
        pRow->data.pTextBuffer = new_buffer;
        pending_edit_db_node_buff();
    }
}

CtTextBufferPtr CtTreeIter::get_node_text_buffer() const
{
    const auto pRow = _row(__FUNCTION__);
    if (not pRow) return CtTextBufferPtr{};
    if (not pRow->data.pTextBuffer) {
        CtStorageControl* pCtStorageControl = _pCtMainWin->get_ct_storage();
        const int64_t nodeId = pRow->data.nodeId;
        pRow->data.pTextBuffer = pCtStorageControl->get_delayed_text_buffer(nodeId);
        if (not pRow->data.pTextBuffer) {
            CtString error;
            if (not pCtStorageControl->try_reopen(error)) {
                CtDialogs::error_dialog(error, *_pCtMainWin);
                (void)pCtStorageControl->try_reopen(error);
            }
            pRow->data.pTextBuffer = pCtStorageControl->get_delayed_text_buffer(nodeId);
        }
    }
    return pRow->data.pTextBuffer;
}

bool CtTreeIter::get_node_buffer_already_loaded() const
{
    const auto pRow = _row(__FUNCTION__);
    return pRow and pRow->data.pTextBuffer;
}

const std::vector<CtDrawingCanvas>& CtTreeIter::get_drawing_canvases() const
{
    static const std::vector<CtDrawingCanvas> none;
    const auto pRow = _row(__FUNCTION__);
    return pRow ? pRow->data.drawingCanvases : none;
}

void CtTreeIter::set_drawing_canvases(const std::vector<CtDrawingCanvas>& canvases)
{
    if (const auto pRow = _row(__FUNCTION__)) pRow->data.drawingCanvases = canvases;
}

void CtTreeIter::pending_edit_db_node_prop()
{
    if (*this) _pCtMainWin->get_ct_storage()->pending_edit_db_node_prop(get_node_id());
}

void CtTreeIter::pending_edit_db_node_buff()
{
    if (*this) _pCtMainWin->get_ct_storage()->pending_edit_db_node_buff(get_node_id());
}

void CtTreeIter::pending_edit_db_node_hier()
{
    if (*this) _pCtMainWin->get_ct_storage()->pending_edit_db_node_hier(get_node_id());
}

void CtTreeIter::pending_new_db_node()
{
    if (*this) _pCtMainWin->get_ct_storage()->pending_new_db_node(get_node_id());
}

CtNodeProps nodePropsFromIter(const CtTreeIter& iter)
{
    CtNodeProps props;
    props.name                      = iter.get_node_name();
    props.tags                      = iter.get_node_tags();
    props.isReadOnly                = iter.get_node_read_only();
    props.isBold                    = iter.get_node_is_bold();
    props.isItalic                  = iter.get_node_is_italic();
    props.isUnderline               = iter.get_node_is_underline();
    props.isStrikethrough           = iter.get_node_is_strikethrough();
    props.customIconId              = iter.get_node_custom_icon_id();
    props.foregroundRgb24           = iter.get_node_foreground();
    props.excludeMeFromSearch       = iter.get_node_is_excluded_from_search();
    props.excludeChildrenFromSearch = iter.get_node_children_are_excluded_from_search();
    props.lineWrap                  = iter.get_node_line_wrap();
    props.hideMeFromAgent           = iter.get_node_is_hidden_from_agent();
    props.hideChildrenFromAgent     = iter.get_node_children_are_hidden_from_agent();
    props.tsCreation                = iter.get_node_creating_time();
    props.tsLastSave                = iter.get_node_modification_time();
    return props;
}

CtNodeData nodeDataFromModel(const CtNodeModel& node)
{
    CtNodeData data;
    static_cast<CtNodeProps&>(data) = node.captureProps();
    data.nodeId          = node.getNodeId();
    data.sequence        = node.getSequence();
    data.drawingCanvases = node.getDrawingCanvases();
    return data;
}

std::string CtMiscUtil::get_node_hierarchical_name(const CtTreeIter& tree_iter,
                                                   const char* separator/*= "--"*/,
                                                   const bool for_filename/*= true*/,
                                                   const bool root_to_leaf/*= true*/,
                                                   const bool trail_node_id/*= false*/,
                                                   const char* trailer/*= ""*/)
{
    std::string hierarchical_name = str::trim(tree_iter.get_node_name());
    for (CtTreeIter father_iter = tree_iter.parent(); father_iter; father_iter = father_iter.parent()) {
        const std::string father_name = str::trim(father_iter.get_node_name());
        if (root_to_leaf) hierarchical_name = father_name + separator + hierarchical_name;
        else hierarchical_name = hierarchical_name + separator + father_name;
    }
    if (trail_node_id) hierarchical_name += "_" + std::to_string(tree_iter.get_node_id());
    hierarchical_name += trailer;
    if (for_filename) {
        hierarchical_name = clean_from_chars_not_for_filename(hierarchical_name);
        if (hierarchical_name.size() > static_cast<size_t>(CtConst::MAX_FILE_NAME_LEN)) {
            size_t start = hierarchical_name.size() - static_cast<size_t>(CtConst::MAX_FILE_NAME_LEN);
            // not in the middle of a character
            while (start < hierarchical_name.size() and 0x80 == (static_cast<unsigned char>(hierarchical_name[start]) & 0xc0)) ++start;
            hierarchical_name = hierarchical_name.substr(start);
        }
    }
    return hierarchical_name;
}

CtTreeStore::CtTreeStore(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
 , _pRoot{std::make_shared<CtTreeRow>()}
{
}

CtTreeStore::~CtTreeStore()
{
    for (CtConnection& conn : _curr_node_conn) conn.disconnect();
}

CtTreeRow* CtTreeStore::_row(const QModelIndex& index) const
{
    return index.isValid() ? static_cast<CtTreeRow*>(index.internalPointer()) : _pRoot.get();
}

CtTreeIter CtTreeStore::_iter(CtTreeRow* pRow) const
{
    return pRow and pRow != _pRoot.get() ? CtTreeIter{pRow->shared_from_this(), _pCtMainWin} : CtTreeIter{};
}

QModelIndex CtTreeStore::index(int row, int column, const QModelIndex& parent) const
{
    const CtTreeRow* pParent = _row(parent);
    if (0 != column or row < 0 or static_cast<size_t>(row) >= pParent->children.size()) return QModelIndex{};
    return createIndex(row, column, pParent->children[static_cast<size_t>(row)].get());
}

QModelIndex CtTreeStore::parent(const QModelIndex& child) const
{
    if (not child.isValid()) return QModelIndex{};
    CtTreeRow* pParent = _row(child)->pParent;
    return not pParent or pParent == _pRoot.get() ? QModelIndex{} : createIndex(pParent->position(), 0, pParent);
}

int CtTreeStore::rowCount(const QModelIndex& parent) const
{
    return static_cast<int>(_row(parent)->children.size());
}

QVariant CtTreeStore::data(const QModelIndex& index, int role) const
{
    if (not index.isValid()) return QVariant{};
    const CtTreeRow& row = *_row(index);
    switch (role) {
        case Qt::DisplayRole:
        case Qt::ToolTipRole:
        case Qt::AccessibleTextRole:
            return static_cast<const QString&>(row.data.name);
        case Qt::DecorationRole:
            return CtIcons::icon(row.icon);
        case ROLE_AUX_ICON:
            return row.auxIcon.empty() ? QVariant{} : QVariant{QString::fromStdString(row.auxIcon)};
        case Qt::FontRole: {
            QFont font;
            font.setFamily(CtFontUtil::get_font_family(_pCtMainWin->get_ct_config()->treeFont));
            const double size = CtFontUtil::get_font_size_d(_pCtMainWin->get_ct_config()->treeFont);
            if (size > 0.0) font.setPointSizeF(size);
            if (row.data.isBold) font.setWeight(QFont::Bold);
            font.setItalic(row.data.isItalic);
            font.setUnderline(row.data.isUnderline);
            font.setStrikeOut(row.data.isStrikethrough);
            return font;
        }
        case Qt::ForegroundRole: {
            const QColor color = to_qcolor(row.data.foregroundRgb24.empty() ? _pCtMainWin->get_ct_config()->ttDefFg : row.data.foregroundRgb24);
            return color.isValid() ? QVariant{color} : QVariant{};
        }
        default: return QVariant{};
    }
}

Qt::ItemFlags CtTreeStore::flags(const QModelIndex& index) const
{
    if (not index.isValid()) return Qt::ItemIsDropEnabled;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
}

QMimeData* CtTreeStore::mimeData(const QModelIndexList& indexes) const
{
    if (indexes.isEmpty()) return nullptr;
    auto pMime = new QMimeData;
    pMime->setData(DRAG_MIME, QByteArray::number(static_cast<qlonglong>(_row(indexes.front())->data.nodeId)));
    return pMime;
}

QModelIndex CtTreeStore::to_index(const CtTreeIter& treeIter) const
{
    const auto pRow = treeIter._pRow.lock();
    return pRow ? createIndex(pRow->position(), 0, pRow.get()) : QModelIndex{};
}

CtTreeIter CtTreeStore::to_iter(const QModelIndex& index) const
{
    return _iter(_row(index));
}

CtTreeIter CtTreeStore::get_iter_first() const
{
    return empty() ? CtTreeIter{} : _iter(_pRoot->children.front().get());
}

bool CtTreeStore::empty() const
{
    return _pRoot->children.empty();
}

CtTreeIter CtTreeStore::get_iter(const std::string& path) const
{
    CtTreeRow* pRow = _pRoot.get();
    for (const std::string& step : str::split(path, ":")) {
        const int position = CtStrUtil::stoi_or_default(step, -1);
        if (position < 0 or static_cast<size_t>(position) >= pRow->children.size()) return CtTreeIter{};
        pRow = pRow->children[static_cast<size_t>(position)].get();
    }
    return _iter(pRow);
}

bool CtTreeStore::foreach(const std::function<bool(CtTreeIter&)>& func) const
{
    const std::function<bool(const CtTreeRow&)> visit = [&](const CtTreeRow& parent) {
        for (size_t i = 0; i < parent.children.size(); ++i) {
            const std::shared_ptr<CtTreeRow> pRow = parent.children[i];
            CtTreeIter iter{pRow, _pCtMainWin};
            if (func(iter) or visit(*pRow)) return true;
        }
        return false;
    };
    return visit(*_pRoot);
}

CtTreeIter CtTreeStore::append_node(const CtNodeData& nodeData, const CtTreeIter& parentIter/*= {}*/)
{
    return insert_node(nodeData, parentIter, -1);
}

CtTreeIter CtTreeStore::insert_node_after(const CtNodeData& nodeData, const CtTreeIter& afterIter)
{
    return insert_node(nodeData, afterIter.parent(), afterIter.get_position() + 1);
}

CtTreeIter CtTreeStore::insert_node(const CtNodeData& nodeData, const CtTreeIter& parentIter, int position)
{
    CtTreeRow* pParent = parentIter ? parentIter._pRow.lock().get() : _pRoot.get();
    const int count = static_cast<int>(pParent->children.size());
    if (position < 0 or position > count) position = count;
    auto pRow = std::make_shared<CtTreeRow>();
    pRow->data = nodeData;
    pRow->pParent = pParent;
    pRow->icon = get_node_icon(pRow->depth(), nodeData.customIconId);
    pRow->auxIcon = _aux_icon(*pRow);
    beginInsertRows(to_index(parentIter), position, position);
    pParent->children.insert(pParent->children.begin() + position, pRow);
    _byId[nodeData.nodeId] = pRow.get();
    endInsertRows();
    add_used_tags(nodeData.tags);
    _signalNodesChanged.emit();
    return CtTreeIter{pRow, _pCtMainWin};
}

void CtTreeStore::remove_node(const CtTreeIter& treeIter)
{
    const auto pRow = treeIter._row(__FUNCTION__);
    if (not pRow) return;
    const int position = pRow->position();
    beginRemoveRows(to_index(treeIter.parent()), position, position);
    const std::function<void(const CtTreeRow&)> forget = [&](const CtTreeRow& row) {
        const auto it = _byId.find(row.data.nodeId);
        if (it != _byId.end() and it->second == &row) _byId.erase(it);
        for (const auto& pChild : row.children) forget(*pChild);
    };
    forget(*pRow);
    pRow->pParent->children.erase(pRow->pParent->children.begin() + position);
    endRemoveRows();
    _signalNodesChanged.emit();
}

void CtTreeStore::move_node(const CtTreeIter& treeIter, const CtTreeIter& newParentIter, int newPosition)
{
    const auto pRow = treeIter._row(__FUNCTION__);
    if (not pRow) return;
    CtTreeRow* const pOldParent = pRow->pParent;
    CtTreeRow* const pNewParent = newParentIter ? newParentIter._pRow.lock().get() : _pRoot.get();
    const int oldPosition = pRow->position();
    const int count = static_cast<int>(pNewParent->children.size()) - (pOldParent == pNewParent ? 1 : 0);
    // newPosition is the one the node has afterwards. Qt wants the row before which it goes
    if (newPosition < 0 or newPosition > count) newPosition = count;
    if (pOldParent == pNewParent and newPosition == oldPosition) return;
    const int beforeRow = pOldParent == pNewParent and newPosition > oldPosition ? newPosition + 1 : newPosition;
    if (not beginMoveRows(to_index(treeIter.parent()), oldPosition, oldPosition, to_index(newParentIter), beforeRow)) {
        ctlog::error("!! {} into itself", __FUNCTION__);
        return;
    }
    pOldParent->children.erase(pOldParent->children.begin() + oldPosition);
    pNewParent->children.insert(pNewParent->children.begin() + newPosition, pRow);
    pRow->pParent = pNewParent;
    endMoveRows();
    if (pOldParent != pNewParent) _update_icons(*pRow, true/*also_below*/);
    _signalNodesChanged.emit();
}

void CtTreeStore::clear()
{
    for (CtConnection& conn : _curr_node_conn) conn.disconnect();
    _curr_node_conn.clear();
    beginResetModel();
    _byId.clear();
    _pRoot->children.clear();
    endResetModel();
    _bookmarks.clear();
    _usedTags.clear();
    _signalNodesChanged.emit();
}

void CtTreeStore::_changed(const CtTreeRow* pRow)
{
    const QModelIndex index = createIndex(pRow->position(), 0, pRow);
    Q_EMIT dataChanged(index, index);
}

CtNodeData CtTreeStore::get_node_data(const CtTreeIter& treeIter, const bool loadTextBuffer) const
{
    if (loadTextBuffer) (void)treeIter.get_node_text_buffer();
    const auto pRow = treeIter._row(__FUNCTION__);
    return pRow ? pRow->data : CtNodeData{};
}

void CtTreeStore::update_node_data(const CtTreeIter& treeIter, const CtNodeData& nodeData)
{
    const auto pRow = treeIter._row(__FUNCTION__);
    if (not pRow) return;
    if (pRow->data.nodeId != nodeData.nodeId) {
        _byId.erase(pRow->data.nodeId);
        _byId[nodeData.nodeId] = pRow.get();
    }
    pRow->data = nodeData;
    _update_icons(*pRow, false/*also_below*/);
    add_used_tags(nodeData.tags);
    _signalNodesChanged.emit();
}

void CtTreeStore::update_node_props(const CtTreeIter& treeIter, const CtNodeProps& props)
{
    const auto pRow = treeIter._row(__FUNCTION__);
    if (not pRow) return;
    static_cast<CtNodeProps&>(pRow->data) = props;
    _update_icons(*pRow, false/*also_below*/);
    add_used_tags(props.tags);
    _signalNodesChanged.emit();
}

void CtTreeStore::_update_icons(CtTreeRow& row, const bool also_below)
{
    row.icon = get_node_icon(row.depth(), row.data.customIconId);
    row.auxIcon = _aux_icon(row);
    _changed(&row);
    if (also_below) for (const auto& pChild : row.children) _update_icons(*pChild, true/*also_below*/);
}

void CtTreeStore::update_node_icon(const CtTreeIter& treeIter)
{
    if (const auto pRow = treeIter._row(__FUNCTION__)) _update_icons(*pRow, false/*also_below*/);
}

void CtTreeStore::update_node_aux_icon(const CtTreeIter& treeIter)
{
    update_node_icon(treeIter);
}

void CtTreeStore::update_nodes_icon()
{
    for (const auto& pChild : _pRoot->children) _update_icons(*pChild, true/*also_below*/);
}

std::string CtTreeStore::_aux_icon(const CtTreeRow& row) const
{
    // Whether an area is open or shut matters more than the rest.
    // The areas are registered after the tree is built, then load_records() updates their icons
    const CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    if (areas.is_protected_root(row.data.nodeId)) {
        return areas.is_unlocked(row.data.nodeId) ? "ct_keys" : "ct_shield";
    }
    const bool excluded = row.data.excludeMeFromSearch or row.data.excludeChildrenFromSearch;
    if (row.data.isReadOnly) return excluded ? "ct_ghostlock" : "ct_locked";
    return excluded ? "ct_ghost" : "";
}

std::string CtTreeStore::get_node_icon(const int nodeDepth, const uint32_t customIconId) const
{
    const CtConfig* pCtConfig = _pCtMainWin->get_ct_config();
    if (0 != customIconId) return CtStockIcon::at(customIconId);
    if (CtConst::NODE_ICON_TYPE_NONE == pCtConfig->nodesIcons) return CtStockIcon::at(CtConst::NODE_ICON_NO_ICON_ID);
    if (CtConst::NODE_ICON_TYPE_CHERRY == pCtConfig->nodesIcons) {
        return CtConst::NODE_CHERRY_ICONS.at(static_cast<size_t>(std::max(0, nodeDepth)) % CtConst::NODE_CHERRY_ICONS.size());
    }
    return CtStockIcon::at(static_cast<size_t>(pCtConfig->defaultIconText));
}

int CtTreeStore::get_tree_icon_size() const
{
    const int fontSize = CtFontUtil::get_font_size(_pCtMainWin->get_ct_config()->treeFont);
    return fontSize <= 0 ? 16 : std::max(8, fontSize * 16 / 10);
}

void CtTreeStore::text_view_apply_textbuffer(CtTreeIter& treeIter, CtTextView* pTextView)
{
    for (CtConnection& conn : _curr_node_conn) conn.disconnect();
    _curr_node_conn.clear();

    if (not treeIter) {
        pTextView->set_buffer(CtTextBufferPtr{});
        pTextView->setEnabled(false);
        if (CtOcrScan* const pOcrScan = _pCtMainWin->get_ocr_scan()) pOcrScan->page_shown(CtTextBufferPtr{});
        return;
    }
    ctlog::debug("Node {} > {}", treeIter.get_node_id(), treeIter.get_node_name());

    const CtTextBufferPtr pTextBuffer = treeIter.get_node_text_buffer();
    pTextView->set_line_wrap(treeIter.get_node_line_wrap());
    pTextView->set_buffer(pTextBuffer);
    pTextView->setEnabled(static_cast<bool>(pTextBuffer));
    if (CtOcrScan* const pOcrScan = _pCtMainWin->get_ocr_scan()) pOcrScan->page_shown(pTextBuffer);
    if (not pTextBuffer) return;
    _curr_node_conn.push_back(pTextBuffer->signal_modified_changed().connect([this, pBuffer = pTextBuffer.get()]() {
        if (_pCtMainWin->user_active() and pBuffer->get_modified()) {
            _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
        }
    }));
}

void CtTreeStore::treeview_set_tree_path_n_text_cursor(CtTreeView* pTreeView,
                                                       const std::string& node_path,
                                                       const CtFileOffset cursor_pos,
                                                       const int v_adj_val)
{
    if (not node_path.empty()) {
        CtTreeIter treeIter = get_iter(node_path);
        if (treeIter) {
            pTreeView->set_cursor_safe(treeIter);
            if (const CtTextBufferPtr pTextBuffer = treeIter.get_node_text_buffer()) {
                _pCtMainWin->text_view_apply_cursor_position(treeIter, pTextBuffer->from_file_offset(cursor_pos), v_adj_val);
            }
            return;
        }
    }
    const CtTreeIter treeIter = get_iter_first();
    if (treeIter) pTreeView->set_cursor_safe(treeIter);
}

std::string CtTreeStore::treeview_get_tree_expanded_collapsed_string(const CtTreeView& treeView) const
{
    std::vector<std::string> expanded_collapsed_vec;
    foreach([&](CtTreeIter& treeIter) {
        expanded_collapsed_vec.push_back(std::to_string(treeIter.get_node_id()) + "," + (treeView.isExpanded(to_index(treeIter)) ? "True" : "False"));
        return false; /* continue */
    });
    return str::join(expanded_collapsed_vec, "_");
}

void CtTreeStore::treeview_set_tree_expanded_collapsed_string(const std::string& expanded_collapsed_string, CtTreeView& treeView)
{
    treeView.collapseAll();
    for (const std::string& element : str::split(expanded_collapsed_string, "_")) {
        const auto couple = str::split(element, ",");
        if (2 != couple.size() or not CtStrUtil::is_str_true(couple[1])) continue;
        const CtTreeIter treeIter = get_node_from_node_id(CtStrUtil::stoll_or_default(couple[0], 0));
        if (treeIter) treeView.expand(to_index(treeIter));
    }
}

int64_t CtTreeStore::node_id_get() const
{
    // 0 is never the number of a node
    int64_t max_node_id{0};
    for (const auto& [node_id, pRow] : _byId) max_node_id = std::max(max_node_id, node_id);
    for (const int64_t node_id : _pCtMainWin->get_ct_storage()->get_storage_sync_pending()->nodes_to_rm_set) {
        max_node_id = std::max(max_node_id, node_id);
    }
    return max_node_id + 1;
}

void CtTreeStore::add_used_tags(const CtString& tags)
{
    for (const CtString& tag : str::split(tags, " ")) {
        const CtString trimmed = str::trim(tag);
        if (not trimmed.empty()) _usedTags.insert(trimmed);
    }
}

CtString CtTreeStore::get_node_name_from_node_id(const int64_t node_id) const
{
    const auto it = _byId.find(node_id);   // the node of a link may be gone
    return it != _byId.end() ? it->second->data.name : CtString{};
}

CtTreeIter CtTreeStore::get_node_from_node_id(const int64_t node_id) const
{
    const auto it = _byId.find(node_id);
    return it != _byId.end() ? _iter(it->second) : CtTreeIter{};
}

CtTreeIter CtTreeStore::get_node_from_node_name(const CtString& node_name) const
{
    CtTreeIter ret;
    foreach([&](CtTreeIter& treeIter) {
        if (treeIter.get_node_name() != node_name) return false; /* continue */
        ret = treeIter;
        return true;
    });
    return ret;
}

bool CtTreeStore::is_node_bookmarked(const int64_t node_id) const
{
    return vec::exists(_bookmarks, node_id);
}

bool CtTreeStore::bookmarks_add(const int64_t nodeId)
{
    if (vec::exists(_bookmarks, nodeId)) return false;
    _bookmarks.push_back(nodeId);
    return true;
}

bool CtTreeStore::bookmarks_remove(const int64_t nodeId)
{
    if (not vec::exists(_bookmarks, nodeId)) return false;
    vec::remove(_bookmarks, nodeId);
    return true;
}

void CtTreeStore::nodes_sequences_fix(const CtTreeIter& father_iter, const bool process_children)
{
    int64_t node_sequence{0};
    for (CtTreeIter child = father_iter ? father_iter.first_child() : get_iter_first(); child; ++child) {
        ++node_sequence;
        if (child.get_node_sequence() != node_sequence) {
            child.set_node_sequence(node_sequence);
            child.pending_edit_db_node_hier();
        }
        if (process_children) nodes_sequences_fix(child, process_children);
    }
}

unsigned CtTreeStore::tree_clear_property_exclude_from_search()
{
    unsigned nodes_properties_changed{0u};
    foreach([&](CtTreeIter& treeIter) {
        if (treeIter.get_node_is_excluded_from_search() or treeIter.get_node_children_are_excluded_from_search()) {
            treeIter.set_node_is_excluded_from_search(false);
            treeIter.set_node_children_are_excluded_from_search(false);
            _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &treeIter);
            ++nodes_properties_changed;
        }
        return false; /* continue */
    });
    return nodes_properties_changed;
}

bool CtTreeStore::populate_summary_info(CtSummaryInfo& summaryInfo) const
{
    std::string error;
    foreach([&](CtTreeIter& treeIter) {
        ++summaryInfo.nodes_num;
        const CtTextBufferPtr pTextBuffer = treeIter.get_node_text_buffer();
        if (not pTextBuffer) {
            error = str::format(_("Failed to retrieve the content of the node '%s'"), treeIter.get_node_name());
            return true; /* stop */
        }
        for (const CtChildAnchorPtr& pAnchor : pTextBuffer->get_child_anchors()) {
            switch (pAnchor->desc.type) {
                case CtAnchWidgType::ImageAnchor: ++summaryInfo.anchors_num; break;
                case CtAnchWidgType::ImageLatex: ++summaryInfo.latexes_num; break;
                case CtAnchWidgType::ImageEmbFile: ++summaryInfo.embfile_num; break;
                case CtAnchWidgType::ImagePng: ++summaryInfo.images_num; break;
                case CtAnchWidgType::TableRich: ++summaryInfo.tables_num; break;
                default: break;
            }
        }
        return false; /* continue */
    });
    if (error.empty()) return true;
    CtDialogs::error_dialog(error, *_pCtMainWin);
    return false;
}
