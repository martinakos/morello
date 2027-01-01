/*
 * ct_text_edit_session.cc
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

#include "ct_text_edit_session.h"
#include "ct_text_commands.h"
#include "ct_node_content.h"
#include "ct_logging.h"
#include "ct_const.h"
#include "ct_text_iter_util.h"

// CtTextEditSession implementation

CtTextEditSession::CtTextEditSession(std::shared_ptr<CtDocumentModel> docModel)
    : _docModel(docModel)
{
}

CtTextEditSession::~CtTextEditSession()
{
    cancel();
}

void CtTextEditSession::begin(int64_t nodeId, const CtTextBufferPtr& buffer, CtTreeIter* /*treeIter*/)
{
    // End any existing session first
    if (_active) {
        ctlog::warn("CtTextEditSession: beginning new session while one is active");
        cancel();
    }

    _nodeId = nodeId;
    _pBuffer = buffer;
    _initialCursorPos = buffer->get_insert()->get_iter().get_offset();
    _active = true;
    _suppressCapture = false;
    _capturedCommands.clear();

    startSignalCapture(buffer);
}

std::unique_ptr<CtCommand> CtTextEditSession::end(const CtTextBufferPtr& /*buffer*/,
                                                   const std::list<CtAnchoredWidget*>& /*widgets*/,
                                                   int cursorPos)
{
    if (!_active) {
        ctlog::debug("CtTextEditSession: end called but no active session");
        return nullptr;
    }

    stopSignalCapture();

    if (_capturedCommands.empty()) {
        _active = false;
        return nullptr;
    }

    // Deduplication: a session that typed some text and then deleted exactly
    // that text again (type then backspace) netted to zero and needs no undo
    // entry.  Only this exact insert+delete shape qualifies: a delete followed
    // by an insert of the same length (overtyping a selection) changes the
    // content and must stay undoable.
    if (_capturedCommands.size() == 2) {
        auto* ins = dynamic_cast<InsertTextCommand*>(_capturedCommands[0].get());
        auto* del = dynamic_cast<DeleteRangeCommand*>(_capturedCommands[1].get());
        if (ins && del &&
            del->getStart() == ins->getOffset() &&
            del->getLength() == static_cast<int>(ins->getText().length()))
        {
            _active = false;
            _capturedCommands.clear();
            return nullptr;
        }
    }

    // Model was kept in sync via onBufferInsert/onBufferErase for all node types

    // Build description from sub-commands
    std::string description;
    if (_capturedCommands.size() == 1) {
        description = _capturedCommands[0]->getDescription();
        if (description.empty()) {
            description = "[" + std::to_string(_nodeId) + "] Edit text";
        }
    } else {
        // Multiple commands - build combined description
        std::vector<std::string> parts;
        for (const auto& cmd : _capturedCommands) {
            std::string desc = cmd->getDescription();
            if (desc.empty()) continue;
            // Strip "N " prefix
            std::string prefix = "[" + std::to_string(_nodeId) + "] ";
            if (desc.find(prefix) == 0) {
                desc = desc.substr(prefix.length());
            }
            // Skip if part is now empty
            if (!desc.empty()) {
                parts.push_back(desc);
            }
        }

        // Combine all parts with " + "
        description = "[" + std::to_string(_nodeId) + "] ";
        if (parts.empty()) {
            description += "Edit text";
        } else {
            for (size_t i = 0; i < parts.size(); ++i) {
                description += parts[i];
                if (i < parts.size() - 1) {
                    description += " + ";
                }
            }
        }
    }

    _active = false;

    // Build compound command from captured delta commands
    auto compound = std::make_unique<CompoundCommand>(description);
    compound->setNodeId(_nodeId);
    compound->setDocumentModel(_docModel);
    compound->setOldCursorPos(_initialCursorPos);
    compound->setNewCursorPos(cursorPos);
    for (auto& cmd : _capturedCommands) {
        compound->addCommand(std::move(cmd));
    }
    _capturedCommands.clear();
    return compound;
}

void CtTextEditSession::cancel()
{
    // tags are also captured without an active session
    stopTagCapture();
    _pendingTagChanges.clear();

    if (!_active) {
        return;
    }

    stopSignalCapture();

    _active = false;
    _nodeId = 0;
    _initialCursorPos = -1;
    _capturedCommands.clear();
}

void CtTextEditSession::startSignalCapture(const CtTextBufferPtr& buffer)
{
    if (!buffer) return;

    _insertConnection = buffer->signal_insert().connect(
        ct_mem_fun(*this, &CtTextEditSession::onBufferInsert), false);

    _eraseConnection = buffer->signal_erase().connect(
        ct_mem_fun(*this, &CtTextEditSession::onBufferErase), false);
}

void CtTextEditSession::stopSignalCapture()
{
    if (_insertConnection.connected()) {
        _insertConnection.disconnect();
    }
    if (_eraseConnection.connected()) {
        _eraseConnection.disconnect();
    }
}

// Returns true if tagName starts with prefix (replacement for str::startswith without ct_misc_utils.h).
static bool startsWith(const std::string& s, const CtString& prefix)
{
    return s.rfind(std::string(prefix), 0) == 0;
}

// Returns true if tagName is a user-applied CherryTree format tag (not syntax/internal).
static bool isUserFormattingTag(const std::string& tagName)
{
    return startsWith(tagName, CtConst::TAG_WEIGHT_PREFIX)
        || startsWith(tagName, CtConst::TAG_FOREGROUND_PREFIX)
        || startsWith(tagName, CtConst::TAG_BACKGROUND_PREFIX)
        || startsWith(tagName, CtConst::TAG_SCALE_PREFIX)
        || startsWith(tagName, CtConst::TAG_JUSTIFICATION_PREFIX)
        || startsWith(tagName, CtConst::TAG_STYLE_PREFIX)
        || startsWith(tagName, CtConst::TAG_UNDERLINE_PREFIX)
        || startsWith(tagName, CtConst::TAG_STRIKETHROUGH_PREFIX)
        || startsWith(tagName, CtConst::TAG_INDENT_PREFIX)
        || startsWith(tagName, CtConst::TAG_FAMILY_PREFIX)
        || startsWith(tagName, CtConst::TAG_LINK_PREFIX);
}

void CtTextEditSession::startTagCapture(const CtTextBufferPtr& buffer)
{
    if (!buffer) return;
    stopTagCapture();
    _pendingTagChanges.clear();
    _applyTagConnection = buffer->signal_apply_tag().connect(
        ct_mem_fun(*this, &CtTextEditSession::onTagApplied));
    _removeTagConnection = buffer->signal_remove_tag().connect(
        ct_mem_fun(*this, &CtTextEditSession::onTagRemoved));
}

void CtTextEditSession::stopTagCapture()
{
    if (_applyTagConnection.connected()) _applyTagConnection.disconnect();
    if (_removeTagConnection.connected()) _removeTagConnection.disconnect();
}

void CtTextEditSession::onTagApplied(const CtTextTagPtr& tag,
                                      const CtTextIter& start,
                                      const CtTextIter& end)
{
    const CtString tagNameU = tag->property_name();
    const std::string tagName = std::string(tagNameU);
    if (tagName.empty() || !isUserFormattingTag(tagName)) return;
    _pendingTagChanges.push_back({tagName, start.get_offset(), end.get_offset(), true});
}

void CtTextEditSession::onTagRemoved(const CtTextTagPtr& tag,
                                      const CtTextIter& start,
                                      const CtTextIter& end)
{
    const CtString tagNameU = tag->property_name();
    const std::string tagName = std::string(tagNameU);
    if (tagName.empty() || !isUserFormattingTag(tagName)) return;
    _pendingTagChanges.push_back({tagName, start.get_offset(), end.get_offset(), false});
}

std::vector<CtTextEditSession::TagChange> CtTextEditSession::drainAndCoalesceTagChanges()
{
    std::vector<TagChange> result;
    for (const auto& ch : _pendingTagChanges) {
        if (!result.empty()
                && result.back().tagName == ch.tagName
                && result.back().isApply == ch.isApply
                && result.back().end == ch.start) {
            // Adjacent range for same tag+direction — extend.
            result.back().end = ch.end;
        } else {
            result.push_back(ch);
        }
    }
    _pendingTagChanges.clear();
    return result;
}

// Attributes of the text inserted at pos: only those of a tag that is set
// on both sides of pos. A tag that starts or ends exactly at pos does not include the text.
static std::map<std::string, std::string> attributesForInsertAt(const CtTextIter& pos)
{
    CtTextIter prev = pos;
    if (!prev.backward_char()) {
        return {};
    }
    const auto before = extractAttributesFromIter(prev);
    auto attrs = extractAttributesFromIter(pos);
    for (auto it = attrs.begin(); it != attrs.end(); ) {
        const auto itBefore = before.find(it->first);
        if (itBefore != before.end() && itBefore->second == it->second) ++it;
        else it = attrs.erase(it);
    }
    return attrs;
}

void CtTextEditSession::onBufferInsert(const CtTextIter& pos,
                                        const CtString& text, int /*bytes*/)
{
    if (_suppressCapture) {
        return;
    }

    // Note: The insert signal passes 'pos' pointing to the START of the newly inserted text
    // This is the offset we need for undo
    int offset = pos.get_offset();
    auto attrs = attributesForInsertAt(pos);

    // Helper to check if text is a special character that should be a separate command
    auto isSpecialChar = [](const CtString& txt) {
        return txt == " " || txt == "\n" || txt == "\t";
    };

    // Coalesce: if last command is an adjacent insert with same attrs, extend it
    // BUT: don't coalesce special characters (space, newline, tab) - keep them separate
    InsertTextCommand* last = _capturedCommands.empty() ? nullptr : dynamic_cast<InsertTextCommand*>(_capturedCommands.back().get());
    // Check if this insert is immediately after the previous insert
    // The new text starts at 'offset', so check if previous insert ends at 'offset'
    const bool isNext = last &&
        last->getOffset() + static_cast<int>(last->getText().length()) == offset &&
        last->getAttributes() == attrs &&
        !isSpecialChar(text) &&
        !isSpecialChar(last->getText());

    // Made before the model changes: it keeps the text around the place
    std::unique_ptr<InsertTextCommand> insertCmd;
    if (!isNext) insertCmd = std::make_unique<InsertTextCommand>(_docModel, _nodeId, offset, text, attrs);

    // Keep model in sync with buffer during session (needed for delta-based undo/redo).
    // Skip when this session tracks a rich cell buffer (independent of node model).
    if (!_skipModelSync) {
        auto node = _docModel->getNodeById(_nodeId);
        if (node) {
            try {
                node->getContent().insertText(offset, text, attrs);
            } catch (const std::out_of_range& e) {
                ctlog::error("onBufferInsert: model out of sync at offset {} (model length={}): {} — "
                              "skipping command capture to avoid phantom undo entry",
                              offset, node->getContent().length(), e.what());
                return;
            }
        }
    }

    if (isNext) last->appendText(text);
    else _capturedCommands.push_back(std::move(insertCmd));
}

void CtTextEditSession::onBufferErase(const CtTextIter& start,
                                       const CtTextIter& end)
{
    if (_suppressCapture) {
        return;
    }

    int startOffset = start.get_offset();
    int length = end.get_offset() - startOffset;

    // Create DeleteRangeCommand (constructor captures deleted content from model via extractRange)
    auto deleteCmd = std::make_unique<DeleteRangeCommand>(_docModel, _nodeId, startOffset, length);

    // Keep model in sync with buffer during session (needed for delta-based undo/redo).
    // Skip when this session tracks a rich cell buffer (independent of node model).
    if (!_skipModelSync) {
        auto node = _docModel->getNodeById(_nodeId);
        if (node) {
            node->getContent().deleteRange(startOffset, length);
        }
    }

    _capturedCommands.push_back(std::move(deleteCmd));
}
