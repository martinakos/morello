/*
 * ct_widget_commands.h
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

#include "ct_content_edit.h"
#include "ct_command.h"
#include "ct_document_model.h"
#include "ct_string.h"
#include <optional>
#include <ctime>
#include <memory>

// Shows a rich table cell in the open editor and updates the model with it.
// Implemented by the command bridge; the commands do not depend on the user interface
class CtRichCellView {
public:
    virtual ~CtRichCellView() = default;
    virtual void applyRichCellInPlace(int64_t nodeId, int charOffset, size_t row, size_t col, const CtCellContent& content) = 0;
    virtual void setLiveWidgetTsLastSave(int64_t nodeId, int charOffset, int64_t ts) = 0;
};

// Lightweight delta command for inserting a widget.
// Stores only the CtWidgetDesc (~1-50KB) instead of two full node XML snapshots (~200KB).
class InsertWidgetDeltaCommand : public CtCommand {
public:
    InsertWidgetDeltaCommand(
        std::shared_ptr<CtDocumentModel> docModel,
        int64_t nodeId,
        int charOffset,
        const CtWidgetDesc& widgetDesc,
        const std::string& description,
        int oldCursorPos = -1,
        int newCursorPos = -1
    );

    void execute() override; // insertWidget on model → notifyNodeChanged
    void undo() override;    // removeWidget from model → notifyNodeChanged
    void redo() override;    // same as execute
    std::string getDescription() const override;

    int64_t getNodeId() const override { return _nodeId; }
    int getOldCursorPos() const override { return _oldCursorPos; }
    int getNewCursorPos() const override { return _newCursorPos; }
    double getOldScrollPos() const override { return _oldScrollPos; }
    double getNewScrollPos() const override { return _newScrollPos; }

    void setOldScrollPos(double pos) { _oldScrollPos = pos; }
    void setNewScrollPos(double pos) { _newScrollPos = pos; }
    std::string getActionType() const override { return "WIns"; }
    int getRegionOffset() const override { return _charOffset; }
    FileRegion getFileRegion() const override { return {_recorded.fileOffset(), 1}; }
    std::string serializeDelta() const override;
    void appendShifts(std::vector<OffsetShift>& log, bool isUndo) const override;

private:
    std::shared_ptr<CtDocumentModel> _docModel;
    int64_t _nodeId;
    int _charOffset;
    CtRecordedOffset _recorded;
    CtTextAround _around;
    CtWidgetDesc _widgetDesc;
    std::string _description;
    int _oldCursorPos;
    int _newCursorPos;
    double _oldScrollPos{-1.0};
    double _newScrollPos{-1.0};
};

// Lightweight delta command for modifying a widget's properties or content.
// Covers: image edit, table structural changes (row/col add/delete/move/sort/width).
class ModifyWidgetDeltaCommand : public CtCommand {
public:
    ModifyWidgetDeltaCommand(
        std::shared_ptr<CtDocumentModel> docModel,
        int64_t nodeId,
        int charOffset,
        const CtWidgetDesc& oldWidgetDesc,
        const CtWidgetDesc& newWidgetDesc,
        const std::string& description,
        int oldCursorPos = -1,
        int newCursorPos = -1
    );

    void execute() override; // replaceWidget with new → notifyNodeChanged
    void undo() override;    // replaceWidget with old → notifyNodeChanged
    void redo() override;    // same as execute
    std::string getDescription() const override;

    int64_t getNodeId() const override { return _nodeId; }
    int getOldCursorPos() const override { return _oldCursorPos; }
    int getNewCursorPos() const override { return _newCursorPos; }
    double getOldScrollPos() const override { return _oldScrollPos; }
    double getNewScrollPos() const override { return _newScrollPos; }

    void setOldScrollPos(double pos) { _oldScrollPos = pos; }
    void setNewScrollPos(double pos) { _newScrollPos = pos; }
    std::string getActionType() const override { return "WMod"; }
    int getRegionOffset() const override { return _charOffset; }
    FileRegion getFileRegion() const override { return {_recorded.fileOffset(), 1}; }
    std::string serializeDelta() const override;

private:
    std::shared_ptr<CtDocumentModel> _docModel;
    int64_t _nodeId;
    int _charOffset;
    CtRecordedOffset _recorded;
    CtTextAround _around;
    CtWidgetDesc _oldWidgetDesc;
    CtWidgetDesc _newWidgetDesc;
    std::string _description;
    int _oldCursorPos;
    int _newCursorPos;
    double _oldScrollPos{-1.0};
    double _newScrollPos{-1.0};
};

// A change in a cell of a table. It keeps the part of the cell that is different
class EditRichCellCommand : public CtCommand {
public:
    EditRichCellCommand(
        std::shared_ptr<CtDocumentModel> docModel,
        CtRichCellView* pView,
        int64_t nodeId,
        int widgetCharOffset,
        size_t row,
        size_t col,
        const CtCellContent& oldContent,
        const CtCellContent& newContent,
        int oldCursorPos = -1,
        int newCursorPos = -1,
        std::string description = ""
    );

    void execute() override;
    void undo() override;
    void redo() override;
    std::string getDescription() const override;

    int64_t getNodeId() const override { return _nodeId; }
    int getOldCursorPos() const override { return _oldCursorPos; }
    int getNewCursorPos() const override { return _newCursorPos; }
    double getOldScrollPos() const override { return _oldScrollPos; }
    double getNewScrollPos() const override { return _newScrollPos; }

    void setOldScrollPos(double pos) { _oldScrollPos = pos; }
    void setNewScrollPos(double pos) { _newScrollPos = pos; }
    // The cell has the change already, and execute() is not called
    void setDone() { _newContent.reset(); }
    std::string getActionType() const override { return "RCel"; }
    int getRegionOffset() const override { return _widgetCharOffset; }
    std::pair<int, int> getTableCell() const override { return {static_cast<int>(_row), static_cast<int>(_col)}; }
    FileRegion getFileRegion() const override { return {_recorded.fileOffset(), 1}; }
    std::string serializeDelta() const override;

private:
    void _applyContent(const CtCellContent& content, int64_t ts);
    // As it is now. Throws a CtTextChangedError when it is not there
    CtNodeContent _cell() const;

    std::shared_ptr<CtDocumentModel> _docModel;
    CtRichCellView* _pView;
    int64_t _nodeId;
    int _widgetCharOffset;
    CtRecordedOffset _recorded;
    CtTextAround _around;
    size_t _row;
    size_t _col;
    std::optional<CtCellContent> _newContent; // the whole cell, until it is done for the first time
    CtContentEdit _edit;
    int _oldCursorPos;
    int _newCursorPos;
    double _oldScrollPos{-1.0};
    double _newScrollPos{-1.0};
    int64_t _oldTsLastSave{0};
    int64_t _newTsLastSave{std::time(nullptr)};
    std::string _description;
};

