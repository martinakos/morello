/*
 * tests_document_model.cpp
 *
 * GTK-free unit tests for CtDocumentModel new mutation methods
 * (Milestone 1 of node-operation undo/redo).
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

#include "ct_document_model.h"
#include "ct_node_commands.h"
#include "ct_command.h"
#include "ct_text_commands.h"
#include "ct_widget_commands.h"
#include "gtest/gtest.h"
#include <algorithm>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

// ─── Test observer that records which callbacks were fired ────────────────────

struct ObserverLog : public CtDocumentObserver {
    struct Event { std::string type; int64_t id{0}; int64_t extra{0}; int pos{-1}; };
    std::vector<Event> events;

    void onNodeChanged(int64_t nodeId) override {
        events.push_back({"changed", nodeId, 0, -1});
    }
    void onNodeAdded(int64_t nodeId, int64_t parentId) override {
        events.push_back({"added", nodeId, parentId, -1});
    }
    void onNodeDeleted(int64_t nodeId) override {
        events.push_back({"deleted", nodeId, 0, -1});
    }
    void onNodeMoved(int64_t nodeId, int64_t newParentId, int newPos) override {
        events.push_back({"moved", nodeId, newParentId, newPos});
    }
    void onTreeStructureChanged() override {
        events.push_back({"structure", 0, 0, -1});
    }
    void onNodePropertiesChanged(int64_t nodeId, const CtNodeProps&, const CtNodeProps&) override {
        events.push_back({"props", nodeId, 0, -1});
    }

    bool hasType(const std::string& t) const {
        for (const auto& e : events) if (e.type == t) return true;
        return false;
    }
    int countType(const std::string& t) const {
        int n = 0;
        for (const auto& e : events) if (e.type == t) ++n;
        return n;
    }
    void clear() { events.clear(); }
};

// ─── Helper: build a 3-level tree (root → A → B → C) ─────────────────────────

static void build3LevelTree(CtDocumentModel& model)
{
    // root (id 0) is the virtual root created by CtDocumentModel
    auto a = model.createNode(1);
    a->setName("A");
    model.addNode(a, /*parentId=*/0, -1);

    auto b = model.createNode(2);
    b->setName("B");
    model.addNode(b, /*parentId=*/1, -1);

    auto c = model.createNode(3);
    c->setName("C");
    model.addNode(c, /*parentId=*/2, -1);
}

// ─── Test 1: removeNodeWithChildren fires bottom-up delete notifications ──────

TEST(CtDocumentModelTest, RemoveNodeWithChildren_Recursive)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    build3LevelTree(model);  // root → 1 → 2 → 3
    log.clear();

    bool ok = model.removeNodeWithChildren(/*nodeId=*/1);
    EXPECT_TRUE(ok);

    // All three nodes must be gone
    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));

    // Notifications: C deleted first, then B, then A (post-order)
    ASSERT_EQ(3, log.countType("deleted"));
    EXPECT_EQ(3, log.events[0].id);  // C
    EXPECT_EQ(2, log.events[1].id);  // B
    EXPECT_EQ(1, log.events[2].id);  // A
}

// ─── Test 2: snapshotSubtree + restoreSubtree preserves node ids ──────────────

TEST(CtDocumentModelTest, SnapshotAndRestoreSubtree_PreservesIds)
{
    CtDocumentModel model;
    build3LevelTree(model);  // root → 1 → 2 → 3

    SubtreeSnapshot snap = model.snapshotSubtree(1);

    // Remove the subtree
    model.removeNodeWithChildren(1);
    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));

    // Restore
    ObserverLog log;
    model.addObserver(&log);
    bool ok = model.restoreSubtree(snap);
    EXPECT_TRUE(ok);

    // All nodes back with original ids
    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_NE(nullptr, model.getNodeById(2));
    EXPECT_NE(nullptr, model.getNodeById(3));

    // Names preserved
    EXPECT_EQ(CtString("A"), model.getNodeById(1)->getName());
    EXPECT_EQ(CtString("B"), model.getNodeById(2)->getName());
    EXPECT_EQ(CtString("C"), model.getNodeById(3)->getName());

    // Added notifications fired (one per node)
    EXPECT_EQ(3, log.countType("added"));
}

// ─── Test 3: restoreSubtree preserves original tree positions ─────────────────

TEST(CtDocumentModelTest, RestoreSubtree_PreservesPosition)
{
    CtDocumentModel model;

    // root → [first(4), target(1 → 2 → 3), last(5)]
    auto first = model.createNode(4);
    first->setName("first");
    model.addNode(first, 0, -1);

    build3LevelTree(model);  // adds 1,2,3 after 4

    auto last = model.createNode(5);
    last->setName("last");
    model.addNode(last, 0, -1);

    // Snapshot the subtree rooted at 1 (position 1 among root's children)
    SubtreeSnapshot snap = model.snapshotSubtree(1);
    ASSERT_FALSE(snap.entries.empty());
    EXPECT_EQ(1, snap.entries.front().position);

    model.removeNodeWithChildren(1);

    // Restore — subtree should land back at position 1
    ASSERT_TRUE(model.restoreSubtree(snap));

    auto root = model.getNodeById(0);
    ASSERT_NE(nullptr, root);
    const auto& children = root->getChildren();
    ASSERT_EQ(3u, children.size());
    EXPECT_EQ(4, children[0]->getNodeId());
    EXPECT_EQ(1, children[1]->getNodeId());
    EXPECT_EQ(5, children[2]->getNodeId());
}

// ─── Test 5: moveNode at position -1 (append) vs explicit index ───────────────

TEST(CtDocumentModelTest, MoveNode_Sequencing)
{
    CtDocumentModel model;

    // root → [10, 11, 12]
    for (int64_t id : {10, 11, 12}) {
        auto n = model.createNode(id);
        model.addNode(n, 0, -1);
    }

    auto root = model.getNodeById(0);
    ASSERT_NE(nullptr, root);
    ASSERT_EQ(3u, root->getChildren().size());

    // Move 12 to position 0 (front)
    EXPECT_TRUE(model.moveNode(12, 0, 0));
    EXPECT_EQ(12, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(10, root->getChildren()[1]->getNodeId());
    EXPECT_EQ(11, root->getChildren()[2]->getNodeId());

    // Move 10 to position -1 (append)
    EXPECT_TRUE(model.moveNode(10, 0, -1));
    EXPECT_EQ(12, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(11, root->getChildren()[1]->getNodeId());
    EXPECT_EQ(10, root->getChildren()[2]->getNodeId());
}

// ─── Helpers shared by command tests ─────────────────────────────────────────

static CtNodeProps makeProps(const std::string& name)
{
    CtNodeProps p;
    p.name = name;
    return p;
}

// ─── EditNodePropertiesCommand ────────────────────────────────────────────────

TEST(NodeCommandsTest, EditNodePropsCmd_ExecuteAppliesNewProps)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    auto node = model.createNode(1);
    node->setName("old");
    node->setBold(false);
    model.addNode(node, 0, -1);
    log.clear();

    CtNodeProps oldProps = node->captureProps();
    CtNodeProps newProps = oldProps;
    newProps.name = "new";
    newProps.isBold = true;

    EditNodePropertiesCommand cmd(&model, 1, oldProps, newProps);
    cmd.execute();

    EXPECT_EQ(CtString("new"), model.getNodeById(1)->getName());
    EXPECT_TRUE(model.getNodeById(1)->isBold());
    EXPECT_EQ(1, log.countType("props"));
    EXPECT_EQ(0, log.countType("changed"));
}

TEST(NodeCommandsTest, EditNodePropsCmd_UndoRestoresOldProps)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    auto node = model.createNode(1);
    node->setName("old");
    model.addNode(node, 0, -1);
    log.clear();

    CtNodeProps oldProps = node->captureProps();
    CtNodeProps newProps = oldProps;
    newProps.name = "new";

    EditNodePropertiesCommand cmd(&model, 1, oldProps, newProps);
    cmd.execute();
    log.clear();
    cmd.undo();

    EXPECT_EQ(CtString("old"), model.getNodeById(1)->getName());
    EXPECT_EQ(1, log.countType("props"));
}

TEST(NodeCommandsTest, EditNodePropsCmd_RedoReappliesNewProps)
{
    CtDocumentModel model;
    auto node = model.createNode(1);
    node->setName("orig");
    model.addNode(node, 0, -1);

    CtNodeProps old = node->captureProps();
    CtNodeProps updated = old;
    updated.name = "changed";

    EditNodePropertiesCommand cmd(&model, 1, old, updated);
    cmd.execute();
    cmd.undo();
    EXPECT_EQ(CtString("orig"), model.getNodeById(1)->getName());
    cmd.redo();
    EXPECT_EQ(CtString("changed"), model.getNodeById(1)->getName());
}

// ─── AddNodeCommand ───────────────────────────────────────────────────────────

TEST(NodeCommandsTest, AddNodeCmd_ExecuteCreatesNodeAtCorrectPosition)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    // Pre-populate root with nodes 1 and 3
    model.addNode(model.createNode(1), 0, -1);
    model.addNode(model.createNode(3), 0, -1);
    log.clear();

    // Insert node 2 at position 1 (between 1 and 3)
    AddNodeCommand cmd(&model, 2, 0, 1, makeProps("middle"), CtNodeContent{});
    cmd.execute();

    auto root = model.getNodeById(0);
    ASSERT_EQ(3u, root->getChildren().size());
    EXPECT_EQ(1, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(2, root->getChildren()[1]->getNodeId());
    EXPECT_EQ(3, root->getChildren()[2]->getNodeId());
    EXPECT_EQ(CtString("middle"), model.getNodeById(2)->getName());
    EXPECT_EQ(1, log.countType("added"));
    EXPECT_EQ(2, log.events.back().id);
}

TEST(NodeCommandsTest, AddNodeCmd_UndoRemovesNode)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    AddNodeCommand cmd(&model, 10, 0, -1, makeProps("to-remove"), CtNodeContent{});
    cmd.execute();
    log.clear();

    cmd.undo();

    EXPECT_EQ(nullptr, model.getNodeById(10));
    EXPECT_EQ(0u, model.getNodeById(0)->getChildren().size());
    EXPECT_EQ(1, log.countType("deleted"));
}

TEST(NodeCommandsTest, AddNodeCmd_RedoReAddsNode)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    AddNodeCommand cmd(&model, 10, 0, -1, makeProps("redoable"), CtNodeContent{});
    cmd.execute();
    cmd.undo();
    ASSERT_EQ(nullptr, model.getNodeById(10));
    log.clear();

    cmd.redo();

    ASSERT_NE(nullptr, model.getNodeById(10));
    EXPECT_EQ(CtString("redoable"), model.getNodeById(10)->getName());
    EXPECT_EQ(1, log.countType("added"));
}

TEST(NodeCommandsTest, AddNodeCmd_PreservesNodeProps)
{
    CtDocumentModel model;

    CtNodeProps props = makeProps("rich");
    props.isBold = true;
    props.tags = "tag1 tag2";

    AddNodeCommand cmd(&model, 5, 0, -1, props, CtNodeContent{});
    cmd.execute();

    auto n = model.getNodeById(5);
    ASSERT_NE(nullptr, n);
    EXPECT_TRUE(n->isBold());
    EXPECT_EQ(CtString("tag1 tag2"), n->getTags());
}

// ─── Per-node line wrap property ──────────────────────────────────────────────

TEST(NodeLineWrapTest, DefaultsToNotWrapping)
{
    CtNodeProps p;
    EXPECT_FALSE(p.lineWrap);

    CtDocumentModel model;
    auto node = model.createNode(1);
    EXPECT_FALSE(node->isLineWrap());
}

TEST(NodeLineWrapTest, CapturePropsRoundTrip)
{
    CtDocumentModel model;
    auto node = model.createNode(1);
    node->setLineWrap(true);

    CtNodeProps p = node->captureProps();
    EXPECT_TRUE(p.lineWrap);

    auto other = model.createNode(2);
    other->applyProps(p);
    EXPECT_TRUE(other->isLineWrap());
}

TEST(NodeLineWrapTest, EditNodePropsCmd_TogglesLineWrap)
{
    CtDocumentModel model;
    auto node = model.createNode(1);
    model.addNode(node, 0, -1);

    CtNodeProps oldProps = node->captureProps();
    ASSERT_FALSE(oldProps.lineWrap);
    CtNodeProps newProps = oldProps;
    newProps.lineWrap = true;

    EditNodePropertiesCommand cmd(&model, 1, oldProps, newProps);
    cmd.execute();
    EXPECT_TRUE(model.getNodeById(1)->isLineWrap());

    cmd.undo();
    EXPECT_FALSE(model.getNodeById(1)->isLineWrap());

    cmd.redo();
    EXPECT_TRUE(model.getNodeById(1)->isLineWrap());
}

TEST(NodeLineWrapTest, AddNodeCmd_PreservesLineWrap)
{
    CtDocumentModel model;

    CtNodeProps props = makeProps("wrapped");
    props.lineWrap = true;

    AddNodeCommand cmd(&model, 7, 0, -1, props, CtNodeContent{});
    cmd.execute();

    auto n = model.getNodeById(7);
    ASSERT_NE(nullptr, n);
    EXPECT_TRUE(n->isLineWrap());
}

// ─── DeleteNodeCommand ────────────────────────────────────────────────────────

TEST(NodeCommandsTest, DeleteNodeCmd_ExecuteRemovesSubtree)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);
    build3LevelTree(model);  // root → 1(A) → 2(B) → 3(C)
    log.clear();

    SubtreeSnapshot snap = model.snapshotSubtree(1);
    DeleteNodeCommand cmd(&model, nullptr, snap, {}, {}, 0, -1);
    cmd.execute();

    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));
    // Bottom-up delete notifications: C, B, A
    ASSERT_EQ(3, log.countType("deleted"));
    EXPECT_EQ(3, log.events[0].id);
    EXPECT_EQ(2, log.events[1].id);
    EXPECT_EQ(1, log.events[2].id);
}

TEST(NodeCommandsTest, DeleteNodeCmd_UndoRestoresSubtreeWithOriginalIds)
{
    CtDocumentModel model;
    build3LevelTree(model);

    SubtreeSnapshot snap = model.snapshotSubtree(1);
    DeleteNodeCommand cmd(&model, nullptr, snap, {}, {}, 0, -1);
    cmd.execute();
    cmd.undo();

    ASSERT_NE(nullptr, model.getNodeById(1));
    ASSERT_NE(nullptr, model.getNodeById(2));
    ASSERT_NE(nullptr, model.getNodeById(3));
    EXPECT_EQ(CtString("A"), model.getNodeById(1)->getName());
    EXPECT_EQ(CtString("B"), model.getNodeById(2)->getName());
    EXPECT_EQ(CtString("C"), model.getNodeById(3)->getName());

    // Tree structure: root → 1 → 2 → 3
    EXPECT_EQ(1, model.getNodeById(0)->getChildren().size());
    EXPECT_EQ(1, model.getNodeById(1)->getChildren().size());
    EXPECT_EQ(1, model.getNodeById(2)->getChildren().size());
}

TEST(NodeCommandsTest, DeleteNodeCmd_UndoRestoresPosition)
{
    CtDocumentModel model;
    // root → [first(4), target(1 → 2 → 3), last(5)]
    model.addNode(model.createNode(4), 0, -1);
    build3LevelTree(model);
    model.addNode(model.createNode(5), 0, -1);

    SubtreeSnapshot snap = model.snapshotSubtree(1);
    DeleteNodeCommand cmd(&model, nullptr, snap, {}, {}, 0, -1);
    cmd.execute();
    cmd.undo();

    auto root = model.getNodeById(0);
    ASSERT_EQ(3u, root->getChildren().size());
    EXPECT_EQ(4, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(1, root->getChildren()[1]->getNodeId());  // restored at original position
    EXPECT_EQ(5, root->getChildren()[2]->getNodeId());
}

TEST(NodeCommandsTest, DeleteNodeCmd_RedoRemovesSubtreeAgain)
{
    CtDocumentModel model;
    build3LevelTree(model);

    SubtreeSnapshot snap = model.snapshotSubtree(1);
    DeleteNodeCommand cmd(&model, nullptr, snap, {}, {}, 0, -1);
    cmd.execute();
    cmd.undo();
    ASSERT_NE(nullptr, model.getNodeById(1));

    cmd.redo();

    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));
}

// ─── MoveNodeCommand ──────────────────────────────────────────────────────────

// The nodes are not the ones that the command has left: nothing is changed, and the command stays on the list
TEST(NodeCommandsTest, NodeCommandsOfAnotherTreeChangeNothing)
{
    CtDocumentModel model;
    build3LevelTree(model); // root → 1 → 2 → 3
    CtCommandManager manager;
    CtNodeContent content;
    content.append("text");
    ASSERT_TRUE(manager.executeCommand(std::make_unique<AddNodeCommand>(&model, 4, 1, 0, CtNodeProps{}, CtNodeContent{})));
    const auto f_expect = [&](const bool isUndo) {
        ObserverLog log;
        model.addObserver(&log);
        const size_t numUndo = manager.undoStackSize(), numRedo = manager.redoStackSize();
        EXPECT_FALSE(isUndo ? manager.undo() : manager.redo());
        EXPECT_TRUE(log.events.empty());
        EXPECT_EQ(numUndo, manager.undoStackSize());
        EXPECT_EQ(numRedo, manager.redoStackSize());
        model.removeObserver(&log);
    };
    // Another node is below the new one
    ASSERT_TRUE(model.moveNode(3, 4, 0));
    f_expect(true);
    ASSERT_TRUE(model.moveNode(3, 2, 0));
    // What was written without a step is not lost
    model.getNodeById(4)->setContent(content);
    ASSERT_TRUE(manager.undo());
    ASSERT_TRUE(model.removeNode(1));
    f_expect(false); // no parent
    build3LevelTree(model);
    ASSERT_TRUE(manager.redo());
    EXPECT_EQ("text", model.getNodeById(4)->getContent().getText().raw());

    ASSERT_TRUE(manager.executeCommand(std::make_unique<MoveNodeCommand>(&model, 4, 1, 0, 0, 0)));
    ASSERT_TRUE(model.moveNode(4, 3, 0));
    f_expect(true); // it is in another place
    ASSERT_TRUE(model.moveNode(4, 0, 0));
    ASSERT_TRUE(model.moveNode(1, 4, 0));
    f_expect(true); // below itself
    ASSERT_TRUE(model.moveNode(1, 0, 1));
    ASSERT_TRUE(manager.undo());
    EXPECT_EQ(1, model.getNodeById(4)->getParent()->getNodeId());
}

// The area 2 locks. Only the pages 1 and 5 are outside of it
TEST(NodeCommandsTest, CommandManager_ForgetArea)
{
    const auto pModel = std::make_shared<CtDocumentModel>();
    CtDocumentModel& model = *pModel;
    build3LevelTree(model); // root → 1 → 2 → 3
    model.addNode(model.createNode(5), 0, -1);
    CtCommandManager manager;
    const auto f_edit = [&](const int64_t nodeId, const char* text) {
        const CtNodeContent before = model.getNodeById(nodeId)->getContent();
        CtNodeContent after = before;
        after.insertText(0, text, {});
        return std::make_unique<TextEditCommand>(pModel, nodeId, before, after, 0, 0, text);
    };
    const auto f_text = [&](const int64_t nodeId) { return model.getNodeById(nodeId)->getContent().getText().raw(); };
    ASSERT_TRUE(manager.executeCommand(f_edit(5, "plain ")));
    ASSERT_TRUE(manager.executeCommand(f_edit(3, "secret ")));
    auto compound = std::make_unique<CompoundCommand>("Import secret");
    compound->setDescriptionOfAPart("Import");
    compound->setNodeId(3);
    compound->addCommand(f_edit(1, "one "));
    compound->addCommand(f_edit(3, "secret2 "));
    ASSERT_TRUE(manager.executeCommand(std::move(compound)));
    ASSERT_TRUE(manager.executeCommand(std::make_unique<DeleteNodeCommand>(&model, nullptr, model.snapshotSubtree(1), std::vector<int64_t>{1, 3},
                                                                           std::vector<int64_t>{}, 0, -1)));
    manager.forgetArea(2, {{5, 0}});
    EXPECT_EQ((std::vector<std::string>{"[1] Delete node", "[1] Import", "[5] plain "}), manager.getUndoStackDescriptions());
    ASSERT_TRUE(manager.undo());
    EXPECT_EQ("one ", f_text(1));
    ASSERT_TRUE(model.getNodeById(2));
    EXPECT_EQ("", f_text(2));
    EXPECT_FALSE(model.getNodeById(3));
    ASSERT_TRUE(manager.undo());
    ASSERT_TRUE(manager.undo());
    EXPECT_EQ("", f_text(1));
    EXPECT_EQ("", f_text(5));
    EXPECT_FALSE(manager.canUndo());
    // and what can be redone
    manager.forgetArea(1, {{1, 0}, {2, 1}, {5, 0}});
    EXPECT_EQ((std::vector<std::string>{"[5] plain ", "[1] Delete node"}), manager.getRedoStackDescriptions());
    manager.redo(2);
    EXPECT_EQ("plain ", f_text(5));
    EXPECT_FALSE(model.getNodeById(1));
}

namespace {

CtDocumentModel::ChildrenOrder order_of(const CtDocumentModel& model, const int64_t parentId = 0)
{
    CtDocumentModel::ChildrenOrder ret;
    for (const auto& pChild : model.getNodeById(parentId)->getChildren()) {
        ret[parentId].push_back(pChild->getNodeId());
        ret.merge(order_of(model, pChild->getNodeId()));
    }
    return ret;
}

// As the lock of an area does it: its steps are dropped, and then the nodes below its root go
void lock_area_of(CtDocumentModel& model, CtCommandManager& manager, const int64_t areaId)
{
    std::vector<std::pair<int64_t, int64_t>> tree;
    std::function<void(const CtNodeModel&)> f_add = [&](const CtNodeModel& parent) {
        for (const auto& pChild : parent.getChildren()) {
            tree.emplace_back(pChild->getNodeId(), parent.getNodeId());
            f_add(*pChild);
        }
    };
    f_add(*model.getNodeById(0));
    manager.forgetArea(areaId, tree);
    while (not model.getNodeById(areaId)->getChildren().empty()) model.removeNodeWithChildren(model.getNodeById(areaId)->getChildren().front()->getNodeId());
}

std::unique_ptr<CtCommand> new_move(CtDocumentModel& model, const int64_t nodeId, const int64_t newParentId, const int newPosition)
{
    const auto& siblings = model.getNodeById(nodeId)->getParent()->getChildren();
    int oldPosition{0};
    while (siblings[static_cast<size_t>(oldPosition)]->getNodeId() != nodeId) ++oldPosition;
    return std::make_unique<MoveNodeCommand>(&model, nodeId, model.getNodeById(nodeId)->getParent()->getNodeId(), oldPosition, newParentId, newPosition);
}

} // anonymous namespace

// The nodes 1, 2, 3 and the area 9 with the page 5. The page goes out of the area to the top, and the lock drops this step
TEST(NodeCommandsTest, ForgetArea_OrderOfTheNodes)
{
    for (const bool isSorted : {false, true}) {
        CtDocumentModel model;
        CtCommandManager manager;
        for (const int64_t id : {1, 2, 3, 9}) model.addNode(model.createNode(id), 0, -1);
        model.addNode(model.createNode(5), 9, -1);
        if (isSorted) {
            ASSERT_TRUE(manager.executeCommand(std::make_unique<SortNodesCommand>(&model, 0, CtDocumentModel::ChildrenOrder{{0, {1, 2, 3, 9}}},
                                                                                  CtDocumentModel::ChildrenOrder{{0, {3, 1, 2, 9}}})));
        }
        else ASSERT_TRUE(manager.executeCommand(new_move(model, 3, 0, 0)));
        ASSERT_TRUE(manager.executeCommand(new_move(model, 5, 0, 0)));
        lock_area_of(model, manager, 9);
        const CtDocumentModel::ChildrenOrder locked{{0, {5, 3, 1, 2, 9}}}, undone{{0, {5, 1, 2, 3, 9}}};
        EXPECT_EQ(locked, order_of(model)) << isSorted;
        ASSERT_EQ(1u, manager.getUndoStackDescriptions().size());
        for (int i = 0; i < 2; ++i) {
            ASSERT_TRUE(manager.undo());
            EXPECT_EQ(undone, order_of(model)) << isSorted;
            ASSERT_TRUE(manager.redo());
            EXPECT_EQ(locked, order_of(model)) << isSorted;
        }
    }
}

// Any steps, some undone, and a lock. The nodes that no dropped step has put somewhere are in the order of before
TEST(NodeCommandsTest, ForgetArea_OrderAfterAnySteps)
{
    const int64_t areaId{1};
    size_t numKept{0u}, numDropped{0u};
    for (unsigned seed = 1u; seed <= 3000u; ++seed) {
        std::mt19937 engine{seed};
        const auto f_random = [&engine](const size_t count) { return static_cast<size_t>(engine() % static_cast<unsigned>(count)); };
        CtDocumentModel model;
        CtCommandManager manager;
        for (int64_t id = 1; id <= 12; ++id) model.addNode(model.createNode(id), id <= 7 ? 0 : id <= 10 ? areaId : 2, -1);
        int64_t lastId{12};
        const auto f_nodes = [&]() {
            std::vector<int64_t> ids;
            for (const auto& [parentId, children] : order_of(model)) ids.insert(ids.end(), children.begin(), children.end());
            return ids;
        };
        const auto f_is_below = [&](const int64_t nodeId, const int64_t topId) {
            for (const CtNodeModel* pNode = model.getNodeById(nodeId).get(); pNode; pNode = pNode->getParent()) if (pNode->getNodeId() == topId) return true;
            return false;
        };
        const auto f_position = [&](const int64_t parentId) { return static_cast<int>(f_random(model.getNodeById(parentId)->getChildren().size() + 2u)) - 1; };
        const CtDocumentModel::ChildrenOrder first = order_of(model);
        std::set<int64_t> wereInArea; // the lock forgets how the nodes below them were sorted then
        for (int i = 0; i < 14; ++i) {
            const std::vector<int64_t> ids = f_nodes();
            for (const int64_t id : ids) if (f_is_below(id, areaId)) wereInArea.insert(id);
            const int64_t nodeId = ids[f_random(ids.size())];
            const int64_t parentId = 0u == f_random(3u) ? 0 : ids[f_random(ids.size())];
            switch (f_random(6u)) {
                case 0:
                    ++lastId;
                    ASSERT_TRUE(manager.executeCommand(std::make_unique<AddNodeCommand>(&model, lastId, parentId, f_position(parentId), CtNodeProps{}, CtNodeContent{})));
                    break;
                case 1:
                    if (f_is_below(areaId, nodeId)) break;
                    ASSERT_TRUE(manager.executeCommand(std::make_unique<DeleteNodeCommand>(&model, nullptr, model.snapshotSubtree(nodeId), std::vector<int64_t>{},
                                                                                           std::vector<int64_t>{}, 0, -1)));
                    break;
                case 2: {
                    CtDocumentModel::ChildrenOrder oldOrder = order_of(model), newOrder;
                    if (0u != f_random(2u)) oldOrder = {*oldOrder.begin()};
                    newOrder = oldOrder;
                    for (auto& [id, children] : newOrder) std::shuffle(children.begin(), children.end(), engine);
                    ASSERT_TRUE(manager.executeCommand(std::make_unique<SortNodesCommand>(&model, 0, oldOrder, newOrder)));
                    break;
                }
                default:
                    if (not f_is_below(parentId, nodeId)) { ASSERT_TRUE(manager.executeCommand(new_move(model, nodeId, parentId, f_position(parentId)))); }
            }
        }
        // All steps are on the list of the undo, or some on the one of the redo
        const size_t numAll = manager.getUndoStackDescriptions().size();
        const CtDocumentModel::ChildrenOrder last = order_of(model);
        const size_t numUndone = f_random(2u) * f_random(numAll + 1u);
        for (size_t i = 0u; i < numUndone; ++i) ASSERT_TRUE(manager.undo());

        const auto f_steps = [&]() {
            std::vector<std::string> steps = manager.getUndoStackDescriptions();
            for (const std::string& step : manager.getRedoStackDescriptions()) steps.push_back(step);
            return steps;
        };
        const std::vector<std::string> stepsBefore = f_steps();
        lock_area_of(model, manager, areaId);
        const std::vector<std::string> stepsAfter = f_steps();
        numKept += stepsAfter.size();
        numDropped += stepsBefore.size() - stepsAfter.size();
        std::set<int64_t> droppedIds;
        bool isDeletionDropped{false};
        for (const std::string& step : stepsBefore) {
            if (std::count(stepsBefore.begin(), stepsBefore.end(), step) == std::count(stepsAfter.begin(), stepsAfter.end(), step)) continue;
            droppedIds.insert(std::stoll(step.substr(1)));
            isDeletionDropped = isDeletionDropped or std::string::npos != step.find("Delete node");
        }

        const auto f_expect_order = [&](const CtDocumentModel::ChildrenOrder& expected) {
            if (isDeletionDropped) return; // it can have had nodes below it too
            const CtDocumentModel::ChildrenOrder found = order_of(model);
            for (const auto& [parentId, children] : expected) {
                const auto it = found.find(parentId);
                if (found.end() == it or 0u != wereInArea.count(parentId)) continue;
                const auto f_common = [&](const std::vector<int64_t>& ids, const std::vector<int64_t>& others) {
                    std::vector<int64_t> ret;
                    for (const int64_t id : ids) if (0u == droppedIds.count(id) and others.end() != std::find(others.begin(), others.end(), id)) ret.push_back(id);
                    return ret;
                };
                EXPECT_EQ(f_common(children, it->second), f_common(it->second, children)) << "seed " << seed << ", below " << parentId;
            }
        };
        // Back to the first step, to the last one and back: the same each time
        std::map<size_t, CtDocumentModel::ChildrenOrder> walked;
        const auto f_walk = [&](const bool isUndo) {
            for (;;) {
                const size_t num = manager.getUndoStackDescriptions().size();
                const auto [it, isNew] = walked.emplace(num, order_of(model));
                if (not isNew) { ASSERT_EQ(it->second, order_of(model)) << "seed " << seed << " step " << num; }
                if (not (isUndo ? manager.canUndo() : manager.canRedo())) return;
                ASSERT_TRUE(isUndo ? manager.undo() : manager.redo()) << "seed " << seed;
            }
        };
        f_walk(true);
        f_expect_order(first);
        f_walk(false);
        f_expect_order(last);
        f_walk(true);
        if (HasFailure()) return;
    }
    EXPECT_GT(numKept, 1000u);
    EXPECT_GT(numDropped, 1000u);
}

TEST(NodeCommandsTest, MoveNodeCmd_ExecuteReordersWithinParent)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);
    for (int64_t id : {1, 2, 3}) model.addNode(model.createNode(id), 0, -1);
    log.clear();

    // Move node 3 from position 2 to position 0
    MoveNodeCommand cmd(&model, 3, 0, 2, 0, 0);
    cmd.execute();

    auto root = model.getNodeById(0);
    EXPECT_EQ(3, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(1, root->getChildren()[1]->getNodeId());
    EXPECT_EQ(2, root->getChildren()[2]->getNodeId());
    EXPECT_EQ(1, log.countType("moved"));
}

TEST(NodeCommandsTest, MoveNodeCmd_UndoRestoresOriginalOrder)
{
    CtDocumentModel model;
    for (int64_t id : {1, 2, 3}) model.addNode(model.createNode(id), 0, -1);

    MoveNodeCommand cmd(&model, 3, 0, 2, 0, 0);
    cmd.execute();
    cmd.undo();

    auto root = model.getNodeById(0);
    EXPECT_EQ(1, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(2, root->getChildren()[1]->getNodeId());
    EXPECT_EQ(3, root->getChildren()[2]->getNodeId());
}

TEST(NodeCommandsTest, MoveNodeCmd_ExecuteReparentsNode)
{
    CtDocumentModel model;
    // root → [parent(1), orphan(2)]
    model.addNode(model.createNode(1), 0, -1);
    model.addNode(model.createNode(2), 0, -1);

    // Move node 2 under node 1
    MoveNodeCommand cmd(&model, 2, 0, 1, 1, 0);
    cmd.execute();

    ASSERT_EQ(1u, model.getNodeById(1)->getChildren().size());
    EXPECT_EQ(2, model.getNodeById(1)->getChildren()[0]->getNodeId());
    EXPECT_EQ(1u, model.getNodeById(0)->getChildren().size());
}

TEST(NodeCommandsTest, MoveNodeCmd_UndoReversesReparent)
{
    CtDocumentModel model;
    model.addNode(model.createNode(1), 0, -1);
    model.addNode(model.createNode(2), 0, -1);

    MoveNodeCommand cmd(&model, 2, 0, 1, 1, 0);
    cmd.execute();
    cmd.undo();

    EXPECT_EQ(0u, model.getNodeById(1)->getChildren().size());
    EXPECT_EQ(2u, model.getNodeById(0)->getChildren().size());
    EXPECT_EQ(2, model.getNodeById(0)->getChildren()[1]->getNodeId());
}

TEST(NodeCommandsTest, MoveNodeCmd_RedoReappliesMove)
{
    CtDocumentModel model;
    for (int64_t id : {1, 2, 3}) model.addNode(model.createNode(id), 0, -1);

    MoveNodeCommand cmd(&model, 1, 0, 0, 0, 2);
    cmd.execute();
    cmd.undo();
    cmd.redo();

    auto root = model.getNodeById(0);
    // After redo, node 1 should be back at position 2 (tail)
    EXPECT_EQ(2, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(3, root->getChildren()[1]->getNodeId());
    EXPECT_EQ(1, root->getChildren()[2]->getNodeId());
}

// ─── CompoundCommand ──────────────────────────────────────────────────────────

TEST(NodeCommandsTest, CompoundCommand_ExecutesAllSubcommands)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    auto compound = std::make_unique<CompoundCommand>("batch add");
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 1, 0, -1, makeProps("A"), CtNodeContent{}));
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 2, 0, -1, makeProps("B"), CtNodeContent{}));
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 3, 0, -1, makeProps("C"), CtNodeContent{}));
    compound->execute();

    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_NE(nullptr, model.getNodeById(2));
    EXPECT_NE(nullptr, model.getNodeById(3));
    EXPECT_EQ(3, log.countType("added"));
}

TEST(NodeCommandsTest, CompoundCommand_UndoReversesAllInReverseOrder)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    auto compound = std::make_unique<CompoundCommand>("batch add");
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 1, 0, -1, makeProps("A"), CtNodeContent{}));
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 2, 1, -1, makeProps("B"), CtNodeContent{}));
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 3, 2, -1, makeProps("C"), CtNodeContent{}));
    compound->execute();
    log.clear();

    compound->undo();

    // Undo fires in reverse order: 3 deleted first, then 2, then 1
    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));
    ASSERT_EQ(3, log.countType("deleted"));
    EXPECT_EQ(3, log.events[0].id);
    EXPECT_EQ(2, log.events[1].id);
    EXPECT_EQ(1, log.events[2].id);
}

TEST(NodeCommandsTest, CompoundCommand_RedoReappliesAll)
{
    CtDocumentModel model;

    auto compound = std::make_unique<CompoundCommand>("batch");
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 1, 0, -1, makeProps("A"), CtNodeContent{}));
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 2, 0, -1, makeProps("B"), CtNodeContent{}));
    compound->execute();
    compound->undo();
    compound->redo();

    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_NE(nullptr, model.getNodeById(2));
}

// ─── Undo and redo in a text that is not the one of the command ───────────────

namespace {

// A page with a table of one cell between two texts: "Dear Ann. ", the table, "one two "
std::shared_ptr<CtDocumentModel> make_page()
{
    auto pModel = std::make_shared<CtDocumentModel>();
    const auto pNode = pModel->createNode(1);
    CtWidgetDesc table;
    table.type = CtAnchWidgType::TableRich;
    CtCellContent cell;
    cell.textSpans.emplace_back("cell");
    table.richTableData = {{cell}};
    pNode->getContent().append("Dear Ann. ");
    pNode->getContent().append(table);
    pNode->getContent().append("one two ");
    pModel->addNode(pNode, 0, -1);
    return pModel;
}

using MakeCommand = std::function<std::unique_ptr<CtCommand>(const std::shared_ptr<CtDocumentModel>&)>;

std::vector<std::pair<const char*, MakeCommand>> text_commands()
{
    using Model = std::shared_ptr<CtDocumentModel>;
    return {
        {"insert", [](const Model& pModel) { return std::make_unique<InsertTextCommand>(pModel, 1, 12, "XYZ", std::map<std::string, std::string>{}); }},
        {"delete", [](const Model& pModel) { return std::make_unique<DeleteRangeCommand>(pModel, 1, 8, 6); }},
        {"format", [](const Model& pModel) { return std::make_unique<ApplyFormatCommand>(pModel, 1, 11, 3, "weight", "heavy"); }},
        {"remove format", [](const Model& pModel) { return std::make_unique<RemoveFormatCommand>(pModel, 1, 11, 3, "weight"); }},
        {"content", [](const Model& pModel) {
            CtNodeContent after = pModel->getNodeById(1)->getContent();
            after.append("more");
            return std::make_unique<TextEditCommand>(pModel, 1, pModel->getNodeById(1)->getContent(), after);
        }},
        {"insert object", [](const Model& pModel) {
            CtWidgetDesc line;
            line.type = CtAnchWidgType::HorizLine;
            return std::make_unique<InsertWidgetDeltaCommand>(pModel, 1, 13, line, "line");
        }},
        {"change object", [](const Model& pModel) {
            const CtWidgetDesc before = pModel->getNodeById(1)->getContent().getWidgetDescAt(10);
            CtWidgetDesc after = before;
            after.setProperty("col_max", "50");
            return std::make_unique<ModifyWidgetDeltaCommand>(pModel, 1, 10, before, after, "width");
        }},
        {"cell", [](const Model& pModel) {
            const CtCellContent before = pModel->getNodeById(1)->getContent().getWidgetDescAt(10).richTableData[0][0];
            CtCellContent after;
            after.textSpans.emplace_back("other");
            return std::make_unique<EditRichCellCommand>(pModel, nullptr, 1, 10, 0, 0, before, after);
        }},
    };
}

} // namespace

TEST(NodeCommandsTest, TextCommandsUndoAndRedo)
{
    for (const auto& [name, f_make] : text_commands()) {
        SCOPED_TRACE(name);
        const auto pModel = make_page();
        CtNodeContent& content = pModel->getNodeById(1)->getContent();
        const CtNodeContent before = content;
        const auto pCommand = f_make(pModel);
        pCommand->execute();
        const CtNodeContent after = content;
        for (int i = 0; i < 2; ++i) {
            pCommand->undo();
            EXPECT_EQ(before.getText(), content.getText());
            pCommand->redo();
            EXPECT_EQ(after.toXml(), content.toXml());
        }
    }
}

// Three letters more before the place, or in the place
TEST(NodeCommandsTest, TextCommandsOfAnotherTextChangeNothing)
{
    for (const auto& [name, f_make] : text_commands()) {
        for (const int offset : {2, 9}) {
            for (const bool isUndo : {true, false}) {
                SCOPED_TRACE(std::string{name} + (isUndo ? ", undo, " : ", redo, ") + std::to_string(offset));
                const auto pModel = make_page();
                CtCommandManager manager;
                ASSERT_TRUE(manager.executeCommand(f_make(pModel)));
                if (not isUndo) { ASSERT_TRUE(manager.undo()); }
                CtNodeContent& content = pModel->getNodeById(1)->getContent();
                content.insertText(std::min(offset, static_cast<int>(content.length())), "123", {});
                const CtString before = content.toXml();
                EXPECT_FALSE(isUndo ? manager.undo() : manager.redo());
                EXPECT_EQ(before, content.toXml());
                EXPECT_FALSE(manager.canUndo());
                EXPECT_FALSE(manager.canRedo());
            }
        }
    }
}

// What was written in the cell without a step stays
TEST(NodeCommandsTest, UndoOfACellWithAnotherTextChangesNothing)
{
    const auto pModel = make_page();
    CtCommandManager manager;
    ASSERT_TRUE(manager.executeCommand(text_commands().back().second(pModel)));
    CtCellContent cell;
    cell.textSpans.emplace_back("other and more");
    CtNodeContent& content = pModel->getNodeById(1)->getContent();
    ASSERT_TRUE(content.setWidgetRichTableCell(10, 0, 0, cell));
    EXPECT_FALSE(manager.undo());
    EXPECT_EQ("other and more", content.getWidgetDescAt(10).richTableData[0][0].getPlainText().raw());
}

// The parts that were already done go back
TEST(NodeCommandsTest, CompoundCommand_NothingIsHalfUndoneOrRedone)
{
    for (const bool isUndo : {true, false}) {
        SCOPED_TRACE(isUndo ? "undo" : "redo");
        const auto pModel = make_page();
        const std::map<std::string, std::string> none;
        CtNodeContent& content = pModel->getNodeById(1)->getContent();
        CtCommandManager manager;
        auto pCompound = std::make_unique<CompoundCommand>("three parts");
        pCompound->setDocumentModel(pModel);
        for (const int offset : {0, 10, static_cast<int>(content.length()) + 2}) {
            pCompound->addCommand(std::make_unique<InsertTextCommand>(pModel, 1, offset, "x", none));
        }
        ASSERT_TRUE(manager.executeCommand(std::move(pCompound)));
        if (not isUndo) { ASSERT_TRUE(manager.undo()); }
        // the first part and the last one are far from this place
        content.insertText(9, "1", none);
        content.deleteRange(11, 1);
        const CtString before = content.toXml();
        EXPECT_FALSE(isUndo ? manager.undo() : manager.redo());
        EXPECT_EQ(before, content.toXml());
    }
}

TEST(NodeContentTest, TextOfAPart)
{
    const CtNodeContent content = make_page()->getNodeById(1)->getContent();
    const CtString all = content.getText();
    const int length = static_cast<int>(all.size());
    for (int start = 0; start <= length; ++start) {
        for (int end = start; end <= length + 3; ++end) {
            EXPECT_EQ(all.substr(static_cast<size_t>(start), static_cast<size_t>(end - start)), content.getText(start, end)) << start << " " << end;
        }
    }
}

// ─── CtCommandManager ─────────────────────────────────────────────────────────

TEST(NodeCommandsTest, CommandManager_InitialStateEmpty)
{
    CtCommandManager mgr;
    EXPECT_FALSE(mgr.canUndo());
    EXPECT_FALSE(mgr.canRedo());
}

TEST(NodeCommandsTest, CommandManager_UndoRedoStackTransitions)
{
    CtDocumentModel model;
    CtCommandManager mgr;

    mgr.executeCommand(std::make_unique<AddNodeCommand>(&model, 1, 0, -1, makeProps("N"), CtNodeContent{}));
    EXPECT_TRUE(mgr.canUndo());
    EXPECT_FALSE(mgr.canRedo());
    ASSERT_NE(nullptr, model.getNodeById(1));

    mgr.undo();
    EXPECT_FALSE(mgr.canUndo());
    EXPECT_TRUE(mgr.canRedo());
    EXPECT_EQ(nullptr, model.getNodeById(1));

    mgr.redo();
    EXPECT_TRUE(mgr.canUndo());
    EXPECT_FALSE(mgr.canRedo());
    ASSERT_NE(nullptr, model.getNodeById(1));
}

TEST(NodeCommandsTest, CommandManager_NewCommandClearsRedoStack)
{
    CtDocumentModel model;
    CtCommandManager mgr;

    mgr.executeCommand(std::make_unique<AddNodeCommand>(&model, 1, 0, -1, makeProps("N1"), CtNodeContent{}));
    mgr.executeCommand(std::make_unique<AddNodeCommand>(&model, 2, 0, -1, makeProps("N2"), CtNodeContent{}));
    mgr.undo();
    EXPECT_TRUE(mgr.canRedo());
    EXPECT_EQ(nullptr, model.getNodeById(2));

    mgr.executeCommand(std::make_unique<AddNodeCommand>(&model, 3, 0, -1, makeProps("N3"), CtNodeContent{}));

    EXPECT_FALSE(mgr.canRedo());
    EXPECT_EQ(nullptr, model.getNodeById(2));  // undone and not redone
    ASSERT_NE(nullptr, model.getNodeById(3));  // new command executed
}

TEST(NodeCommandsTest, CommandManager_MultipleUndoRedo)
{
    CtDocumentModel model;
    CtCommandManager mgr;

    for (int64_t id : {1, 2, 3}) {
        mgr.executeCommand(std::make_unique<AddNodeCommand>(&model, id, 0, -1, makeProps("N"), CtNodeContent{}));
    }

    mgr.undo(3);
    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));
    EXPECT_FALSE(mgr.canUndo());

    mgr.redo(3);
    ASSERT_NE(nullptr, model.getNodeById(1));
    ASSERT_NE(nullptr, model.getNodeById(2));
    ASSERT_NE(nullptr, model.getNodeById(3));
    EXPECT_FALSE(mgr.canRedo());
}

TEST(NodeCommandsTest, CommandManager_CompoundUndoRedoAsUnit)
{
    CtDocumentModel model;
    CtCommandManager mgr;

    auto compound = std::make_unique<CompoundCommand>("add 3 nodes");
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 1, 0, -1, makeProps("A"), CtNodeContent{}));
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 2, 0, -1, makeProps("B"), CtNodeContent{}));
    compound->addCommand(std::make_unique<AddNodeCommand>(&model, 3, 0, -1, makeProps("C"), CtNodeContent{}));
    mgr.executeCommand(std::move(compound));

    EXPECT_EQ(1u, mgr.getUndoStackDescriptions().size());  // one entry despite 3 nodes
    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_NE(nullptr, model.getNodeById(2));
    EXPECT_NE(nullptr, model.getNodeById(3));

    mgr.undo();  // undoes the entire compound in one step
    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));
    EXPECT_FALSE(mgr.canUndo());
    EXPECT_TRUE(mgr.canRedo());
}

// ─── DeleteNodeCommand: sibling preservation (regression for save-corruption bug)

TEST(NodeCommandsTest, DeleteNodeCmd_SiblingsSurviveDeletion)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    // root → [A(1), B(2), C(3)]
    for (int64_t id : {1, 2, 3}) {
        auto n = model.createNode(id);
        n->setName(id == 1 ? "A" : id == 2 ? "B" : "C");
        model.addNode(n, 0, -1);
    }
    log.clear();

    SubtreeSnapshot snap = model.snapshotSubtree(2);
    DeleteNodeCommand cmd(&model, nullptr, snap, {}, {}, 0, -1);
    cmd.execute();

    // Only node 2 should be deleted
    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_NE(nullptr, model.getNodeById(3));

    // Observer must see exactly one delete notification, for node 2 only
    ASSERT_EQ(1, log.countType("deleted"));
    EXPECT_EQ(2, log.events[0].id);

    // Remaining siblings should be intact under root
    auto root = model.getNodeById(0);
    ASSERT_EQ(2u, root->getChildren().size());
    EXPECT_EQ(1, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(3, root->getChildren()[1]->getNodeId());
}

TEST(NodeCommandsTest, DeleteNodeCmd_UndoRedoPreservesSiblings)
{
    CtDocumentModel model;

    // root → [A(1), B(2), C(3)]
    for (int64_t id : {1, 2, 3}) {
        auto n = model.createNode(id);
        n->setName(id == 1 ? "A" : id == 2 ? "B" : "C");
        model.addNode(n, 0, -1);
    }

    SubtreeSnapshot snap = model.snapshotSubtree(2);
    DeleteNodeCommand cmd(&model, nullptr, snap, {}, {}, 0, -1);
    cmd.execute();
    cmd.undo();

    // All three siblings restored
    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_NE(nullptr, model.getNodeById(2));
    EXPECT_NE(nullptr, model.getNodeById(3));
    auto root = model.getNodeById(0);
    ASSERT_EQ(3u, root->getChildren().size());
    EXPECT_EQ(1, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(2, root->getChildren()[1]->getNodeId());
    EXPECT_EQ(3, root->getChildren()[2]->getNodeId());

    // Redo: only B deleted again, siblings survive
    cmd.redo();
    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_NE(nullptr, model.getNodeById(3));
    ASSERT_EQ(2u, root->getChildren().size());
    EXPECT_EQ(1, root->getChildren()[0]->getNodeId());
    EXPECT_EQ(3, root->getChildren()[1]->getNodeId());
}

TEST(NodeCommandsTest, DeleteNodeCmd_OnlyTargetSubtreeDeleteNotifications)
{
    CtDocumentModel model;
    ObserverLog log;
    model.addObserver(&log);

    // root → [A(1), B(2 → D(4)), C(3)]
    for (int64_t id : {1, 2, 3}) {
        model.addNode(model.createNode(id), 0, -1);
    }
    model.addNode(model.createNode(4), 2, -1);  // D is child of B
    log.clear();

    SubtreeSnapshot snap = model.snapshotSubtree(2);
    DeleteNodeCommand cmd(&model, nullptr, snap, {}, {}, 0, -1);
    cmd.execute();

    // Exactly 2 deletes: D(4) then B(2), bottom-up
    ASSERT_EQ(2, log.countType("deleted"));
    EXPECT_EQ(4, log.events[0].id);
    EXPECT_EQ(2, log.events[1].id);

    // Siblings A and C untouched
    EXPECT_NE(nullptr, model.getNodeById(1));
    EXPECT_NE(nullptr, model.getNodeById(3));
}

// ─── Drawing canvases travel with subtree snapshots and AddNodeCommand ─────────
// The storage writes canvases from the model, so losing them on delete→undo or
// on duplicate would persist the loss at the next save.

namespace {

CtDrawingCanvas makeCanvas(const std::string& name)
{
    CtDrawingCanvas canvas;
    canvas.x = 10.0; canvas.y = 20.0; canvas.width = 100.0; canvas.height = 50.0;
    canvas.name = name;
    CtDrawingStroke stroke;
    stroke.points = {{1.0, 1.0}, {2.0, 2.0}};
    canvas.strokes.push_back(std::move(stroke));
    return canvas;
}

} // namespace

TEST(CtDocumentModelTest, SnapshotAndRestoreSubtree_PreservesDrawingCanvases)
{
    CtDocumentModel model;
    build3LevelTree(model);  // root → 1 → 2 → 3
    model.getNodeById(1)->getDrawingCanvasesMut().push_back(makeCanvas("top"));
    model.getNodeById(3)->getDrawingCanvasesMut().push_back(makeCanvas("leaf"));

    SubtreeSnapshot snap = model.snapshotSubtree(1);
    ASSERT_TRUE(model.removeNodeWithChildren(1));
    ASSERT_TRUE(model.restoreSubtree(snap));

    ASSERT_EQ(1u, model.getNodeById(1)->getDrawingCanvases().size());
    EXPECT_EQ("top", model.getNodeById(1)->getDrawingCanvases()[0].name);
    EXPECT_TRUE(model.getNodeById(2)->getDrawingCanvases().empty());
    ASSERT_EQ(1u, model.getNodeById(3)->getDrawingCanvases().size());
    EXPECT_EQ("leaf", model.getNodeById(3)->getDrawingCanvases()[0].name);
    EXPECT_EQ(1u, model.getNodeById(3)->getDrawingCanvases()[0].strokes.size());
}

TEST(NodeCommandsTest, AddNodeCmd_CarriesDrawingCanvasesThroughUndoRedo)
{
    CtDocumentModel model;
    AddNodeCommand cmd(&model, 10, 0, -1, makeProps("with-drawing"), CtNodeContent{},
                       std::vector<CtDrawingCanvas>{makeCanvas("dup")});
    cmd.execute();
    ASSERT_NE(nullptr, model.getNodeById(10));
    ASSERT_EQ(1u, model.getNodeById(10)->getDrawingCanvases().size());

    cmd.undo();
    EXPECT_EQ(nullptr, model.getNodeById(10));

    cmd.redo();
    ASSERT_NE(nullptr, model.getNodeById(10));
    ASSERT_EQ(1u, model.getNodeById(10)->getDrawingCanvases().size());
    EXPECT_EQ("dup", model.getNodeById(10)->getDrawingCanvases()[0].name);
}

// ─── restoreSubtree must not re-attach a node that is still in the tree ───────

TEST(CtDocumentModelTest, RestoreSubtree_SkipsNodesStillAttached)
{
    CtDocumentModel model;
    build3LevelTree(model);  // root → 1 → 2 → 3
    SubtreeSnapshot snap = model.snapshotSubtree(1);

    // nothing removed: a restore must leave the tree exactly as it is
    ASSERT_TRUE(model.restoreSubtree(snap));
    EXPECT_EQ(1u, model.getRootNode()->getChildren().size());
    EXPECT_EQ(1u, model.getNodeById(1)->getChildren().size());
    EXPECT_EQ(1u, model.getNodeById(2)->getChildren().size());
}

// ─── removeNode drops the descendants from the id map too ─────────────────────

TEST(CtDocumentModelTest, RemoveNode_DropsDescendantsFromMap)
{
    CtDocumentModel model;
    build3LevelTree(model);  // root → 1 → 2 → 3
    ASSERT_TRUE(model.removeNode(1));
    EXPECT_EQ(nullptr, model.getNodeById(1));
    EXPECT_EQ(nullptr, model.getNodeById(2));
    EXPECT_EQ(nullptr, model.getNodeById(3));
    // the ids are free again
    EXPECT_NE(nullptr, model.createNode(2));
}
