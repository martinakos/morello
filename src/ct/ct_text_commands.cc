/*
 * ct_text_commands.cc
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

#include "ct_text_commands.h"
#include "ct_node_content.h"
#include "ct_logging.h"
#include "ct_const.h"
#include "ct_base.h"
#include <algorithm>

// TextEditCommand implementation

TextEditCommand::TextEditCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    int64_t nodeId,
    CtNodeContent oldContent,
    CtNodeContent newContent,
    int oldCursorPos,
    int newCursorPos,
    const std::string& description)
    : _docModel(docModel)
    , _nodeId(nodeId)
    , _oldContent(std::move(oldContent))
    , _newContent(std::move(newContent))
    , _change(CtDeltaEngine::changedRange(_oldContent, _newContent))
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
    , _description(description)
{
}

void TextEditCommand::execute()
{
    if (!_docModel) {
        ctlog::error("TextEditCommand: null document model");
        return;
    }

    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("TextEditCommand: node {} not found", _nodeId);
        return;
    }

    ctlog::debug("TextEditCommand: executing for node {} (current model: elements={}, length={}, "
                  "newContent: elements={}, length={})",
                  _nodeId,
                  node->getContent().getElements().size(), node->getContent().length(),
                  _newContent.getElements().size(), _newContent.length());
    node->setContent(_newContent);
    _docModel->notifyNodeChanged(_nodeId);
}

void TextEditCommand::undo()
{
    if (!_docModel) {
        ctlog::error("TextEditCommand: null document model");
        return;
    }

    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("TextEditCommand: node {} not found", _nodeId);
        return;
    }

    ctlog::debug("TextEditCommand: undoing for node {} (current model: elements={}, length={}, "
                  "oldContent: elements={}, length={})",
                  _nodeId,
                  node->getContent().getElements().size(), node->getContent().length(),
                  _oldContent.getElements().size(), _oldContent.length());
    checkSameText(_newContent.getText(), node->getContent().getText());
    node->setContent(_oldContent);
    _docModel->notifyNodeChanged(_nodeId);
}

void TextEditCommand::redo()
{
    if (const auto node = _docModel ? _docModel->getNodeById(_nodeId) : nullptr) {
        checkSameText(_oldContent.getText(), node->getContent().getText());
    }
    execute();
}

std::string TextEditCommand::getDescription() const
{
    if (!_description.empty()) {
        return "[" + std::to_string(_nodeId) + "] " + _description;
    }

    std::string description = "[" + std::to_string(_nodeId) + "] ";

    CtString oldText = _oldContent.getText();
    CtString newText = _newContent.getText();

    if (newText.length() > oldText.length()) {
        // Text was added
        size_t addedLen = newText.length() - oldText.length();

        // Find where text was added by comparing from start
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
    }
    else if (oldText.length() > newText.length()) {
        size_t deletedLen = oldText.length() - newText.length();
        description += "Delete " + std::to_string(deletedLen) + " chars";
    }
    else {
        description += "Edit text";
    }

    return description;
}

// InsertTextCommand implementation

InsertTextCommand::InsertTextCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    int64_t nodeId,
    int offset,
    const CtString& text,
    const std::map<std::string, std::string>& attributes,
    int oldCursorPos,
    int newCursorPos)
    : _docModel(docModel)
    , _nodeId(nodeId)
    , _offset(offset)
    , _text(text)
    , _attributes(attributes)
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
    , _insertedLength(static_cast<int>(text.length()))
    , _recorded(*_docModel, _nodeId, _offset)
{
    if (const auto node = _docModel->getNodeById(_nodeId)) _around.capture(node->getContent(), _offset, _offset);
}

void InsertTextCommand::execute()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("InsertTextCommand: node {} not found", _nodeId);
        return;
    }

    ctlog::debug("InsertTextCommand::execute() - inserting {} chars at offset {} (model: elements={}, length={})",
                  static_cast<int>(_text.length()), _offset,
                  node->getContent().getElements().size(), node->getContent().length());

    // Insert text into the content model
    _recorded.capture(node->getContent(), _offset);
    _around.capture(node->getContent(), _offset, _offset);
    int endOffset = node->getContent().insertText(_offset, _text, _attributes);
    _insertedLength = endOffset - _offset;

    // Notify observers that node changed
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("InsertTextCommand: inserted {} chars at offset {} in node {}",
                  _insertedLength, _offset, _nodeId);
}

void InsertTextCommand::undo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("InsertTextCommand: node {} not found for undo", _nodeId);
        return;
    }

    ctlog::debug("InsertTextCommand::undo() - deleting {} chars at offset {} (model: elements={}, length={})",
                  static_cast<int>(_text.length()), _offset,
                  node->getContent().getElements().size(), node->getContent().length());

    // Use delta-based undo
    int lengthToDelete = static_cast<int>(_text.length());
    checkSameText(_text, node->getContent().getText(_offset, _offset + lengthToDelete));
    _around.check(node->getContent(), _offset, _offset + lengthToDelete);
    node->getContent().deleteRange(_offset, lengthToDelete);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("InsertTextCommand: undone - deleted {} chars at offset {} in node {}",
                  static_cast<int>(_text.length()), _offset, _nodeId);
}

void InsertTextCommand::redo()
{
    if (const auto node = _docModel->getNodeById(_nodeId)) _around.check(node->getContent(), _offset, _offset);
    // Re-execute the insert
    execute();
}

std::string InsertTextCommand::getDescription() const
{
    std::string description = "[" + std::to_string(_nodeId) + "] ";

    // Handle special characters for readable single-line display
    if (_text == " ") {
        description += "Space";
    }
    else if (_text == "\n") {
        description += "Newline";
    }
    else if (_text == "\t") {
        description += "Tab";
    }
    else {
        // Check if text is only whitespace
        bool onlySpaces = true;
        bool onlyNewlines = true;
        for (auto c : _text) {
            if (c != ' ') onlySpaces = false;
            if (c != '\n') onlyNewlines = false;
        }
        if (onlySpaces && _text.length() > 1) {
            description += "Space × " + std::to_string(_text.length());
        }
        else if (onlyNewlines && _text.length() > 1) {
            description += "Newline × " + std::to_string(_text.length());
        }
        else {
            // Replace newlines with visible representation for display
            CtString displayText = _text;
            size_t pos = 0;
            while ((pos = displayText.find('\n', pos)) != CtString::npos) {
                displayText.replace(pos, 1, "\\n");
                pos += 2;
            }

            // Strip trailing single space from display (word separator)
            if (displayText.length() > 1 && displayText[displayText.length() - 1] == ' ') {
                // Check if only one trailing space (not multiple)
                if (displayText.length() < 2 || displayText[displayText.length() - 2] != ' ') {
                    displayText = displayText.substr(0, displayText.length() - 1);
                }
            }

            if (displayText.length() > 20) {
                const size_t numShown = CtOffset::is_low_surrogate(displayText[20]) ? 19 : 20;
                description += "Type \"" + displayText.substr(0, numShown).raw() + "...\"";
            } else {
                description += "Type \"" + displayText.raw() + "\"";
            }
        }
    }

    return description;
}

// DeleteRangeCommand implementation

DeleteRangeCommand::DeleteRangeCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    int64_t nodeId,
    int start,
    int length,
    int oldCursorPos,
    int newCursorPos)
    : _docModel(docModel)
    , _nodeId(nodeId)
    , _start(start)
    , _length(length)
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
    , _deletedContent(start)
    , _recorded(*_docModel, _nodeId, _start)
{
    // Capture deleted content from model at construction time
    // The model still has pre-edit state when signals fire (buffer-first architecture)
    auto node = _docModel->getNodeById(_nodeId);
    if (node) {
        _deletedContent = node->getContent().extractRange(_start, _length);
        _around.capture(node->getContent(), _start, _start + _length);
        ctlog::debug("DeleteRangeCommand: captured {} elements from range [{}, {})",
                      _deletedContent.elements.size(), _start, _start + _length);
    }
}

void DeleteRangeCommand::execute()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("DeleteRangeCommand: node {} not found", _nodeId);
        return;
    }

    _recorded.capture(node->getContent(), _start);
    _around.capture(node->getContent(), _start, _start + _length);

    // Delete range (content already captured in constructor for buffer-first flow)
    // If executed normally (model-first flow), capture content now
    if (_deletedContent.isEmpty()) {
        _deletedContent = node->getContent().deleteRange(_start, _length);
    } else {
        // Content already captured, just delete
        node->getContent().deleteRange(_start, _length);
    }

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("DeleteRangeCommand: deleted {} chars at offset {} in node {}",
                  _length, _start, _nodeId);
}

void DeleteRangeCommand::undo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("DeleteRangeCommand: node {} not found for undo", _nodeId);
        return;
    }

    ctlog::debug("DeleteRangeCommand::undo() - reinserting {} elements at offset {} (model: elements={}, length={})",
                  _deletedContent.elements.size(), _start,
                  node->getContent().getElements().size(), node->getContent().length());

    // Re-insert the deleted content
    _around.check(node->getContent(), _start, _start);
    node->getContent().reinsertContent(_deletedContent);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("DeleteRangeCommand: undone - reinserted {} chars at offset {} in node {}",
                  _length, _start, _nodeId);
}

void DeleteRangeCommand::redo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("DeleteRangeCommand: node {} not found for redo", _nodeId);
        return;
    }

    ctlog::debug("DeleteRangeCommand::redo() - deleting {} chars at offset {} (model: elements={}, length={})",
                  _length, _start,
                  node->getContent().getElements().size(), node->getContent().length());

    // Delete again (don't call execute() because we don't want to overwrite _deletedContent)
    CtNodeContent deleted;
    for (const CtContentElement& elem : _deletedContent.elements) {
        if (elem.isTextSpan()) deleted.append(elem.textSpan.text);
        else deleted.append(elem.widget);
    }
    checkSameText(deleted.getText(), node->getContent().getText(_start, _start + _length));
    _around.check(node->getContent(), _start, _start + _length);
    node->getContent().deleteRange(_start, _length);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);
}

std::string DeleteRangeCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Delete " + std::to_string(_numDeletedChars()) + " chars";
}

// ApplyFormatCommand implementation

ApplyFormatCommand::ApplyFormatCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    int64_t nodeId,
    int start,
    int length,
    const std::string& attribute,
    const std::string& value,
    int oldCursorPos,
    int newCursorPos)
    : _docModel(docModel)
    , _nodeId(nodeId)
    , _start(start)
    , _length(length)
    , _attribute(attribute)
    , _value(value)
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
{
}

void ApplyFormatCommand::execute()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("ApplyFormatCommand: node {} not found", _nodeId);
        return;
    }

    // Apply format and capture old values for undo
    _formatChange = node->getContent().applyFormat(_start, _length, _attribute, _value);
    _recorded.capture(node->getContent(), _start, _length, _formatChange);
    _around.capture(node->getContent(), _start, _start + _length);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("ApplyFormatCommand: applied {}={} to {} chars at offset {} in node {}",
                  _attribute, _value, _length, _start, _nodeId);
}

void ApplyFormatCommand::undo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("ApplyFormatCommand: node {} not found for undo", _nodeId);
        return;
    }

    // Restore old format values
    _around.check(node->getContent(), _start, _start + _length);
    node->getContent().restoreFormat(_start, _length, _attribute, _formatChange);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("ApplyFormatCommand: undone format {}={} in node {}", _attribute, _value, _nodeId);
}

void ApplyFormatCommand::redo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("ApplyFormatCommand: node {} not found for redo", _nodeId);
        return;
    }

    // Re-apply format (don't call execute() to avoid overwriting _formatChange)
    _around.check(node->getContent(), _start, _start + _length);
    node->getContent().applyFormat(_start, _length, _attribute, _value);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);
}

std::string ApplyFormatCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Format " + _attribute + "=" + _value;
}

// RemoveFormatCommand implementation

RemoveFormatCommand::RemoveFormatCommand(
    std::shared_ptr<CtDocumentModel> docModel,
    int64_t nodeId,
    int start,
    int length,
    const std::string& attribute,
    int oldCursorPos,
    int newCursorPos)
    : _docModel(docModel)
    , _nodeId(nodeId)
    , _start(start)
    , _length(length)
    , _attribute(attribute)
    , _oldCursorPos(oldCursorPos)
    , _newCursorPos(newCursorPos)
{
}

void RemoveFormatCommand::execute()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("RemoveFormatCommand: node {} not found", _nodeId);
        return;
    }

    // Remove format and capture old values for undo
    _formatChange = node->getContent().removeFormat(_start, _length, _attribute);
    _recorded.capture(node->getContent(), _start, _length, _formatChange);
    _around.capture(node->getContent(), _start, _start + _length);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("RemoveFormatCommand: removed {} from {} chars at offset {} in node {}",
                  _attribute, _length, _start, _nodeId);
}

void RemoveFormatCommand::undo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("RemoveFormatCommand: node {} not found for undo", _nodeId);
        return;
    }

    // Restore old format values
    _around.check(node->getContent(), _start, _start + _length);
    node->getContent().restoreFormat(_start, _length, _attribute, _formatChange);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);

    ctlog::debug("RemoveFormatCommand: undone removal of {} in node {}", _attribute, _nodeId);
}

void RemoveFormatCommand::redo()
{
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) {
        ctlog::error("RemoveFormatCommand: node {} not found for redo", _nodeId);
        return;
    }

    // Re-remove format (don't call execute() to avoid overwriting _formatChange)
    _around.check(node->getContent(), _start, _start + _length);
    node->getContent().removeFormat(_start, _length, _attribute);

    // Notify observers
    _docModel->notifyNodeChanged(_nodeId);
}

std::string RemoveFormatCommand::getDescription() const
{
    return "[" + std::to_string(_nodeId) + "] Remove format " + _attribute;
}

CtCommand::FileRegion TextEditCommand::getFileRegion() const
{
    if (_change.start < 0) return {};
    const CtFileOffset start = _newContent.toFileOffset(_change.start);
    return {start, _newContent.toFileOffset(_change.endAfter).value - start.value};
}

// --- appendShifts() implementations ---

void TextEditCommand::appendShifts(std::vector<OffsetShift>& log, bool isUndo) const
{
    if (_change.start < 0) return;
    // What is after the changed text moves. An offset inside it stays inside
    const int endBefore = _oldContent.toFileOffset(_change.endBefore).value;
    const int endAfter = _newContent.toFileOffset(_change.endAfter).value;
    if (endBefore == endAfter) return;
    const int delta = endAfter - endBefore;
    log.push_back({std::min(endBefore, endAfter), isUndo ? -delta : delta});
}

void InsertTextCommand::appendShifts(std::vector<OffsetShift>& log, bool isUndo) const
{
    const int len = CtOffset::num_chars(_text);
    log.push_back({_recorded.value(), isUndo ? -len : len});
}

int DeleteRangeCommand::_numDeletedChars() const
{
    if (_deletedContent.isEmpty()) return _length; // not known: the node was not there
    int numChars{0};
    for (const auto& elem : _deletedContent.elements) {
        numChars += elem.isTextSpan() ? CtOffset::num_chars(elem.textSpan.text) : 1;
    }
    return numChars;
}

void DeleteRangeCommand::appendShifts(std::vector<OffsetShift>& log, bool isUndo) const
{
    const int len = _numDeletedChars();
    log.push_back({_recorded.value(), isUndo ? len : -len});
}

static std::string _serialize_attrs(const std::map<std::string, std::string>& attrs)
{
    std::string result;
    for (const auto& [k, v] : attrs) {
        if (!result.empty()) result += ';';
        result += k + '=' + v;
    }
    return result;
}

std::string InsertTextCommand::serializeDelta() const
{
    std::string textB64 = CtBase64::encode(_text);
    return "INS|" + _recorded.str() + "|" + textB64 + "|" + _serialize_attrs(_attributes);
}

std::string DeleteRangeCommand::serializeDelta() const
{
    std::string result = "DEL|" + _recorded.str();
    for (const auto& elem : _deletedContent.elements) {
        if (elem.isTextSpan()) {
            result += "|T" + CtBase64::encode(elem.textSpan.text) + "|" + _serialize_attrs(elem.textSpan.attributes);
        } else if (elem.isWidget()) {
            std::string widgetXml = elem.widget.toXml().raw();
            result += "|W" + CtBase64::encode(widgetXml);
        }
    }
    return result;
}

void ApplyFormatCommand::captureOldValues()
{
    if (!_formatChange.changes.empty()) return;
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) return;
    _formatChange = node->getContent().captureFormatState(_start, _length, _attribute);
    _recorded.capture(node->getContent(), _start, _length, _formatChange);
    _around.capture(node->getContent(), _start, _start + _length);
}

std::string ApplyFormatCommand::serializeDelta() const
{
    return "FMT|" + _recorded.range() + "|" + _attribute + "|" + _value + _recorded.oldValues();
}

void RemoveFormatCommand::captureOldValues()
{
    if (!_formatChange.changes.empty()) return;
    auto node = _docModel->getNodeById(_nodeId);
    if (!node) return;
    _formatChange = node->getContent().captureFormatState(_start, _length, _attribute);
    _recorded.capture(node->getContent(), _start, _length, _formatChange);
    _around.capture(node->getContent(), _start, _start + _length);
}

std::string RemoveFormatCommand::serializeDelta() const
{
    return "RFM|" + _recorded.range() + "|" + _attribute + "|" + _recorded.oldValues();
}

std::string TextEditCommand::serializeDelta() const
{
    std::string oldXml = _oldContent.toXml().raw();
    std::string newXml = _newContent.toXml().raw();
    return "TED|" + CtBase64::encode(oldXml) + "|" + CtBase64::encode(newXml);
}

