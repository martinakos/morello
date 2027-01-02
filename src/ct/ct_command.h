/*
 * ct_command.h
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

#include <set>

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>
#include <string>
#include <utility>
#include "ct_string.h"
#include "ct_node_content.h"

class CtDocumentModel;

// A node that a command puts in another place of the tree
struct CtPlaceChange {
    static constexpr int64_t NOT_IN_TREE{-1};
    int64_t nodeId{0};
    int64_t oldParentId{NOT_IN_TREE}; // 0 is the root of the tree
    int64_t newParentId{NOT_IN_TREE};
    // Among the nodes below the parent, without the node itself. At the end when there are fewer, or with -1
    int oldPosition{-1};
    int newPosition{-1};
};

// The nodes below each parent, in their order
using CtChildrenOrder = std::map<int64_t, std::vector<int64_t>>;

// Base class for all commands in the command pattern
class CtCommand {
public:
    virtual ~CtCommand() = default;

    // Execute the command (performs the action)
    virtual void execute() = 0;

    // Undo the command (reverses the action)
    virtual void undo() = 0;

    // Redo the command (default: same as execute)
    virtual void redo() { execute(); }

    // Get human-readable description for debugging/UI
    virtual std::string getDescription() const = 0;

    // Node and cursor accessors — default to "unknown"; override in concrete commands
    virtual int64_t getNodeId() const { return -1; }
    virtual int getOldCursorPos() const { return -1; }
    virtual int getNewCursorPos() const { return -1; }

    // Scroll position for undo/redo restoration (-1.0 = not captured)
    virtual double getOldScrollPos() const { return -1.0; }
    virtual double getNewScrollPos() const { return -1.0; }

    // Drawing canvas index (-1 = not a drawing command)
    virtual int getDrawingCanvasIdx() const { return -1; }

    // Row and column of the table cell that the command changes (-1 = not a cell command)
    virtual std::pair<int, int> getTableCell() const { return {-1, -1}; }

    // Every node this command touches. The default covers the single node
    // commands; CompoundCommand adds the nodes of the commands it holds.
    virtual void collectNodeIds(std::set<int64_t>& rNodeIds) const {
        const int64_t nodeId = getNodeId();
        if (nodeId > 0) rNodeIds.insert(nodeId);
    }
    // Also the parents and the subnodes: all the nodes without which it cannot be undone or redone
    virtual void collectNeededNodeIds(std::set<int64_t>& rNodeIds) const { collectNodeIds(rNodeIds); }
    // The nodes that it adds, deletes or moves, in the order in which it is done
    virtual void collectPlaceChanges(std::vector<CtPlaceChange>& /*rChanges*/) const {}
    // Takes the positions of these changes, which are the ones of collectPlaceChanges
    virtual void setPositions(const std::vector<CtPlaceChange>& /*changes*/) {}
    // The order of the nodes before and after it when it sorts them, or else nullptr
    virtual std::pair<CtChildrenOrder*, CtChildrenOrder*> getOrders() { return {nullptr, nullptr}; }
    // Drops what it keeps of the nodes for which isInArea is true: the password protected area is locked.
    // False when it cannot be undone or redone without them. By default it can when it does not touch them
    virtual bool forgetArea(int64_t areaId, const std::function<bool(int64_t)>& isInArea);
    // Timeline position accessors
    virtual std::string getActionType() const { return ""; }
    // A position in the text, as in memory
    virtual int getRegionOffset() const { return -1; }
    // The same place and its length in characters, as the timeline keeps them
    struct FileRegion { CtFileOffset offset{-1}; int length{0}; };
    virtual FileRegion getFileRegion() const { return {}; }
    virtual int getCanvasIndex() const { return -1; }

    // Serialize delta data for timeline replay
    virtual std::string serializeDelta() const { return ""; }

    // Offset shift extraction for timeline offset correction
    // In characters, like the offsets of the timeline that they move
    struct OffsetShift { int offset; int delta; };
    virtual void appendShifts(std::vector<OffsetShift>& /*log*/, bool /*isUndo*/) const {}
    // Where an offset ends up after the shifts; negative offsets (no position) are kept
    static int applyOffsetShifts(int offset, const std::vector<OffsetShift>& shifts);
};

// A command cannot be undone or redone, because the text is not the one that it has left.
// It is thrown before anything is changed
struct CtTextChangedError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Throws a CtTextChangedError when the texts are different. The characters that a page
// cannot have count as the ones that it has in their place
void checkSameText(const CtString& expected, const CtString& found);

// The characters before and after the place of a change. They show whether the place is still
// the same one when the change is undone or redone
class CtTextAround {
public:
    void capture(const CtNodeContent& content, int start, int end);
    // Throws a CtTextChangedError when there are others around [start, end) now
    void check(const CtNodeContent& content, int start, int end) const;

private:
    static constexpr int MAX_CHARS{16};
    bool _captured{false};
    CtString _before, _after;
};

// Where a command changed the text, in characters, for the timeline. Taken while the text
// is the one that the command changes: later commands may move what is before it
class CtRecordedOffset {
public:
    CtRecordedOffset() = default;
    CtRecordedOffset(const CtDocumentModel& docModel, int64_t nodeId, int position);

    void capture(const CtNodeContent& content, int position) { _fileOffset = content.toFileOffset(position); }
    std::string str() const { return std::to_string(_fileOffset.value); }
    int value() const { return _fileOffset.value; }
    CtFileOffset fileOffset() const { return _fileOffset; }

private:
    CtFileOffset _fileOffset{0};
};

// The same for a change of format, with the values that it replaced
class CtRecordedFormat {
public:
    void capture(const CtNodeContent& content, int start, int length, const CtFormatChange& change);
    std::string range() const { return std::to_string(_start) + "|" + std::to_string(_length); }
    CtFileOffset start() const { return CtFileOffset{_start}; }
    int length() const { return _length; }
    const std::string& oldValues() const { return _oldValues; }

private:
    int _start{0};
    int _length{0};
    std::string _oldValues;
};

// Compound command that groups multiple commands together
// Useful for operations that should undo/redo as a single unit
class CompoundCommand : public CtCommand {
public:
    explicit CompoundCommand(const std::string& description);

    void addCommand(std::unique_ptr<CtCommand> cmd);
    void execute() override;
    void undo() override;
    void redo() override;
    std::string getDescription() const override;

    bool isEmpty() const { return _commands.empty(); }
    // Keeps only the commands for which keep is true. They are asked in the order of a redo, or of an undo.
    // False when none is left
    bool keepCommands(const std::function<bool(CtCommand&)>& keep, bool isUndo);
    // The one to show when a part of the commands is gone, if the other one has the name of a node
    void setDescriptionOfAPart(const std::string& desc) { _descriptionOfAPart = desc; }

    // Node and cursor tracking for bridge integration (used by lightweight text commands)
    void setDescription(const std::string& desc) { _description = desc; }
    void setNodeId(int64_t nodeId) { _nodeId = nodeId; }
    void setOldCursorPos(int pos) { _oldCursorPos = pos; }
    void setNewCursorPos(int pos) { _newCursorPos = pos; }
    void setOldScrollPos(double pos) { _oldScrollPos = pos; }
    void setNewScrollPos(double pos) { _newScrollPos = pos; }
    void setDrawingCanvasIdx(int idx) { _drawingCanvasIdx = idx; }
    int64_t getNodeId() const override { return _nodeId; }
    int getOldCursorPos() const override { return _oldCursorPos; }
    int getNewCursorPos() const override { return _newCursorPos; }
    double getOldScrollPos() const override { return _oldScrollPos; }
    double getNewScrollPos() const override { return _newScrollPos; }
    int getDrawingCanvasIdx() const override { return _drawingCanvasIdx; }
    void collectNodeIds(std::set<int64_t>& rNodeIds) const override;
    void collectNeededNodeIds(std::set<int64_t>& rNodeIds) const override;
    void collectPlaceChanges(std::vector<CtPlaceChange>& rChanges) const override;

    // Document model for notification suppression during delta replay
    void setDocumentModel(std::shared_ptr<CtDocumentModel> model) { _docModel = model; }

    std::string getActionType() const override;
    int getRegionOffset() const override;
    FileRegion getFileRegion() const override;
    int getCanvasIndex() const override;
    std::string serializeDelta() const override;
    void appendShifts(std::vector<OffsetShift>& log, bool isUndo) const override;
    const std::vector<std::unique_ptr<CtCommand>>& getCommands() const { return _commands; }

private:
    std::vector<std::unique_ptr<CtCommand>> _commands;
    std::string _description;
    std::string _descriptionOfAPart;
    int64_t _nodeId{-1};
    int _oldCursorPos{-1};
    int _newCursorPos{-1};
    double _oldScrollPos{-1.0};
    double _newScrollPos{-1.0};
    int _drawingCanvasIdx{-1};
    std::shared_ptr<CtDocumentModel> _docModel;
};

// Manages undo/redo stacks and command execution
class CtCommandManager {
public:
    CtCommandManager();
    ~CtCommandManager();

    // Execute a command and add it to the undo stack.
    // Returns false if it failed: the command is deleted then.
    bool executeCommand(std::unique_ptr<CtCommand> cmd);

    // Add a command to the undo stack without executing it
    // Used for commands that represent changes that already happened
    void addCommandToStack(std::unique_ptr<CtCommand> cmd);

    // Undo the last command. Returns true on success, false if undo failed. When the text is
    // not the one that the command has left, the command is dropped: it can never be undone
    bool undo();

    // Redo the last undone command. Returns true on success, false if redo failed. A command
    // of another text is dropped, as in undo()
    bool redo();

    // Check if undo/redo is available
    bool canUndo() const;
    bool canRedo() const;
    size_t undoStackSize() const { return _undoStack.size(); }
    size_t redoStackSize() const { return _redoStack.size(); }

    // Peek at the next command to be undone/redone (returns nullptr if stack is empty)
    CtCommand* peekUndoCommand() const;
    CtCommand* peekRedoCommand() const;

    // Get descriptions of all commands in the undo/redo stacks
    std::vector<std::string> getUndoStackDescriptions() const;
    std::vector<std::string> getRedoStackDescriptions() const;

    // Undo/Redo multiple commands at once
    void undo(size_t count);
    void redo(size_t count);

    // Clear all history
    void clear();

    // A password protected area is about to be locked, or is locked while it is deleted. Drops from both
    // stacks what is about the nodes that are, or were then, in the area: undo and redo must not bring back
    // their text. What depends on a dropped command goes too, so that each command that stays finds the
    // nodes and the text that it has left. The places of the nodes in the commands that stay are corrected.
    // tree has each node and its parent, 0 is the root, and the nodes below a parent are in their order.
    void forgetArea(int64_t areaId, const std::vector<std::pair<int64_t, int64_t>>& tree);

    // The nodes of the commands that touch one of these nodes
    std::set<int64_t> nodesInCommandsOf(const std::set<int64_t>& nodeIds) const;
    // The highest number of a node of the commands, 0 when there is none
    int64_t maxNodeId() const;

private:
    void trimUndoStack();

    // deque: trimUndoStack drops the oldest entry from the front
    std::deque<std::unique_ptr<CtCommand>> _undoStack;
    std::deque<std::unique_ptr<CtCommand>> _redoStack;
    size_t _maxUndoDepth;
};
