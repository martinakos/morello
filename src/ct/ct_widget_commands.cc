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
    , _oldContent(oldContent)
    , _newContent(newContent)
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
    , _description(std::move(description))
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
    _applyContent(_newContent, _newTsLastSave);
}

void EditRichCellCommand::_checkCell(const CtCellContent& expected) const
{
    const auto node = _docModel->getNodeById(_nodeId);
    if (!node) return;
    const CtWidgetDesc table = node->getContent().getWidgetDescAt(_widgetCharOffset);
    if (_row >= table.richTableData.size() || _col >= table.richTableData[_row].size()) throw CtTextChangedError{"the cell is not there"};
    checkSameText(expected.getPlainText(), table.richTableData[_row][_col].getPlainText());
    _around.check(node->getContent(), _widgetCharOffset, _widgetCharOffset + 1);
}

void EditRichCellCommand::undo()    { _checkCell(_newContent); _applyContent(_oldContent, _oldTsLastSave); }
void EditRichCellCommand::redo()    { _checkCell(_oldContent); _applyContent(_newContent, _newTsLastSave); }

std::string EditRichCellCommand::getDescription() const
{
    if (!_description.empty()) {
        return "[" + std::to_string(_nodeId) + "] " + _description;
    }

    // Match the descriptions produced by TextEditCommand
    std::string description = "[" + std::to_string(_nodeId) + "] ";
    CtString oldText = _oldContent.getPlainText();
    CtString newText = _newContent.getPlainText();

    if (newText.length() > oldText.length()) {
        size_t addedLen = newText.length() - oldText.length();
        size_t diffPos = 0;
        while (diffPos < oldText.length() && diffPos < newText.length() &&
               oldText[diffPos] == newText[diffPos]) {
            diffPos++;
        }
        CtString addedText = newText.substr(diffPos, addedLen);
        if (addedText == "\n") {
            description += "Type newline";
        } else if (addedText.find('\n') != CtString::npos) {
            description += "Type text with newlines";
        } else {
            CtString displayText = addedText;
            if (displayText.length() > 1 && displayText[displayText.length() - 1] == ' ') {
                if (displayText.length() < 2 || displayText[displayText.length() - 2] != ' ') {
                    displayText = displayText.substr(0, displayText.length() - 1);
                }
            }
            if (displayText.length() > 30) {
                description += "Type \"" + displayText.substr(0, 30).raw() + "...\"";
            } else {
                description += "Type \"" + displayText.raw() + "\"";
            }
        }
    } else if (oldText.length() > newText.length()) {
        size_t deletedLen = oldText.length() - newText.length();
        description += "Delete " + std::to_string(deletedLen) + " chars";
    } else {
        description += "Edit text";
    }

    return description;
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
    std::string oldXml = _oldWidgetDesc.toXml(_charOffset).raw();
    std::string newXml = _newWidgetDesc.toXml(_charOffset).raw();
    return "WMod|" + _recorded.str() + "|" + CtBase64::encode(oldXml) + "|" + CtBase64::encode(newXml);
}

std::string EditRichCellCommand::serializeDelta() const
{
    std::string oldXml = _oldContent.toXml().raw();
    std::string newXml = _newContent.toXml().raw();
    return "RCel|" + _recorded.str() + "|" + std::to_string(_row)
         + "|" + std::to_string(_col) + "|" + CtBase64::encode(oldXml) + "|" + CtBase64::encode(newXml);
}

