/*
 * ct_text_edit_session.h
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

#include "ct_command.h"
#include "ct_document_model.h"
#include "ct_string.h"
#include "ct_signal.h"
#include "ct_text_buffer.h"
#include <list>
#include <memory>

class CtTreeIter;
class CtCommandBridge;
class CtAnchoredWidget;

// Edit session manager - batches rapid keystrokes into single command
// Session ends on: space/enter key release, focus out, node switch, save, formatting action
// Edit session with signal-based lightweight command capture
// Replaces XML snapshot approach with real-time delta command capture
class CtTextEditSession {
public:
    explicit CtTextEditSession(std::shared_ptr<CtDocumentModel> docModel);
    ~CtTextEditSession();

    // Begin tracking edits for a node with signal-based capture
    void begin(int64_t nodeId, const CtTextBufferPtr& buffer, CtTreeIter* treeIter = nullptr);

    // End session and create command (if changes were made)
    // Returns the created command (or nullptr if no changes)
    std::unique_ptr<CtCommand> end(const CtTextBufferPtr& buffer,
                                   const std::list<CtAnchoredWidget*>& widgets,
                                   int cursorPos);

    // Cancel session without creating command
    void cancel();

    // Check if session is active
    bool isActive() const { return _active; }
    int64_t getActiveNodeId() const { return _nodeId; }
    // This text of the node is being recorded
    bool isTracking(int64_t nodeId, const CtTextBuffer* buffer) const { return _active && _nodeId == nodeId && _pBuffer.lock().get() == buffer; }

    // Set the bridge for session management
    void setBridge(CtCommandBridge* bridge) { _bridge = bridge; }

    // Enable/disable signal capture (for undo/redo operations)
    void setSuppressCapture(bool suppress) { _suppressCapture = suppress; }

    // When true, onBufferInsert/onBufferErase skip node content model updates.
    // Used for rich cell sessions where the cell buffer is independent of the node model.
    void setSkipModelSync(bool skip) { _skipModelSync = skip; }

    // True if the session captured any buffer insert/erase events.
    bool hasCapturedCommands() const { return !_capturedCommands.empty(); }

    // A single apply_tag / remove_tag event captured from the signals of the buffer.
    struct TagChange {
        std::string tagName;
        int start{0};
        int end{0};
        bool isApply{false};
    };

    // Tag-signal capture for format operations (beginFormatChange path).
    // Connects to signal_apply_tag / signal_remove_tag and accumulates TagChange entries.
    void startTagCapture(const CtTextBufferPtr& buffer);
    void stopTagCapture();
    // Drain pending tag changes, merging consecutive same-tag ranges.
    std::vector<TagChange> drainAndCoalesceTagChanges();

private:
    // Signal handlers for buffer changes
    void onBufferInsert(const CtTextIter& pos,
                        const CtString& text, int bytes);
    void onBufferErase(const CtTextIter& start,
                       const CtTextIter& end);

    // Tag signal handlers (format path)
    void onTagApplied(const CtTextTagPtr& tag,
                      const CtTextIter& start,
                      const CtTextIter& end);
    void onTagRemoved(const CtTextTagPtr& tag,
                      const CtTextIter& start,
                      const CtTextIter& end);

    // Start/stop signal capture
    void startSignalCapture(const CtTextBufferPtr& buffer);
    void stopSignalCapture();

    std::shared_ptr<CtDocumentModel> _docModel;
    CtCommandBridge* _bridge{nullptr};
    int64_t _nodeId{0};
    std::weak_ptr<CtTextBuffer> _pBuffer;
    int _initialCursorPos{-1};
    bool _active{false};
    bool _suppressCapture{false};
    bool _skipModelSync{false};
    CtConnection _insertConnection;
    CtConnection _eraseConnection;

    // Tag-signal capture (format path)
    CtConnection _applyTagConnection;
    CtConnection _removeTagConnection;
    std::vector<TagChange> _pendingTagChanges;

    // Captured commands during the session
    std::vector<std::unique_ptr<CtCommand>> _capturedCommands;
};
