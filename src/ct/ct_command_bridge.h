/*
 * ct_command_bridge.h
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
#include "ct_text_commands.h"
#include "ct_widget_commands.h"
#include "ct_node_content.h"
#include "ct_text_edit_session.h"
#include "ct_treestore.h"
#include <memory>
#include <set>

class CtMainWin;
class CtAnchoredWidget;

// High-level operation currently in progress.
// Replaces five individual boolean flags and makes illegal state combinations
// impossible at the type level.
enum class BridgeOp {
    None,            // idle, normal editing
    CapturingPaste,  // beginPaste..endPaste
    CapturingCut,    // beginCut..endCut
    CapturingFormat, // beginFormatChange..endFormatChange
    TrackingWidget,  // widget focus-in..focus-out
    ExecutingUndo,   // undo() scope
    ExecutingRedo,   // redo() scope
    ExecutingNodeOp, // pushNodeCommand() scope
    Replay,          // timeline replay animation
};

// Bridge class to integrate new command system with existing code
class CtCommandBridge : public CtRichCellView {
public:
    CtCommandBridge(CtMainWin* pMainWin);
    ~CtCommandBridge() override;

    // Initialize the document model from existing tree
    void initializeFromExistingDocument();

    // Register a subtree (properties only) in the document model. Used when a
    // password protected area is unlocked and its nodes reappear in the tree.
    void registerSubtreeInModel(CtTreeIter ctTreeIter, int64_t parentId);

    // Get the command manager
    CtCommandManager& getCommandManager() { return _commandManager; }

    // Helper: Execute a command and add to undo stack
    void executeCommand(std::unique_ptr<CtCommand> cmd);

    // Helper: Add command to undo stack without executing (for operations already done)
    void addCommandToStack(std::unique_ptr<CtCommand> cmd);

    // Undo/Redo operations
    // False when there was nothing to do, or when it could not be done. The user is told then
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;

    // Multi-step undo/redo
    void undo(size_t count);
    void redo(size_t count);

    // Get command stack information
    std::vector<std::string> getUndoStackDescriptions() const;
    std::vector<std::string> getRedoStackDescriptions() const;

    // Text editing helpers
    void beginTextEditSession(int64_t nodeId);
    void endTextEditSession();
    void cancelTextEditSession();
    void onCursorMoved();
    // The user is about to change the text of the page on the screen. From now on it is recorded
    void pageWillChange(int64_t nodeId, const CtTextBuffer* pBuffer);
    // The cell that has the keyboard is recorded again, after something else was changed
    void resumeCellEdit();

    // Format change helpers (captures before/after for undo)
    void beginFormatChange(int64_t nodeId, const std::string& formatType);
    void endFormatChange();

    // Paste helpers (captures before/after for undo).
    // useSnapshotPath=false: use session-based delta path (same as cut). Only
    //   safe for plain, widget-free text — the delta path captures run
    //   attributes before tags are applied, so formatted runs lose formatting.
    // useSnapshotPath=true (default): use structured snapshot path.
    void beginPaste(int64_t nodeId, bool useSnapshotPath = true);
    void endPaste(const std::string& description = "Paste clipboard");

    // Cut helpers (captures before/after for undo)
    void beginCut(int64_t nodeId);
    void endCut();

    // Check if we're in a special operation that should suppress normal text tracking
    bool isSuppressingTextEdits() const {
        return _currentOp == BridgeOp::CapturingPaste
            || _currentOp == BridgeOp::CapturingCut
            || _currentOp == BridgeOp::CapturingFormat
            || _currentOp == BridgeOp::Replay;
    }

    // Check if we're inside an undo or redo operation
    bool isInUndoRedo() const {
        return _currentOp == BridgeOp::ExecutingUndo
            || _currentOp == BridgeOp::ExecutingRedo
            || _currentOp == BridgeOp::ExecutingNodeOp
            || _currentOp == BridgeOp::Replay;
    }

    bool isUndoingOrRedoing() const { return _currentOp == BridgeOp::ExecutingUndo || _currentOp == BridgeOp::ExecutingRedo; }

    // Flash animation: set/clear the Replay bridge op to suppress signal handling
    void beginReplay() { _currentOp = BridgeOp::Replay; }
    void endReplay();

    // What a timeline entry records: a command run, or a command undone or redone
    enum class TimelineStep { Run, Undo, Redo };
    // Create a timeline entry from a command and apply offset shifts to older entries;
    // nameBefore/pathBefore name the node when the command removed it, areaIdBefore is
    // the password protected area it was in before the command
    void createTimelineEntry(CtCommand* cmd, int64_t nodeId, TimelineStep step = TimelineStep::Run,
                             const std::string& nameBefore = "", const std::string& pathBefore = "",
                             int64_t areaIdBefore = 0);

    // The password protected area the node is in, or is the root of; 0 when none
    int64_t _protectedAreaId(int64_t nodeId) const;

    // Execute a node-structure command (add/delete/move/properties).
    // Flushes any active text/widget session first, then executes the command
    // under ExecutingNodeOp so buffer-signal handlers don't capture side-effects.
    void pushNodeCommand(std::unique_ptr<CtCommand> cmd);

    // The cell of a table that is being edited. Its text is another buffer, and each change
    // of it is one command
    // Runs changes of the text or of the properties of several nodes as one step for the undo.
    // The page of the current node is built again
    void executeInNodes(std::unique_ptr<CompoundCommand> cmd);

    void beginWidgetEdit(int64_t nodeId, CtAnchoredWidget* widget, int row, int col);
    void endWidgetEdit();
    // The cell that is being edited in this node, as it was before the edit. Null when there is none
    CtCellContent* editedCellBefore(int64_t nodeId) { return 0 != nodeId && nodeId == _widgetEditNodeId ? &_widgetEditOldCellContent : nullptr; }

    // A cell of a table is being edited
    bool isTrackingRichCell() const { return _currentOp == BridgeOp::TrackingWidget; }
    CtTextBufferPtr getActiveRichCellBuffer() const { return _cellBuffer(_widgetEditNodeId, _widgetEditCharOffset, _widgetEditRow, _widgetEditCol); }
    // After applying a format to the active cell: one command with what changed in it
    void commitRichCellFormatChange(std::string description = "Format text");

    // Flush the rich cell edit session: end the current session, create an
    // EditRichCellCommand with a description built from captured sub-commands
    // (matching main-page undo granularity), and start a new session.
    void flushRichCellSession();

    // Cancel the active rich cell session without creating a command.
    // Use before bulk buffer modifications (e.g. paste) so individual insert
    // signals aren't captured as separate undo entries.
    void cancelRichCellSession();

    // Commit a widget structural modification: create ModifyWidgetDeltaCommand and sync model.
    // Call AFTER modifying the widget. oldDesc must have been captured BEFORE modification.
    void commitWidgetModification(
        int64_t nodeId,
        int charOffset,
        const CtWidgetDesc& oldDesc,
        const CtWidgetDesc& newDesc,
        const std::string& description);

    // Reset all state for a new document (clears undo stacks, model, active session).
    // Must be called whenever a new file is opened so stale undo entries are discarded.
    void resetForNewDocument();

    // Check if bridge is active (model is initialized)
    bool isActive() const { return _active; }

    // Enable/disable the bridge
    void setActive(bool active) { _active = active; }

    // Access to document model (for testing)
    std::shared_ptr<CtDocumentModel> getDocumentModel() const { return _docModel; }

    void setPendingCursorPos(int pos) { _pendingCursorPos = pos; }
    void setPendingScrollPos(double pos) { _pendingScrollPos = pos; }
    // A node that is moved meanwhile is not shown: the change is not of the user
    void setStaysOnPage(bool stays) { _staysOnPage = stays; }

    // Changes the content of a cell in the model and in the page, without building the
    // page again: the cell keeps the focus
    void applyRichCellInPlace(int64_t nodeId,
                              int charOffset,
                              size_t row,
                              size_t col,
                              const CtCellContent& content) override;
    void setLiveWidgetTsLastSave(int64_t nodeId, int charOffset, int64_t ts) override;

private:
    // Shared implementation of undo() and redo()
    bool _undoRedo(bool isUndo);
    bool _undoRedoAndTell(bool isUndo);
    // Whether the step may be undone or redone in the tree and with the protected areas of now.
    // The user is told or asked
    bool _isStepAllowed(const CtCommand& cmd, bool isUndo);

    // The node in the model, with the content of its buffer. It is added when it is not there
    std::shared_ptr<CtNodeModel> _syncedNode(CtTreeIter& treeIter, bool force);
    // Changes of the tags as commands of a compound
    void _addTagChanges(CompoundCommand& compound, int64_t nodeId, const std::vector<CtTextEditSession::TagChange>& tagChanges);
    double _scrollPos() const;
    void _numberAddedNodes();
    // The anchor of an object of the page, when the node was already read
    CtChildAnchorPtr _anchorAt(int64_t nodeId, int charOffset) const;
    // Empty when no view shows the table
    CtTextBufferPtr _cellBuffer(int64_t nodeId, int charOffset, int row, int col) const;
    // A change of the cell that is being edited, as a command
    void _pushRichCellCommand(const CtCellContent& newContent, std::string description);

    // The end of a paste or a cut: a command with what the session captured, or with the
    // content before and after
    void _endCaptureSession(const std::string& description);
    void _endCaptureSnapshot(const std::string& description);

    // Observer implementation for model changes
    class BridgeObserver : public CtDocumentObserver {
    public:
        BridgeObserver(CtCommandBridge* bridge) : _bridge(bridge) {}

        void onNodeChanged(int64_t nodeId) override;
        void onNodeAdded(int64_t nodeId, int64_t parentId) override;
        void onNodeDeleted(int64_t nodeId) override;
        void onNodeMoved(int64_t nodeId, int64_t newParentId, int newPosition) override;
        void onTreeStructureChanged() override;
        void onNodePropertiesChanged(int64_t nodeId,
                                     const CtNodeProps& oldProps,
                                     const CtNodeProps& newProps) override;
        void onNodeDrawingChanged(int64_t nodeId) override;

    private:
        void buildBufferForNode(int64_t nodeId,
                                const CtNodeContent& content,
                                const CtTextBufferPtr& buf);
        static int _positionInModel(const CtNodeModel& node);

        CtCommandBridge* _bridge;

        // onNodeChanged state: nodes already rebuilt during the current
        // undo/redo (keyed by _bridge->_undoRedoGeneration) and a reentrancy
        // guard. Per observer, so several windows do not share them.
        std::set<int64_t> _nodesUpdatedThisUndoRedo;
        int _lastUndoRedoGeneration{-1};
        bool _inOnNodeChanged{false};
    };

    CtMainWin* _pMainWin;
    std::shared_ptr<CtDocumentModel> _docModel;
    CtCommandManager _commandManager;
    std::unique_ptr<CtTextEditSession> _editSession;
    std::unique_ptr<CtTextEditSession> _richCellSession;  // per-word signal capture on rich cell buffer
    std::unique_ptr<BridgeObserver> _observer;
    bool _active;

    // Current high-level operation (replaces five individual booleans)
    BridgeOp _currentOp{BridgeOp::None};

    // True only while a command's execute/undo/redo runs (so the observer
    // can distinguish replay from the gap before session restart).
    bool _inCommandExecution{false};

    // Why the last undo or redo was not done. The user was told already when a protected area is the reason
    enum class StepRefusal { None, OtherText, OtherNodes, Told };
    StepRefusal _stepRefusal{StepRefusal::None};

    // Format change tracking
    int64_t _formatChangeNodeId{0};
    std::string _captureFormatType;
    int _formatChangeOldCursorPos{-1};
    int _formatChangeNewCursorPos{-1};

    // The cell that is being edited, when _widgetEditNodeId is not 0
    int64_t _widgetEditNodeId{0};
    int _widgetEditOldCursorPos{-1};
    double _widgetEditOldScrollPos{-1.0};
    int _widgetEditCharOffset{-1};
    int _widgetEditRow{-1};
    int _widgetEditCol{-1};
    CtCellContent _widgetEditOldCellContent;

    // Unified paste/cut capture fields (shared between CapturingPaste and CapturingCut)
    int64_t _captureNodeId{0};
    CtNodeContent _captureInitialContent;
    int _captureOldCursorPos{-1};

    // Cursor and scroll position restoration after undo/redo (consumed by observer in onNodeChanged).
    int _pendingCursorPos{-1};
    double _pendingScrollPos{-1.0};

    // Scroll position captured at beginTextEditSession (before-edit state)
    double _sessionScrollPosOld{-1.0};

    // Generation counter to distinguish separate undo/redo operations
    int _undoRedoGeneration{0};

    // When true, the next beginTextEditSession skips the buffer→model re-sync.
    bool _skipNextModelSync{false};

    // When set to a node id, the next BridgeObserver::onNodeChanged for that
    // node skips the full buffer rebuild — used by applyRichCellInPlace which
    // updates the live cell widget directly.
    int64_t _skipNextRebuildNodeId{-1};

    // The last command, undo or redo has put nodes in the tree, that have no number among their siblings yet
    bool _areNodesAdded{false};
    bool _staysOnPage{false};

    // Node ID whose model was last kept in sync by a clean session end.
    // When beginTextEditSession is called for the same node, the expensive
    // re-sync is skipped because delta commands already maintained the model.
    // Reset to -1 whenever sync can't be guaranteed
    // (widget edits, paste/cut, format changes, node switches).
    int64_t _lastSyncedNodeId{-1};
};
