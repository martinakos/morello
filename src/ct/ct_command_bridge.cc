/*
 * ct_command_bridge.cc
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

#include "ct_command_bridge.h"
#include "ct_drawing.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"
#include "ct_buffer_converter.h"
#include "ct_object_host.h"
#include "ct_const.h"
#include "ct_delta_engine.h"
#include "ct_dialogs.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_node_commands.h"
#include "ct_storage_control.h"
#include "ct_text_commands.h"
#include "ct_timeline_grouping.h"
#include "ct_timeline_panel.h"
#include "ct_table.h"
#include "ct_widgets.h"
#include <QApplication>
#include <algorithm>
#include <functional>
#include <map>
#include <set>

// The attribute and the value of a tag name like "weight_heavy" into (attribute, value) pair.
// Returns ("", "") for unknown / non-formatting tags.
static std::pair<std::string, std::string> decomposeTagName(const std::string& tagName)
{
    if (str::startswith(tagName, CtConst::TAG_WEIGHT_PREFIX))        return {CtConst::TAG_WEIGHT,        tagName.substr(7)};
    if (str::startswith(tagName, CtConst::TAG_FOREGROUND_PREFIX))    return {CtConst::TAG_FOREGROUND,    tagName.substr(11)};
    if (str::startswith(tagName, CtConst::TAG_BACKGROUND_PREFIX))    return {CtConst::TAG_BACKGROUND,    tagName.substr(11)};
    if (str::startswith(tagName, CtConst::TAG_SCALE_PREFIX))         return {CtConst::TAG_SCALE,         tagName.substr(6)};
    if (str::startswith(tagName, CtConst::TAG_JUSTIFICATION_PREFIX)) return {CtConst::TAG_JUSTIFICATION, tagName.substr(14)};
    if (str::startswith(tagName, CtConst::TAG_STYLE_PREFIX))         return {CtConst::TAG_STYLE,         tagName.substr(6)};
    if (str::startswith(tagName, CtConst::TAG_UNDERLINE_PREFIX))     return {CtConst::TAG_UNDERLINE,     tagName.substr(10)};
    if (str::startswith(tagName, CtConst::TAG_STRIKETHROUGH_PREFIX)) return {CtConst::TAG_STRIKETHROUGH, tagName.substr(14)};
    if (str::startswith(tagName, CtConst::TAG_INDENT_PREFIX))        return {CtConst::TAG_INDENT,        tagName.substr(7)};
    if (str::startswith(tagName, CtConst::TAG_FAMILY_PREFIX))        return {CtConst::TAG_FAMILY,        tagName.substr(7)};
    if (str::startswith(tagName, CtConst::TAG_LINK_PREFIX))          return {CtConst::TAG_LINK,          tagName.substr(5)};
    return {"", ""};
}

CtCommandBridge::CtCommandBridge(CtMainWin* pMainWin)
    : _pMainWin(pMainWin)
    , _active(false)
{
    ctlog::debug("CtCommandBridge: initializing");

    // Create document model
    _docModel = std::make_shared<CtDocumentModel>();

    // Create observer
    _observer = std::make_unique<BridgeObserver>(this);
    _docModel->addObserver(_observer.get());

    // Create edit session and link it back to this bridge
    _editSession = std::make_unique<CtTextEditSession>(_docModel);
    _editSession->setBridge(this);

    // Rich cell session: captures buffer signals for description building only (no model sync)
    _richCellSession = std::make_unique<CtTextEditSession>(_docModel);
    _richCellSession->setBridge(this);
    _richCellSession->setSkipModelSync(true);

    ctlog::info("CtCommandBridge: initialized (inactive by default)");
}

CtCommandBridge::~CtCommandBridge()
{
    ctlog::debug("CtCommandBridge: destroying");

    if (_docModel && _observer) {
        _docModel->removeObserver(_observer.get());
    }
}

void CtCommandBridge::initializeFromExistingDocument()
{
    if (!_active || !_pMainWin) return;

    ctlog::info("CtCommandBridge: initializing model hierarchy from existing document");

    // Suppress observer notifications — we're just populating the structural
    // skeleton; the tree is already the source of truth here.
    _docModel->suppressNotifications(true);

    auto& treeStore = _pMainWin->get_tree_store();

    auto iter = treeStore.get_iter_first();
    for (; iter; ++iter) {
        registerSubtreeInModel(iter, 0);
    }

    _docModel->suppressNotifications(false);
    ctlog::info("CtCommandBridge: model hierarchy initialized");
}

// Registers a node and everything under it in the document model, properties
// only: the content is captured lazily, when a snapshot is needed or a text edit
// session begins. CtDocumentModel::addNode does not notify, so this never
// creates rows and is safe to call for a subtree that already has them.
void CtCommandBridge::registerSubtreeInModel(CtTreeIter ctTreeIter, int64_t parentId)
{
    if (!_active || !_pMainWin || !ctTreeIter) return;

    const int64_t nid = ctTreeIter.get_node_id();

    if (!_docModel->getNodeById(nid)) {
        auto nodeModel = std::make_shared<CtNodeModel>(nid);
        nodeModel->applyProps(nodePropsFromIter(ctTreeIter));
        nodeModel->setSequence(ctTreeIter.get_node_sequence());
        // Content is NOT loaded here — it is captured lazily when a snapshot
        // is needed (e.g. before node_delete) or via beginTextEditSession.
        nodeModel->getDrawingCanvasesMut() = ctTreeIter.get_drawing_canvases();
        _docModel->addNode(nodeModel, parentId, -1);
    }

    for (CtTreeIter child = ctTreeIter.first_child(); child; ++child) {
        registerSubtreeInModel(child, nid);
    }
}

void CtCommandBridge::resetForNewDocument()
{
    ctlog::info("CtCommandBridge: resetting for new document");

    // Cancel any in-progress session so it doesn't try to commit stale data.
    if (_editSession && _editSession->isActive()) {
        _editSession->cancel();
    }

    // Clear all undo/redo history — it belongs to the previous document.
    _commandManager.clear();

    if (_richCellSession && _richCellSession->isActive()) {
        _richCellSession->cancel();
    }

    // Drop all node models — they belong to the previous document.
    // Nodes for the new document will be added lazily on first edit visit.
    _docModel->removeObserver(_observer.get());
    _docModel->reset();
    _docModel->addObserver(_observer.get());

    // Reset transient operation state.
    _currentOp = BridgeOp::None;
    _inCommandExecution = false;
    _skipNextModelSync = false;
    _lastSyncedNodeId = -1;
    _widgetEditNodeId = 0;
    _captureNodeId = 0;
    _formatChangeNodeId = 0;
    _pendingCursorPos = -1;
    _pendingScrollPos = -1.0;
}

void CtCommandBridge::executeCommand(std::unique_ptr<CtCommand> cmd)
{
    if (!_active) {
        ctlog::debug("CtCommandBridge: not active, command not executed");
        return;
    }

    if (!cmd) {
        ctlog::warn("CtCommandBridge: attempted to execute null command");
        return;
    }

    if (!isInUndoRedo()) {
        createTimelineEntry(cmd.get(), cmd->getNodeId());
    }
    _commandManager.executeCommand(std::move(cmd));
}

void CtCommandBridge::addCommandToStack(std::unique_ptr<CtCommand> cmd)
{
    if (!_active) {
        ctlog::debug("CtCommandBridge: not active, command not added to stack");
        return;
    }

    if (!cmd) {
        ctlog::warn("CtCommandBridge: attempted to add null command to stack");
        return;
    }

    // Create timeline entry (only for forward commands, not during undo/redo)
    if (!isInUndoRedo()) {
        createTimelineEntry(cmd.get(), cmd->getNodeId());
    }

    _commandManager.addCommandToStack(std::move(cmd));
}

void CtCommandBridge::pushNodeCommand(std::unique_ptr<CtCommand> cmd)
{
    if (!_active) {
        ctlog::debug("CtCommandBridge::pushNodeCommand — bridge not active, skipping");
        return;
    }
    if (!cmd) {
        ctlog::warn("CtCommandBridge::pushNodeCommand — null command, skipping");
        return;
    }

    // Flush any in-progress text or widget edit session before executing a
    // structural node operation, so the sessions land on the stack in order.
    // The end of a widget edit begins a session of the page: it must not take the
    // changes that the command makes in the page as something typed.
    if (_widgetEditNodeId != 0) {
        endWidgetEdit();
    }
    if (_editSession && _editSession->isActive()) {
        endTextEditSession();
    }

    // the node's name and path before a delete removes it
    std::string nameBefore, pathBefore;
    if (CtTreeIter nodeIter = _pMainWin->get_tree_store().get_node_from_node_id(cmd->getNodeId())) {
        nameBefore = nodeIter.get_node_name();
        pathBefore = CtMiscUtil::get_node_hierarchical_name(nodeIter, " / ", false/*for_filename*/);
    }
    // asked before the command too: it may delete the node or move it out of the area
    const int64_t areaIdBefore = _protectedAreaId(cmd->getNodeId());
    _currentOp = BridgeOp::ExecutingNodeOp;
    CtCommand* rawCmd = cmd.get();
    const bool isDone = _commandManager.executeCommand(std::move(cmd));
    _currentOp = BridgeOp::None;
    _numberAddedNodes();
    // a command that failed is deleted
    if (auto pMove = isDone ? dynamic_cast<MoveNodeCommand*>(rawCmd) : nullptr) pMove->setAreas(areaIdBefore, _protectedAreaId(pMove->getNodeId()));
    if (isDone) createTimelineEntry(rawCmd, rawCmd->getNodeId(), TimelineStep::Run, nameBefore, pathBefore, areaIdBefore);

    // Restart an edit session so subsequent keystrokes are captured.
    // Without this, characters typed before the next cursor-change or
    // special-key event go into the buffer untracked.
    auto curr_iter = _pMainWin->curr_tree_iter();
    if (curr_iter) {
        beginTextEditSession(curr_iter.get_node_id());
    }
    resumeCellEdit();
}

void CtCommandBridge::_numberAddedNodes()
{
    if (_areNodesAdded) _pMainWin->get_tree_store().nodes_sequences_fix(CtTreeIter{}, true/*process_children*/);
    _areNodesAdded = false;
}

void CtCommandBridge::executeInNodes(std::unique_ptr<CompoundCommand> cmd)
{
    if (!_active || !cmd || cmd->isEmpty()) return;
    if (_widgetEditNodeId != 0) endWidgetEdit();
    endTextEditSession();

    const double scrollPos = _scrollPos();
    CompoundCommand* const rawCmd = cmd.get();
    _currentOp = BridgeOp::ExecutingNodeOp;
    _inCommandExecution = true;
    ++_undoRedoGeneration;
    _pendingScrollPos = scrollPos;
    _commandManager.executeCommand(std::move(cmd));
    _inCommandExecution = false;
    _pendingCursorPos = -1;
    _pendingScrollPos = -1.0;
    _currentOp = BridgeOp::None;
    if (_commandManager.peekUndoCommand() == rawCmd) createTimelineEntry(rawCmd, rawCmd->getNodeId());

    if (const CtTreeIter currIter = _pMainWin->curr_tree_iter()) beginTextEditSession(currIter.get_node_id());
    resumeCellEdit();
}

void CtCommandBridge::endReplay()
{
    _currentOp = BridgeOp::None;
}

double CtCommandBridge::_scrollPos() const
{
    return _pMainWin->text_scroll_pos();
}

std::shared_ptr<CtNodeModel> CtCommandBridge::_syncedNode(CtTreeIter& treeIter, const bool force)
{
    const int64_t nodeId = treeIter.get_node_id();
    const CtTextBufferPtr buffer = treeIter.get_node_text_buffer();
    std::shared_ptr<CtNodeModel> node = _docModel->getNodeById(nodeId);
    if (!node) {
        // Attach under the real parent when the model knows it, so that
        // position-based node commands stay correct; root otherwise.
        const CtTreeIter parentIter = treeIter.parent();
        const int64_t parentId = parentIter && _docModel->getNodeById(parentIter.get_node_id()) ? parentIter.get_node_id() : 0;
        node = std::make_shared<CtNodeModel>(nodeId);
        node->applyProps(nodePropsFromIter(treeIter));
        node->setSequence(treeIter.get_node_sequence());
        node->getDrawingCanvasesMut() = treeIter.get_drawing_canvases();
        node->setContent(buildContentFromBuffer(buffer));
        _docModel->addNode(node, parentId);
        return node;
    }
    const int bufferLen = buffer->get_char_count();
    const int modelLen = static_cast<int>(node->getContent().length());
    if (bufferLen != modelLen or force) {
        node->setContent(buildContentFromBuffer(buffer));
    }
    return node;
}

bool CtCommandBridge::undo() { return _undoRedoAndTell(true/*isUndo*/); }
bool CtCommandBridge::redo() { return _undoRedoAndTell(false/*isUndo*/); }

bool CtCommandBridge::_undoRedoAndTell(const bool isUndo)
{
    _stepRefusal = StepRefusal::None;
    const bool isDone = _undoRedo(isUndo);
    resumeCellEdit();
    if (StepRefusal::OtherText == _stepRefusal) {
        CtDialogs::error_dialog(_("This step cannot be undone or redone, because the text of the page is different now. The page stays as it is."), *_pMainWin);
    }
    else if (StepRefusal::OtherNodes == _stepRefusal) {
        CtDialogs::error_dialog(_("This step cannot be undone or redone. Nothing was changed."), *_pMainWin);
    }
    return isDone;
}

bool CtCommandBridge::_isStepAllowed(const CtCommand& cmd, const bool isUndo)
{
    std::vector<CtPlaceChange> changes;
    cmd.collectPlaceChanges(changes);
    if (changes.empty()) {
        std::set<int64_t> nodeIds;
        cmd.collectNodeIds(nodeIds);
        const bool areThere = std::all_of(nodeIds.begin(), nodeIds.end(), [this](const int64_t nodeId) { return nullptr != _docModel->getNodeById(nodeId); });
        if (!areThere) _stepRefusal = StepRefusal::OtherNodes;
        return areThere;
    }
    const CtProtectedAreas& areas = _pMainWin->get_protected_areas();
    if (!areas.has_any()) return true;
    if (isUndo) {
        std::reverse(changes.begin(), changes.end());
        for (CtPlaceChange& change : changes) std::swap(change.oldParentId, change.newParentId);
    }
    // The same rules as for a move by the user. The areas may be others than when the step was made
    std::map<int64_t, int64_t> newAreaIds;
    bool isMovedOut{false};
    for (const CtPlaceChange& change : changes) {
        if (CtPlaceChange::NOT_IN_TREE == change.newParentId) continue;
        const auto itParent = newAreaIds.find(change.newParentId);
        const int64_t newAreaId = newAreaIds.end() != itParent ? itParent->second : _protectedAreaId(change.newParentId);
        newAreaIds[change.nodeId] = areas.is_protected_root(change.nodeId) ? change.nodeId : newAreaId;
        const CtTreeIter nodeIter = _pMainWin->get_tree_store().get_node_from_node_id(change.nodeId);
        const int64_t oldAreaId = areas.enclosing_area_id(nodeIter);
        if (newAreaId == oldAreaId) continue;
        if (0 != newAreaId) {
            std::vector<int64_t> nodeIds = nodeIter ? nodeIter.get_children_node_ids() : std::vector<int64_t>{};
            nodeIds.push_back(change.nodeId);
            if (std::any_of(nodeIds.begin(), nodeIds.end(), [&areas](const int64_t nodeId) { return areas.is_protected_root(nodeId); })) {
                CtDialogs::error_dialog(_("A password protected area cannot contain another one."), *_pMainWin);
                _stepRefusal = StepRefusal::Told;
                return false;
            }
        }
        if (0 != oldAreaId && oldAreaId != change.nodeId) isMovedOut = true;
    }
    // Asked only when the node was not in this area when it was moved
    if (const auto pMove = dynamic_cast<const MoveNodeCommand*>(&cmd); isMovedOut && pMove) {
        const int64_t areaIdThen = isUndo ? pMove->getNewAreaId() : pMove->getOldAreaId();
        if (areaIdThen != _protectedAreaId(pMove->getNodeId()) && !_pMainWin->confirm_move_out_of_area()) {
            _stepRefusal = StepRefusal::Told;
            return false;
        }
    }
    return true;
}

// A cell keeps the focus after an undo, a redo or a command on nodes: what is typed next is tracked again
void CtCommandBridge::resumeCellEdit()
{
    if (!_active || !_pMainWin || isInUndoRedo()) return;
    // The one of the window: the application has none while a menu closes
    auto pView = dynamic_cast<CtTextView*>(_pMainWin->focusWidget());
    if (pView && pView->is_table_cell() && pView->isVisible()) _pMainWin->view_got_focus(*pView);
}

// Shared body of undo() and redo(): the two differ only in which stack is
// peeked, which cursor/scroll positions of the command are restored and which
// CtCommandManager call runs.
bool CtCommandBridge::_undoRedo(const bool isUndo)
{
    const char* const opName = isUndo ? "undo" : "redo";

    if (!_active) {
        ctlog::debug("CtCommandBridge: not active, {} skipped", opName);
        return false;
    }

    // Reentrancy guard - prevent nested undo/redo calls
    if (isInUndoRedo()) {
        ctlog::warn("CtCommandBridge: {} called while another undo/redo is in progress, ignoring", opName);
        return false;
    }
    _currentOp = isUndo ? BridgeOp::ExecutingUndo : BridgeOp::ExecutingRedo;
    const auto beginSessionOfPage = [this]() {
        if (const CtTreeIter pageIter = _pMainWin->curr_tree_iter()) beginTextEditSession(pageIter.get_node_id());
    };

    // Flush any active widget edit first so it becomes a distinct undo entry
    if (_widgetEditNodeId != 0) {
        endWidgetEdit();
    }

    // End any active edit session so intermediate edits become a separate
    // undo entry.  Using cancel() would discard the edits from the command
    // history while leaving the model/buffer modified, desynchronizing the
    // redo stack's expected model state.
    endTextEditSession();

    // Get the node ID and cursor position from the command about to run
    auto cmd = isUndo ? _commandManager.peekUndoCommand() : _commandManager.peekRedoCommand();
    if (!cmd) {
        ctlog::debug("CtCommandBridge: no command to {}", opName);
        _currentOp = BridgeOp::None;
        beginSessionOfPage();
        return false;
    }

    const bool isAllowed = _isStepAllowed(*cmd, isUndo);
    // While the user was asked, a protected area may have been locked, and have dropped the step
    if (cmd != (isUndo ? _commandManager.peekUndoCommand() : _commandManager.peekRedoCommand()) || !isAllowed) {
        _currentOp = BridgeOp::None;
        beginSessionOfPage();
        return false;
    }

    int64_t affectedNodeId = cmd->getNodeId();
    _pendingCursorPos = isUndo ? cmd->getOldCursorPos() : cmd->getNewCursorPos();
    // Save before the command runs: the observer consumes _pendingCursorPos, and the
    // node-switch handler resets the cursor to 0 during undo, so scrollTargetOffset
    // is the only reliable record of where we need to scroll afterwards.
    int const scrollTargetOffset = _pendingCursorPos;
    // Use the command's stored scroll position if available (reliable for all command types).
    double const cmdScrollPos = isUndo ? cmd->getOldScrollPos() : cmd->getNewScrollPos();

    // The scroll position stored in the command, or the one of now. The observer restores it
    // right after it has built the page again, so the page does not jump
    const double savedScrollVal = cmdScrollPos >= 0 ? cmdScrollPos : _scrollPos();
    _pendingScrollPos = savedScrollVal;

    // Switch to the affected node if it's different from current
    auto curr_iter = _pMainWin->curr_tree_iter();
    if (affectedNodeId != -1 && curr_iter && curr_iter.get_node_id() != affectedNodeId) {
        auto& treeStore = _pMainWin->get_tree_store();
        auto affectedIter = treeStore.get_node_from_node_id(affectedNodeId);
        if (affectedIter) {
            _pMainWin->get_tree_view().set_cursor_safe(affectedIter);
        }
    }

    ctlog::debug("CtCommandBridge::{} - for node {}", opName, affectedNodeId);

    const int64_t areaIdBefore = _protectedAreaId(affectedNodeId);
    _inCommandExecution = true;
    _undoRedoGeneration++;

    bool success = false;
    const size_t numSteps = isUndo ? _commandManager.undoStackSize() : _commandManager.redoStackSize();
    try {
        success = isUndo ? _commandManager.undo() : _commandManager.redo();
    } catch (const std::exception& e) {
        ctlog::error("CtCommandBridge: exception during {}: {}", opName, e.what());
    } catch (...) {
        ctlog::error("CtCommandBridge: unknown exception during {}", opName);
    }
    _inCommandExecution = false;
    _numberAddedNodes();

    // Whatever the observer did not consume (commands that emit no
    // onNodeChanged, or a failed command) must not leak into a later rebuild.
    _pendingCursorPos = -1;
    _pendingScrollPos = -1.0;

    // Create timeline entry; the command just run now sits on the opposite stack
    if (success) {
        auto* doneCmd = isUndo ? _commandManager.peekRedoCommand() : _commandManager.peekUndoCommand();
        if (doneCmd) {
            createTimelineEntry(doneCmd, affectedNodeId, isUndo ? TimelineStep::Undo : TimelineStep::Redo,
                                "", "", areaIdBefore);
        }
    }

    // Clear the in-progress op BEFORE restarting the session so that
    // beginTextEditSession will actually connect signals and re-sync the model.
    _currentOp = BridgeOp::None;

    if (!success) {
        // The model may be out of sync with the page: it is read again
        const bool isDropped = (isUndo ? _commandManager.undoStackSize() : _commandManager.redoStackSize()) < numSteps;
        _stepRefusal = isDropped ? StepRefusal::OtherText : StepRefusal::OtherNodes;
        _lastSyncedNodeId = -1;
        beginSessionOfPage();
        return false;
    }

    // The node of the command may be gone (undo of AddNodeCommand), or be back without being shown (redo
    // of it): what is typed next goes to the page on the screen
    curr_iter = _pMainWin->curr_tree_iter();
    _skipNextModelSync = affectedNodeId == -1 || (curr_iter && curr_iter.get_node_id() == affectedNodeId);
    beginSessionOfPage();

    CtTextView& textView = _pMainWin->get_text_view();
    const CtTextBufferPtr buffer = _pMainWin->curr_buffer();
    if (!buffer) return true;
    const int drawingCanvasIdx = cmd->getDrawingCanvasIdx();
    if (drawingCanvasIdx >= 0) {
        // the change is in a drawing: show it when it is out of view
        _pMainWin->text_scroll_to(savedScrollVal);
        const auto nodeModel = _docModel->getNodeById(affectedNodeId);
        if (nodeModel && static_cast<size_t>(drawingCanvasIdx) < nodeModel->getDrawingCanvases().size()) {
            const CtDrawingCanvas& canvas = nodeModel->getDrawingCanvases()[static_cast<size_t>(drawingCanvasIdx)];
            const double zoom = _pMainWin->get_rt_zoom_scale_factor();
            const double viewHeight = textView.viewport()->height();
            const double viewTop = _scrollPos();
            if (canvas.y * zoom < viewTop || (canvas.y + canvas.height) * zoom > viewTop + viewHeight) {
                _pMainWin->text_scroll_to(std::max(0.0, (canvas.y + canvas.height / 2.0) * zoom - viewHeight / 2.0));
            }
        }
        return true;
    }
    if (cmdScrollPos < 0 && scrollTargetOffset >= 0) {
        buffer->place_cursor(buffer->get_iter_at_offset(std::min(scrollTargetOffset, buffer->get_char_count())));
    }
    _pMainWin->text_scroll_to(savedScrollVal);
    if (const auto [row, col] = cmd->getTableCell(); row >= 0) {
        // the change is in a cell: the cursor of the page may be far from it
        const auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(buffer->get_iter_at_offset(cmd->getRegionOffset())));
        CtTextView* const pCell = pTable ? pTable->get_cell_view(static_cast<size_t>(row), static_cast<size_t>(col)) : nullptr;
        if (pCell && pCell->get_buffer()) {
            const QRect rect = pCell->get_iter_rect(pCell->get_buffer()->get_insert()->get_iter());
            const int top = pCell->viewport()->mapTo(textView.viewport(), rect.topLeft()).y();
            const int viewHeight = textView.viewport()->height();
            if (top < 0 || top + rect.height() > viewHeight) {
                _pMainWin->text_scroll_to(std::max(0.0, _scrollPos() + top + (rect.height() - viewHeight) / 2.0));
            }
            return true;
        }
    }
    const CtTextIter cursorIter = buffer->get_insert()->get_iter();
    const QRect cursorRect = textView.get_iter_rect(cursorIter);
    if (cursorRect.top() < 0 || cursorRect.bottom() > textView.viewport()->height()) {
        textView.scroll_to(cursorIter);
    }
    return true;
}

bool CtCommandBridge::canUndo() const
{
    if (!_active) {
        return false;
    }
    // what is being typed becomes a step when it is undone
    if (_editSession and _editSession->isActive() and _editSession->hasCapturedCommands()) return true;
    if (_richCellSession and _richCellSession->isActive() and _richCellSession->hasCapturedCommands()) return true;
    return _commandManager.canUndo();
}

bool CtCommandBridge::canRedo() const
{
    if (!_active) {
        return false;
    }
    return _commandManager.canRedo();
}

void CtCommandBridge::undo(size_t count)
{
    if (!_active || count == 0) {
        return;
    }

    // Limit count to available undo stack size
    size_t actualCount = std::min(count, _commandManager.undoStackSize());

    ctlog::debug("CtCommandBridge: undoing {} command(s)", actualCount);

    // Call single-step undo() for each operation to ensure proper UI updates.
    // Stop on first failure to avoid cascading errors and command loss.
    for (size_t i = 0; i < actualCount; ++i) {
        if (!undo()) break;
    }
}

void CtCommandBridge::redo(size_t count)
{
    if (!_active || count == 0) {
        return;
    }

    // Limit count to available redo stack size
    size_t actualCount = std::min(count, _commandManager.redoStackSize());

    ctlog::debug("CtCommandBridge: redoing {} command(s)", actualCount);

    // Call single-step redo() for each operation to ensure proper UI updates.
    // Stop on first failure to avoid cascading errors and command loss.
    for (size_t i = 0; i < actualCount; ++i) {
        if (!redo()) break;
    }
}

std::vector<std::string> CtCommandBridge::getUndoStackDescriptions() const
{
    if (!_active) {
        return {};
    }
    return _commandManager.getUndoStackDescriptions();
}

std::vector<std::string> CtCommandBridge::getRedoStackDescriptions() const
{
    if (!_active) {
        return {};
    }
    return _commandManager.getRedoStackDescriptions();
}

void CtCommandBridge::beginTextEditSession(int64_t nodeId)
{
    if (!_active) {
        return;
    }

    // Don't start text edit sessions during paste, cut, or format operations
    if (isSuppressingTextEdits()) {
        ctlog::debug("CtCommandBridge: suppressing text edit session (special operation in progress)");
        return;
    }

    if (!_editSession) {
        ctlog::error("CtCommandBridge: no edit session");
        return;
    }

    ctlog::debug("CtCommandBridge: beginning text edit session for node {}", nodeId);

    // Get the buffer for the specific node we're starting a session for
    auto& treeStore = _pMainWin->get_tree_store();
    CtTreeIter treeIter = treeStore.get_node_from_node_id(nodeId);
    if (!treeIter) {
        ctlog::error("CtCommandBridge: could not find tree iter for node {}", nodeId);
        return;
    }

    auto buffer = treeIter.get_node_text_buffer();
    if (!buffer) {
        ctlog::error("CtCommandBridge: no buffer for node {}", nodeId);
        return;
    }

    // The model follows the text while a session is active. The buffer may have changed without
    // one: then the content is read again. After undo and redo the page was built from the
    // model, and after a session that ended well both are the same. Different lengths show
    // that something went wrong, and always read the content again.
    const bool inSync = _skipNextModelSync || nodeId == _lastSyncedNodeId || !buffer->get_modified();
    _skipNextModelSync = false;
    (void)_syncedNode(treeIter, !inSync);

    // Capture scroll position at session start so it can be restored on undo
    _sessionScrollPosOld = _scrollPos();

    // Begin signal-based capture
    _editSession->begin(nodeId, buffer, &treeIter);

    // Also capture tag apply/remove signals so that link insertion and other
    // tag-only operations within a text edit session produce proper undo entries.
    _editSession->startTagCapture(buffer);

    // During undo/redo, suppress signal capture so the buffer rebuild from the
    // observer doesn't modify the model via onBufferInsert/onBufferErase.
    if (isInUndoRedo()) {
        _editSession->setSuppressCapture(true);
    }
}

void CtCommandBridge::_addTagChanges(CompoundCommand& compound, const int64_t nodeId, const std::vector<CtTextEditSession::TagChange>& tagChanges)
{
    for (const auto& tc : tagChanges) {
        const auto [attr, val] = decomposeTagName(tc.tagName);
        if (attr.empty()) {
            ctlog::warn("CtCommandBridge: unknown tag '{}', skipping", tc.tagName);
            continue;
        }
        const int len = tc.end - tc.start;
        if (tc.isApply) {
            auto fmtCmd = std::make_unique<ApplyFormatCommand>(_docModel, nodeId, tc.start, len, attr, val, -1, -1);
            fmtCmd->captureOldValues();
            compound.addCommand(std::move(fmtCmd));
        }
        else {
            auto rfmCmd = std::make_unique<RemoveFormatCommand>(_docModel, nodeId, tc.start, len, attr, -1, -1);
            rfmCmd->captureOldValues();
            compound.addCommand(std::move(rfmCmd));
        }
    }
}

void CtCommandBridge::endTextEditSession()
{
    if (!_active) {
        return;
    }

    if (!_editSession || !_editSession->isActive()) {
        ctlog::debug("CtCommandBridge: no active edit session to end");
        return;
    }

    int64_t nodeId = _editSession->getActiveNodeId();
    auto node = _docModel->getNodeById(nodeId);
    if (!node) {
        ctlog::error("CtCommandBridge: node {} not found", nodeId);
        _editSession->cancel();
        return;
    }

    ctlog::debug("CtCommandBridge: ending text edit session for node {}", nodeId);

    // Get the buffer for the SESSION's node, not curr_buffer (which may be a different node)
    auto& treeStore = _pMainWin->get_tree_store();
    CtTreeIter sessionTreeIter = treeStore.get_node_from_node_id(nodeId);
    if (!sessionTreeIter) {
        ctlog::error("CtCommandBridge: could not find tree iter for session node {}", nodeId);
        _editSession->cancel();
        return;
    }

    auto buffer = sessionTreeIter.get_node_text_buffer();
    if (!buffer) {
        ctlog::error("CtCommandBridge: no buffer for session node {}", nodeId);
        _editSession->cancel();
        return;
    }

    // Get current cursor position
    int cursorPos = buffer->get_insert()->get_iter().get_offset();

    // Drain any pending tag changes (e.g. link tag applied during this session)
    auto tagChanges = _editSession->drainAndCoalesceTagChanges();
    _editSession->stopTagCapture();

    // End session and get command — always a CompoundCommand of delta commands
    auto cmd = _editSession->end(buffer, {}, cursorPos);

    // If we have tag changes, inject them into the compound command
    if (!tagChanges.empty()) {
        CompoundCommand* cc = cmd ? dynamic_cast<CompoundCommand*>(cmd.get()) : nullptr;
        // If no text-edit command was created, create a new compound for tags only
        if (!cc) {
            auto tagCompound = std::make_unique<CompoundCommand>(
                "[" + std::to_string(nodeId) + "] Format");
            tagCompound->setNodeId(nodeId);
            tagCompound->setDocumentModel(_docModel);
            tagCompound->setOldCursorPos(cursorPos);
            tagCompound->setNewCursorPos(cursorPos);
            cmd = std::move(tagCompound);
            cc = dynamic_cast<CompoundCommand*>(cmd.get());
        }
        _addTagChanges(*cc, nodeId, tagChanges);
        // Unlike the text, the tags were not put in the model during the session
        node->setContent(buildContentFromBuffer(buffer));
    }

    if (cmd) {
        ctlog::info("CtCommandBridge: session created command, adding to undo stack");

        // Stamp scroll positions so undo/redo can restore the viewport
        if (auto* cc = dynamic_cast<CompoundCommand*>(cmd.get())) {
            const double scrollPosNew = _scrollPos();
            cc->setOldScrollPos(_sessionScrollPosOld);
            cc->setNewScrollPos(scrollPosNew);
        }

        createTimelineEntry(cmd.get(), nodeId);
        _commandManager.addCommandToStack(std::move(cmd));
    } else {
        ctlog::debug("CtCommandBridge: session ended but no command created (no changes)");
    }

    // Mark this node's model as in sync — delta commands maintained it.
    // The next beginTextEditSession for the same node does not read the buffer again.
    _lastSyncedNodeId = nodeId;
}

void CtCommandBridge::cancelTextEditSession()
{
    if (!_active) {
        return;
    }

    if (_editSession) {
        _editSession->cancel();
    }
    _lastSyncedNodeId = -1;  // cancelled session — can't guarantee model sync
}

void CtCommandBridge::onCursorMoved()
{
    if (!_active || !_editSession || !_editSession->isActive()) return;
    if (isSuppressingTextEdits()) return; // the session is the record of a paste or a cut, which ends it
    if (!_editSession->hasCapturedCommands()) return;
    int64_t nodeId = _editSession->getActiveNodeId();
    endTextEditSession();
    beginTextEditSession(nodeId);
}

void CtCommandBridge::pageWillChange(const int64_t nodeId, const CtTextBuffer* const pBuffer)
{
    if (!_active || !_editSession) return;
    if (BridgeOp::TrackingWidget == _currentOp) endWidgetEdit();
    if (BridgeOp::None != _currentOp || _editSession->isTracking(nodeId, pBuffer)) return;
    if (_editSession->isActive()) {
        if (_editSession->getActiveNodeId() == nodeId) cancelTextEditSession(); // of a text that is not shown any more
        else endTextEditSession();
    }
    beginTextEditSession(nodeId);
}

CtChildAnchorPtr CtCommandBridge::_anchorAt(const int64_t nodeId, const int charOffset) const
{
    if (!_pMainWin || charOffset < 0) return {};
    const CtTreeIter treeIter = _pMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (!treeIter || !treeIter.get_node_buffer_already_loaded()) return {};
    return treeIter.get_node_text_buffer()->get_iter_at_offset(charOffset).get_child_anchor();
}

CtTextBufferPtr CtCommandBridge::_cellBuffer(const int64_t nodeId, const int charOffset, const int row, const int col) const
{
    if (0 == nodeId || row < 0 || col < 0) return {};
    const CtChildAnchorPtr pAnchor = _anchorAt(nodeId, charOffset);
    const auto* pWidget = pAnchor ? dynamic_cast<const CtAnchoredWidget*>(pAnchor->pObject.get()) : nullptr;
    return pWidget ? pWidget->get_cell_buffer(static_cast<size_t>(row), static_cast<size_t>(col)) : CtTextBufferPtr{};
}

void CtCommandBridge::beginWidgetEdit(const int64_t nodeId, CtAnchoredWidget* widget, const int row, const int col)
{
    if (!_active || !_pMainWin || !widget || row < 0 || col < 0) return;
    if (isSuppressingTextEdits() || isInUndoRedo()) return;

    const int charOffset = widget->getOffset();
    if (_widgetEditNodeId == nodeId && _widgetEditCharOffset == charOffset && _widgetEditRow == row && _widgetEditCol == col) return;
    if (_widgetEditNodeId != 0) endWidgetEdit(); // another cell

    // What was typed in the page is a command of its own
    if (_editSession && _editSession->isActive()) endTextEditSession();

    const CtTextBufferPtr cellBuf = _cellBuffer(nodeId, charOffset, row, col);
    if (!cellBuf) {
        ctlog::error("CtCommandBridge: beginWidgetEdit - no cell ({},{}) at offset {} of node {}", row, col, charOffset, nodeId);
        beginTextEditSession(nodeId);
        return;
    }

    _currentOp = BridgeOp::TrackingWidget;
    _widgetEditNodeId = nodeId;
    _widgetEditCharOffset = charOffset;
    _widgetEditRow = row;
    _widgetEditCol = col;
    // The cursor of the page is somewhere else: undo has to go back to the table
    _widgetEditOldCursorPos = charOffset;
    _widgetEditOldScrollPos = _scrollPos();
    _widgetEditOldCellContent = buildCellFromBuffer(cellBuf);
    if (_richCellSession->isActive()) _richCellSession->cancel();
    _richCellSession->begin(nodeId, cellBuf);
}

void CtCommandBridge::endWidgetEdit()
{
    if (_widgetEditNodeId == 0 || !_active || !_pMainWin) return;

    commitRichCellFormatChange(); // what is left to be a command, text included
    if (_richCellSession->isActive()) _richCellSession->cancel();

    const int64_t nodeId = _widgetEditNodeId;
    _widgetEditNodeId = 0;
    _widgetEditOldCursorPos = -1;
    _widgetEditOldScrollPos = -1.0;
    _widgetEditCharOffset = -1;
    _widgetEditRow = -1;
    _widgetEditCol = -1;
    _widgetEditOldCellContent = CtCellContent{};

    // Restart the session of the page, so edits after the table are captured.
    // Undo and redo do it themselves.
    if (!isInUndoRedo()) {
        _currentOp = BridgeOp::None;
        beginTextEditSession(nodeId);
    }
}

void CtCommandBridge::_pushRichCellCommand(const CtCellContent& newContent, std::string description)
{
    const int64_t now = std::time(nullptr);
    if (auto node = _docModel->getNodeById(_widgetEditNodeId)) {
        node->getContent().setWidgetRichTableCell(_widgetEditCharOffset, _widgetEditRow, _widgetEditCol, newContent);
        node->getContent().setWidgetTsLastSave(_widgetEditCharOffset, now);
    }
    setLiveWidgetTsLastSave(_widgetEditNodeId, _widgetEditCharOffset, now);

    // The offset of the table in the page is the cursor for undo and redo: the cursor of the
    // cell means nothing in the page
    auto cmd = std::make_unique<EditRichCellCommand>(
        _docModel, this, _widgetEditNodeId, _widgetEditCharOffset,
        static_cast<size_t>(_widgetEditRow), static_cast<size_t>(_widgetEditCol),
        _widgetEditOldCellContent, newContent,
        _widgetEditOldCursorPos, _widgetEditCharOffset,
        std::move(description));
    cmd->setOldScrollPos(_widgetEditOldScrollPos);
    cmd->setNewScrollPos(_scrollPos());
    cmd->setDone();
    if (!isInUndoRedo()) createTimelineEntry(cmd.get(), _widgetEditNodeId);
    _commandManager.addCommandToStack(std::move(cmd));

    _widgetEditOldCellContent = newContent;
}

void CtCommandBridge::flushRichCellSession()
{
    if (!_richCellSession || !_richCellSession->isActive()) return;
    const CtTextBufferPtr cellBuf = _widgetEditNodeId != 0 ? getActiveRichCellBuffer() : CtTextBufferPtr{};
    if (!cellBuf) {
        _richCellSession->cancel();
        return;
    }

    // The text that the session captured gives the description of the command. Changes of
    // tags are not captured: they are for commitRichCellFormatChange
    const bool hadCaptures = _richCellSession->hasCapturedCommands();
    const auto compound = _richCellSession->end(cellBuf, {}, cellBuf->property_cursor_position());

    const CtCellContent newContent = buildCellFromBuffer(cellBuf);
    if (newContent != _widgetEditOldCellContent) {
        if (compound) {
            std::string desc = compound->getDescription();
            // the command puts the number of the node in front itself
            const std::string prefix = "[" + std::to_string(_widgetEditNodeId) + "] ";
            if (str::startswith(desc, prefix)) desc = desc.substr(prefix.length());
            _pushRichCellCommand(newContent, std::move(desc));
        }
        else if (hadCaptures) {
            // only spaces: no command, as in the page
            if (auto node = _docModel->getNodeById(_widgetEditNodeId)) {
                node->getContent().setWidgetRichTableCell(_widgetEditCharOffset, _widgetEditRow, _widgetEditCol, newContent);
            }
            _widgetEditOldCellContent = newContent;
        }
    }
    _richCellSession->begin(_widgetEditNodeId, cellBuf);
}

void CtCommandBridge::cancelRichCellSession()
{
    if (_richCellSession && _richCellSession->isActive()) _richCellSession->cancel();
}

void CtCommandBridge::commitRichCellFormatChange(std::string description)
{
    if (_widgetEditNodeId == 0 || !_pMainWin) return;

    // What was typed before is a command of its own
    flushRichCellSession();

    const CtTextBufferPtr cellBuf = getActiveRichCellBuffer();
    if (!cellBuf) return;
    const CtCellContent newContent = buildCellFromBuffer(cellBuf);
    if (newContent != _widgetEditOldCellContent) _pushRichCellCommand(newContent, std::move(description));

    // it may have been cancelled before a change of many things at once, such as a paste
    if (!_richCellSession->isActive()) _richCellSession->begin(_widgetEditNodeId, cellBuf);
}

void CtCommandBridge::applyRichCellInPlace(const int64_t nodeId,
                                           const int charOffset,
                                           const size_t row,
                                           const size_t col,
                                           const CtCellContent& contentOfCommand)
{
    CtCellContent content{contentOfCommand};
    if (auto node = _docModel->getNodeById(nodeId)) {
        // The pictures may have been read after the command was made
        const CtWidgetDesc table = node->getContent().getWidgetDescAt(charOffset);
        if (row < table.richTableData.size() && col < table.richTableData[row].size()) content.keepOcrOf(table.richTableData[row][col]);
        node->getContent().setWidgetRichTableCell(charOffset, row, col, content);
    }

    const int iRow = static_cast<int>(row);
    const int iCol = static_cast<int>(col);
    if (const CtTextBufferPtr cellBuf = _cellBuffer(nodeId, charOffset, iRow, iCol)) {
        // The session would take what follows as something typed by the user
        const bool isTracked = _widgetEditNodeId == nodeId && _widgetEditCharOffset == charOffset && _widgetEditRow == iRow && _widgetEditCol == iCol;
        if (_richCellSession->isActive()) _richCellSession->cancel();
        buildBufferFromCell(content, cellBuf);
        if (isTracked) {
            _widgetEditOldCellContent = content;
            _richCellSession->begin(nodeId, cellBuf);
        }
    }
    else if (const CtChildAnchorPtr pAnchor = _anchorAt(nodeId, charOffset)) {
        // no view shows the table: its data is in the text
        if (row < pAnchor->desc.richTableData.size() && col < pAnchor->desc.richTableData[row].size()) {
            pAnchor->desc.richTableData[row][col] = content;
        }
    }

    // The page already shows the change
    _skipNextRebuildNodeId = nodeId;
    _docModel->notifyNodeChanged(nodeId);
    _skipNextRebuildNodeId = -1;
}

void CtCommandBridge::setLiveWidgetTsLastSave(const int64_t nodeId, const int charOffset, const int64_t ts)
{
    const CtChildAnchorPtr pAnchor = _anchorAt(nodeId, charOffset);
    if (!pAnchor) return;
    if (auto* pWidget = dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get())) pWidget->setTsLastSave(ts);
    else pAnchor->desc.setProperty("ts_lastsave", std::to_string(ts));
}

void CtCommandBridge::beginFormatChange(int64_t nodeId, const std::string& formatType)
{
    _lastSyncedNodeId = -1;  // format change modifies buffer outside delta tracking
    if (!_active || !_pMainWin) {
        return;
    }

    // Flush widget edit first so format change gets its own undo entry
    if (_widgetEditNodeId != 0) {
        endWidgetEdit(); // starts a text edit session
        endTextEditSession();
    }

    // If already capturing a format change, end it first to avoid conflating operations
    if (_currentOp == BridgeOp::CapturingFormat) {
        ctlog::warn("CtCommandBridge: beginFormatChange called while already capturing, ending previous capture first");
        endFormatChange();
    }

    auto buffer = _pMainWin->curr_buffer();
    if (!buffer) {
        ctlog::error("CtCommandBridge: no current buffer for format change");
        return;
    }

    _currentOp = BridgeOp::CapturingFormat;
    _formatChangeNodeId = nodeId;
    _captureFormatType = formatType;
    _formatChangeOldCursorPos = buffer->get_insert()->get_iter().get_offset();

    // Start tag-signal capture
    _editSession->startTagCapture(buffer);
}

void CtCommandBridge::endFormatChange()
{
    if (!_active || !_pMainWin || _currentOp != BridgeOp::CapturingFormat) {
        return;
    }

    // Stop tag capture and drain changes before anything else
    auto tagChanges = _editSession->drainAndCoalesceTagChanges();
    _editSession->stopTagCapture();

    auto& treeStore = _pMainWin->get_tree_store();
    CtTreeIter treeIter = treeStore.get_node_from_node_id(_formatChangeNodeId);
    if (!treeIter) {
        ctlog::error("CtCommandBridge: could not find tree iter for node {}", _formatChangeNodeId);
        _currentOp = BridgeOp::None;
        return;
    }

    auto buffer = treeIter.get_node_text_buffer();
    if (!buffer) {
        ctlog::error("CtCommandBridge: no buffer for node {} after format change", _formatChangeNodeId);
        _currentOp = BridgeOp::None;
        return;
    }

    _formatChangeNewCursorPos = buffer->get_insert()->get_iter().get_offset();
    // Clear op BEFORE executeCommand so observer notifications flow through normally
    _currentOp = BridgeOp::None;

    if (tagChanges.empty()) {
        // No-op (e.g. toggling off a format that wasn't applied, or applying same justify)
        ctlog::debug("CtCommandBridge: endFormatChange — no tag changes, skipping command");
        return;
    }

    // Build a CompoundCommand wrapping one sub-command per coalesced tag change.
    // The compound description uses the human-friendly formatType (e.g. "bold").
    std::string desc = "[" + std::to_string(_formatChangeNodeId)
                       + "] Format (" + _captureFormatType + ")";
    auto compound = std::make_unique<CompoundCommand>(desc);
    compound->setNodeId(_formatChangeNodeId);
    compound->setDocumentModel(_docModel);
    compound->setOldCursorPos(_formatChangeOldCursorPos);
    compound->setNewCursorPos(_formatChangeNewCursorPos);

    _addTagChanges(*compound, _formatChangeNodeId, tagChanges);

    if (compound->isEmpty()) {
        return;
    }

    ctlog::info("CtCommandBridge: endFormatChange — {} tag change(s), executing command",
                 tagChanges.size());
    executeCommand(std::move(compound));
}

void CtCommandBridge::beginPaste(int64_t nodeId, bool useSnapshotPath)
{
    if (!_active || !_pMainWin) return;
    if (_widgetEditNodeId != 0) endWidgetEdit();
    if (_editSession->isActive()) endTextEditSession();
    if (_currentOp == BridgeOp::CapturingPaste) {
        ctlog::warn("CtCommandBridge: beginPaste called while already capturing, ending the previous one first");
        endPaste();
    }

    CtTreeIter treeIter = _pMainWin->get_tree_store().get_node_from_node_id(nodeId);
    const CtTextBufferPtr buffer = treeIter ? treeIter.get_node_text_buffer() : CtTextBufferPtr{};
    if (!buffer) {
        ctlog::error("CtCommandBridge: beginPaste - no text for node {}", nodeId);
        return;
    }
    (void)_syncedNode(treeIter, !_skipNextModelSync && nodeId != _lastSyncedNodeId && buffer->get_modified());
    _skipNextModelSync = false;
    _sessionScrollPosOld = _scrollPos();
    _currentOp = BridgeOp::CapturingPaste;
    _captureNodeId = nodeId;
    if (useSnapshotPath) {
        _lastSyncedNodeId = -1;
        _captureInitialContent = buildContentFromBuffer(buffer);
        _captureOldCursorPos = buffer->property_cursor_position();
    }
    else {
        _editSession->begin(nodeId, buffer, &treeIter);
    }
}

void CtCommandBridge::endPaste(const std::string& description/*= "Paste clipboard"*/)
{
    if (!_active || !_pMainWin || _currentOp != BridgeOp::CapturingPaste) return;
    if (_editSession->isActive()) _endCaptureSession(description);
    else _endCaptureSnapshot(description);
}

void CtCommandBridge::beginCut(int64_t nodeId)
{
    if (!_active || !_pMainWin) return;
    // Flush any pending edit so each gets its own undo entry.
    if (_widgetEditNodeId != 0) endWidgetEdit();
    if (_editSession->isActive()) endTextEditSession();

    CtTreeIter treeIter = _pMainWin->get_tree_store().get_node_from_node_id(nodeId);
    const CtTextBufferPtr buffer = treeIter ? treeIter.get_node_text_buffer() : CtTextBufferPtr{};
    if (!buffer) {
        ctlog::error("CtCommandBridge: beginCut - no text for node {}", nodeId);
        return;
    }
    (void)_syncedNode(treeIter, !_skipNextModelSync && nodeId != _lastSyncedNodeId && buffer->get_modified());
    _skipNextModelSync = false;
    _sessionScrollPosOld = _scrollPos();
    _currentOp = BridgeOp::CapturingCut;
    _captureNodeId = nodeId;
    _editSession->begin(nodeId, buffer, &treeIter);
}

void CtCommandBridge::endCut()
{
    if (!_active || !_pMainWin || _currentOp != BridgeOp::CapturingCut) return;
    _endCaptureSession("Cut clipboard");
}

void CtCommandBridge::_endCaptureSession(const std::string& description)
{
    const CtTreeIter treeIter = _pMainWin->get_tree_store().get_node_from_node_id(_captureNodeId);
    const CtTextBufferPtr buffer = treeIter ? treeIter.get_node_text_buffer() : CtTextBufferPtr{};
    if (buffer && _editSession->isActive()) {
        if (auto cmd = _editSession->end(buffer, {}, buffer->property_cursor_position())) {
            if (auto* cc = dynamic_cast<CompoundCommand*>(cmd.get())) {
                cc->setDescription("[" + std::to_string(_captureNodeId) + "] " + description);
                cc->setOldScrollPos(_sessionScrollPosOld);
                cc->setNewScrollPos(_scrollPos());
            }
            addCommandToStack(std::move(cmd));
        }
    }
    else {
        _editSession->cancel();
    }
    _currentOp = BridgeOp::None;
    _captureNodeId = 0;
}

void CtCommandBridge::_endCaptureSnapshot(const std::string& description)
{
    const CtTreeIter treeIter = _pMainWin->get_tree_store().get_node_from_node_id(_captureNodeId);
    const CtTextBufferPtr buffer = treeIter ? treeIter.get_node_text_buffer() : CtTextBufferPtr{};
    // The page of an area that was locked meanwhile is empty now, and the undo must not bring its text back
    if (buffer && !_pMainWin->get_protected_areas().is_locked(_captureNodeId)) {
        const CtNodeContent finalContent = buildContentFromBuffer(buffer);
        if (!(_captureInitialContent == finalContent)) {
            auto pCommand = std::make_unique<TextEditCommand>(
                _docModel, _captureNodeId, _captureInitialContent, finalContent,
                _captureOldCursorPos, buffer->property_cursor_position(), description);
            pCommand->setDone();
            addCommandToStack(std::move(pCommand));
            if (const auto node = _docModel->getNodeById(_captureNodeId)) node->setContent(finalContent);
        }
    }
    _currentOp = BridgeOp::None;
    _captureNodeId = 0;
    _captureInitialContent = CtNodeContent{};
}

void CtCommandBridge::commitWidgetModification(
    int64_t nodeId,
    int charOffset,
    const CtWidgetDesc& oldDesc,
    const CtWidgetDesc& newDesc,
    const std::string& description)
{
    // Capture cursor and scroll position so undo/redo restores them
    const CtTextBufferPtr buffer = _pMainWin->curr_buffer();
    const int cursorPos = buffer ? buffer->property_cursor_position() : -1;
    const double scrollPos = _scrollPos();
    auto cmd = std::make_unique<ModifyWidgetDeltaCommand>(
        _docModel, nodeId, charOffset, oldDesc, newDesc, description,
        cursorPos, cursorPos);
    cmd->setOldScrollPos(scrollPos);
    cmd->setNewScrollPos(scrollPos);
    addCommandToStack(std::move(cmd));
    auto node = _docModel->getNodeById(nodeId);
    if (node) {
        node->getContent().replaceWidget(charOffset, newDesc);
    }
}

// BridgeObserver implementation

void CtCommandBridge::BridgeObserver::onNodeChanged(int64_t nodeId)
{
    if (!_bridge || !_bridge->_pMainWin) {
        return;
    }

    // Track which nodes have already been updated during this undo/redo operation
    // to prevent duplicate updates from cascading model changes within a single operation.
    // Clear the tracking set when a NEW undo/redo operation starts
    // (detected by generation counter changing)
    if (!_bridge->_inCommandExecution) {
        _nodesUpdatedThisUndoRedo.clear();
        _lastUndoRedoGeneration = -1;
    } else if (_bridge->_undoRedoGeneration != _lastUndoRedoGeneration) {
        _nodesUpdatedThisUndoRedo.clear();
        _lastUndoRedoGeneration = _bridge->_undoRedoGeneration;
    } else if (_nodesUpdatedThisUndoRedo.count(nodeId) > 0) {
        ctlog::warn("BridgeObserver::onNodeChanged: skipping duplicate update for node {} during undo/redo", nodeId);
        return;
    }

    // Reentrancy guard - prevent recursive calls during buffer updates
    if (_inOnNodeChanged) {
        ctlog::warn("BridgeObserver::onNodeChanged: ignoring recursive call for node {}", nodeId);
        return;
    }

    // RAII guard to ensure flag is always reset, even if exceptions occur or early returns happen
    struct ReentrancyGuard {
        bool& flag;
        ReentrancyGuard(bool& f) : flag(f) { flag = true; }
        ~ReentrancyGuard() { flag = false; }
    };
    ReentrancyGuard guard(_inOnNodeChanged);

    if (_bridge->_inCommandExecution) {
        _nodesUpdatedThisUndoRedo.insert(nodeId);
    }

    ctlog::debug("BridgeObserver::onNodeChanged: node {} changed, inCommandExecution={}, pendingCursorPos={}",
                 nodeId, _bridge->_inCommandExecution, _bridge->_pendingCursorPos);

    // applyRichCellInPlace already changed the cell: the page is not built again, so the
    // cell keeps the focus
    if (_bridge->_skipNextRebuildNodeId == nodeId) {
        ctlog::debug("BridgeObserver::onNodeChanged: skipping rebuild for node {} (in-place rich cell update)", nodeId);
        // Still consume pending cursor/scroll so they don't get lost or applied
        // to a later, unrelated notification.
        if (_bridge->_pendingCursorPos >= 0) {
            auto treeIter = _bridge->_pMainWin->get_tree_store().get_node_from_node_id(nodeId);
            if (treeIter) {
                auto buf = treeIter.get_node_text_buffer();
                if (buf) {
                    int cursor_offset = _bridge->_pendingCursorPos;
                    int max_offset = buf->get_char_count();
                    auto restore_iter = buf->get_iter_at_offset(std::min(cursor_offset, max_offset));
                    buf->place_cursor(restore_iter);
                }
            }
            _bridge->_pendingCursorPos = -1;
        }
        if (_bridge->_pendingScrollPos >= 0) {
            _bridge->_pMainWin->text_scroll_to(_bridge->_pendingScrollPos);
            _bridge->_pendingScrollPos = -1.0;
        }
        const CtTreeIter changedIter = _bridge->_pMainWin->get_tree_store().get_node_from_node_id(nodeId);
        if (changedIter) _bridge->_pMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, false, &changedIter);
        return;
    }

    // No node selected is fine: the changed node is then simply not the one on screen
    auto curr_iter = _bridge->_pMainWin->curr_tree_iter();

    // Get the updated content from the model
    auto node = _bridge->_docModel->getNodeById(nodeId);
    if (!node) {
        ctlog::error("BridgeObserver: node {} not found in model", nodeId);
        return;
    }

    // Find the tree node and update its buffer
    auto treeIter = _bridge->_pMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (!treeIter) {
        ctlog::error("BridgeObserver: tree node {} not found", nodeId);
        return;
    }

    // Get the buffers
    auto treeBuffer = treeIter.get_node_text_buffer();
    if (!treeBuffer) {
        ctlog::error("BridgeObserver: no buffer for node {}", nodeId);
        return;
    }

    bool isCurrentNode = curr_iter and (curr_iter.get_node_id() == nodeId);

    // Rebuild buffer from structured model content (handles both text-only and widget nodes)
    try {
        // An edit of the page on the screen, that is not built again, is marked by its action
        const auto f_mark = [&]() {
            if (_bridge->_currentOp != BridgeOp::Replay) {
                _bridge->_pMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, false, &treeIter);
            }
        };
        if (!isCurrentNode) {
            buildBufferForNode(nodeId, node->getContent(), treeBuffer);
            f_mark();
        } else if (_bridge->_pendingCursorPos >= 0 || _bridge->_inCommandExecution) {
            buildBufferForNode(nodeId, node->getContent(), treeBuffer);
            f_mark();

            if (_bridge->_pendingCursorPos >= 0) {
                int cursor_offset = _bridge->_pendingCursorPos;
                _bridge->_pendingCursorPos = -1;
                int max_offset = treeBuffer->get_char_count();
                auto restore_iter = treeBuffer->get_iter_at_offset(std::min(cursor_offset, max_offset));
                treeBuffer->place_cursor(restore_iter);
            }
            if (_bridge->_pendingScrollPos >= 0) {
                _bridge->_pMainWin->text_scroll_to(_bridge->_pendingScrollPos);
                _bridge->_pendingScrollPos = -1.0;
            }
        }
        // Else: skip update during normal editing — buffer is already correct
    } catch (...) {
        ctlog::error("BridgeObserver::onNodeChanged: exception during buffer reconstruction for node {}", nodeId);
    }
}

void CtCommandBridge::BridgeObserver::buildBufferForNode(
    int64_t nodeId,
    const CtNodeContent& content,
    const CtTextBufferPtr& buf)
{
    // This is not an edit of the user
    CtMainWin& win = *_bridge->_pMainWin;
    const bool prevUserActive = win.user_active();
    win.user_active() = false;
    auto on_scope_exit = scope_guard([&](void*) { win.user_active() = prevUserActive; });

    // The widgets that did not change stay, and also the cells of a table that did
    const CtNodeContent current = buildContentFromBuffer(buf);
    if (update_only_objects(buf, current, content)) {
        buf->set_modified(true);
        return;
    }

    // The cell of a table that has the focus is about to be deleted
    if (win.curr_buffer() == buf && win.get_text_view().isAncestorOf(QApplication::focusWidget())) {
        win.get_text_view().setFocus();
    }
    try {
        updateBufferFromContent(current, content, buf);
    } catch (const std::exception& e) {
        ctlog::error("BridgeObserver::buildBufferForNode: node {}: {}", nodeId, e.what());
        buf->set_text("(Content reconstruction failed due to corrupt data)");
    }
    buf->set_modified(true);
}

void CtCommandBridge::BridgeObserver::onNodeAdded(int64_t nodeId, int64_t parentId)
{
    if (!_bridge || !_bridge->_pMainWin) return;
    ctlog::debug("BridgeObserver: node {} added to parent {}", nodeId, parentId);

    const auto node = _bridge->_docModel->getNodeById(nodeId);
    if (!node) {
        ctlog::error("BridgeObserver: cannot add node {}, not found in model", nodeId);
        return;
    }

    CtNodeData nodeData = nodeDataFromModel(*node);
    // The page is not in the file yet, so it cannot be read later
    nodeData.pTextBuffer = _bridge->_pMainWin->get_new_text_buffer();
    if (!node->getContent().isEmpty()) buildBufferFromContent(node->getContent(), nodeData.pTextBuffer);

    CtTreeStore& treeStore = _bridge->_pMainWin->get_tree_store();
    const CtTreeIter parentIter = parentId > 0 ? treeStore.get_node_from_node_id(parentId) : CtTreeIter{}; // 0 is the virtual root
    CtTreeIter newIter = treeStore.insert_node(nodeData, parentIter, _positionInModel(*node));

    if (!newIter) return;
    // So that the storage knows about this node
    newIter.pending_new_db_node();
    _bridge->_pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, false/*new_machine_state*/, &newIter);
    _bridge->_areNodesAdded = true;
}

int CtCommandBridge::BridgeObserver::_positionInModel(const CtNodeModel& node)
{
    if (const auto parent = node.getParent()) {
        const auto& siblings = parent->getChildren();
        for (size_t i = 0; i < siblings.size(); ++i) {
            if (siblings[i]->getNodeId() == node.getNodeId()) return static_cast<int>(i);
        }
    }
    return -1;
}

void CtCommandBridge::BridgeObserver::onNodeDeleted(int64_t nodeId)
{
    if (!_bridge || !_bridge->_pMainWin) return;
    ctlog::debug("BridgeObserver: node {} deleted", nodeId);

    CtMainWin& win = *_bridge->_pMainWin;
    CtTreeStore& treeStore = win.get_tree_store();

    // Remove from navigation history
    for (auto it = win._visitedNodes.begin(); it != win._visitedNodes.end(); ) {
        if (*it == nodeId) {
            it = win._visitedNodes.erase(it);
            if (win._visitedNodesIdx > 0) --win._visitedNodesIdx;
        }
        else ++it;
    }
    // The lock of a protected area takes its nodes out of the tree too, and is no change of the document
    const bool isChange = _bridge->isInUndoRedo() && _bridge->_currentOp != BridgeOp::Replay;
    if (treeStore.bookmarks_remove(nodeId) && isChange) win.get_ct_storage()->pending_edit_db_bookmarks();

    const CtTreeIter nodeIter = treeStore.get_node_from_node_id(nodeId);
    if (!nodeIter) {
        ctlog::warn("BridgeObserver: node {} not found in the tree for deletion", nodeId);
        return;
    }

    // The selection goes to a neighbour before the row is gone
    const CtTreeIter currIter = win.curr_tree_iter();
    bool lastNode{false};
    if (currIter && currIter.get_node_id() == nodeId) {
        CtTreeIter nextSel = nodeIter;
        --nextSel;
        if (!nextSel) { nextSel = nodeIter; ++nextSel; }
        if (!nextSel) nextSel = nodeIter.parent();
        win.resetPrevTreeIter();
        if (nextSel) win.get_tree_view().set_cursor_safe(nextSel);
        else lastNode = true;
    }

    // the nodes below it were removed by the notifications before this one
    treeStore.remove_node(nodeIter);
    if (lastNode) win.no_node_is_selected();

    // Remove any pending write for this node and schedule it for removal from the file (covers
    // both a delete and the undo of an add; pending_new_db_node cancels it when it is added again).
    win.get_ct_storage()->pending_rm_db_nodes({nodeId});
    if (isChange) win.update_window_save_needed();
}

void CtCommandBridge::BridgeObserver::onNodeMoved(int64_t nodeId, int64_t newParentId, int newPosition)
{
    if (!_bridge || !_bridge->_pMainWin) return;
    ctlog::debug("BridgeObserver: node {} moved to parent {} at position {}", nodeId, newParentId, newPosition);

    CtMainWin& win = *_bridge->_pMainWin;
    CtTreeStore& treeStore = win.get_tree_store();
    CtTreeIter movedIter = treeStore.get_node_from_node_id(nodeId);
    const auto node = _bridge->_docModel->getNodeById(nodeId);
    if (!movedIter || !node) {
        ctlog::error("BridgeObserver: cannot move node {}, not found", nodeId);
        return;
    }
    const CtTreeIter newParentIter = newParentId > 0 ? treeStore.get_node_from_node_id(newParentId) : CtTreeIter{};
    treeStore.move_node(movedIter, newParentIter, _positionInModel(*node));

    // A move across the boundary of a password protected area changes whether
    // each node in the subtree owns rows of its own, so the whole subtree has
    // to be re-marked, not just the node that moved.
    CtProtectedAreas& areas = win.get_protected_areas();
    if (areas.has_any()) {
        std::vector<int64_t> subtreeIds = movedIter.get_children_node_ids();
        subtreeIds.push_back(nodeId);
        if (0 != areas.enclosing_area_id(movedIter) and not areas.is_protected_root(nodeId)) {
            // from now on these live in the blob, so their rows must go
            win.get_ct_storage()->pending_rm_db_nodes(subtreeIds);
            areas.hide_timeline_content_of(movedIter);
        }
        else {
            // back out in the open: they need rows of their own again
            for (const int64_t subtreeNodeId : subtreeIds) {
                CtTreeIter subtreeIter = treeStore.get_node_from_node_id(subtreeNodeId);
                if (subtreeIter) subtreeIter.pending_new_db_node();
            }
        }
    }

    // Without this the file still has the old parent, and removing that one later would
    // remove this node too. Inside of an area it says that the area has changed: a move is
    // not always seen in the order and in the numbers of its nodes
    movedIter.pending_edit_db_node_hier();

    treeStore.nodes_sequences_fix(CtTreeIter{}, true/*process_children*/);
    if (!_bridge->_staysOnPage) win.get_tree_view().set_cursor_safe(movedIter);
    win.update_window_save_needed();
}

void CtCommandBridge::BridgeObserver::onTreeStructureChanged()
{
    if (!_bridge || !_bridge->_pMainWin) return;
    ctlog::debug("BridgeObserver: tree structure changed");

    // The nodes are the same ones, in other places
    CtMainWin& win = *_bridge->_pMainWin;
    CtTreeStore& treeStore = win.get_tree_store();
    std::function<void(const CtNodeModel&, const CtTreeIter&)> f_place;
    f_place = [&](const CtNodeModel& parent, const CtTreeIter& parentIter) {
        int position{0};
        for (const auto& child : parent.getChildren()) {
            CtTreeIter childIter = treeStore.get_node_from_node_id(child->getNodeId());
            if (!childIter) {
                ctlog::error("BridgeObserver: node {} not found in the tree", child->getNodeId());
                continue;
            }
            if (childIter.parent() != parentIter or childIter.get_position() != position) {
                treeStore.move_node(childIter, parentIter, position);
                childIter.pending_edit_db_node_hier();
            }
            ++position;
            f_place(*child, childIter);
        }
    };
    if (const auto root = _bridge->_docModel->getRootNode()) f_place(*root, CtTreeIter{});
    treeStore.nodes_sequences_fix(CtTreeIter{}, true/*process_children*/);
    win.update_window_save_needed();
}

void CtCommandBridge::BridgeObserver::onNodePropertiesChanged(
        int64_t nodeId, const CtNodeProps& /*oldProps*/, const CtNodeProps& newProps)
{
    if (!_bridge || !_bridge->_pMainWin) return;
    CtMainWin& win = *_bridge->_pMainWin;
    CtTreeStore& treeStore = win.get_tree_store();
    CtTreeIter treeIter = treeStore.get_node_from_node_id(nodeId);
    if (!treeIter) {
        ctlog::error("BridgeObserver::onNodePropertiesChanged: node {} not in the tree", nodeId);
        return;
    }
    treeStore.update_node_props(treeIter, newProps);

    const CtTreeIter currIter = win.curr_tree_iter();
    if (currIter && currIter.get_node_id() == nodeId) {
        win.update_selected_node_statusbar_info();
        win.get_text_view().change_line_wrap(newProps.lineWrap);
        if (newProps.isReadOnly and win.get_drawing_overlay()->isDrawingMode()) win.get_drawing_overlay()->setDrawingMode(false);
    }
    win.update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &treeIter);
}

void CtCommandBridge::BridgeObserver::onNodeDrawingChanged(int64_t nodeId)
{
    if (!_bridge || !_bridge->_pMainWin) return;
    _bridge->_pMainWin->drawings_changed();
    if (_bridge->_currentOp == BridgeOp::Replay) return;
    CtTreeIter treeIter = _bridge->_pMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (treeIter) {
        if (const auto nodeModel = _bridge->_docModel->getNodeById(nodeId)) {
            treeIter.set_drawing_canvases(nodeModel->getDrawingCanvases());
        }
        treeIter.pending_edit_db_node_buff();
        _bridge->_pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, false/*new_machine_state*/, &treeIter);
    }
}

int64_t CtCommandBridge::_protectedAreaId(const int64_t nodeId) const
{
    const CtProtectedAreas& areas = _pMainWin->get_protected_areas();
    return areas.has_any() ? areas.enclosing_area_id(_pMainWin->get_tree_store().get_node_from_node_id(nodeId)) : 0;
}

void CtCommandBridge::createTimelineEntry(CtCommand* cmd, int64_t nodeId, TimelineStep step,
                                          const std::string& nameBefore, const std::string& pathBefore,
                                          const int64_t areaIdBefore)
{
    const bool isUndo = step == TimelineStep::Undo;
    if (!_pMainWin) return;
    if (!_pMainWin->get_ct_config()->timelineEnabled) return;
    auto* panel = _pMainWin->get_timeline_panel();
    if (!panel) return;
    // A change of several nodes has an entry for each one
    if (const auto pCompound = dynamic_cast<const CompoundCommand*>(cmd)) {
        std::set<int64_t> nodeIds;
        pCompound->collectNodeIds(nodeIds);
        if (nodeIds.size() > 1u) {
            for (const auto& pCommand : pCompound->getCommands()) {
                createTimelineEntry(pCommand.get(), pCommand->getNodeId(), step);
            }
            return;
        }
    }
    // The timeline is not encrypted: it does not get what is done inside a password protected area
    const int64_t areaId = 0 != areaIdBefore ? areaIdBefore : _protectedAreaId(nodeId);
    if (0 != areaId) {
        panel->add_protected_entry(areaId);
        return;
    }

    // Extract shifts and apply to older entries
    std::vector<CtCommand::OffsetShift> shifts;
    cmd->appendShifts(shifts, isUndo);
    if (!shifts.empty()) {
        panel->adjustOffsetsForNode(nodeId, shifts);
    }

    // Build description — strip the "[nodeId] " prefix if present
    std::string desc = cmd->getDescription();
    if (auto pos = desc.find("] "); pos != std::string::npos) {
        desc = desc.substr(pos + 2);
    }
    if (step == TimelineStep::Undo) desc = "Undo: " + desc;
    else if (step == TimelineStep::Redo) desc = "Redo: " + desc;

    // Create entry
    CtTimelineEntry entry;
    entry.nodeId = nodeId;
    entry.timestamp = std::time(nullptr);
    entry.useDay = _pMainWin->get_ct_config()->timelineUseDay;
    entry.actionDescription = desc;
    entry.actionType = cmd->getActionType();
    const CtCommand::FileRegion region = cmd->getFileRegion();
    entry.regionOffset = region.offset;
    entry.regionLength = region.length;
    entry.canvasIdx = cmd->getCanvasIndex();

    // The node's name and path, so that the entry still names the node once it is deleted
    if (CtTreeIter nodeIter = _pMainWin->get_tree_store().get_node_from_node_id(nodeId)) {
        entry.nodeName = nodeIter.get_node_name();
        entry.nodePath = CtMiscUtil::get_node_hierarchical_name(nodeIter, " / ", false/*for_filename*/);
    }
    else if (not nameBefore.empty()) {
        entry.nodeName = nameBefore;
        entry.nodePath = pathBefore;
    }
    else if (step == TimelineStep::Run and _pMainWin->get_protected_areas().has_any()) {
        // the end of an edit on a node that has just left the tree: its area was locked
        return;
    }
    else {
        panel->find_node_name(nodeId, entry.nodeName, entry.nodePath);
    }

    // Serialize delta data for replay
    entry.deltaData = cmd->serializeDelta();
    if (isUndo) entry.deltaData = CtDeltaEngine::markUndone(entry.deltaData);

    entry.kind = CtTimelineGrouping::kind_of(entry);

    // Capture cursor/scroll
    if (const CtTextBufferPtr buffer = _pMainWin->curr_buffer()) {
        entry.cursorPos = buffer->to_file_offset(buffer->property_cursor_position());
    }
    entry.scrollPos = static_cast<int>(_scrollPos());

    panel->add_entry(entry);
}
