/*
 * tests_command_undo_redo.cpp
 *
 * Verifies that the command pattern properly implements undo/redo.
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

#include "ct_clipboard.h"
#include "tests_gui_common.h"
#include "ct_const.h"
#include "ct_text_iter_util.h"
#include "ct_text_commands.h"
#include "ct_node_commands.h"
#include "ct_delta_engine.h"
#include "ct_dialogs.h"
#include "ct_image.h"
#include "ct_menu.h"
#include "ct_protected_area.h"
#include "ct_timeline_panel.h"
#include <gtest/gtest.h>
#include <fstream>
#include <QClipboard>
#include <QInputMethodEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QTemporaryDir>
#include <QTimer>

class CommandUndoRedoTests : public GuiTest {};

static void _run_tests(CtMainWin* pWin);

TEST_F(CommandUndoRedoTests, Phase6_2_UndoRedoFunctionality)
{
    // Create window and load test document
    CtMainWin* pWin = new_window();
    const fs::path test_file = fs::path(UT::unitTestsDataDir) / "test_document.ctb";
    ASSERT_TRUE(pWin->file_open(test_file, ""/*node*/, ""/*anchor*/));

    // Realize the window (required for cursor/buffer operations) then hide it
    pWin->show();
    QApplication::processEvents();

    _run_tests(pWin);

    // Cleanup
    close_window(pWin);
}

static void _run_tests(CtMainWin* pWin)
{
    auto drainEvents = [](){
        QApplication::processEvents();
    };

    auto pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge);
    ASSERT_TRUE(pBridge->isActive());

    ctlog::info("=== Command Pattern Undo/Redo Testing ===");

    // TEST 1: Text editing undo/redo (model level)
    {
        ctlog::info("Test 1: Text editing → undo → redo (command pattern verification)");

        // Find a rich text node without complex widgets
        auto ctIter = pWin->get_tree_store().get_node_from_node_name("b");
        ASSERT_TRUE(ctIter);
        int64_t nodeId = ctIter.get_node_id();

        // Select node "b" and let GTK settle
        pWin->get_tree_view().set_cursor_safe(ctIter);
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);

        // Store original model content
        auto docModel = pBridge->getDocumentModel();
        auto node = docModel->getNodeById(nodeId);
        ASSERT_TRUE(node);
        CtString originalXml = node->getContent().toXml();

        // End any session that was auto-started by the cursor change, then
        // start a fresh session explicitly so we control exactly what's captured.
        pBridge->endTextEditSession();
        pBridge->beginTextEditSession(nodeId);

        // Insert text — the active session captures this
        buffer->insert(buffer->end(), "\nTest undo/redo");

        // End session explicitly (creates the undo command)
        pBridge->endTextEditSession();
        drainEvents();

        // Verify model was modified
        CtString modifiedXml = node->getContent().toXml();
        ASSERT_NE(originalXml, modifiedXml);

        // Undo — still on node "b", so no node-switch happens during undo
        ASSERT_TRUE(pBridge->canUndo());
        pBridge->undo();
        drainEvents();

        CtString afterUndoXml = node->getContent().toXml();

        // Verify undo fully restored the original content
        ASSERT_EQ(originalXml, afterUndoXml);
        ASSERT_TRUE(afterUndoXml.find("Test undo/redo") == CtString::npos);

        // Redo — verify model re-applies change
        ASSERT_TRUE(pBridge->canRedo());
        pBridge->redo();
        drainEvents();

        CtString afterRedoXml = node->getContent().toXml();
        ASSERT_TRUE(afterRedoXml.find("Test undo/redo") != CtString::npos);
        ASSERT_NE(originalXml, afterRedoXml);

        ctlog::info("✓ Test 1 passed: Text undo/redo works at model level");
    }

    // TEST 2: canUndo/canRedo state management
    {
        ctlog::info("Test 2: canUndo/canRedo tracking");

        // After Test 1, we should have undo/redo available
        int undoCount = 0;
        while (pBridge->canUndo()) {
            pBridge->undo();
            drainEvents();
            undoCount++;
        }
        ASSERT_GT(undoCount, 0); // Should have at least the edit from Test 1

        // Now no more undos
        ASSERT_FALSE(pBridge->canUndo());

        // But we should have redos
        int redoCount = 0;
        while (pBridge->canRedo()) {
            pBridge->redo();
            drainEvents();
            redoCount++;
        }
        ASSERT_EQ(undoCount, redoCount); // Should match

        // Now no more redos
        ASSERT_FALSE(pBridge->canRedo());

        ctlog::info("✓ Test 2 passed: Undo/redo stack management works");
    }

    ctlog::info("=== All command undo/redo tests passed! ===");
}

// ─── Middle-click PRIMARY-selection paste ────────────────────────────────────
//
// Regression test for the bug where middle-click paste (X11 PRIMARY selection)
// inserted text into the buffer without going through the command bridge,
// producing no undo entry. The fix routes middle-click through the same
// _paste_clipboard path as Ctrl+V via paste_from_primary().

TEST_F(CommandUndoRedoTests, MiddleClickPrimaryPasteCreatesUndoCommand)
{
    CtMainWin* pWin = new_window();
    const fs::path test_file = fs::path(UT::unitTestsDataDir) / "test_document.ctb";
    ASSERT_TRUE(pWin->file_open(test_file, ""/*node*/, ""/*anchor*/));

    pWin->show();
    auto drainEvents = [](){
        QApplication::processEvents();
    };
    drainEvents();

    auto pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge);
    ASSERT_TRUE(pBridge->isActive());

    auto ctIter = pWin->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(ctIter);
    pWin->get_tree_view().set_cursor_safe(ctIter);
    drainEvents();

    auto buffer = pWin->curr_buffer();
    ASSERT_TRUE(buffer);

    // Park the cursor at the end so the paste insertion point is deterministic,
    // then drop any session the cursor change auto-started so we measure the
    // command-stack delta caused only by the paste itself.
    buffer->place_cursor(buffer->end());
    pBridge->endTextEditSession();
    drainEvents();

    const CtString originalText = buffer->get_text();
    const size_t baselineUndoSize = pBridge->getUndoStackDescriptions().size();

    // What the text view does with a middle click
    const CtString pasteText = "PRIMARY-paste-test";
    QMimeData mimeData;
    mimeData.setText(pasteText);
    pWin->mime_dropped(pWin->get_text_view(), &mimeData);
    drainEvents();

    // The text must have been inserted ...
    const CtString afterPasteText = buffer->get_text();
    ASSERT_NE(originalText, afterPasteText);
    ASSERT_TRUE(afterPasteText.find(pasteText) != CtString::npos);

    // ... and a new undo command must have been pushed (the regression check).
    const auto undoStack = pBridge->getUndoStackDescriptions();
    ASSERT_GT(undoStack.size(), baselineUndoSize);
    ASSERT_TRUE(pBridge->canUndo());

    // Undo must reverse the paste.
    pBridge->undo();
    drainEvents();
    const CtString afterUndoText = buffer->get_text();
    ASSERT_TRUE(afterUndoText.find(pasteText) == CtString::npos);

    close_window(pWin);
}

// ─── InsertTextCommand space description ────────────────────────────────────
// Regression: single-space InsertTextCommands used to return "" as description,
// causing CtTextEditSession::end() to discard entire sessions and lose model
// changes from the undo stack.

TEST_F(CommandUndoRedoTests, InsertTextCommand_SpaceHasDescription)
{
    auto model = std::make_shared<CtDocumentModel>();
    auto node = model->createNode(1);
    model->addNode(node, 0);

    InsertTextCommand cmd(model, 1, 0, " ", {});
    std::string desc = cmd.getDescription();
    ASSERT_FALSE(desc.empty());
    ASSERT_NE(desc.find("Space"), std::string::npos);
}

// ─── CtTextEditSession: space-only sessions produce commands ────────────────
// Regression: sessions with only space inserts were discarded by the allEmpty
// check, silently dropping model changes from the undo history.

TEST_F(CommandUndoRedoTests, SpaceOnlySession_ProducesCommand)
{
    auto model = std::make_shared<CtDocumentModel>();
    auto node = model->createNode(1);
    node->setName("test");
    model->addNode(node, 0);

    CtTextEditSession session(model);

    // Simulate what beginTextEditSession + buffer insert does:
    // create a minimal buffer, begin session, then manually call onBufferInsert
    auto buffer = CtTextBuffer::create();
    session.begin(1, buffer, nullptr);

    // Insert a space into both the model and the session
    node->getContent().insertText(0, " ", {});
    buffer->insert(buffer->end(), " ");

    auto cmd = session.end(buffer, {}, 1);
    ASSERT_NE(cmd, nullptr);
    ASSERT_FALSE(cmd->getDescription().empty());
}

// ─── Overtyping a selection must stay undoable ──────────────────────────────
// Regression: a session ending with exactly two commands and an unchanged
// content length was dropped as "net zero". Select "b", type "X": delete 1 +
// insert 1, same length — the edit was real but could never be undone.

TEST_F(CommandUndoRedoTests, OvertypeSelectionSameLength_ProducesCommand)
{
    auto model = std::make_shared<CtDocumentModel>();
    auto node = model->createNode(1);
    model->addNode(node, 0);
    node->getContent().insertText(0, "abc", {});

    auto buffer = CtTextBuffer::create();
    buffer->set_text("abc");

    CtTextEditSession session(model);
    session.begin(1, buffer, nullptr);

    // GTK does this on overtype: erase the selection, then insert the char
    buffer->erase(buffer->get_iter_at_offset(1), buffer->get_iter_at_offset(2));
    buffer->insert(buffer->get_iter_at_offset(1), "X");
    ASSERT_EQ(CtString("aXc"), node->getContent().getText()) << "session keeps the model in sync";

    auto cmd = session.end(buffer, {}, 2);
    ASSERT_NE(cmd, nullptr) << "same-length replacement must produce an undo entry";

    cmd->undo();
    EXPECT_EQ(CtString("abc"), node->getContent().getText());
    cmd->redo();
    EXPECT_EQ(CtString("aXc"), node->getContent().getText());
}

TEST_F(CommandUndoRedoTests, TypeThenBackspaceSameText_IsNetZero)
{
    auto model = std::make_shared<CtDocumentModel>();
    auto node = model->createNode(1);
    model->addNode(node, 0);
    node->getContent().insertText(0, "abc", {});

    auto buffer = CtTextBuffer::create();
    buffer->set_text("abc");

    CtTextEditSession session(model);
    session.begin(1, buffer, nullptr);

    buffer->insert(buffer->end(), "xyz");
    buffer->erase(buffer->get_iter_at_offset(3), buffer->end());
    ASSERT_EQ(CtString("abc"), node->getContent().getText());

    auto cmd = session.end(buffer, {}, 3);
    EXPECT_EQ(cmd, nullptr) << "typing then deleting the same text needs no undo entry";
}

// ─── pushNodeCommand restarts edit session ──────────────────────────────────
// Regression: after pushNodeCommand, no edit session was active. Characters
// typed before the next cursor-change event went into the GTK buffer untracked,
// making them invisible to undo/redo.

TEST_F(CommandUndoRedoTests, PushNodeCommand_RestartsEditSession)
{
    CtMainWin* pWin = new_window();
    const fs::path test_file = fs::path(UT::unitTestsDataDir) / "test_document.ctb";
    ASSERT_TRUE(pWin->file_open(test_file, "", ""));

    pWin->show();
    auto drainEvents = [](){ QApplication::processEvents(); };
    drainEvents();

    auto pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge && pBridge->isActive());

    // Select a rich-text node
    auto ctIter = pWin->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(ctIter);
    int64_t nodeId = ctIter.get_node_id();
    pWin->get_tree_view().set_cursor_safe(ctIter);
    drainEvents();

    auto docModel = pBridge->getDocumentModel();
    auto node = docModel->getNodeById(nodeId);
    ASSERT_TRUE(node);

    // Flush any auto-started session
    pBridge->endTextEditSession();
    drainEvents();

    size_t undoStackBefore = pBridge->getUndoStackDescriptions().size();

    // Simulate a node command (AddNodeCommand for a child node)
    CtNodeProps props;
    props.name = "temp_child";
    int64_t childId = 9999;
    auto addCmd = std::make_unique<AddNodeCommand>(
        docModel.get(), childId, nodeId, -1, props, CtNodeContent{});
    pBridge->pushNodeCommand(std::move(addCmd));
    drainEvents();

    // After pushNodeCommand, an edit session should be active.
    // Insert text into the current buffer — it should be captured.
    auto buffer = pWin->curr_buffer();
    ASSERT_TRUE(buffer);
    buffer->insert(buffer->end(), "tracked");
    pBridge->endTextEditSession();
    drainEvents();

    // The undo stack should have grown by at least 2:
    // 1 for AddNodeCommand + 1 for the text edit
    size_t undoStackAfter = pBridge->getUndoStackDescriptions().size();
    EXPECT_GE(undoStackAfter, undoStackBefore + 2);

    // Undo all and redo all — the text edit must survive the round-trip
    while (pBridge->canUndo()) {
        pBridge->undo();
        drainEvents();
    }
    while (pBridge->canRedo()) {
        pBridge->redo();
        drainEvents();
    }

    // After full redo, the buffer should contain "tracked"
    buffer = pWin->curr_buffer();
    if (buffer) {
        CtString text = buffer->get_text();
        EXPECT_TRUE(text.find("tracked") != CtString::npos)
            << "Expected 'tracked' in buffer after full undo+redo, got: " << text.raw();
    }

    close_window(pWin);
}

// ─── A node command that fails ──────────────────────────────────────────────
// The command is deleted when it fails, so nothing may use it afterwards (WITH_ASAN shows it).

TEST_F(CommandUndoRedoTests, PushNodeCommand_FailedCommandLeavesNothing)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(fs::path(UT::unitTestsDataDir) / "test_document.ctb", "", ""));
    pWin->show();
    QApplication::processEvents();

    auto pBridge = pWin->get_command_bridge();
    const auto ctIter = pWin->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(ctIter);
    const int64_t nodeId = ctIter.get_node_id();
    pWin->get_tree_view().set_cursor_safe(ctIter);
    QApplication::processEvents();
    pBridge->endTextEditSession();
    const size_t numUndo = pBridge->getUndoStackDescriptions().size();

    // The second step fails: there is no such place in the text
    const auto docModel = pBridge->getDocumentModel();
    const int64_t newId = 9999;
    CtNodeProps props;
    props.name = "new";
    auto compound = std::make_unique<CompoundCommand>("two steps");
    compound->setNodeId(nodeId);
    compound->addCommand(std::make_unique<AddNodeCommand>(docModel.get(), newId, nodeId, -1, props, CtNodeContent{}));
    compound->addCommand(std::make_unique<InsertTextCommand>(docModel, nodeId, 1000000, "x", std::map<std::string, std::string>{}));
    pBridge->pushNodeCommand(std::move(compound));

    EXPECT_EQ(numUndo, pBridge->getUndoStackDescriptions().size());
    EXPECT_FALSE(docModel->getNodeById(newId));
    EXPECT_FALSE(pWin->get_tree_store().get_node_from_node_id(newId));

    // What is typed next can be undone
    const CtTextBufferPtr buffer = pWin->curr_buffer();
    buffer->insert(buffer->end(), "tracked");
    pBridge->endTextEditSession();
    EXPECT_EQ(numUndo + 1, pBridge->getUndoStackDescriptions().size());
    pBridge->undo();
    EXPECT_EQ(CtString::npos, buffer->get_text().find("tracked"));

    close_window(pWin);
}

// ─── A link set during a text edit session ──────────────────────────────────

TEST_F(CommandUndoRedoTests, TagSetDuringSessionIsInTheModel)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(fs::path(UT::unitTestsDataDir) / "test_document.ctb", "", ""));
    pWin->show();
    QApplication::processEvents();

    auto pBridge = pWin->get_command_bridge();
    const auto ctIter = pWin->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(ctIter);
    const int64_t nodeId = ctIter.get_node_id();
    pWin->get_tree_view().set_cursor_safe(ctIter);
    QApplication::processEvents();

    const CtTextBufferPtr buffer = pWin->curr_buffer();
    const auto f_has_link = [](const CtNodeContent& content) { return content.toXml().find("webs https://example.com") != CtString::npos; };
    const auto f_page_has_link = [&]() { return f_has_link(buildContentFromBuffer(buffer)); };
    const auto f_model_has_link = [&]() { return f_has_link(pBridge->getDocumentModel()->getNodeById(nodeId)->getContent()); };

    pBridge->endTextEditSession();
    pBridge->beginTextEditSession(nodeId);
    const int start = buffer->get_char_count();
    buffer->insert(buffer->end(), "mylink");
    buffer->apply_tag_by_name(buffer->get_tag_table()->name_exist_or_create(CtConst::TAG_LINK, "webs https://example.com"),
                              buffer->get_iter_at_offset(start), buffer->end());
    pBridge->endTextEditSession();
    EXPECT_TRUE(f_page_has_link());
    EXPECT_TRUE(f_model_has_link());

    // The undo of what is typed later builds the page from the model
    pBridge->beginTextEditSession(nodeId);
    buffer->insert(buffer->begin(), "typed");
    pBridge->endTextEditSession();
    pBridge->undo();
    EXPECT_EQ(CtString::npos, buffer->get_text().find("typed"));
    EXPECT_TRUE(f_page_has_link());

    // The link itself
    pBridge->undo();
    EXPECT_FALSE(f_page_has_link());
    EXPECT_FALSE(f_model_has_link());
    EXPECT_EQ(CtString::npos, buffer->get_text().find("mylink"));
    pBridge->redo();
    EXPECT_TRUE(f_page_has_link());
    EXPECT_TRUE(f_model_has_link());

    close_window(pWin);
}

// ─── Paste of formatted text survives undo/redo ─────────────────────────────
// Regression: pasting rich text with formatting but no widgets used the
// lightweight delta path, which captured run attributes during the insert-text
// signal (before insert_with_tags_by_name applied the tags). The paste looked
// right but its undo command stored unformatted text, so redo rebuilt the
// buffer with all formatting lost. Formatted pastes now use the XML snapshot
// path. This drives the real copy→paste code path end to end.

TEST_F(CommandUndoRedoTests, PasteRichTextPreservesFormattingAfterRedo)
{
    CtMainWin* pWin = new_window();
    const fs::path test_file = fs::path(UT::unitTestsDataDir) / "test_document.ctb";
    ASSERT_TRUE(pWin->file_open(test_file, "", ""));

    pWin->show();
    auto drainEvents = [](){ QApplication::processEvents(); };
    drainEvents();

    auto pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge && pBridge->isActive());

    auto ctIter = pWin->get_tree_store().get_node_from_node_name("d");
    ASSERT_TRUE(ctIter);
    ctIter.set_node_read_only(false);
    pWin->get_tree_view().set_cursor_safe(ctIter);
    drainEvents();

    auto buffer = pWin->curr_buffer();
    ASSERT_TRUE(buffer);

    auto isBoldAtOffset = [&](int offset) {
        return CtTextIterUtil::iter_get_tag_startingwith(buffer->get_iter_at_offset(offset), CtConst::TAG_WEIGHT).has_value();
    };
    const CtString boldWord = "PASTETEST";
    auto countBoldWord = [&]() {
        const CtString text = buffer->get_text();
        size_t count = 0, pos = 0;
        while ((pos = text.find(boldWord, pos)) != CtString::npos) { ++count; pos += boldWord.size(); }
        return count;
    };

    // Create a bold run at the end of the buffer to act as the copy source.
    {
        CtTextIter endIter = buffer->end();
        const int boldStart = endIter.get_offset();
        buffer->insert_with_attributes(endIter, boldWord, {{CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY}});
        drainEvents();
        ASSERT_TRUE(isBoldAtOffset(boldStart));
        buffer->select_range(buffer->get_iter_at_offset(boldStart),
                             buffer->get_iter_at_offset(boldStart + (int)boldWord.size()));
        drainEvents();
    }

    // Copy the bold selection (sets the CherryTree rich-text clipboard target).
    CtClipboard{pWin}.copy(pWin->get_text_view());
    drainEvents();

    // Paste at the very start of the buffer, where there is no pre-existing
    // formatting, so the bold tag at offset 0 is an unambiguous signal.
    buffer->place_cursor(buffer->begin());
    pBridge->endTextEditSession();
    drainEvents();

    const size_t boldWordsBefore = countBoldWord();
    const size_t baselineUndo = pBridge->getUndoStackDescriptions().size();

    CtClipboard{pWin}.paste(pWin->get_text_view());
    drainEvents();

    // Paste inserted a bold copy at offset 0 and pushed an undo command.
    ASSERT_EQ(boldWordsBefore + 1, countBoldWord());
    ASSERT_TRUE(isBoldAtOffset(0));
    ASSERT_GT(pBridge->getUndoStackDescriptions().size(), baselineUndo);

    // Undo removes the pasted copy.
    pBridge->undo();
    drainEvents();
    ASSERT_EQ(boldWordsBefore, countBoldWord());

    // Redo restores the paste — and the formatting must come back with it.
    pBridge->redo();
    drainEvents();
    ASSERT_EQ(boldWordsBefore + 1, countBoldWord());
    ASSERT_TRUE(isBoldAtOffset(0)) << "Pasted text lost its bold formatting after undo+redo";

    close_window(pWin);
}

// Each word that the user types in a page is a step, whatever came before it
class TypingTest : public GuiTest
{
protected:
    void SetUp() override {
        _pWin = new_window();
        _pWin->show();
        _pWin->activateWindow();
        ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
        _letterId = add_node("Letter", "Dear Ann. ");
        _areaId = add_node("Area", "secret");
        show(_letterId);
        type_at(10, "one two ");
        ASSERT_EQ("Dear Ann. one two ", text());
        _stepsBefore = steps();
    }
    void TearDown() override { close_window(_pWin); }
    CtCommandBridge& bridge() { return *_pWin->get_command_bridge(); }
    CtProtectedAreas& areas() { return _pWin->get_protected_areas(); }
    CtTreeIter node(const int64_t id) { return _pWin->get_tree_store().get_node_from_node_id(id); }
    CtTextBufferPtr buffer() { return _pWin->curr_buffer(); }
    std::string text() { return node(_letterId).get_node_text_buffer()->get_text().raw(); }
    std::string text_in_model() { return bridge().getDocumentModel()->getNodeById(_letterId)->getContent().getText().raw(); }
    size_t steps() { return bridge().getUndoStackDescriptions().size(); }
    int64_t add_node(const char* name, const char* text, const int64_t parentId = 0) {
        CtNodeProps props;
        props.name = name;
        CtNodeContent content;
        content.insertText(0, text, {});
        const int64_t id = _pWin->get_tree_store().node_id_get();
        bridge().pushNodeCommand(std::make_unique<AddNodeCommand>(bridge().getDocumentModel().get(), id, parentId, -1, props, content));
        return id;
    }
    void show(const int64_t id) {
        _pWin->get_tree_view().set_cursor_safe(node(id));
        _pWin->get_text_view().setFocus();
        QApplication::processEvents();
    }
    void place(const int offset) {
        buffer()->place_cursor(buffer()->get_iter_at_offset(offset));
        QApplication::processEvents();
    }
    // Where the keyboard is: the page or a cell
    void type(const char* text) { GuiEventSimulator::simulate_text_typed(&_pWin->active_text_view(), text); }
    void type_at(const int offset, const char* text) { place(offset); type(text); }
    void step_back()  { _pWin->get_ct_actions()->requested_step_back(); QApplication::processEvents(); }
    void step_ahead() { _pWin->get_ct_actions()->requested_step_ahead(); QApplication::processEvents(); }
    void protect_area() {
        CtString error;
        ASSERT_TRUE(areas().protect(node(_areaId), "swordfish", error)) << error.raw();
    }
    void lock_area() {
        CtString error;
        ASSERT_TRUE(areas().lock(_areaId, error)) << error.raw();
        QApplication::processEvents();
    }
    void expect_page_is_the_model() {
        const auto pNode = bridge().getDocumentModel()->getNodeById(_letterId);
        EXPECT_EQ(pNode->getContent().toXml(), buildContentFromBuffer(node(_letterId).get_node_text_buffer()).toXml());
    }
    // A word at the start of the page, and all the steps back and ahead
    void expect_typing_is_recorded() {
        const std::string before = text();
        type_at(0, "Monday ");
        EXPECT_EQ("Monday " + before, text());
        expect_page_is_the_model();
        step_back();
        EXPECT_EQ(before, text());
        step_ahead();
        EXPECT_EQ("Monday " + before, text());
        step_back();
        EXPECT_EQ(before, text());
        expect_page_is_the_model();
    }
    // The text changes and no step knows it
    void change_without_a_step(const int offset, const char* text) {
        bridge().cancelTextEditSession();
        _pWin->user_active() = false;
        (void)buffer()->insert(buffer()->get_iter_at_offset(offset), text);
        _pWin->user_active() = true;
        bridge().beginTextEditSession(_letterId);
        ASSERT_EQ(this->text(), text_in_model());
    }
    // Runs f_run and returns the text of the message that it shows
    static QString message_of(const std::function<void()>& f_run) {
        QString message;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            if (auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                message = pBox->text();
                pBox->close();
            }
        });
        timer.start(20);
        CtDialogs::set_no_gui(false);
        f_run();
        CtDialogs::set_no_gui(true);
        return message;
    }
    CtMainWin* _pWin{nullptr};
    int64_t _letterId{0}, _areaId{0};
    size_t _stepsBefore{0};
};

TEST_F(TypingTest, AfterAnAreaIsLocked)
{
    protect_area();
    lock_area();
    expect_typing_is_recorded();
    step_back();
    EXPECT_EQ("Dear Ann. one ", text());
}

// The page on the screen is in the area
TEST_F(TypingTest, AfterTheAreaOfThePageIsUnlocked)
{
    protect_area();
    std::swap(_letterId, _areaId);
    show(_letterId);
    CtString error;
    ASSERT_TRUE(areas().lock(_letterId, error)) << error.raw();
    ASSERT_TRUE(areas().unlock(_letterId, "swordfish", error)) << error.raw();
    _pWin->re_load_current_buffer();
    ASSERT_EQ("secret", text());
    ASSERT_EQ(text(), _pWin->get_text_view().get_buffer()->get_text().raw());
    expect_typing_is_recorded();
}

TEST_F(TypingTest, AfterAnAreaIsLockedWithTheCursorInACell)
{
    protect_area();
    CtCellContent cell;
    cell.textSpans.push_back(CtTextSpan{CtString{"cell"}});
    CtTableRich* const pTable = insert_rich_table(_pWin, {{cell}}, 100, 0);
    ASSERT_TRUE(pTable);
    _pWin->text_undo_point(_pWin->get_text_view());
    const auto f_cell = [&]() {
        auto pNow = dynamic_cast<CtTableRich*>(get_anchored_widget(buffer()->begin()));
        return pNow ? pNow->get_cell_buffer(0, 0)->get_text().raw() : "no table";
    };
    pTable->set_current_row_column(0, 0);
    pTable->grab_focus();
    QApplication::processEvents();
    ASSERT_TRUE(bridge().isTrackingRichCell());
    _pWin->active_text_view().get_buffer()->place_cursor(_pWin->active_text_view().get_buffer()->end());
    type(" price");
    lock_area();
    expect_page_is_the_model();
    EXPECT_EQ("cell price", f_cell());
    ASSERT_TRUE(_pWin->active_text_view().is_table_cell()) << "the cell has lost the keyboard";
    type(" list");
    EXPECT_EQ("cell price list", f_cell());
    step_back();
    EXPECT_EQ("cell price ", f_cell());
    step_back();
    EXPECT_EQ("cell price", f_cell());
    step_back();
    step_back();
    EXPECT_EQ("cell", f_cell());
    expect_page_is_the_model();
}

// Its page is not shown
TEST_F(TypingTest, AfterTheRedoOfANewNode)
{
    (void)add_node("New", "", _letterId);
    step_back();
    step_ahead();
    ASSERT_EQ(_letterId, _pWin->curr_tree_iter().get_node_id());
    expect_typing_is_recorded();
}

TEST_F(TypingTest, AfterARedoWithoutAStep)
{
    step_back();
    type("x");
    step_ahead();
    ASSERT_EQ("Dear Ann. one x", text());
    type_at(0, "Monday ");
    ASSERT_EQ("Monday Dear Ann. one x", text());
    step_back();
    EXPECT_EQ("Dear Ann. one x", text());
    step_back();
    EXPECT_EQ("Dear Ann. one ", text());
    expect_page_is_the_model();
}

TEST_F(TypingTest, ObjectAfterAWord)
{
    protect_area();
    lock_area();
    type_at(static_cast<int>(text().size()), "end");
    ASSERT_NO_THROW(_pWin->get_ct_actions()->horiz_line_insert());
    expect_page_is_the_model();
    step_back();
    EXPECT_EQ("Dear Ann. one two end", text());
    step_back();
    EXPECT_EQ("Dear Ann. one two ", text());
}

// The user hears why nothing happens, the text stays, and the steps before can be reached
TEST_F(TypingTest, StepOfAnotherText)
{
    place(0);
    change_without_a_step(3, "XYZ");
    const std::string before = text();
    ASSERT_EQ("DeaXYZr Ann. one two ", before);
    EXPECT_FALSE(message_of([this]() { step_back(); }).isEmpty());
    EXPECT_EQ(before, text());
    expect_page_is_the_model();
    EXPECT_EQ(_stepsBefore - 1, steps());
    EXPECT_FALSE(bridge().canRedo());
    expect_typing_is_recorded();
    // with the list of the steps it ends at the first one that is refused
    EXPECT_FALSE(message_of([this]() { bridge().undo(2); }).isEmpty());
    EXPECT_EQ(before, text());
    EXPECT_EQ(_stepsBefore - 2, steps());
}

TEST_F(TypingTest, RedoOfAnotherText)
{
    step_back();
    step_back();
    ASSERT_EQ("Dear Ann. ", text());
    change_without_a_step(3, "XYZ");
    EXPECT_FALSE(message_of([this]() { step_ahead(); }).isEmpty());
    EXPECT_EQ("DeaXYZr Ann. ", text());
    expect_page_is_the_model();
    EXPECT_EQ(_stepsBefore - 2, steps());
    expect_typing_is_recorded();
}

// Several parts in one step: when one of them cannot be done, none is
TEST_F(TypingTest, PartOfAStepOfAnotherText)
{
    bridge().endTextEditSession();
    bridge().beginTextEditSession(_letterId);
    (void)buffer()->insert(buffer()->get_iter_at_offset(5), "Miss ");
    (void)buffer()->insert(buffer()->end(), "end");
    bridge().endTextEditSession();
    ASSERT_EQ(_stepsBefore + 1, steps());
    change_without_a_step(4, "XYZ");
    const std::string before = text();
    // the last part is after the place that is different
    (void)message_of([this]() { step_back(); });
    EXPECT_EQ(before, text());
    expect_page_is_the_model();
    EXPECT_EQ(_stepsBefore, steps());
    expect_typing_is_recorded();
}

TEST_F(TypingTest, TickOfAToDoItem)
{
    const CtString box = _pWin->get_ct_config()->charsTodo[0], ticked = _pWin->get_ct_config()->charsTodo[1];
    type_at(0, "\n");
    place(0);
    (void)buffer()->insert(buffer()->begin(), box + " item");
    _pWin->text_undo_point(_pWin->get_text_view());
    type_at(static_cast<int>(buffer()->get_text().size()), "last ");
    const CtString before = buffer()->get_text();
    ASSERT_EQ(0u, before.raw().find(box.raw()));
    place(3);
    EXPECT_TRUE(GuiEventSimulator::simulate_key_press(&_pWin->get_text_view(), Qt::Key_Space, Qt::ControlModifier));
    ASSERT_EQ(0u, text().find(ticked.raw()));
    expect_page_is_the_model();
    step_back();
    EXPECT_EQ(before.raw(), text());
    step_ahead();
    EXPECT_EQ(0u, text().find(ticked.raw()));
    step_back();
    step_back();
    EXPECT_EQ(std::string::npos, text().find("last"));
    expect_page_is_the_model();
}

// The second press of a double click is on an empty line: Qt moves the cursor without a signal
TEST_F(TypingTest, PasteAfterADoubleClickOnAnEmptyLine)
{
    buffer()->set_text("first line\nsecond line\n");
    _pWin->text_undo_point(_pWin->get_text_view());
    CtTextView& view = _pWin->get_text_view();
    const int end = buffer()->get_char_count();
    const QPoint onEmpty = view.get_iter_rect(buffer()->get_iter_at_offset(end)).topLeft() + QPoint{1, 1};
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, onEmpty + QPoint{30, -3}); // the line above
    ASSERT_NE(end, buffer()->property_cursor_position());
    QTest::mouseDClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, onEmpty);
    ASSERT_EQ(end, view.textCursor().position());
    EXPECT_EQ(end, buffer()->property_cursor_position());
    QMimeData mime;
    mime.setText("pasted words");
    const size_t steps = bridge().getUndoStackDescriptions().size();
    (void)_pWin->mime_dropped(view, &mime);
    EXPECT_EQ("first line\nsecond line\npasted words", text());
    EXPECT_EQ(steps + 1u, bridge().getUndoStackDescriptions().size());
    ASSERT_TRUE(bridge().undo());
    EXPECT_EQ("first line\nsecond line\n", text());
    ASSERT_TRUE(bridge().redo());
    EXPECT_EQ("first line\nsecond line\npasted words", text());
}

// The step of a paste or of a cut is not ended by the cursor
TEST_F(TypingTest, CursorMovesInTheMiddleOfAPasteOrACut)
{
    const std::string before = text();
    bridge().beginPaste(_letterId, false/*useSnapshotPath*/);
    (void)buffer()->insert(buffer()->begin(), "pasted ");
    bridge().onCursorMoved();
    (void)buffer()->insert(buffer()->begin(), "more ");
    bridge().endPaste();
    EXPECT_EQ("more pasted " + before, text());
    bridge().beginCut(_letterId);
    (void)buffer()->erase(buffer()->begin(), buffer()->get_iter_at_offset(5));
    bridge().onCursorMoved();
    bridge().endCut();
    EXPECT_EQ("pasted " + before, text());
    ASSERT_TRUE(bridge().undo());
    EXPECT_EQ("more pasted " + before, text());
    ASSERT_TRUE(bridge().undo());
    EXPECT_EQ(before, text());
    ASSERT_TRUE(bridge().redo());
    EXPECT_EQ("more pasted " + before, text());
}

// Each step back and ahead gives the page as it was, with the formats beside the symbol too
TEST_F(TypingTest, SymbolsInsteadOfWhatIsTyped)
{
    CtNodeProps props;
    props.name = "Symbols";
    CtNodeContent content;
    content.insertText(0, "plain\n", {});
    content.insertText(6, "bold", {{CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY}});
    content.insertText(10, "red\n\n- item\n", {{CtConst::TAG_FOREGROUND, "#ff0000"}});
    content.insertText(22, "last", {{CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY}});
    for (const char* typed : {"-> ", "--> ", " -> <- x ", "<-> ", "(c) ", "* ", "[] ", "- -> ", "\"q\" ", "\n=> "}) {
        for (int offset = 0; offset <= 26; ++offset) {
            SCOPED_TRACE(std::string{typed} + " at " + std::to_string(offset));
            _letterId = _pWin->get_tree_store().node_id_get();
            bridge().pushNodeCommand(std::make_unique<AddNodeCommand>(bridge().getDocumentModel().get(), _letterId, 0, -1, props, content));
            show(_letterId);
            bridge().getCommandManager().clear();
            std::map<size_t, std::string> pages;
            const auto f_page = [this]() {
                EXPECT_EQ(text(), text_in_model());
                return buildContentFromBuffer(node(_letterId).get_node_text_buffer()).toXml().raw();
            };
            pages[0] = f_page();
            place(offset);
            type(typed);
            _pWin->text_undo_point(_pWin->get_text_view());
            const size_t numSteps = steps();
            ASSERT_LT(0u, numSteps);
            pages[numSteps] = f_page();
            while (steps() > 0u) {
                step_back();
                const std::string page = f_page();
                ASSERT_EQ(pages.emplace(steps(), page).first->second, page);
            }
            while (steps() < numSteps) {
                step_ahead();
                ASSERT_EQ(pages.at(steps()), f_page());
            }
            if (HasFailure()) return;
        }
    }
}

// Lines of lists with an alignment, an indent and a heading, that are changed by a click, by Enter and by Tab
TEST_F(TypingTest, FormatOfListLines)
{
    const std::string box = _pWin->get_ct_config()->charsTodo[0].raw();
    const std::map<std::string, std::string> format{{"scale", "h2"}, {"justification", "center"}, {"indent", "2"}};
    struct Case { const char* name; std::string before; int cursor; int key; Qt::KeyboardModifiers modifiers; };
    for (const Case& test : std::vector<Case>{{"tick", box + " item", 3, Qt::Key_Space, Qt::ControlModifier},
                                              {"tab", "1. a\n2. b\n3. c", 9, Qt::Key_Tab, Qt::NoModifier},
                                              {"shift tab", "   1. a\n      more\n4. b", 5, Qt::Key_Backtab, Qt::ShiftModifier}}) {
        SCOPED_TRACE(test.name);
        buffer()->set_text("");
        buffer()->insert_with_attributes(buffer()->begin(), test.before, format);
        _pWin->text_undo_point(_pWin->get_text_view());
        const CtNodeContent before = buildContentFromBuffer(buffer());
        const size_t stepsBefore = steps();
        place(test.cursor);
        GuiEventSimulator::simulate_key_press(&_pWin->get_text_view(), test.key, test.modifiers);
        _pWin->text_undo_point(_pWin->get_text_view());
        EXPECT_NE(test.before, text());
        for (int line = 0; line < 3; ++line) {
            const CtTextIter iter = buffer()->get_iter_at_line(line);
            if (iter.get_line() != line or iter.ends_line()) continue;
            EXPECT_EQ(format, iter.get_attributes()) << line;
        }
        const CtNodeContent after = buildContentFromBuffer(buffer());
        expect_page_is_the_model();
        while (steps() > stepsBefore) step_back();
        EXPECT_EQ(before.toXml(), buildContentFromBuffer(buffer()).toXml());
        expect_page_is_the_model();
        while (bridge().canRedo()) step_ahead();
        EXPECT_EQ(after.toXml(), buildContentFromBuffer(buffer()).toXml());
        expect_page_is_the_model();
    }
}

// What is put at the start of a line has the format of the line, also in the document in memory and after the steps
TEST_F(TypingTest, FormatAtTheStartOfALine)
{
    const std::map<std::string, std::string> format{{"scale", "h2"}, {"justification", "center"}, {"indent", "2"}};
    CtTextView& view = _pWin->get_text_view();
    const auto f_key = [&](const int key, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) { GuiEventSimulator::simulate_key_press(&view, key, modifiers); };
    const auto f_paste = [&]() { GuiEventSimulator::simulate_shortcut(&view, Qt::Key_V, Qt::ControlModifier); };
    // The document in memory can have two parts with the same format
    const auto f_letters = [](const CtNodeContent& content) {
        std::vector<std::pair<char32_t, std::map<std::string, std::string>>> letters;
        for (const CtContentElement& element : content.getElements()) for (const char32_t c : element.textSpan.text) letters.emplace_back(c, element.textSpan.attributes);
        return letters;
    };
    const auto f_expect_model = [&]() {
        EXPECT_TRUE(f_letters(bridge().getDocumentModel()->getNodeById(_letterId)->getContent()) == f_letters(buildContentFromBuffer(buffer())))
            << bridge().getDocumentModel()->getNodeById(_letterId)->getContent().toXml() << "\n" << buildContentFromBuffer(buffer()).toXml();
    };
    struct Case { const char* name; std::function<void()> f_change; std::string text; int numPlain; /*positions of the new text without a format*/ };
    const std::string bullet = _pWin->get_ct_config()->charsListbul[0].raw();
    for (const Case& test : std::vector<Case>{
            {"a word", [&]() { type("one"); }, "oneHead", 0},
            {"two words", [&]() { type("one two "); }, "one two Head", 0},
            {"input method", [&]() {
                QInputMethodEvent event;
                event.setCommitString("one");
                QApplication::sendEvent(&view, &event);
            }, "oneHead", 0},
            {"paste", [&]() { QApplication::clipboard()->setText("one"); f_paste(); }, "oneHead", 0},
            {"paste lines", [&]() { QApplication::clipboard()->setText("one\ntwo"); f_paste(); }, "one\ntwoHead", 4},
            {"enter", [&]() { f_key(Qt::Key_Return); }, "\nHead", 1},
            {"enter and a letter", [&]() { f_key(Qt::Key_Return); type("x"); }, "\nxHead", 1},
            {"list", [&]() { _pWin->get_ct_actions()->list_bulleted_handler(); }, bullet + " Head", 0},
            {"symbol", [&]() { type("* "); }, bullet + " Head", 0}}) {
        for (const std::string before : {"", "a\n"}) {
            SCOPED_TRACE(std::string{test.name} + ", after '" + before + "'");
            buffer()->set_text("");
            buffer()->insert_with_attributes(buffer()->begin(), before + "Head\nend", {});
            const int start = static_cast<int>(before.size());
            for (const auto& [property, value] : format) {
                buffer()->apply_tag_by_name(buffer()->get_tag_table()->name_exist_or_create(property, value), buffer()->get_iter_at_offset(start), buffer()->get_iter_at_offset(start + 4));
            }
            _pWin->get_command_bridge()->cancelTextEditSession();
            bridge().getDocumentModel()->getNodeById(_letterId)->getContent() = buildContentFromBuffer(buffer());
            bridge().beginTextEditSession(_letterId);
            const CtNodeContent content = buildContentFromBuffer(buffer());
            f_expect_model();
            const size_t stepsBefore = steps();
            place(start);
            test.f_change();
            _pWin->text_undo_point(view);
            EXPECT_EQ(before + test.text + "\nend", text());
            const int numNew = static_cast<int>(CtString{test.text}.size()) - 4;
            for (int i = 0; i < numNew; ++i) {
                EXPECT_EQ(i < test.numPlain ? (std::map<std::string, std::string>{}) : format, buffer()->get_iter_at_offset(start + i).get_attributes()) << i;
            }
            EXPECT_EQ(format, buffer()->get_iter_at_offset(start + numNew).get_attributes());
            const CtNodeContent after = buildContentFromBuffer(buffer());
            f_expect_model();
            ASSERT_GT(steps(), stepsBefore);
            while (steps() > stepsBefore) {
                step_back();
                f_expect_model();
            }
            EXPECT_EQ(content.toXml(), buildContentFromBuffer(buffer()).toXml());
            while (bridge().canRedo()) {
                step_ahead();
                f_expect_model();
            }
            EXPECT_EQ(after.toXml(), buildContentFromBuffer(buffer()).toXml());
        }
    }
}

// A picture takes the alignment of the line
TEST_F(TypingTest, ObjectAtTheStartOfALine)
{
    const std::map<std::string, std::string> format{{"justification", "center"}};
    buffer()->set_text("");
    buffer()->insert_with_attributes(buffer()->begin(), "Head", format);
    _pWin->text_undo_point(_pWin->get_text_view());
    place(0);
    _pWin->get_ct_actions()->object_insert(CtImagePng::make_desc(CtPixbuf::create(20, 20)), "Insert image");
    const auto f_alignment = [this]() { return buildContentFromBuffer(buffer()).getElements().at(0).widget.getProperty("justification"); };
    EXPECT_EQ("center", f_alignment());
    expect_page_is_the_model();
    step_back();
    EXPECT_EQ("Head", text());
    expect_page_is_the_model();
    step_ahead();
    EXPECT_EQ("center", f_alignment());
    expect_page_is_the_model();
}

// An accent waits for its letter, and the whole page is selected
TEST_F(TypingTest, SelectAllDuringAComposition)
{
    const auto f_send = [this](const char* composed, const char* final) {
        QInputMethodEvent event{QString::fromUtf8(composed), {}};
        event.setCommitString(QString::fromUtf8(final));
        QApplication::sendEvent(&_pWin->get_text_view(), &event);
    };
    const std::string before = text();
    place(3);
    f_send("´", "");
    GuiEventSimulator::simulate_shortcut(&_pWin->get_text_view(), Qt::Key_A, Qt::ControlModifier);
    f_send("", "");
    EXPECT_EQ(before, text());
    EXPECT_EQ(_stepsBefore, steps());
    // the letter replaces the page, as a step
    place(3);
    f_send("´", "");
    GuiEventSimulator::simulate_shortcut(&_pWin->get_text_view(), Qt::Key_A, Qt::ControlModifier);
    f_send("", "á");
    EXPECT_EQ("á", text());
    expect_page_is_the_model();
    step_back();
    EXPECT_EQ(before, text());
    expect_page_is_the_model();
}

// The alignment of lines with objects. In the texts of these tests a digit is an object
class AlignmentTest : public TypingTest
{
protected:
    struct Part { const char* text; const char* alignment; };
    using Parts = std::vector<Part>;

    void SetUp() override {
        CtConfig::GetCtConfig()->import_preferences(CtConfig::defaults());
        TypingTest::SetUp();
        _path = fs::path{_dir.path().toStdString()} / "alignment.ctbx";
        ASSERT_TRUE(_pWin->file_save_as(_path));
        show(_letterId);
        run("tree_node_toggle_wrap"); // only these lines can be filled
        ASSERT_TRUE(node(_letterId).get_node_line_wrap());
    }
    static CtWidgetDesc object(const char digit) {
        switch (digit) {
            case '1': return CtImagePng::make_desc(CtPixbuf::create(20, 20));
            case '2': return CtTableOps::make_table(1, 1, 60);
            case '3': return CtImageLatex::make_desc("x^2");
            case '4': return CtHorizLine::make_desc();
            case '5': return CtImageEmbFile::make_desc("file.txt", "data", 1);
            default:  return CtImageAnchor::make_desc("anchor");
        }
    }
    // The positions from first to last get the alignment newAlignment
    static CtNodeContent content_of(const Parts& parts, const int first = 0, const int last = 0, const std::string& newAlignment = "") {
        CtNodeContent content;
        int position{0};
        for (const Part& part : parts) {
            for (const char* p = part.text; *p; ++p, ++position) {
                const std::string alignment = position >= first and position < last ? newAlignment : part.alignment;
                if (*p >= '1' and *p <= '6') {
                    CtWidgetDesc desc = object(*p);
                    if (not alignment.empty()) desc.setProperty("justification", alignment);
                    content.append(desc);
                }
                else if (alignment.empty()) content.append(std::string{*p});
                else content.append(std::string{*p}, {{"justification", alignment}});
            }
        }
        return content;
    }
    // A page with a table of one cell, which has this content
    static CtNodeContent page_with_cell(const CtNodeContent& content, const std::string& halign) {
        CtCellContent cell;
        int offset{0};
        for (const CtContentElement& element : content.getElements()) {
            if (element.isTextSpan()) cell.textSpans.push_back(element.textSpan);
            else {
                cell.embeddedWidgets.push_back(element.widget);
                cell.embeddedWidgets.back().setProperty("char_offset", std::to_string(offset));
            }
            offset += static_cast<int>(element.length());
        }
        CtWidgetDesc table = CtTableOps::make_table({{cell}}, 200);
        (void)CtTableOps::set_cell_halign(table, 0, 0, halign);
        CtNodeContent page;
        page.append(CtString{"a"});
        page.append(table);
        return page;
    }
    void set_page(const CtNodeContent& content) {
        bridge().endWidgetEdit();
        _pWin->get_text_view().setFocus();
        bridge().cancelTextEditSession();
        _pWin->user_active() = false;
        buildBufferFromContent(content, buffer());
        _pWin->user_active() = true;
        bridge().getDocumentModel()->getNodeById(_letterId)->getContent() = buildContentFromBuffer(buffer());
        bridge().beginTextEditSession(_letterId);
        QApplication::processEvents();
        _pWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
        ASSERT_TRUE(_pWin->file_save(false/*need_vacuum*/));
        _stepsBefore = steps();
    }
    // The first letter of the alignment of each position, or a point. In brackets what is in a table: first the texts of a cell, then its objects
    static std::string alignments(const CtNodeContent& content) {
        std::string ret;
        const auto f_text = [&ret](const CtTextSpan& span) { ret.append(span.length(), span.getAttribute("justification", ".").front()); };
        for (const CtContentElement& element : content.getElements()) {
            if (element.isTextSpan()) { f_text(element.textSpan); continue; }
            ret += element.widget.getJustification().front(); // each object has one
            for (const auto& row : element.widget.richTableData) for (const CtCellContent& cell : row) {
                ret += "[";
                for (const CtTextSpan& span : cell.textSpans) f_text(span);
                for (const CtWidgetDesc& desc : cell.embeddedWidgets) ret += desc.getJustification().front();
                ret += "]";
            }
        }
        return ret;
    }
    std::string in_page() { return alignments(buildContentFromBuffer(buffer())); }
    std::string in_model() { return alignments(bridge().getDocumentModel()->getNodeById(_letterId)->getContent()); }
    std::string in_file() {
        CtMainWin* const pOther = open_document(_path);
        const CtTreeIter treeIter = pOther->get_tree_store().get_node_from_node_id(_letterId);
        pOther->get_tree_view().set_cursor_safe(treeIter); // with the widgets of the objects
        QApplication::processEvents();
        const std::string ret = alignments(buildContentFromBuffer(treeIter.get_node_text_buffer()));
        close_window(pOther);
        return ret;
    }
    // In the page, in the document in memory and in the file
    void expect_alignments(const CtNodeContent& content, const char* when) {
        const std::string expected = alignments(content);
        EXPECT_EQ(expected, in_page()) << when;
        EXPECT_EQ(expected, in_model()) << when << ", in memory";
        EXPECT_TRUE(_pWin->get_file_save_needed()) << when;
        ASSERT_TRUE(_pWin->file_save(false/*need_vacuum*/));
        EXPECT_FALSE(_pWin->get_file_save_needed()) << when;
        EXPECT_EQ(expected, in_file()) << when << ", in the file";
    }
    void run(const std::string& command) {
        _pWin->get_ct_menu().find_action(command)->pAction->trigger();
        QApplication::processEvents();
    }
    // What was done after set_page is one step
    void expect_one_step(const CtNodeContent& before, const CtNodeContent& after) {
        EXPECT_EQ(_stepsBefore + 1u, steps());
        expect_alignments(after, "after the change");
        step_back();
        EXPECT_EQ(_stepsBefore, steps());
        expect_alignments(before, "after the undo");
        step_ahead();
        EXPECT_EQ(_stepsBefore + 1u, steps());
        expect_alignments(after, "after the redo");
        step_back();
        EXPECT_EQ(alignments(before), in_page());
        step_ahead();
        EXPECT_EQ(alignments(after), in_page());
    }
    static void select(const CtTextBufferPtr& pBuffer, const int start, const int end) {
        pBuffer->select_range(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
        QApplication::processEvents();
    }
    CtTableRich* table() { return dynamic_cast<CtTableRich*>(get_anchored_widget(buffer()->get_iter_at_offset(1))); }
    CtTextBufferPtr enter_cell() {
        table()->set_current_row_column(0, 0);
        table()->grab_focus();
        QApplication::processEvents();
        return table()->get_cell_buffer(0, 0);
    }
    // Where the first object of the cell is, from 0 (left) to 1 (right)
    double place_in_cell() {
        QApplication::processEvents();
        const CtAnchoredWidget* const pObject = get_anchored_widgets(table()->get_cell_buffer(0, 0)).front();
        const QRect cellRect = table()->cell_rect(0, 0);
        return static_cast<double>(pObject->mapTo(table(), pObject->rect().center()).x() - cellRect.left()) / cellRect.width();
    }

    static inline const std::vector<std::string> ALL{"left", "center", "right", "fill"};
    QTemporaryDir _dir;
    fs::path _path;
};

TEST_F(AlignmentTest, LinesWithObjects)
{
    // start and end are the selection, first and last the positions of its lines without the last line end
    struct Case { const char* name; Parts parts; int start, end, first, last; };
    for (const Case& test : std::vector<Case>{
            {"picture", {{"a\n1\nb", ""}}, 2, 2, 2, 3},
            {"table", {{"a\n", ""}, {"2\n", "right"}, {"b", ""}}, 2, 3, 2, 3},
            {"formula", {{"a\n", "right"}, {"3\n", "center"}, {"b", ""}}, 2, 2, 2, 3},
            {"horizontal line", {{"a\n4\nb", ""}}, 2, 2, 2, 3},
            {"attached file and anchor", {{"a\n", ""}, {"5", "center"}, {"6", "right"}, {"\nb", ""}}, 2, 2, 2, 4},
            {"object before the text", {{"1", ""}, {" text ", "center"}, {"3", "right"}, {" more\nb", ""}}, 3, 3, 0, 13},
            {"object behind the text", {{"text 13\n", ""}, {"b1", "right"}}, 0, 0, 0, 7},
            {"only an object", {{"1", ""}}, 0, 0, 0, 1},
            {"last line", {{"1\n", "center"}, {"2", ""}}, 2, 3, 2, 3},
            {"several lines", {{"a\n", ""}, {"1\n", "center"}, {"2 text\n", "right"}, {"3", "fill"}, {"4\nb5", ""}}, 2, 13, 2, 13}}) {
        for (const std::string& alignment : ALL) {
            SCOPED_TRACE(std::string{test.name} + ", " + alignment);
            set_page(content_of(test.parts));
            ASSERT_EQ(alignments(content_of(test.parts)), in_page());
            select(buffer(), test.start, test.end);
            run("fmt_justify_" + alignment);
            expect_one_step(content_of(test.parts), content_of(test.parts, test.first, test.last, alignment));
            if (HasFailure()) break;
        }
    }
}

// Several steps at once, as with the list of the steps
TEST_F(AlignmentTest, ListOfSteps)
{
    const Parts parts{{"a\n", ""}, {"1", "right"}, {" text ", ""}, {"3\n", "center"}, {"b", ""}};
    set_page(content_of(parts));
    place(2);
    for (const std::string& alignment : ALL) run("fmt_justify_" + alignment);
    EXPECT_EQ(_stepsBefore + 4u, steps());
    bridge().undo(4);
    EXPECT_EQ(_stepsBefore, steps());
    expect_alignments(content_of(parts), "after the undo");
    bridge().redo(3);
    expect_alignments(content_of(parts, 2, 10, "right"), "after the redo");
    bridge().undo(2);
    expect_alignments(content_of(parts, 2, 10, "left"), "after the second undo");
}

TEST_F(AlignmentTest, OtherCommands)
{
    const Parts parts{{"word\n", ""}, {"1", "right"}, {" text ", "center"}, {"3\n", "center"}, {"b", ""}};
    set_page(content_of(parts));
    select(buffer(), 5, 13);
    run("fmt_rm");
    expect_one_step(content_of(parts), content_of(parts, 5, 13, ""));

    // The format of another text
    set_page(content_of(parts));
    place(8);
    run("fmt_clone");
    select(buffer(), 0, 7);
    run("fmt_latest");
    expect_one_step(content_of(parts), content_of(parts, 0, 7, "center"));
}

// The timeline has the step, and can go back and ahead with it
TEST_F(AlignmentTest, Timeline)
{
    const Parts parts{{"a\n", ""}, {"1", "right"}, {" text ", ""}, {"3\n", "center"}, {"b", ""}};
    set_page(content_of(parts));
    const size_t numBefore = _pWin->get_timeline_panel()->get_all_entries().size();
    place(2);
    run("fmt_justify_fill");
    const std::vector<CtTimelineEntry> entries = _pWin->get_timeline_panel()->get_all_entries(); // the newest first
    ASSERT_GT(entries.size(), numBefore);
    CtNodeContent content = buildContentFromBuffer(buffer());
    const auto itEnd = entries.begin() + static_cast<std::ptrdiff_t>(entries.size() - numBefore);
    for (auto it = entries.begin(); it != itEnd; ++it) ASSERT_TRUE(CtDeltaEngine::applyReverse(content, it->deltaData)) << it->deltaData;
    EXPECT_EQ(alignments(content_of(parts)), alignments(content));
    for (auto it = itEnd; it != entries.begin(); ) ASSERT_TRUE(CtDeltaEngine::applyForward(content, (--it)->deltaData)) << it->deltaData;
    EXPECT_EQ(alignments(content_of(parts, 2, 10, "fill")), alignments(content));
}

TEST_F(AlignmentTest, LinesInACell)
{
    const Parts parts{{"a\n", ""}, {"1", ""}, {" text ", "right"}, {"3\n", "center"}, {"5", ""}};
    for (const char* halign : {"left", "center", "right"}) {
        for (const std::string& alignment : ALL) {
            for (const bool isLastLine : {false, true}) {
                SCOPED_TRACE(ct_format("cell {}, {}, last line {}", halign, alignment, isLastLine));
                const CtNodeContent before = page_with_cell(content_of(parts), halign);
                const CtNodeContent after = page_with_cell(isLastLine ? content_of(parts, 11, 12, alignment) : content_of(parts, 2, 10, alignment), halign);
                set_page(before);
                ASSERT_EQ(alignments(before), in_page());
                const CtTextBufferPtr pCell = enter_cell();
                select(pCell, isLastLine ? 11 : 2, isLastLine ? 11 : 2);
                run("fmt_justify_" + alignment);
                if (alignments(before) == alignments(after)) EXPECT_EQ(_stepsBefore, steps()); // an object is on the left already
                else expect_one_step(before, after);

                // The table is built again, and changed
                bridge().endWidgetEdit();
                show(_areaId);
                show(_letterId);
                _pWin->re_load_current_buffer();
                EXPECT_EQ(alignments(after), in_page());
                CtTableStyle style = table()->getTableStyle();
                style.borderWidth = 3;
                set_table_style(table(), style);
                EXPECT_EQ(alignments(after), in_page());
                if (HasFailure()) return;
            }
        }
    }
}

// An object without an alignment of its own has the one of its cell, also when that changes
TEST_F(AlignmentTest, AlignmentOfTheCell)
{
    const CtNodeContent content = content_of({{"1\n", ""}, {"3", ""}});
    set_page(page_with_cell(content, "center"));
    EXPECT_NEAR(0.5, place_in_cell(), 0.05);
    EXPECT_EQ(alignments(page_with_cell(content, "center")), in_page());
    _pWin->get_ct_actions()->curr_table_anchor = table();
    (void)enter_cell();
    run("table_cell_align_right");
    EXPECT_GT(place_in_cell(), 0.9);
    step_back();
    EXPECT_NEAR(0.5, place_in_cell(), 0.05);
    EXPECT_EQ(in_model(), in_page());

    // One that has the same alignment as the cell follows it too: older documents have it in all the objects
    const CtNodeContent withOwn = content_of({{"1\n", "center"}, {"3", "right"}});
    set_page(page_with_cell(withOwn, "center"));
    _pWin->get_ct_actions()->curr_table_anchor = table();
    (void)enter_cell();
    run("table_cell_align_left");
    EXPECT_LT(place_in_cell(), 0.1);
    EXPECT_EQ("right", table()->to_widget_desc(1).richTableData[0][0].embeddedWidgets[1].getJustification());
    EXPECT_EQ(in_model(), in_page());
    step_back();
    EXPECT_NEAR(0.5, place_in_cell(), 0.05);
    EXPECT_EQ(alignments(page_with_cell(withOwn, "center")), in_page());
    EXPECT_EQ(in_model(), in_page());
}
