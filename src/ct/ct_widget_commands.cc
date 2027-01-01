/*
 * ct_widget_commands.cc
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

#include "ct_widget_commands.h"
#include "ct_delta_engine.h"
#include "ct_logging.h"
#include "ct_base.h"

// Throws a CtTextChangedError when there is no object of this kind at the offset
static void checkObject(const CtNodeContent& content, const int charOffset, const CtWidgetDesc& expected)
{
    if (content.getWidgetDescAt(charOffset).type != expected.type) throw CtTextChangedError{"the object is not there"};
}

// InsertWidgetDeltaCommand implementation

InsertWidgetDeltaCommand::InsertWidgetDeltaCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    int64_t nodeId,
    int charOffset,
    const CtWidgetDesc& widgetDesc,
    const std::string& description,
    int oldCursorPos,
    int newCursorPos)
    : _docModel(std::move(docModel))
    , _nodeId(nodeId)
    , _charOffset(charOffset)
    , _recorded(*_docModel, _nodeId, _charOffset)
    , _widgetDesc(widgetDesc)
    , _description(description)
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
{
    if (const auto node = _docModel->getNodeById(_nodeId)) _around.capture(node->getContent(), _charOffset, _charOffset);
}

void InsertWidgetDeltaCommand::execute()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) { ctlog::error("InsertWidgetDeltaCommand: node {} not found", _nodeId); return; }
    _recorded.capture(node->getContent(), _charOffset);
    _around.capture(node->getContent(), _charOffset, _charOffset);
    node->getContent().insertWidget(_charOffset, _widgetDesc);
    _docModel->notifyNodeChanged(_nodeId);
}

void InsertWidgetDeltaCommand::undo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) { ctlog::error("InsertWidgetDeltaCommand::undo: node {} not found", _nodeId); return; }
    checkObject(node->getContent(), _charOffset, _widgetDesc);
    _around.check(node->getContent(), _charOffset, _charOffset + 1);
    node->getContent().removeWidget(_charOffset);
    _docModel->notifyNodeChanged(_nodeId);
}

void InsertWidgetDeltaCommand::redo()
{
    if (const auto node = _docModel->getNodeById(_nodeId)) _around.check(node->getContent(), _charOffset, _charOffset);
    execute();
}

std::string InsertWidgetDeltaCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] " + _description;
}

// ModifyWidgetDeltaCommand implementation

ModifyWidgetDeltaCommand::ModifyWidgetDeltaCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    int64_t nodeId,
    int charOffset,
    const CtWidgetDesc& oldWidgetDesc,
    const CtWidgetDesc& newWidgetDesc,
    const std::string& description,
    int oldCursorPos,
    int newCursorPos)
    : _docModel(std::move(docModel))
    , _nodeId(nodeId)
    , _charOffset(charOffset)
    , _recorded(*_docModel, _nodeId, _charOffset)
    , _oldWidgetDesc(oldWidgetDesc)
    , _newWidgetDesc(newWidgetDesc)
    , _description(description)
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
{
    if (const auto node = _docModel->getNodeById(_nodeId)) _around.capture(node->getContent(), _charOffset, _charOffset + 1);
}

void ModifyWidgetDeltaCommand::execute()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) { ctlog::error("ModifyWidgetDeltaCommand: node {} not found", _nodeId); return; }
    _recorded.capture(node->getContent(), _charOffset);
    _around.capture(node->getContent(), _charOffset, _charOffset + 1);
    node->getContent().replaceWidget(_charOffset, _newWidgetDesc);
    _docModel->notifyNodeChanged(_nodeId);
}

void ModifyWidgetDeltaCommand::undo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) { ctlog::error("ModifyWidgetDeltaCommand::undo: node {} not found", _nodeId); return; }
    checkObject(node->getContent(), _charOffset, _newWidgetDesc);
    _around.check(node->getContent(), _charOffset, _charOffset + 1);
    node->getContent().replaceWidget(_charOffset, _oldWidgetDesc);
    _docModel->notifyNodeChanged(_nodeId);
}

void ModifyWidgetDeltaCommand::redo()
{
    if (const auto node = _docModel->getNodeById(_nodeId)) {
        checkObject(node->getContent(), _charOffset, _oldWidgetDesc);
        _around.check(node->getContent(), _charOffset, _charOffset + 1);
    }
    execute();
}

std::string ModifyWidgetDeltaCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] " + _description;
}

// EditRichCellCommand implementation

EditRichCellCommand::EditRichCellCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    CtRichCellView* pView,
    int64_t nodeId,
    int widgetCharOffset,
    size_t row,
    size_t col,
    const CtCellContent& oldContent,
    const CtCellContent& newContent,
    int oldCursorPos,
    int newCursorPos,
    std::string description)
    : _docModel(std::move(docModel))
    , _pView(pView)
    , _nodeId(nodeId)
    , _widgetCharOffset(widgetCharOffset)
    , _recorded(*_docModel, _nodeId, _widgetCharOffset)
    , _row(row)
    , _col(col)
    , _newContent(newContent)
    , _edit(CtContentEdit::as_in_page(CtContentEdit::from_cell(oldContent)), CtContentEdit::as_in_page(CtContentEdit::from_cell(newContent)))
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
    , _description(not description.empty() ? std::move(description) : CtContentEdit::describe(oldContent.getPlainText(), newContent.getPlainText()))
{
    if (const auto node = _docModel->getNodeById(_nodeId)) _around.capture(node->getContent(), _widgetCharOffset, _widgetCharOffset + 1);
}

void EditRichCellCommand::_applyContent(const CtCellContent& content, int64_t ts)
{
    if (_pView) {
        _pView->applyRichCellInPlace(_nodeId, _widgetCharOffset, _row, _col, content);
        _pView->setLiveWidgetTsLastSave(_nodeId, _widgetCharOffset, ts);
    }
    else {
        auto node = _docModel->getNodeById(_nodeId);
        if (!node) return;
        node->getContent().setWidgetRichTableCell(_widgetCharOffset, _row, _col, content);
        _docModel->notifyNodeChanged(_nodeId);
    }
    auto node = _docModel->getNodeById(_nodeId);
    if (node) node->getContent().setWidgetTsLastSave(_widgetCharOffset, ts);
}

void EditRichCellCommand::execute()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (node) {
        _oldTsLastSave = node->getContent().getWidgetDescAt(_widgetCharOffset).getTsLastSave();
        _recorded.capture(node->getContent(), _widgetCharOffset);
        _around.capture(node->getContent(), _widgetCharOffset, _widgetCharOffset + 1);
    }
    // The first time the model may not have yet what the user wrote in the cell
    _applyContent(_newContent ? *_newContent : CtContentEdit::to_cell(_edit.done(_cell())), _newTsLastSave);
    _newContent.reset();
}

CtNodeContent EditRichCellCommand::_cell() const
{
    const auto node = _docModel->getNodeById(_nodeId);
    const CtWidgetDesc table = node ? node->getContent().getWidgetDescAt(_widgetCharOffset) : CtWidgetDesc{};
    if (_row >= table.richTableData.size() || _col >= table.richTableData[_row].size()) throw CtTextChangedError{"the cell is not there"};
    _around.check(node->getContent(), _widgetCharOffset, _widgetCharOffset + 1);
    return CtContentEdit::from_cell(table.richTableData[_row][_col]);
}

void EditRichCellCommand::undo()
{
    _applyContent(CtContentEdit::to_cell(_edit.undone(_cell())), _oldTsLastSave);
    _newContent.reset();
}

void EditRichCellCommand::redo()
{
    _applyContent(CtContentEdit::to_cell(_edit.done(_cell())), _newTsLastSave);
    _newContent.reset();
}

std::string EditRichCellCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] " + _description;
}

std::string InsertWidgetDeltaCommand::serializeDelta() const
{
    std::string widgetXml = _widgetDesc.toXml(_charOffset).raw();
    return "WIns|" + _recorded.str() + "|" + CtBase64::encode(widgetXml);
}

void InsertWidgetDeltaCommand::appendShifts(std::vector<OffsetShift>& log, bool isUndo) const
{
    log.push_back({_recorded.value(), isUndo ? -1 : 1}); // an object is one character
}

std::string ModifyWidgetDeltaCommand::serializeDelta() const
{
    // without the picture, or the cells, when they are the same
    if (const std::string props = CtDeltaEngine::serializePropsChange(_recorded.str(), _oldWidgetDesc, _newWidgetDesc); not props.empty()) return props;
    // with the pictures that are in both only once, in the page
    if (CtContentEdit::have_same_data(_oldWidgetDesc, _newWidgetDesc)) {
        return "RPL|" + CtContentEdit::serialize(_recorded.value(), {CtContentElement{_oldWidgetDesc}}, {CtContentElement{_newWidgetDesc}});
    }
    std::string oldXml = _oldWidgetDesc.toXml(_charOffset).raw();
    std::string newXml = _newWidgetDesc.toXml(_charOffset).raw();
    return "WMod|" + _recorded.str() + "|" + CtBase64::encode(oldXml) + "|" + CtBase64::encode(newXml);
}

std::string EditRichCellCommand::serializeDelta() const
{
    return "CRpl|" + _recorded.str() + "|" + std::to_string(_row) + "|" + std::to_string(_col) + "|" + _edit.serialize();
}

