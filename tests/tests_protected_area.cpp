/*
 * tests_protected_area.cpp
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

#include "tests_gui_common.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include "ct_storage_sqlite.h"
#include "ct_storage_xml.h"
#include "ct_command.h"
#include "ct_node_commands.h"
#include "ct_timeline_panel.h"
#include "ct_timeline_storage.h"
#include "ct_menu.h"
#include "ct_const.h"
#include "ct_actions.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_imports.h"
#include "ct_node_commands.h"

#include <tuple>
#include <sqlite3.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <algorithm>
#include <iterator>
#include <QDialog>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>

// ── protecting a node is persisted, and marked in the level bitfield ───────

class ProtectedAreaFlag : public GuiTest {};

TEST_F(ProtectedAreaFlag, SqliteSaveAndReload)
{
    CtMainWin* pWin1 = new_window();
    ASSERT_TRUE(pWin1->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    fs::path tmpDir = pWin1->get_ct_tmp()->getHiddenDirPath("UT_PROTFLAG");
    fs::path tmpDoc = tmpDir / "protflag_test.ctbx";
    pWin1->file_save_as(tmpDoc);

    CtTreeIter treeIter = pWin1->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(treeIter);
    const int64_t nodeId = treeIter.get_node_id();
    EXPECT_FALSE(pWin1->get_protected_areas().is_protected_root(nodeId)) << "should default to off";

    CtString error;
    ASSERT_TRUE(pWin1->get_protected_areas().protect(treeIter, "swordfish", error)) << error.raw();
    ASSERT_TRUE(pWin1->file_save(false/*need_vacuum*/));

    close_window(pWin1);

    // Raw file check: the storage marks bit 3 of node.level so that a leftover
    // protected_area row can be recognised as stale, and it leaves the other
    // flags packed in that column alone
    {
        sqlite3* pDb{nullptr};
        ASSERT_EQ(SQLITE_OK, sqlite3_open_v2(tmpDoc.string().c_str(), &pDb, SQLITE_OPEN_READONLY, nullptr));
        sqlite3_stmt* pStmt{nullptr};
        ASSERT_EQ(SQLITE_OK, sqlite3_prepare_v2(pDb, "SELECT level FROM node WHERE name='b'", -1, &pStmt, nullptr));
        ASSERT_EQ(SQLITE_ROW, sqlite3_step(pStmt));
        const int64_t level = sqlite3_column_int64(pStmt, 0);
        EXPECT_EQ(0x08, level & 0x08) << "protected root bit missing from node.level";
        EXPECT_EQ(0, level & 0x07) << "the other level bits were disturbed";
        sqlite3_finalize(pStmt);
        sqlite3_close(pDb);
    }

    // reopening finds the area again, from the protected_area table
    CtMainWin* pWin2 = new_window();
    ASSERT_TRUE(pWin2->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));
    EXPECT_TRUE(pWin2->get_protected_areas().is_protected_root(nodeId)) << "protection not persisted";
    EXPECT_TRUE(pWin2->get_protected_areas().is_locked(nodeId));

    // and it is per node: the neighbours are untouched
    CtTreeIter treeIterD = pWin2->get_tree_store().get_node_from_node_name("d");
    ASSERT_TRUE(treeIterD);
    EXPECT_FALSE(pWin2->get_protected_areas().is_protected_root(treeIterD.get_node_id()));

    close_window(pWin2);
}

// ── the protected_area table stores and returns an encrypted blob ───────────

class ProtectedAreaTable : public GuiTest {};

TEST_F(ProtectedAreaTable, WriteReadDelete)
{
    const std::string secretXml = "<node name=\"diary\"><rich_text>the treasure is buried under the oak</rich_text></node>";

    CtMainWin* pWin1 = new_window();
    ASSERT_TRUE(pWin1->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));

    fs::path tmpDir = pWin1->get_ct_tmp()->getHiddenDirPath("UT_PROTAREA");
    fs::path tmpDoc = tmpDir / "protarea_test.ctbx";
    pWin1->file_save_as(tmpDoc);

    CtTreeIter treeIter = pWin1->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(treeIter);
    const int64_t protectedNodeId = treeIter.get_node_id();

    // seal the payload and hand it to the storage backend
    // the row must belong to a genuinely protected node, otherwise the storage
    // treats it as an orphan and filters it out on read
    CtString protectError;
    ASSERT_TRUE(pWin1->get_protected_areas().protect(treeIter, "swordfish", protectError)) << protectError.raw();
    ASSERT_TRUE(pWin1->file_save(false/*need_vacuum*/));

    CtProtectedAreaRecord record;
    record.nodeId = protectedNodeId;
    record.tsLastSave = 1234567890;
    ASSERT_TRUE(CtCrypto::seal(secretXml, "swordfish", record.envelope, 1000u/*fast for tests*/));

    auto* pStorage = pWin1->get_ct_storage()->get_storage_entity();
    ASSERT_TRUE(pStorage) << "expected the sqlite backend";
    pStorage->write_protected_area(record);

    // read it straight back
    std::vector<CtProtectedAreaRecord> readBack = pStorage->read_protected_areas();
    ASSERT_EQ(1u, readBack.size());
    EXPECT_EQ(protectedNodeId, readBack[0].nodeId);
    EXPECT_EQ(1234567890, readBack[0].tsLastSave);
    EXPECT_EQ(record.envelope.kdfSalt, readBack[0].envelope.kdfSalt);
    EXPECT_EQ(record.envelope.iv, readBack[0].envelope.iv);
    EXPECT_EQ(record.envelope.mac, readBack[0].envelope.mac);
    EXPECT_EQ(record.envelope.payload, readBack[0].envelope.payload);
    EXPECT_EQ(record.envelope.kdfIterations, readBack[0].envelope.kdfIterations);

    // the blob is what it claims to be
    std::string recovered;
    ASSERT_TRUE(CtCrypto::unseal(readBack[0].envelope, "swordfish", recovered));
    EXPECT_EQ(secretXml, recovered);
    EXPECT_FALSE(CtCrypto::unseal(readBack[0].envelope, "wrong", recovered));

    // replacing the row for the same node keeps exactly one record
    CtProtectedAreaRecord second = record;
    ASSERT_TRUE(CtCrypto::seal("<node/>", "swordfish", second.envelope, 1000u));
    pStorage->write_protected_area(second);
    EXPECT_EQ(1u, pStorage->read_protected_areas().size());

    // the plaintext must not be findable anywhere in the raw file
    pStorage->write_protected_area(record);
    {
        std::ifstream rawFile{tmpDoc.string(), std::ios::binary};
        ASSERT_TRUE(rawFile.is_open());
        const std::string rawBytes{std::istreambuf_iterator<char>{rawFile}, std::istreambuf_iterator<char>{}};
        EXPECT_EQ(std::string::npos, rawBytes.find("the treasure is buried under the oak"))
            << "protected content found in clear in the document file";
        EXPECT_NE(std::string::npos, rawBytes.find(record.envelope.payload))
            << "the encrypted payload was not written to the file";
    }

    pStorage->remove_protected_area(protectedNodeId);
    EXPECT_TRUE(pStorage->read_protected_areas().empty());

    close_window(pWin1);
}

// ── the payload serialiser round-trips a whole subtree ──────────────────────

namespace {

CtTextBufferPtr new_page() { return CtTextBuffer::create(CtTextTagTable::create(CtConfig::GetCtConfig())); }

struct NodeSnapshot {
    int64_t        nodeId{0};
    CtString name;
    CtString text;
    size_t        numWidgets{0};
    int           depth{0};
};

// depth first walk, the same order both times so the vectors compare directly
void collect_subtree(CtTreeIter iter, std::vector<NodeSnapshot>& rCollected, const int depth)
{
    while (iter) {
        NodeSnapshot snapshot;
        snapshot.nodeId = iter.get_node_id();
        snapshot.name = iter.get_node_name();
        snapshot.depth = depth;
        auto pBuffer = iter.get_node_text_buffer();
        if (pBuffer) snapshot.text = pBuffer->get_text();
        snapshot.numWidgets = objects_of(iter).size();
        rCollected.push_back(snapshot);
        CtTreeIter child = iter.first_child();
        collect_subtree(child, rCollected, depth + 1);
        ++iter;
    }
}

} // anonymous namespace

class ProtectedAreaSerial : public GuiTest {};

TEST_F(ProtectedAreaSerial, SubtreeRoundTrip)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    CtTreeStore& ctTreeStore = pWin->get_tree_store();

    // node "b" carries an image and a three level subtree beneath it
    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);

    std::vector<NodeSnapshot> before;
    collect_subtree(rootIter, before, 0);
    // only the subtree of "b", not its siblings
    before.erase(std::remove_if(before.begin(), before.end(),
                                [&](const NodeSnapshot& s){ return 0 == s.depth and s.nodeId != rootIter.get_node_id(); }),
                 before.end());
    ASSERT_EQ(6u, before.size()) << "expected b + c + sh + html + xml + py";
    EXPECT_LT(0u, before[0].numWidgets) << "node b should carry an image";

    const std::string payloadXml = CtProtectedAreaSerial::subtree_to_xml(pWin, rootIter);
    ASSERT_FALSE(payloadXml.empty());
    // the payload really contains the descendants, this is what gets encrypted
    EXPECT_NE(std::string::npos, payloadXml.find("cherrytree_protected_area"));
    for (const NodeSnapshot& snapshot : before) {
        EXPECT_NE(std::string::npos, payloadXml.find(std::string{"\""} + snapshot.name.raw() + "\""))
            << "node name " << snapshot.name.raw() << " missing from the payload";
    }

    // now drop the descendants, the way locking will
    {
        while (rootIter.first_child()) {
            ctTreeStore.remove_node(rootIter.first_child());
        }
    }
    ASSERT_TRUE(not rootIter.first_child());
    rootIter.set_node_text_buffer(new_page());
    EXPECT_TRUE(rootIter.get_node_text_buffer()->get_text().empty());

    // and restore
    ASSERT_TRUE(CtProtectedAreaSerial::subtree_from_xml(pWin, payloadXml, rootIter));

    std::vector<NodeSnapshot> after;
    collect_subtree(rootIter, after, 0);
    after.erase(std::remove_if(after.begin(), after.end(),
                               [&](const NodeSnapshot& s){ return 0 == s.depth and s.nodeId != rootIter.get_node_id(); }),
                after.end());

    ASSERT_EQ(before.size(), after.size()) << "subtree shape changed";
    for (size_t i = 0; i < before.size(); ++i) {
        EXPECT_EQ(before[i].nodeId, after[i].nodeId)   << "node id differs at " << i;
        EXPECT_EQ(before[i].name, after[i].name)       << "name differs at " << i;
        EXPECT_EQ(before[i].text, after[i].text)       << "text differs at " << i;
        EXPECT_EQ(before[i].depth, after[i].depth)     << "depth differs at " << i;
        EXPECT_EQ(before[i].numWidgets, after[i].numWidgets) << "widget count differs at " << i;
    }

    close_window(pWin);
}

// ── widgets and drawing canvases survive the payload round-trip ─────────────

TEST_F(ProtectedAreaSerial, WidgetsAndCanvasesRoundTrip)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    CtTreeStore& ctTreeStore = pWin->get_tree_store();

    // node id 5 ("e") is the widget rich one: images, a codebox and two tables.
    // by id and not by name, because it also has a shared instance
    CtTreeIter rootIter = ctTreeStore.get_node_from_node_id(5);
    ASSERT_TRUE(rootIter);
    ASSERT_TRUE(not rootIter.first_child()) << "this test wants a leaf node";

    // give it a drawing canvas too, so that path is covered
    auto* pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge and pBridge->isActive());
    auto pNodeModel = pBridge->getDocumentModel()->getNodeById(5);
    ASSERT_TRUE(pNodeModel);
    {
        CtDrawingCanvas canvas;
        canvas.x = 11.5; canvas.y = 22.5; canvas.width = 130.0; canvas.height = 140.0;
        canvas.name = "sketch";
        CtDrawingStroke stroke;
        stroke.color = "#123456";
        stroke.lineWidth = 2.5;
        stroke.opacity = 0.5;
        stroke.points = {{1.0, 2.0}, {3.0, 4.0}};
        canvas.strokes.push_back(std::move(stroke));
        pNodeModel->getDrawingCanvasesMut().push_back(std::move(canvas));
    }

    auto f_widgetTypeCounts = [](CtTreeIter& iter){
        std::map<CtAnchWidgType, size_t> counts;
        for (const PlacedObject& object : objects_of(iter)) ++counts[object.desc.type];
        return counts;
    };
    const std::map<CtAnchWidgType, size_t> countsBefore = f_widgetTypeCounts(rootIter);
    const CtString textBefore = rootIter.get_node_text_buffer()->get_text();
    ASSERT_FALSE(countsBefore.empty()) << "expected widgets on node 5";

    const std::string payloadXml = CtProtectedAreaSerial::subtree_to_xml(pWin, rootIter);
    ASSERT_FALSE(payloadXml.empty());

    // wipe the node content, then bring it back from the payload
    rootIter.set_node_text_buffer(new_page());
    pNodeModel->getDrawingCanvasesMut().clear();
    ASSERT_TRUE(objects_of(rootIter).empty());

    ASSERT_TRUE(CtProtectedAreaSerial::subtree_from_xml(pWin, payloadXml, rootIter));

    EXPECT_EQ(textBefore.raw(), rootIter.get_node_text_buffer()->get_text().raw());
    const std::map<CtAnchWidgType, size_t> countsAfter = f_widgetTypeCounts(rootIter);
    EXPECT_EQ(countsBefore, countsAfter) << "widget types or counts changed across the payload";

    const auto& canvasesAfter = pNodeModel->getDrawingCanvases();
    ASSERT_EQ(1u, canvasesAfter.size()) << "drawing canvas lost";
    EXPECT_EQ("sketch", canvasesAfter[0].name);
    EXPECT_DOUBLE_EQ(11.5, canvasesAfter[0].x);
    EXPECT_DOUBLE_EQ(140.0, canvasesAfter[0].height);
    ASSERT_EQ(1u, canvasesAfter[0].strokes.size());
    EXPECT_EQ("#123456", canvasesAfter[0].strokes[0].color);
    EXPECT_EQ(2u, canvasesAfter[0].strokes[0].points.size());

    close_window(pWin);
}

// ── end to end: subtree -> xml -> sealed blob -> sqlite -> back again ───────

class ProtectedAreaEndToEnd : public GuiTest {};

TEST_F(ProtectedAreaEndToEnd, SealStoreReadUnsealRestore)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));

    fs::path tmpDir = pWin->get_ct_tmp()->getHiddenDirPath("UT_E2E");
    fs::path tmpDoc = tmpDir / "e2e_test.ctbx";
    pWin->file_save_as(tmpDoc);

    // NB: file_save_as goes through CtMainWin::_reset_CtTreestore_CtTreeview(),
    // which destroys and rebuilds the tree store, so the reference must be taken
    // after it and never cached across a document level operation
    CtTreeStore& ctTreeStore = pWin->get_tree_store();

    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);
    const int64_t rootNodeId = rootIter.get_node_id();

    // a recognisable secret, to grep for in the raw file afterwards
    const CtString secretText = "correct-horse-battery-staple-42";
    CtTreeIter childIter = ctTreeStore.get_node_from_node_name("html");
    ASSERT_TRUE(childIter);
    childIter.get_node_text_buffer()->set_text(secretText);

    std::vector<NodeSnapshot> before;
    collect_subtree(rootIter, before, 0);
    before.erase(std::remove_if(before.begin(), before.end(),
                                [&](const NodeSnapshot& s){ return 0 == s.depth and s.nodeId != rootNodeId; }),
                 before.end());
    ASSERT_EQ(6u, before.size());

    // lock: serialise, seal, store, drop the plaintext nodes
    const std::string payloadXml = CtProtectedAreaSerial::subtree_to_xml(pWin, rootIter);
    ASSERT_FALSE(payloadXml.empty());
    EXPECT_NE(std::string::npos, payloadXml.find(secretText.raw())) << "secret missing from the payload";

    // protect and save first, so the node carries the on disk mark that stops
    // the storage treating the row as an orphan
    CtString protectError;
    ASSERT_TRUE(pWin->get_protected_areas().protect(rootIter, "hunter2", protectError)) << protectError.raw();
    ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));

    CtProtectedAreaRecord record;
    record.nodeId = rootNodeId;
    ASSERT_TRUE(CtCrypto::seal(payloadXml, "hunter2", record.envelope, 1000u/*fast for tests*/));

    auto* pStorage = pWin->get_ct_storage()->get_storage_entity();
    ASSERT_TRUE(pStorage);
    pStorage->write_protected_area(record);

    while (rootIter.first_child()) {
            ctTreeStore.remove_node(rootIter.first_child());
    }
    rootIter.set_node_text_buffer(new_page());

    // unlock: read back, unseal, restore
    std::vector<CtProtectedAreaRecord> stored = pStorage->read_protected_areas();
    ASSERT_EQ(1u, stored.size());
    EXPECT_EQ(rootNodeId, stored[0].nodeId);

    std::string wrongPasswordPlaintext;
    EXPECT_FALSE(CtCrypto::unseal(stored[0].envelope, "hunter3", wrongPasswordPlaintext));

    std::string recoveredXml;
    ASSERT_TRUE(CtCrypto::unseal(stored[0].envelope, "hunter2", recoveredXml));
    EXPECT_EQ(payloadXml, recoveredXml);
    ASSERT_TRUE(CtProtectedAreaSerial::subtree_from_xml(pWin, recoveredXml, rootIter));

    std::vector<NodeSnapshot> after;
    collect_subtree(rootIter, after, 0);
    after.erase(std::remove_if(after.begin(), after.end(),
                               [&](const NodeSnapshot& s){ return 0 == s.depth and s.nodeId != rootNodeId; }),
                after.end());
    ASSERT_EQ(before.size(), after.size());
    for (size_t i = 0; i < before.size(); ++i) {
        EXPECT_EQ(before[i].nodeId, after[i].nodeId) << "at " << i;
        EXPECT_EQ(before[i].name, after[i].name)     << "at " << i;
        EXPECT_EQ(before[i].text, after[i].text)     << "at " << i;
        EXPECT_EQ(before[i].numWidgets, after[i].numWidgets) << "at " << i;
    }

    close_window(pWin);
}

// ── protect, save, reopen locked, unlock ───────────────────────────────────

class ProtectedAreaLifecycle : public GuiTest {};

TEST_F(ProtectedAreaLifecycle, ProtectSaveReopenUnlock)
{
    const CtString secretText = "correct-horse-battery-staple-42";
    const CtString rootSecretText = "root-level-secret-zebra-99";
    fs::path tmpDoc;
    std::vector<NodeSnapshot> before;
    int64_t rootNodeId{0};

    // ── phase 1: protect a subtree and save ────────────────────────────────
    {
        CtMainWin* pWin = new_window();
        ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
        tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_LIFECYCLE") / "lifecycle.ctbx";
        pWin->file_save_as(tmpDoc);

        CtTreeStore& ctTreeStore = pWin->get_tree_store();
        CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
        ASSERT_TRUE(rootIter);
        rootNodeId = rootIter.get_node_id();

        CtTreeIter childIter = ctTreeStore.get_node_from_node_name("html");
        ASSERT_TRUE(childIter);
        childIter.get_node_text_buffer()->set_text(secretText);
        // the protected root's OWN content must be protected too
        rootIter.get_node_text_buffer()->set_text(rootSecretText);

        collect_subtree(rootIter, before, 0);
        before.erase(std::remove_if(before.begin(), before.end(),
                                    [&](const NodeSnapshot& s){ return 0 == s.depth and s.nodeId != rootNodeId; }),
                     before.end());
        ASSERT_EQ(6u, before.size());

        CtProtectedAreas& areas = pWin->get_protected_areas();
        CtString error;
        ASSERT_TRUE(areas.protect(rootIter, "swordfish", error)) << error.raw();
        EXPECT_TRUE(areas.is_protected_root(rootNodeId));
        EXPECT_TRUE(areas.is_unlocked(rootNodeId)) << "the area stays open right after protecting";
        // the subtree is still there to work in
        EXPECT_FALSE(not rootIter.first_child());

        // nesting is refused
        CtTreeIter innerIter = ctTreeStore.get_node_from_node_name("sh");
        ASSERT_TRUE(innerIter);
        EXPECT_FALSE(areas.protect(innerIter, "other", error));
        EXPECT_EQ(rootNodeId, areas.enclosing_area_id(innerIter));

        ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
        close_window(pWin);
    }

    // ── phase 2: the saved file must not hold the plaintext ────────────────
    {
        std::ifstream rawFile{tmpDoc.string(), std::ios::binary};
        ASSERT_TRUE(rawFile.is_open());
        const std::string rawBytes{std::istreambuf_iterator<char>{rawFile}, std::istreambuf_iterator<char>{}};
        EXPECT_EQ(std::string::npos, rawBytes.find(secretText.raw()))
            << "protected content found in clear in the saved document";
        EXPECT_EQ(std::string::npos, rawBytes.find(rootSecretText.raw()))
            << "the protected root's own content found in clear in the saved document";
        // content that was already written to this file before protecting must
        // be gone from it too, not merely left behind unreferenced
        EXPECT_EQ(std::string::npos, rawBytes.find("BOLDWORDBOLDWORDBOLDWORD"))
            << "pre-existing plaintext of the protected root survived in the file";
        EXPECT_EQ(std::string::npos, rawBytes.find("html"))
            << "a protected node name found in clear in the saved document";

        sqlite3* pDb{nullptr};
        ASSERT_EQ(SQLITE_OK, sqlite3_open_v2(tmpDoc.string().c_str(), &pDb, SQLITE_OPEN_READONLY, nullptr));
        sqlite3_stmt* pStmt{nullptr};
        // the descendants own no rows at all
        ASSERT_EQ(SQLITE_OK, sqlite3_prepare_v2(pDb,
            "SELECT COUNT(*) FROM children WHERE father_id=(SELECT node_id FROM node WHERE name='b')",
            -1, &pStmt, nullptr));
        ASSERT_EQ(SQLITE_ROW, sqlite3_step(pStmt));
        EXPECT_EQ(0, sqlite3_column_int(pStmt, 0)) << "protected descendants still have children rows";
        sqlite3_finalize(pStmt);
        // and there is exactly one blob
        ASSERT_EQ(SQLITE_OK, sqlite3_prepare_v2(pDb, "SELECT COUNT(*) FROM protected_area", -1, &pStmt, nullptr));
        ASSERT_EQ(SQLITE_ROW, sqlite3_step(pStmt));
        EXPECT_EQ(1, sqlite3_column_int(pStmt, 0));
        sqlite3_finalize(pStmt);
        sqlite3_close(pDb);
    }

    // ── phase 3: reopen, it is locked, then unlock and compare ─────────────
    {
        CtMainWin* pWin = new_window();
        ASSERT_TRUE(pWin->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));
        CtTreeStore& ctTreeStore = pWin->get_tree_store();
        CtProtectedAreas& areas = pWin->get_protected_areas();

        EXPECT_TRUE(areas.is_protected_root(rootNodeId));
        EXPECT_TRUE(areas.is_locked(rootNodeId)) << "an area must come back locked";

        CtTreeIter rootIter = ctTreeStore.get_node_from_node_id(rootNodeId);
        ASSERT_TRUE(rootIter) << "the protected root itself stays visible";
        EXPECT_EQ("b", rootIter.get_node_name());
        EXPECT_TRUE(not rootIter.first_child()) << "the descendants must not be in the tree while locked";
        EXPECT_FALSE(ctTreeStore.get_node_from_node_id(before[1].nodeId)) << "a locked descendant is reachable";

        CtString error;
        EXPECT_FALSE(areas.unlock(rootNodeId, "wrong password", error));
        EXPECT_TRUE(areas.is_locked(rootNodeId));
        EXPECT_TRUE(not rootIter.first_child()) << "a failed unlock must not leak anything";

        ASSERT_TRUE(areas.unlock(rootNodeId, "swordfish", error)) << error.raw();
        EXPECT_TRUE(areas.is_unlocked(rootNodeId));

        std::vector<NodeSnapshot> after;
        collect_subtree(rootIter, after, 0);
        after.erase(std::remove_if(after.begin(), after.end(),
                                   [&](const NodeSnapshot& s){ return 0 == s.depth and s.nodeId != rootNodeId; }),
                    after.end());
        ASSERT_EQ(before.size(), after.size()) << "the subtree did not come back whole";
        for (size_t i = 0; i < before.size(); ++i) {
            EXPECT_EQ(before[i].nodeId, after[i].nodeId) << "at " << i;
            EXPECT_EQ(before[i].name, after[i].name)     << "at " << i;
            EXPECT_EQ(before[i].text, after[i].text)     << "at " << i;
            EXPECT_EQ(before[i].numWidgets, after[i].numWidgets) << "at " << i;
        }

        // the restored nodes are in the document model too
        auto* pBridge = pWin->get_command_bridge();
        ASSERT_TRUE(pBridge and pBridge->isActive());
        for (const NodeSnapshot& snapshot : after) {
            EXPECT_TRUE(pBridge->getDocumentModel()->getNodeById(snapshot.nodeId))
                << "node " << snapshot.nodeId << " missing from the document model";
        }

        // locking again puts it away
        ASSERT_TRUE(areas.lock(rootNodeId, error)) << error.raw();
        EXPECT_TRUE(areas.is_locked(rootNodeId));
        EXPECT_TRUE(not rootIter.first_child());

        close_window(pWin);
    }
}

// ── locking purges the undo history of the nodes that leave the tree ────────

class ProtectedAreaUndo : public GuiTest {};

TEST_F(ProtectedAreaUndo, LockPurgesHistoryOfLockedNodes)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    fs::path tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_PURGE") / "purge.ctbx";
    pWin->file_save_as(tmpDoc);

    CtTreeStore& ctTreeStore = pWin->get_tree_store();
    CtProtectedAreas& areas = pWin->get_protected_areas();
    auto* pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge and pBridge->isActive());
    CtCommandManager& commandManager = pBridge->getCommandManager();

    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);
    const int64_t rootNodeId = rootIter.get_node_id();
    CtTreeIter insideIter = ctTreeStore.get_node_from_node_name("html");
    ASSERT_TRUE(insideIter);
    const int64_t insideNodeId = insideIter.get_node_id();
    CtTreeIter outsideIter = ctTreeStore.get_node_from_node_name("d");
    ASSERT_TRUE(outsideIter);
    const int64_t outsideNodeId = outsideIter.get_node_id();

    CtString error;
    ASSERT_TRUE(areas.protect(rootIter, "swordfish", error)) << error.raw();

    // one edit inside the area, one outside it
    commandManager.clear();
    {
        auto insideCmd = std::make_unique<CompoundCommand>("edit inside");
        insideCmd->setNodeId(insideNodeId);
        commandManager.addCommandToStack(std::move(insideCmd));
        auto outsideCmd = std::make_unique<CompoundCommand>("edit outside");
        outsideCmd->setNodeId(outsideNodeId);
        commandManager.addCommandToStack(std::move(outsideCmd));
    }
    EXPECT_EQ(2u, commandManager.getUndoStackDescriptions().size());

    ASSERT_TRUE(areas.lock(rootNodeId, error)) << error.raw();

    const std::vector<std::string> remaining = commandManager.getUndoStackDescriptions();
    ASSERT_EQ(1u, remaining.size()) << "the entry touching the locked node should be gone";
    // the manager prefixes an index, so match on the description itself
    EXPECT_NE(std::string::npos, remaining[0].find("edit outside")) << "the wrong entry was purged: " << remaining[0];
    EXPECT_EQ(std::string::npos, remaining[0].find("edit inside"));

    close_window(pWin);
}

// ── changing the password invalidates the old one ───────────────────────────

class ProtectedAreaPassword : public GuiTest {};

TEST_F(ProtectedAreaPassword, ChangePasswordInvalidatesTheOldOne)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    fs::path tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_CHGPW") / "chgpw.ctbx";
    pWin->file_save_as(tmpDoc);

    CtTreeStore& ctTreeStore = pWin->get_tree_store();
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);
    const int64_t rootNodeId = rootIter.get_node_id();

    CtString error;
    ASSERT_TRUE(areas.protect(rootIter, "first-password", error)) << error.raw();
    ASSERT_TRUE(areas.lock(rootNodeId, error)) << error.raw();
    ASSERT_TRUE(areas.unlock(rootNodeId, "first-password", error)) << error.raw();

    ASSERT_TRUE(areas.change_password(rootNodeId, "second-password", error)) << error.raw();
    ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
    ASSERT_TRUE(areas.lock(rootNodeId, error)) << error.raw();

    // the old password must no longer open it, the new one must
    EXPECT_FALSE(areas.unlock(rootNodeId, "first-password", error));
    EXPECT_TRUE(areas.is_locked(rootNodeId));
    ASSERT_TRUE(areas.unlock(rootNodeId, "second-password", error)) << error.raw();
    EXPECT_FALSE(not rootIter.first_child()) << "the content came back under the new password";

    // Change and remove ask for the password also while the area is unlocked, and
    // only the right one is accepted
    ASSERT_TRUE(areas.is_unlocked(rootNodeId));
    error.clear();
    EXPECT_FALSE(areas.unlock(rootNodeId, "wrong password", error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(areas.unprotect(rootNodeId, "wrong password", error));
    EXPECT_TRUE(areas.is_protected_root(rootNodeId));
    EXPECT_TRUE(areas.is_unlocked(rootNodeId)) << "a wrong password must not lock the area";
    EXPECT_FALSE(not rootIter.first_child());
    EXPECT_TRUE(areas.unlock(rootNodeId, "second-password", error)) << error.raw();
    EXPECT_TRUE(areas.unprotect(rootNodeId, "second-password", error)) << error.raw();
    EXPECT_FALSE(areas.is_protected_root(rootNodeId));

    close_window(pWin);
}

// ── every action referenced by the default menus really exists ──────────────

class ProtectedAreaMenu : public GuiTest {};

TEST_F(ProtectedAreaMenu, DefaultMenuActionIdsAllResolve)
{
    CtMainWin* pWin = new_window();
    CtMenu& menu = pWin->get_ct_menu();

    std::set<std::string> knownIds;
    for (const CtMenuAction& action : menu.get_actions()) {
        knownIds.insert(action.id);
    }
    ASSERT_FALSE(knownIds.empty());

    // pull every id out of a menu config string, ignoring separators and the
    // "{SubMenuName," markers
    auto f_checkConfig = [&knownIds](const char* configName, const std::string& configStr){
        for (std::string token : str::split(configStr, ",")) {
            if (not token.empty() and '{' == token[0]) token = token.substr(1);
            if (token.empty() or "separator" == token or "}" == token) continue;
            EXPECT_NE(0u, knownIds.count(token))
                << "menu config " << configName << " refers to the unknown action '" << token << "'";
        }
    };
    f_checkConfig("TOOL_STRIP_NODES_DEFAULT", CtConst::TOOL_STRIP_NODES_DEFAULT);
    f_checkConfig("POPUP_NODE_DEFAULT", CtConst::POPUP_NODE_DEFAULT);

    // and specifically the password protection entries added for this feature
    for (const char* actionId : {"tree_node_protect", "tree_node_unprotect",
                                 "tree_node_change_password", "tree_lock_protected",
                                 "TreeProtectSubMenu"}) {
        EXPECT_NE(0u, knownIds.count(actionId)) << "action '" << actionId << "' is not registered";
    }

    // two actions on the same keys: only one of them ever runs
    std::map<QString, std::string> actionByKeys;
    for (const CtMenuAction& action : menu.get_actions()) {
        if (action.built_in_shortcut.empty()) continue;
        const QKeySequence keys = CtMenu::shortcut_to_qt(action.built_in_shortcut);
        ASSERT_EQ(1, keys.count()) << action.id << " has the invalid shortcut " << action.built_in_shortcut;
        ASSERT_NE(Qt::Key_unknown, keys[0].key()) << action.id << " has the invalid shortcut " << action.built_in_shortcut;
        const auto inserted = actionByKeys.insert({keys.toString(), action.id});
        EXPECT_TRUE(inserted.second) << action.id << " and " << inserted.first->second
                                     << " share the shortcut " << action.built_in_shortcut;
        EXPECT_EQ(keys, CtMenu::shortcut_to_qt(CtMenu::shortcut_from_qt(keys))) << action.id;
    }

    close_window(pWin);
}

// ── bookmarks inside an area survive a lock/unlock cycle ───────────────────

class ProtectedAreaBookmarks : public GuiTest {};

TEST_F(ProtectedAreaBookmarks, SurviveALockUnlockCycle)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    pWin->file_save_as(pWin->get_ct_tmp()->getHiddenDirPath("UT_BOOKM") / "bookm.ctbx");

    CtTreeStore& ctTreeStore = pWin->get_tree_store();
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);
    const int64_t rootNodeId = rootIter.get_node_id();
    CtTreeIter insideIter = ctTreeStore.get_node_from_node_name("html");
    ASSERT_TRUE(insideIter);
    const int64_t insideNodeId = insideIter.get_node_id();

    ctTreeStore.bookmarks_add(insideNodeId);
    ASSERT_TRUE(ctTreeStore.is_node_bookmarked(insideNodeId));

    CtString error;
    ASSERT_TRUE(areas.protect(rootIter, "swordfish", error)) << error.raw();
    ASSERT_TRUE(areas.lock(rootNodeId, error)) << error.raw();
    // while locked the node is gone, so its bookmark is gone from the menu too
    EXPECT_FALSE(ctTreeStore.is_node_bookmarked(insideNodeId));

    ASSERT_TRUE(areas.unlock(rootNodeId, "swordfish", error)) << error.raw();
    EXPECT_TRUE(ctTreeStore.is_node_bookmarked(insideNodeId))
        << "the bookmark should have travelled inside the encrypted payload";

    close_window(pWin);
}

// ── locking must stop showing the content that was on screen ───────────────

class ProtectedAreaLock : public GuiTest {};

TEST_F(ProtectedAreaLock, LockStopsShowingTheContent)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    pWin->file_save_as(pWin->get_ct_tmp()->getHiddenDirPath("UT_CURSOR") / "cursor.ctbx");

    CtTreeStore& ctTreeStore = pWin->get_tree_store();
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);
    const int64_t rootNodeId = rootIter.get_node_id();

    // sit on the area's own root, the way someone reading it would
    pWin->get_tree_view().set_cursor_safe(rootIter);
    ASSERT_EQ(rootNodeId, pWin->curr_tree_iter().get_node_id());

    const CtString secretText = "still-on-screen-armadillo-31";
    rootIter.get_node_text_buffer()->set_text(secretText);
    ctTreeStore.text_view_apply_textbuffer(rootIter, &pWin->get_text_view());
    ASSERT_NE(std::string::npos, pWin->curr_buffer()->get_text().raw().find(secretText.raw()))
        << "the fixture should start with the protected content on screen";

    CtString error;
    ASSERT_TRUE(areas.protect(rootIter, "swordfish", error)) << error.raw();
    ASSERT_TRUE(areas.lock(rootNodeId, error)) << error.raw();

    // the whole point: it must not still be on screen after the area closed
    EXPECT_EQ(std::string::npos, pWin->curr_buffer()->get_text().raw().find(secretText.raw()))
        << "the locked content is still displayed after the area closed";
    EXPECT_TRUE(not rootIter.first_child());
    EXPECT_TRUE(areas.is_locked(rootNodeId));

    close_window(pWin);
}

// ── removing the protection must actually stick across a reopen ────────────
// Regression test for the reported bug: unprotect cleared the in memory record
// but left the protected_area row behind, so the area came back on reload.

class ProtectedAreaUnprotect : public GuiTest {};

TEST_F(ProtectedAreaUnprotect, RemovingProtectionSurvivesAReopen)
{
    fs::path tmpDoc;
    int64_t childNodeId{0};
    int64_t parentNodeId{0};
    const CtString secretText = "unprotect-me-pangolin-77";

    // protect a child node, save
    {
        CtMainWin* pWin = new_window();
        ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
        tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_UNPROT") / "unprot.ctbx";
        pWin->file_save_as(tmpDoc);

        CtTreeStore& ctTreeStore = pWin->get_tree_store();
        CtTreeIter childIter = ctTreeStore.get_node_from_node_name("sh");
        ASSERT_TRUE(childIter);
        childNodeId = childIter.get_node_id();
        CtTreeIter parentIter = ctTreeStore.get_node_from_node_name("b");
        ASSERT_TRUE(parentIter);
        parentNodeId = parentIter.get_node_id();
        childIter.get_node_text_buffer()->set_text(secretText);

        CtString error;
        ASSERT_TRUE(pWin->get_protected_areas().protect(childIter, "swordfish", error)) << error.raw();
        ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
        close_window(pWin);
    }

    // reopen, remove the protection, save, close
    {
        CtMainWin* pWin = new_window();
        ASSERT_TRUE(pWin->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));
        CtProtectedAreas& areas = pWin->get_protected_areas();
        ASSERT_TRUE(areas.is_protected_root(childNodeId));

        CtString error;
        ASSERT_TRUE(areas.unprotect(childNodeId, "swordfish", error)) << error.raw();
        EXPECT_FALSE(areas.is_protected_root(childNodeId));
        ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
        close_window(pWin);
    }

    // reopen again: it must be an ordinary node
    {
        CtMainWin* pWin = new_window();
        ASSERT_TRUE(pWin->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));
        CtTreeStore& ctTreeStore = pWin->get_tree_store();
        CtProtectedAreas& areas = pWin->get_protected_areas();

        EXPECT_FALSE(areas.is_protected_root(childNodeId)) << "the protection came back from the dead";
        EXPECT_FALSE(areas.is_locked(childNodeId));
        EXPECT_FALSE(areas.has_any()) << "a stale blob was left in the document";

        CtTreeIter childIter = ctTreeStore.get_node_from_node_id(childNodeId);
        ASSERT_TRUE(childIter);
        // its content and its subtree are back in the open
        EXPECT_EQ(secretText, childIter.get_node_text_buffer()->get_text());
        EXPECT_FALSE(not childIter.first_child()) << "the subnodes did not come back";

        // and now the parent can be protected, which was the second symptom
        CtTreeIter parentIter = ctTreeStore.get_node_from_node_id(parentNodeId);
        ASSERT_TRUE(parentIter);
        CtString error;
        EXPECT_TRUE(areas.protect(parentIter, "newpassword", error)) << error.raw();

        close_window(pWin);
    }
}

// ── a document already left in the broken state repairs itself ─────────────

TEST_F(ProtectedAreaUnprotect, StaleBlobIsIgnoredAndCleanedUp)
{
    fs::path tmpDoc;
    int64_t nodeId{0};
    {
        CtMainWin* pWin = new_window();
        ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
        tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_STALE") / "stale.ctbx";
        pWin->file_save_as(tmpDoc);
        CtTreeIter iter = pWin->get_tree_store().get_node_from_node_name("b");
        ASSERT_TRUE(iter);
        nodeId = iter.get_node_id();

        // fabricate the state the bug produced: a blob whose node is not marked
        // as a protected root
        CtProtectedAreaRecord record;
        record.nodeId = nodeId;
        ASSERT_TRUE(CtCrypto::seal("<cherrytree_protected_area/>", "pw", record.envelope, 1000u));
        auto* pStorage = pWin->get_ct_storage()->get_storage_entity();
        ASSERT_TRUE(pStorage);
        pStorage->write_protected_area(record);

        std::vector<int64_t> staleIds;
        EXPECT_TRUE(pStorage->read_protected_areas(&staleIds).empty())
            << "an orphaned row must not be returned as a real area";
        ASSERT_EQ(1u, staleIds.size()) << "and it should be reported as stale";
        EXPECT_EQ(nodeId, staleIds[0]);

        close_window(pWin);
    }

    {
        CtMainWin* pWin = new_window();
        ASSERT_TRUE(pWin->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));
        EXPECT_FALSE(pWin->get_protected_areas().is_protected_root(nodeId));
        EXPECT_FALSE(pWin->get_protected_areas().is_locked(nodeId));

        // and saving clears it out of the document for good
        ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
        auto* pStorage = pWin->get_ct_storage()->get_storage_entity();
        ASSERT_TRUE(pStorage);
        std::vector<int64_t> staleIds;
        EXPECT_TRUE(pStorage->read_protected_areas(&staleIds).empty());
        EXPECT_TRUE(staleIds.empty()) << "the stale row should have been deleted from the table";

        close_window(pWin);
    }
}

// ── the drawings of a protected root stay inside the blob ───────────────────
// Regression: lock() emptied the root's buffer but left the model node alone.
// The overlay renders the canvases from the model and the storage writes them
// from there, so the drawings stayed on screen and were saved unencrypted.

class ProtectedAreaCanvas : public GuiTest {};

TEST_F(ProtectedAreaCanvas, LockedRootKeepsDrawingsInBlobOnly)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    fs::path tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_ROOTCANVAS") / "root_canvas.ctbx";
    pWin->file_save_as(tmpDoc);

    CtTreeStore& ctTreeStore = pWin->get_tree_store();
    CtProtectedAreas& areas = pWin->get_protected_areas();
    auto* pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge and pBridge->isActive());

    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);
    const int64_t rootNodeId = rootIter.get_node_id();

    auto pNodeModel = pBridge->getDocumentModel()->getNodeById(rootNodeId);
    ASSERT_TRUE(pNodeModel);
    {
        CtDrawingCanvas canvas;
        canvas.x = 5.0; canvas.y = 6.0; canvas.width = 70.0; canvas.height = 80.0;
        canvas.name = "secret sketch";
        CtDrawingStroke stroke;
        stroke.points = {{1.0, 2.0}, {3.0, 4.0}};
        canvas.strokes.push_back(std::move(stroke));
        pNodeModel->getDrawingCanvasesMut().push_back(std::move(canvas));
    }
    // make the storage rewrite the root's rows, as a real drawing edit would
    rootIter.pending_edit_db_node_buff();
    pWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, false/*new_machine_state*/, &rootIter);
    ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));

    auto f_countCanvasRows = [&tmpDoc](const int64_t nodeId)->int{
        sqlite3* pDb{nullptr};
        if (SQLITE_OK != sqlite3_open_v2(tmpDoc.string().c_str(), &pDb, SQLITE_OPEN_READONLY, nullptr)) return -1;
        sqlite3_stmt* pStmt{nullptr};
        int count{-1};
        if (SQLITE_OK == sqlite3_prepare_v2(pDb, "SELECT COUNT(*) FROM drawing_canvas WHERE node_id=?", -1, &pStmt, nullptr)) {
            sqlite3_bind_int64(pStmt, 1, nodeId);
            if (SQLITE_ROW == sqlite3_step(pStmt)) count = sqlite3_column_int(pStmt, 0);
            sqlite3_finalize(pStmt);
        }
        sqlite3_close(pDb);
        return count;
    };
    ASSERT_EQ(1, f_countCanvasRows(rootNodeId)) << "unprotected: the canvas is stored in its own row";

    CtString error;
    ASSERT_TRUE(areas.protect(rootIter, "swordfish", error)) << error.raw();
    ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
    EXPECT_EQ(0, f_countCanvasRows(rootNodeId)) << "protected: the canvas must live in the blob only";

    ASSERT_TRUE(areas.lock(rootNodeId, error)) << error.raw();
    EXPECT_TRUE(pNodeModel->getDrawingCanvases().empty()) << "locked: the model must not keep the drawings";
    EXPECT_TRUE(pNodeModel->getContent().isEmpty()) << "locked: the model must not keep the text";
    EXPECT_TRUE(ctTreeStore.get_node_from_node_id(rootNodeId).get_drawing_canvases().empty());
    ASSERT_TRUE(pWin->file_save(true/*need_vacuum*/)); // also without changes
    EXPECT_EQ(0, f_countCanvasRows(rootNodeId));

    ASSERT_TRUE(areas.unlock(rootNodeId, "swordfish", error)) << error.raw();
    ASSERT_EQ(1u, pNodeModel->getDrawingCanvases().size()) << "unlock must bring the drawing back";
    EXPECT_EQ("secret sketch", pNodeModel->getDrawingCanvases()[0].name);

    close_window(pWin);
}

// ── the timeline, a separate file without encryption, hides what is in areas ─

namespace {

std::string read_whole_file(const fs::path& filepath)
{
    std::ifstream file{filepath.string(), std::ios::binary};
    return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

// the entries, newest first, as "node id:action type"
std::vector<std::string> timeline_summary(const std::vector<CtTimelineEntry>& entries)
{
    std::vector<std::string> summary;
    for (const CtTimelineEntry& entry : entries) {
        summary.push_back(std::to_string(entry.nodeId) + ":" + entry.actionType);
    }
    return summary;
}

std::vector<std::string> timeline_summary(CtMainWin* pWin)
{
    return timeline_summary(pWin->get_timeline_panel()->get_all_entries());
}

// an edit of the node, as the timeline sees it
void timeline_edit(CtMainWin* pWin, const int64_t nodeId, const std::string& description)
{
    auto pCommand = std::make_unique<CompoundCommand>(description);
    pCommand->setNodeId(nodeId);
    pWin->get_command_bridge()->addCommandToStack(std::move(pCommand));
}

} // namespace

class ProtectedAreaTimeline : public GuiTest {};

TEST_F(ProtectedAreaTimeline, ContentOfAnAreaIsNotRecorded)
{
    CtMainWin* pWin = new_window();
    CtConfig* pConfig = pWin->get_ct_config();
    pConfig->timelineEnabled = true;
    pConfig->timelineShowVisits = true;
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    fs::path tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_TLAREA") / "tlarea.ctbx";
    pWin->file_save_as(tmpDoc);
    const fs::path timelinePath = CtTimelineStorage::get_timeline_file_path(tmpDoc);

    CtTreeStore& ctTreeStore = pWin->get_tree_store();
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    CtTreeIter insideIter = ctTreeStore.get_node_from_node_name("html");
    CtTreeIter outsideIter = ctTreeStore.get_node_from_node_name("d");
    ASSERT_TRUE(rootIter and insideIter and outsideIter);
    const int64_t rootId = rootIter.get_node_id();
    const int64_t insideId = insideIter.get_node_id();
    const int64_t outsideId = outsideIter.get_node_id();
    CtTimelinePanel* pPanel = pWin->get_timeline_panel();
    pPanel->clear();
    using Summary = std::vector<std::string>;
    const std::string edit = CompoundCommand{""}.getActionType();
    const std::string rootEdited = std::to_string(rootId) + ":" + edit;
    const std::string insideEdited = std::to_string(insideId) + ":" + edit;
    const std::string outsideEdited = std::to_string(outsideId) + ":" + edit;
    const std::string areaProtected = std::to_string(rootId) + ":" + CtTimelinePanel::PROTECTED_ACTION_TYPE;
    const std::string areaVisited = std::to_string(rootId) + ":" + CtTimelinePanel::VISIT_ACTION_TYPE;

    // edits made before the node is protected reach the timeline file
    timeline_edit(pWin, rootId, "Type \"ocelot-root\"");
    timeline_edit(pWin, insideId, "Type \"ocelot-inside\"");
    timeline_edit(pWin, outsideId, "Type \"heron-outside\"");
    EXPECT_EQ((Summary{outsideEdited, insideEdited, rootEdited}), timeline_summary(pWin));
    pWin->update_window_save_needed();
    ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
    ASSERT_NE(std::string::npos, read_whole_file(timelinePath).find("ocelot-inside"));

    // protecting it leaves one "Protected" entry for them, on the root of the area
    CtString error;
    ASSERT_TRUE(areas.protect(rootIter, "swordfish", error)) << error.raw();
    EXPECT_EQ((Summary{outsideEdited, areaProtected}), timeline_summary(pWin));

    // a visit and the edits in the unlocked area
    pPanel->add_visit(ctTreeStore.get_node_from_node_id(insideId));
    EXPECT_EQ((Summary{areaVisited, outsideEdited, areaProtected}), timeline_summary(pWin));
    timeline_edit(pWin, rootId, "Type \"ocelot-root-unlocked\"");
    timeline_edit(pWin, insideId, "Type \"ocelot-inside-unlocked\"");
    const Summary oneStay{areaProtected, areaVisited, outsideEdited, areaProtected};
    EXPECT_EQ(oneStay, timeline_summary(pWin));
    auto* pBridge = pWin->get_command_bridge();
    pBridge->undo();
    pBridge->redo();
    EXPECT_EQ(oneStay, timeline_summary(pWin));
    {
        const CtTimelineEntry entry = pPanel->get_all_entries().front();
        EXPECT_EQ("b", entry.nodeName);
        EXPECT_EQ(std::string{_("Protected")}, entry.actionDescription);
        EXPECT_TRUE(entry.deltaData.empty());
        EXPECT_EQ(-1, entry.regionOffset.value);
    }

    // the entries of a node moved into the area are hidden as well
    timeline_edit(pWin, outsideId, "Type \"ocelot-moved-in\"");
    CtTreeIter outsideParent = ctTreeStore.get_node_from_node_id(outsideId).parent();
    const int64_t outsideParentId = outsideParent ? outsideParent.get_node_id() : 0;
    auto pDocModel = pBridge->getDocumentModel();
    pBridge->pushNodeCommand(std::make_unique<MoveNodeCommand>(
        pDocModel.get(), outsideId, outsideParentId, 0/*oldPosition*/, rootId, 0/*newPosition*/));
    ASSERT_EQ(rootId, areas.enclosing_area_id(ctTreeStore.get_node_from_node_id(outsideId)));
    const Summary allInArea{areaProtected, areaVisited};
    EXPECT_EQ(allInArea, timeline_summary(pWin));

    // a node deleted in the area is not in the tree any more when the entry is made
    pBridge->pushNodeCommand(pWin->get_ct_actions()->node_delete_build_command(ctTreeStore.get_node_from_node_id(outsideId)));
    ASSERT_FALSE(ctTreeStore.get_node_from_node_id(outsideId));
    EXPECT_EQ(allInArea, timeline_summary(pWin));
    pBridge->undo();
    ASSERT_TRUE(ctTreeStore.get_node_from_node_id(outsideId));
    pBridge->redo();
    ASSERT_FALSE(ctTreeStore.get_node_from_node_id(outsideId));
    EXPECT_EQ(allInArea, timeline_summary(pWin));

    ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
    pWin->get_tree_view().set_cursor_safe(ctTreeStore.get_node_from_node_id(rootId));
    ASSERT_TRUE(areas.lock(rootId, error)) << error.raw();
    ASSERT_TRUE(pWin->file_save(true/*need_vacuum*/)); // also without changes
    const std::string timelineBytes = read_whole_file(timelinePath);
    EXPECT_NE(std::string::npos, timelineBytes.find(_("Protected")));
    EXPECT_EQ(std::string::npos, timelineBytes.find("ocelot")) << "protected text in the timeline file";
    EXPECT_EQ(std::string::npos, timelineBytes.find("html")) << "protected node name in the timeline file";

    // without the protection the edits are recorded again
    ASSERT_TRUE(areas.unprotect(rootId, "swordfish", error)) << error.raw();
    timeline_edit(pWin, insideId, "Type \"open again\"");
    EXPECT_EQ((Summary{insideEdited, areaProtected, areaVisited}), timeline_summary(pWin));

    close_window(pWin);
}

// ── entries on an area already in a timeline file are hidden when it opens ───

class ProtectedAreaOldTimeline : public GuiTest, public ::testing::WithParamInterface<bool> {};

TEST_P(ProtectedAreaOldTimeline, EntriesAreHidden)
{
    CtMainWin* pWin1 = new_window();
    pWin1->get_ct_config()->timelineEnabled = GetParam();
    ASSERT_TRUE(pWin1->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    fs::path tmpDoc = pWin1->get_ct_tmp()->getHiddenDirPath("UT_TLCLEAN") / "tlclean.ctbx";
    pWin1->file_save_as(tmpDoc);
    CtTreeStore& ctTreeStore1 = pWin1->get_tree_store();
    CtTreeIter rootIter = ctTreeStore1.get_node_from_node_name("b");
    CtTreeIter insideIter = ctTreeStore1.get_node_from_node_name("html");
    ASSERT_TRUE(rootIter and insideIter);
    const int64_t rootId = rootIter.get_node_id();
    const int64_t insideId = insideIter.get_node_id();
    const int64_t outsideId = ctTreeStore1.get_node_from_node_name("d").get_node_id();
    const std::string insidePath = CtMiscUtil::get_node_hierarchical_name(insideIter, " / ", false/*for_filename*/);
    CtString error;
    ASSERT_TRUE(pWin1->get_protected_areas().protect(rootIter, "swordfish", error)) << error.raw();
    ASSERT_TRUE(pWin1->file_save(false/*need_vacuum*/));
    close_window(pWin1);

    auto f_entry = [](const int64_t nodeId, const std::string& description, const std::string& path){
        CtTimelineEntry entry;
        entry.nodeId = nodeId;
        entry.timestamp = 1000;
        entry.actionDescription = description;
        entry.actionType = "INS";
        entry.nodeName = path;
        entry.nodePath = path;
        return entry;
    };
    {
        auto pStorage = CtTimelineStorage::open(tmpDoc);
        ASSERT_TRUE(pStorage);
        pStorage->writeEntries({f_entry(outsideId, "heron-outside", "d"),
                                f_entry(rootId, "ocelot-root", "b"),
                                f_entry(insideId, "ocelot-inside", insidePath),
                                // written before entries had names
                                f_entry(insideId, "ocelot-nameless", "")});
    }
    const fs::path timelinePath = CtTimelineStorage::get_timeline_file_path(tmpDoc);
    ASSERT_NE(std::string::npos, read_whole_file(timelinePath).find("ocelot-inside"));

    CtMainWin* pWin2 = new_window();
    pWin2->get_ct_config()->timelineEnabled = GetParam();
    pWin2->get_ct_config()->timelineMaxUseDays = 0;
    ASSERT_TRUE(pWin2->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));
    std::string timelineBytes = read_whole_file(timelinePath);
    EXPECT_EQ(std::string::npos, timelineBytes.find("ocelot-root"));
    EXPECT_EQ(std::string::npos, timelineBytes.find("ocelot-inside"));
    EXPECT_NE(std::string::npos, timelineBytes.find("heron-outside")) << "an entry on another node was lost";

    // an entry with no path cannot be told from one on a deleted node until the area opens
    ASSERT_TRUE(pWin2->get_protected_areas().unlock(rootId, "swordfish", error)) << error.raw();
    timelineBytes = read_whole_file(timelinePath);
    EXPECT_EQ(std::string::npos, timelineBytes.find("ocelot"));
    EXPECT_NE(std::string::npos, timelineBytes.find("heron-outside"));
    {
        auto pStorage = CtTimelineStorage::open(tmpDoc);
        ASSERT_TRUE(pStorage);
        EXPECT_EQ((std::vector<std::string>{std::to_string(outsideId) + ":INS",
                                            std::to_string(rootId) + ":" + CtTimelinePanel::PROTECTED_ACTION_TYPE}),
                  timeline_summary(pStorage->readEntries()));
    }

    close_window(pWin2);
}

INSTANTIATE_TEST_SUITE_P(TimelineOnAndOff, ProtectedAreaOldTimeline, ::testing::Bool());

// ── the icon in the tree tells whether the area is locked ───────────────────

TEST_F(ProtectedAreaLock, IconFollowsLockAndUnlock)
{
    CtMainWin* pWin = new_window();
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    fs::path tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_LOCKICON") / "lockicon.ctbx";
    pWin->file_save_as(tmpDoc);

    CtTreeStore& ctTreeStore = pWin->get_tree_store();
    CtTreeIter rootIter = ctTreeStore.get_node_from_node_name("b");
    ASSERT_TRUE(rootIter);
    const int64_t rootId = rootIter.get_node_id();
    const auto f_icon = [&]() { return ctTreeStore.get_node_from_node_id(rootId).get_node_aux_icon(); };
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtString error;
    ASSERT_TRUE(areas.protect(rootIter, "swordfish", error)) << error.raw();
    const std::string iconUnlocked = f_icon();
    EXPECT_FALSE(iconUnlocked.empty());
    {
        // The keys after the icon of the node can be seen on the light page
        CtTreeView& treeView = pWin->get_tree_view();
        treeView.set_cursor_safe(ctTreeStore.get_node_from_node_name("d"));
        QTreeView list; // without a selected row
        list.setModel(treeView.model());
        list.setItemDelegate(treeView.itemDelegate());
        list.resize(400, 400);
        list.expandAll();
        const QModelIndexList found = list.model()->match(list.model()->index(0, 0), Qt::DisplayRole, "b", 1, Qt::MatchExactly | Qt::MatchRecursive);
        ASSERT_EQ(1, found.size());
        const QRect row = list.visualRect(found.at(0));
        const QImage picture = list.viewport()->grab(row).toImage();
        const int size = list.style()->pixelMetric(QStyle::PM_SmallIconSize);
        int numDark{0};
        for (int y = 0; y < picture.height(); ++y) {
            for (int x = size + 2; x < 2 * size; ++x) { // between the icon of the node and the name
                if (picture.pixelColor(x, y).lightness() < 90) ++numDark;
            }
        }
        EXPECT_GT(numDark, 10) << "the keys cannot be seen";
    }

    ASSERT_TRUE(areas.lock(rootId, error)) << error.raw();
    const std::string iconLocked = f_icon();
    EXPECT_FALSE(iconLocked.empty());
    EXPECT_TRUE(iconUnlocked != iconLocked) << "the icon did not change when the area locked";

    ASSERT_TRUE(areas.unlock(rootId, "swordfish", error)) << error.raw();
    EXPECT_TRUE(iconUnlocked == f_icon()) << "the icon did not change back when the area unlocked";

    close_window(pWin);
}

// ── an area is sealed again only when something in it changed ───────────────

class ProtectedAreaSaves : public GuiTest
{
protected:
    void SetUp() override
    {
        pWin = open_document(UT::testCtbDocPath);
        tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_PROTSAVES") / "saves.ctbx";
        ASSERT_TRUE(pWin->file_save_as(tmpDoc));
        const CtTreeIter root = node("b");
        rootId = root.get_node_id();
        ASSERT_TRUE(root.first_child());
        childName = root.first_child().get_node_name();
        CtString error;
        ASSERT_TRUE(pWin->get_protected_areas().protect(root, "swordfish", error)) << error.raw();
        ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
    }
    CtTreeIter node(const CtString& name) { return pWin->get_tree_store().get_node_from_node_name(name); }
    // what is in the file
    std::string mac() { return pWin->get_ct_storage()->get_storage_entity()->read_protected_areas().at(0).envelope.mac; }
    void type(const CtTreeIter& treeIter, const char* text)
    {
        pWin->get_tree_view().set_cursor_safe(treeIter);
        (void)pWin->curr_buffer()->insert(pWin->curr_buffer()->begin(), text);
    }
    // The names and texts of the area in a new window
    std::string area_in_file(const fs::path& filepath)
    {
        CtMainWin* const pWin2 = open_document(filepath);
        CtString error;
        EXPECT_TRUE(pWin2->get_protected_areas().unlock(rootId, "swordfish", error)) << error.raw();
        const CtTreeIter root = pWin2->get_tree_store().get_node_from_node_id(rootId);
        std::string ret = root.get_node_text_buffer()->get_text().raw().substr(0, 6) + "|";
        for (const int64_t nodeId : root.get_children_node_ids()) {
            const CtTreeIter treeIter = pWin2->get_tree_store().get_node_from_node_id(nodeId);
            ret += treeIter.get_node_name().raw() + ":" + treeIter.get_node_text_buffer()->get_text().raw().substr(0, 6) + "|";
        }
        close_window(pWin2);
        return ret;
    }
    CtMainWin* pWin{nullptr};
    fs::path   tmpDoc;
    int64_t    rootId{0};
    CtString   childName;
};

TEST_F(ProtectedAreaSaves, OnlyWhatChangedIsSealed)
{
    const std::string first = mac();
    type(node("d"), "out");
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_EQ(first, mac()) << "a change outside of the area";

    type(node(childName), "inside");
    ASSERT_TRUE(pWin->file_save(false));
    const std::string second = mac();
    EXPECT_NE(first, second);
    EXPECT_NE(std::string::npos, area_in_file(tmpDoc).find(childName.raw() + ":inside")) << area_in_file(tmpDoc);

    // undo is a change too
    pWin->get_ct_actions()->requested_step_back();
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_EQ(std::string::npos, area_in_file(tmpDoc).find(":inside"));

    // locked without changes: the bytes stay
    const std::string third = mac();
    CtString error;
    ASSERT_TRUE(pWin->get_protected_areas().lock(rootId, error));
    ASSERT_TRUE(pWin->file_save(true)); // also without changes
    EXPECT_EQ(third, mac());
    close_window(pWin);
}

TEST_F(ProtectedAreaSaves, LockedBeforeTheSave)
{
    type(node("b"), "secret");
    CtString error;
    ASSERT_TRUE(pWin->get_protected_areas().lock(rootId, error));
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_EQ(0u, area_in_file(tmpDoc).find("secret|"));
    close_window(pWin);
}

// Reading an area changes nothing in the document
TEST_F(ProtectedAreaSaves, LockWithoutChangesNeedsNoSave)
{
    const auto f_needs_save = [this]() { return pWin->get_file_save_needed() or pWin->windowTitle().startsWith("*"); };
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtString error;
    EXPECT_FALSE(f_needs_save());
    for (const CtString& name : {CtString{"b"}, childName, CtString{"d"}}) { // the page that is shown when it is locked
        SCOPED_TRACE(name.raw());
        pWin->get_tree_view().set_cursor_safe(node(name));
        ASSERT_TRUE(areas.lock(rootId, error)) << error.raw();
        QApplication::processEvents();
        EXPECT_FALSE(f_needs_save());
        ASSERT_TRUE(areas.unlock(rootId, "swordfish", error)) << error.raw();
        QApplication::processEvents();
        EXPECT_FALSE(f_needs_save());
    }
    type(node(childName), "inside");
    ASSERT_TRUE(areas.lock(rootId, error)) << error.raw();
    EXPECT_TRUE(f_needs_save());
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_FALSE(f_needs_save());
    EXPECT_NE(std::string::npos, area_in_file(tmpDoc).find(childName.raw() + ":inside")) << area_in_file(tmpDoc);
    close_window(pWin);
}

TEST_F(ProtectedAreaSaves, DeletedPageAndAnExportBeforeTheSave)
{
    const int64_t childId = node(childName).get_node_id();
    ASSERT_NE(std::string::npos, area_in_file(tmpDoc).find("|" + childName.raw() + ":"));
    pWin->get_command_bridge()->pushNodeCommand(pWin->get_ct_actions()->node_delete_build_command(node(childName)));
    pWin->update_window_save_needed(CtSaveNeededUpdType::book);
    ASSERT_FALSE(pWin->get_tree_store().get_node_from_node_id(childId));
    const fs::path copy = tmpDoc.parent_path() / "copy.ctbx";
    CtString error;
    const std::unique_ptr<CtStorageControl> pCopy{CtStorageControl::save_as(pWin, copy, error, CtExporting::ALL_TREE)};
    ASSERT_TRUE(pCopy) << error.raw();
    EXPECT_EQ(std::string::npos, area_in_file(copy).find("|" + childName.raw() + ":"));
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_EQ(std::string::npos, area_in_file(tmpDoc).find("|" + childName.raw() + ":")) << "the page is back";
    close_window(pWin);
}

TEST_F(ProtectedAreaSaves, UnlockShowsThePageOnTheScreen)
{
    CtProtectedAreas& areas = pWin->get_protected_areas();
    CtTextView& view = pWin->get_text_view();
    pWin->get_tree_view().set_cursor_safe(node("b"));
    const std::string text = view.get_buffer()->get_text().raw();
    ASSERT_FALSE(text.empty());
    CtString error;
    ASSERT_TRUE(areas.lock(rootId, error)) << error.raw();
    QApplication::processEvents();
    EXPECT_EQ("", view.get_buffer()->get_text().raw());
    ASSERT_TRUE(areas.unlock(rootId, "swordfish", error)) << error.raw();
    QApplication::processEvents();
    EXPECT_EQ(text, view.get_buffer()->get_text().raw());
    // what is typed now is in the page of the node
    (void)view.get_buffer()->insert(view.get_buffer()->begin(), "secret");
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_EQ(0u, area_in_file(tmpDoc).find("secret|"));
    close_window(pWin);
}

TEST_F(ProtectedAreaSaves, AreaThatCannotBeEncryptedStopsTheSave)
{
    const auto f_bytes = [](const fs::path& filepath) { return fs::file_get_contents(filepath.string()); };
    const auto f_rows = [this]() {
        std::string rows;
        sqlite3* pDb{nullptr};
        EXPECT_EQ(SQLITE_OK, sqlite3_open_v2(tmpDoc.string().c_str(), &pDb, SQLITE_OPEN_READONLY, nullptr));
        const auto f_add = [](void* pRows, int num, char** values, char**) {
            for (int i = 0; i < num; ++i) *static_cast<std::string*>(pRows) += std::string{values[i] ? values[i] : "NULL"} + "|";
            return 0;
        };
        for (const char* query : {"SELECT node_id, name, txt, level FROM node ORDER BY node_id", "SELECT * FROM children ORDER BY node_id",
                                  "SELECT node_id, hex(payload) FROM protected_area ORDER BY node_id"}) {
            EXPECT_EQ(SQLITE_OK, sqlite3_exec(pDb, query, f_add, &rows, nullptr)) << sqlite3_errmsg(pDb);
        }
        sqlite3_close(pDb);
        return rows;
    };
    const fs::path otherDoc = tmpDoc.parent_path() / "other.ctbx", newDoc = tmpDoc.parent_path() / "new.ctbx";
    std::ofstream{otherDoc.string(), std::ios::binary} << "another document";
    const auto f_num_files = [this]() { return std::distance(std::filesystem::directory_iterator{tmpDoc.parent_path().string()}, std::filesystem::directory_iterator{}); };

    type(node(childName), "inside");
    type(node("d"), "outside");
    CtTreeIter child = node(childName);
    const CtTextBufferPtr pBuffer = child.get_node_text_buffer();
    child.set_node_text_buffer(CtTextBufferPtr{}); // a page that cannot be read: it has no row in the file
    const auto numFiles = f_num_files();
    CtConfig* const pConfig = pWin->get_ct_config();
    const bool backupCopy = pConfig->backupCopy;
    for (const bool withBackup : {true, false}) {
        SCOPED_TRACE(withBackup);
        pConfig->backupCopy = withBackup;
        const std::string before = f_rows();
        EXPECT_EQ(std::string::npos, before.find("outside"));
        CtString error;
        EXPECT_FALSE(pWin->get_ct_storage()->save(false/*need_vacuum*/, error));
        EXPECT_FALSE(error.empty());
        EXPECT_TRUE(before == f_rows()) << "the file was changed by a save that stopped";
    }
    pConfig->backupCopy = backupCopy;
    for (const CtExporting exporting : {CtExporting::NONESAVEAS, CtExporting::ALL_TREE}) {
        CtString error;
        EXPECT_FALSE(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(pWin, otherDoc, error, exporting)});
        EXPECT_FALSE(error.empty());
        EXPECT_TRUE(fs::is_regular_file(otherDoc)) << "the file that was there is lost";
        if (fs::is_regular_file(otherDoc)) { EXPECT_EQ("another document", f_bytes(otherDoc)); }
        EXPECT_FALSE(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(pWin, newDoc, error, exporting)});
        EXPECT_FALSE(fs::exists(newDoc));
        std::ofstream{otherDoc.string(), std::ios::binary} << "another document";
    }
    EXPECT_EQ(numFiles, f_num_files());

    // everything is written once the page can be read
    child.set_node_text_buffer(pBuffer);
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_NE(std::string::npos, area_in_file(tmpDoc).find(childName.raw() + ":inside"));
    CtString error;
    ASSERT_TRUE(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(pWin, otherDoc, error, CtExporting::ALL_TREE)}) << error.raw();
    EXPECT_NE(std::string::npos, area_in_file(otherDoc).find(childName.raw() + ":inside"));
    close_window(pWin);
}

// The record of a deleted area stays in memory, because undo brings the area back.
// The parameters: whether the area is locked, the saves between the deletion and its undo
class ProtectedAreaDeleted : public ProtectedAreaSaves, public ::testing::WithParamInterface<std::tuple<bool, int>> {};

TEST_P(ProtectedAreaDeleted, SavedAgainAfterUndo)
{
    const auto [isLocked, numSaves] = GetParam();
    const auto f_num_in_file = [this]() { return pWin->get_ct_storage()->get_storage_entity()->read_protected_areas().size(); };
    const auto f_save = [this]() {
        pWin->update_window_save_needed(CtSaveNeededUpdType::book);
        return pWin->file_save(false);
    };
    type(node(childName), "inside");
    ASSERT_TRUE(f_save());
    CtString error;
    if (isLocked) { ASSERT_TRUE(pWin->get_protected_areas().lock(rootId, error)) << error.raw(); }
    ASSERT_TRUE(f_save());
    ASSERT_EQ(1u, f_num_in_file());

    pWin->get_command_bridge()->pushNodeCommand(pWin->get_ct_actions()->node_delete_build_command(node("b")));
    ASSERT_FALSE(node("b"));
    for (int i = 0; i < numSaves; ++i) {
        ASSERT_TRUE(f_save());
        EXPECT_EQ(0u, f_num_in_file());
    }
    pWin->get_ct_actions()->requested_step_back();
    ASSERT_TRUE(node("b"));
    ASSERT_TRUE(f_save());
    ASSERT_EQ(1u, f_num_in_file()) << "the content of the area is lost";
    EXPECT_NE(std::string::npos, area_in_file(tmpDoc).find(childName.raw() + ":inside")) << area_in_file(tmpDoc);
    close_window(pWin);
}

INSTANTIATE_TEST_SUITE_P(LockedAndSaves, ProtectedAreaDeleted, ::testing::Combine(::testing::Bool(), ::testing::Values(0, 1, 2)));

// ---- What is locked

// Also with a window that asks for the password
class ProtectedAreaLocked : public ProtectedAreaSaves
{
protected:
    void SetUp() override {
        ProtectedAreaSaves::SetUp();
        CtString error;
        ASSERT_TRUE(pWin->get_protected_areas().lock(rootId, error)) << error.raw();
    }
    void TearDown() override { close_window(pWin); }
    CtTreeIter with_id(const int64_t nodeId) { return pWin->get_tree_store().get_node_from_node_id(nodeId); }
    void ask_for_the_password()
    {
        close_window(pWin);
        pWin = _app.create_window(false/*no_gui*/);
        ASSERT_TRUE(pWin->file_open(tmpDoc, "d", ""));
        ASSERT_TRUE(pWin->get_protected_areas().is_locked(rootId));
    }
    // Empty: cancelled
    void with_password(const char* password, const std::function<void()>& f_action)
    {
        numQuestions = 0;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (not pDialog) return;
            ++numQuestions;
            if (pDialog->objectName() != "ask_password" or not *password) return pDialog->reject();
            pDialog->findChild<QLineEdit*>()->setText(password);
            pDialog->accept();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f_action();
        CtDialogs::set_no_gui(true);
    }
    int numQuestions{0};
};

// It would be in no file: only the encrypted text of the area is written
TEST_F(ProtectedAreaLocked, NoNodeGoesIn)
{
    CtActions* const pActions = pWin->get_ct_actions();
    const int64_t movedId = node("d").get_node_id();
    pWin->get_tree_view().set_cursor_safe(node("d"));
    pActions->node_move_after(node("d"), with_id(rootId));
    pActions->move_to_parent("b");
    EXPECT_FALSE(with_id(rootId).first_child());
    // the one below the area, with Move Right
    pActions->node_move_after(node("d"), with_id(rootId).parent(), with_id(rootId));
    pWin->get_tree_view().set_cursor_safe(node("d"));
    pActions->node_right();
    EXPECT_FALSE(with_id(rootId).first_child());
    EXPECT_FALSE(pActions->node_child_exist_or_create(with_id(rootId), "new"));
    CtImportedNode imported{"imported.txt", "imported"};
    imported.xml_content->create_root_node("root");
    pActions->import_nodes(imported, with_id(rootId));
    EXPECT_FALSE(with_id(rootId).first_child());
    ASSERT_TRUE(with_id(movedId));

    ask_for_the_password();
    const auto f_move = [&]() { pWin->get_ct_actions()->node_move_after(with_id(movedId), with_id(rootId)); };
    with_password("", f_move);
    EXPECT_EQ(1, numQuestions);
    EXPECT_FALSE(with_id(rootId).first_child());
    with_password("swordfish", f_move);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(rootId, with_id(movedId).parent().get_node_id());
    EXPECT_FALSE(with_id(rootId).get_children_node_ids().size() < 2u) << "the ones that were in the area";
    CtString error;
    ASSERT_TRUE(pWin->get_protected_areas().lock(rootId, error)) << error.raw();
    pWin->get_tree_view().set_cursor_safe(node("e"));
    with_password("swordfish", [&]() { (void)pWin->get_ct_actions()->node_child_exist_or_create(with_id(rootId), "new"); });
    ASSERT_TRUE(pWin->file_save(false));
    const std::string inFile = area_in_file(tmpDoc);
    EXPECT_NE(std::string::npos, inFile.find("|d:")) << inFile;
    EXPECT_NE(std::string::npos, inFile.find("|new:")) << inFile;
    EXPECT_NE(std::string::npos, inFile.find(childName.raw() + ":")) << inFile;
}

TEST_F(ProtectedAreaLocked, ACopyIsNotEmpty)
{
    const auto f_num_nodes = [this]() {
        int num{0};
        (void)pWin->get_tree_store().foreach([&num](CtTreeIter&) { ++num; return false; });
        return num;
    };
    const auto f_duplicate = [this]() { pWin->get_ct_actions()->node_subnodes_paste2(with_id(rootId), pWin); };
    int numNodes = f_num_nodes();
    f_duplicate();
    EXPECT_EQ(0, pWin->get_ct_actions()->node_duplicate_cli(rootId, nullptr));
    EXPECT_EQ(numNodes, f_num_nodes());

    ask_for_the_password();
    numNodes = f_num_nodes();
    with_password("", f_duplicate);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(numNodes, f_num_nodes());
    with_password("swordfish", f_duplicate);
    const CtTreeIter copy = pWin->curr_tree_iter(), root = with_id(rootId);
    ASSERT_NE(rootId, copy.get_node_id());
    EXPECT_EQ(root.get_node_name().raw(), copy.get_node_name().raw());
    EXPECT_FALSE(copy.get_node_text_buffer()->get_text().empty());
    EXPECT_EQ(root.get_node_text_buffer()->get_text().raw(), copy.get_node_text_buffer()->get_text().raw());
    EXPECT_EQ(root.get_children_node_ids().size(), copy.get_children_node_ids().size());
    EXPECT_GT(copy.get_children_node_ids().size(), 0u);
}

// What is locked cannot come back with undo or redo
class ProtectedAreaHistory : public ProtectedAreaSaves
{
protected:
    void TearDown() override { close_window(pWin); }
    void undo_all() { for (int i = 0; i < 20; ++i) pWin->get_ct_actions()->requested_step_back(); }
    void redo_all() { for (int i = 0; i < 20; ++i) pWin->get_ct_actions()->requested_step_ahead(); }
    void delete_node(const CtTreeIter& treeIter) { pWin->get_command_bridge()->pushNodeCommand(pWin->get_ct_actions()->node_delete_build_command(treeIter)); }
    CtTreeIter root() { return pWin->get_tree_store().get_node_from_node_id(rootId); }
};

TEST_F(ProtectedAreaHistory, DeletedAreaLocks)
{
    type(node(childName), "inside");
    (void)pWin->get_ct_actions()->node_child_exist_or_create(root(), "new");
    type(node("d"), "outside");
    delete_node(root());
    CtProtectedAreas& areas = pWin->get_protected_areas();
    EXPECT_TRUE(areas.is_unlocked(rootId));
    areas.lock_all();
    EXPECT_FALSE(areas.is_unlocked(rootId));
    pWin->get_tree_view().set_cursor_safe(node("e")); // its page can be changed
    undo_all();
    EXPECT_FALSE(root());
    EXPECT_FALSE(node(childName));
    EXPECT_NE(0u, node("d").get_node_text_buffer()->get_text().raw().find("outside")) << "the other changes can still be undone";
    redo_all();
    EXPECT_FALSE(root());
    EXPECT_TRUE(pWin->file_save(false));
}

TEST_F(ProtectedAreaHistory, NodesThatLeftTheArea)
{
    CtActions* const pActions = pWin->get_ct_actions();
    const int64_t outId = pActions->node_child_exist_or_create(root(), "out").get_node_id();
    type(node(childName), "inside");
    delete_node(node(childName));
    CtDocumentModel* const pModel = pWin->get_command_bridge()->getDocumentModel().get();
    pWin->get_command_bridge()->pushNodeCommand(std::make_unique<MoveNodeCommand>(pModel, outId, rootId, node("out").get_position(), 0, 0));
    pWin->get_protected_areas().lock_all();
    ASSERT_TRUE(pWin->get_protected_areas().is_locked(rootId));
    undo_all();
    EXPECT_FALSE(root().first_child());
    ASSERT_TRUE(node("out"));
    EXPECT_FALSE(node("out").parent());
}

TEST_F(ProtectedAreaHistory, NodeThatWasNotAddedInTheEnd)
{
    (void)pWin->get_ct_actions()->node_child_exist_or_create(root(), "new");
    pWin->get_ct_actions()->requested_step_back();
    ASSERT_FALSE(node("new"));
    pWin->get_protected_areas().lock_all();
    redo_all();
    EXPECT_FALSE(root().first_child());
}

// Exports to another Morello document
class ProtectedAreaExport : public ProtectedAreaSaves
{
protected:
    void SetUp() override {
        ProtectedAreaSaves::SetUp();
        type(node("b"), "ocelot "); // not saved yet
        type(node(INSIDE), "puma ");
        numInside = node("b").get_children_node_ids().size();
        numBelow = node(INSIDE).get_children_node_ids().size();
        ASSERT_GT(numBelow, 0u);
    }
    void TearDown() override {
        if (pExported) close_window(pExported);
        close_window(pWin);
    }
    CtProtectedAreas& areas() { return pWin->get_protected_areas(); }
    void lock(const int64_t nodeId) {
        CtString error;
        ASSERT_TRUE(areas().lock(nodeId, error)) << error.raw();
    }
    // Opens the new file, and gives the node that was selected
    CtTreeIter export_node(const CtString& name, const CtExporting exporting, const int end = -1) {
        pWin->get_tree_view().set_cursor_safe(node(name));
        if (pExported) close_window(pExported);
        exported = tmpDoc.parent_path() / "exported.ctbx";
        CtString error;
        EXPECT_TRUE(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(pWin, exported, error, exporting, 0, end)}) << error.raw();
        pExported = open_document(exported);
        return pExported->get_tree_store().get_node_from_node_name(name);
    }
    static std::string text(const CtTreeIter& treeIter) { return treeIter.get_node_text_buffer()->get_text().raw(); }
    // An area in the new file: only its password shows the content
    void expect_encrypted(const int64_t areaId, const std::string& expectedText, const size_t numNodes) {
        for (const char* secret : {"ocelot", "puma"}) EXPECT_EQ(std::string::npos, read_whole_file(exported).find(secret)) << secret;
        const CtTreeIter root = pExported->get_tree_store().get_node_from_node_id(areaId);
        ASSERT_TRUE(root);
        EXPECT_EQ("", text(root));
        EXPECT_FALSE(root.first_child());
        CtString error;
        ASSERT_TRUE(pExported->get_protected_areas().unlock(areaId, "swordfish", error)) << error.raw();
        EXPECT_EQ(expectedText, text(root));
        EXPECT_EQ(numNodes, root.get_children_node_ids().size());
    }
    void expect_not_encrypted(const CtTreeIter& treeIter, const std::string& expectedText, const size_t numNodes) {
        ASSERT_TRUE(treeIter);
        EXPECT_FALSE(pExported->get_protected_areas().has_any());
        EXPECT_EQ(expectedText, text(treeIter));
        EXPECT_EQ(numNodes, treeIter.get_children_node_ids().size());
    }

    static constexpr const char* INSIDE{"sh"}; // a node of the area with subnodes
    CtMainWin* pExported{nullptr};
    fs::path   exported;
    size_t     numInside{0u}, numBelow{0u};
};

TEST_F(ProtectedAreaExport, WithTheSubnodesItStaysEncrypted)
{
    const std::string rootText = text(node("b"));
    for (const bool isLocked : {false, true}) {
        if (isLocked) lock(rootId);
        for (const CtExporting exporting : {CtExporting::CURRENT_NODE_AND_SUBNODES, CtExporting::ALL_TREE}) {
            SCOPED_TRACE(std::to_string(isLocked) + " " + std::to_string(static_cast<int>(exporting)));
            (void)export_node("b", exporting);
            expect_encrypted(rootId, rootText, numInside);
        }
    }
}

TEST_F(ProtectedAreaExport, PartOfAnUnlockedArea)
{
    const std::string rootText = text(node("b")), insideText = text(node(INSIDE));
    expect_not_encrypted(export_node("b", CtExporting::CURRENT_NODE), rootText, 0u);
    expect_not_encrypted(export_node("b", CtExporting::SELECTED_TEXT, 6), "ocelot", 0u);
    expect_not_encrypted(export_node(INSIDE, CtExporting::CURRENT_NODE), insideText, 0u);
    expect_not_encrypted(export_node(INSIDE, CtExporting::SELECTED_TEXT, 4), "puma", 0u);
    expect_not_encrypted(export_node(INSIDE, CtExporting::CURRENT_NODE_AND_SUBNODES), insideText, numBelow);
    // the areas of other nodes stay where they are
    expect_not_encrypted(export_node("d", CtExporting::CURRENT_NODE_AND_SUBNODES), text(node("d")), node("d").get_children_node_ids().size());
    // and the document did not change
    EXPECT_TRUE(areas().is_unlocked(rootId));
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_EQ(0u, area_in_file(tmpDoc).find("ocelot|"));
}

TEST_F(ProtectedAreaExport, AreaBelowTheExportedNode)
{
    CtString error;
    ASSERT_TRUE(areas().unprotect(rootId, "swordfish", error)) << error.raw();
    ASSERT_TRUE(areas().protect(node(INSIDE), "swordfish", error)) << error.raw();
    const int64_t areaId = node(INSIDE).get_node_id();
    const std::string rootText = text(node("b")), insideText = text(node(INSIDE));
    for (const bool isLocked : {false, true}) {
        SCOPED_TRACE(isLocked);
        if (isLocked) lock(areaId);
        const CtTreeIter root = export_node("b", CtExporting::CURRENT_NODE_AND_SUBNODES);
        ASSERT_TRUE(root);
        EXPECT_EQ(rootText, text(root));
        EXPECT_EQ(numInside - numBelow, root.get_children_node_ids().size());
        CtProtectedAreas& exportedAreas = pExported->get_protected_areas();
        ASSERT_TRUE(exportedAreas.unlock(areaId, "swordfish", error)) << error.raw();
        EXPECT_EQ(insideText, text(pExported->get_tree_store().get_node_from_node_id(areaId)));
        EXPECT_EQ(numInside, root.get_children_node_ids().size());
        EXPECT_EQ(std::string::npos, read_whole_file(exported).find("puma"));
    }
}

// The warning comes only when something is left out
TEST_F(ProtectedAreaExport, Warning)
{
    ASSERT_TRUE(pWin->file_save(false));
    close_window(pWin);
    pWin = _app.create_window(false/*no_gui*/);
    ASSERT_TRUE(pWin->file_open(tmpDoc, "d", ""));
    // Chooses what to export, answers no to the warning, and cancels the choice of the file
    const auto f_export = [this](const int radio) {
        std::string seen;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                seen += "warning ";
                pBox->button(QMessageBox::No)->click();
            }
            else if (auto pFiles = qobject_cast<QFileDialog*>(pModal)) {
                seen += "file ";
                pFiles->reject();
            }
            else if (auto pDialog = qobject_cast<QDialog*>(pModal)) {
                pDialog->findChildren<QRadioButton*>().at(radio)->setChecked(true);
                pDialog->accept();
            }
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        pWin->get_ct_actions()->export_to_ct();
        CtDialogs::set_no_gui(true);
        return seen;
    };
    constexpr int NODE{1}, NODE_AND_SUBNODES{2}, ALL_TREE{3};
    ASSERT_TRUE(areas().is_locked(rootId));
    for (const int radio : {NODE, NODE_AND_SUBNODES, ALL_TREE}) EXPECT_EQ("file ", f_export(radio)) << "a node outside of the area, " << radio;
    CtString error;
    ASSERT_TRUE(areas().unlock(rootId, "swordfish", error)) << error.raw();
    pWin->get_tree_view().set_cursor_safe(node("b"));
    for (const int radio : {NODE, NODE_AND_SUBNODES, ALL_TREE}) EXPECT_EQ("file ", f_export(radio)) << "unlocked, " << radio;
    lock(rootId);
    ASSERT_EQ(rootId, pWin->curr_tree_iter().get_node_id());
    EXPECT_EQ("warning ", f_export(NODE));
    for (const int radio : {NODE_AND_SUBNODES, ALL_TREE}) EXPECT_EQ("file ", f_export(radio)) << "locked, " << radio;
}

// ---- Nodes that go in or out of an area, and what is then in the file

class ProtectedAreaMoves : public ProtectedAreaSaves
{
protected:
    void SetUp() override {
        ProtectedAreaSaves::SetUp();
        // a second area with a page below another one, saved without protection
        topId = add(CtTreeIter{}, "top", "toptext");
        rootId2 = add(with_id(topId), "area", "areatext");
        insideId = add(with_id(rootId2), "inside", "puma");
        belowId = add(with_id(insideId), "below", "puma below");
        outsideId = add(CtTreeIter{}, "outside", "outsidetext");
        ASSERT_TRUE(save());
    }
    void TearDown() override { close_window(pWin); }
    CtTreeIter with_id(const int64_t nodeId) { return pWin->get_tree_store().get_node_from_node_id(nodeId); }
    CtActions* actions() { return pWin->get_ct_actions(); }
    int64_t add(const CtTreeIter& parentIter, const char* name, const char* text) {
        const int64_t nodeId = actions()->node_child_exist_or_create(parentIter, name).get_node_id();
        type(with_id(nodeId), text);
        return nodeId;
    }
    void protect() {
        CtString error;
        ASSERT_TRUE(pWin->get_protected_areas().protect(with_id(rootId2), "swordfish", error)) << error.raw();
    }
    void lock() {
        CtString error;
        ASSERT_TRUE(pWin->get_protected_areas().lock(rootId2, error)) << error.raw();
    }
    void unlock() {
        CtString error;
        ASSERT_TRUE(pWin->get_protected_areas().unlock(rootId2, "swordfish", error)) << error.raw();
    }
    bool save() {
        pWin->update_window_save_needed(CtSaveNeededUpdType::book);
        return pWin->file_save(false);
    }
    void reopen() { ASSERT_TRUE(pWin->file_open(tmpDoc, "", "", true/*is_reload*/)) << "the document does not open"; }
    std::string text(const int64_t nodeId) {
        const CtTreeIter treeIter = with_id(nodeId);
        return treeIter ? treeIter.get_node_text_buffer()->get_text().raw() : "no node";
    }
    int64_t parent_of(const int64_t nodeId) {
        const CtTreeIter parentIter = with_id(nodeId).parent();
        return parentIter ? parentIter.get_node_id() : 0;
    }
    // Also with the question of a move out of an area, answered with yes
    void move(const int64_t nodeId, const int64_t newParentId) {
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, []() {
            if (auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) pBox->button(QMessageBox::Yes)->click();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        actions()->node_move_after(with_id(nodeId), 0 != newParentId ? with_id(newParentId) : CtTreeIter{});
        CtDialogs::set_no_gui(true);
        ASSERT_EQ(newParentId, parent_of(nodeId));
    }
    std::string sql(const std::string& query) {
        sqlite3* pDb{nullptr};
        EXPECT_EQ(SQLITE_OK, sqlite3_open_v2(tmpDoc.string().c_str(), &pDb, SQLITE_OPEN_READWRITE, nullptr));
        std::string ret;
        const auto f_add = [](void* pRet, int, char** values, char**) {
            *static_cast<std::string*>(pRet) += std::string{values[0] ? values[0] : "NULL"} + "|";
            return 0;
        };
        EXPECT_EQ(SQLITE_OK, sqlite3_exec(pDb, query.c_str(), f_add, &ret, nullptr)) << sqlite3_errmsg(pDb);
        sqlite3_close(pDb);
        return ret;
    }
    // The pages below the root have no rows, and come back once with the password
    void expect_encrypted_in_file() {
        EXPECT_EQ("", sql("SELECT name FROM node WHERE name IN ('inside', 'below') OR txt LIKE '%puma%'"));
        EXPECT_EQ("0|", sql("SELECT count(*) FROM children WHERE father_id IN (" + std::to_string(rootId2) + "," + std::to_string(insideId) + ")"));
        EXPECT_EQ(std::string::npos, read_whole_file(tmpDoc).find("puma"));
        reopen();
        EXPECT_FALSE(with_id(rootId2).first_child());
        unlock();
        EXPECT_EQ(2u, with_id(rootId2).get_children_node_ids().size());
        EXPECT_EQ("puma", text(insideId));
        EXPECT_EQ("puma below", text(belowId));
    }
    int64_t topId{0}, rootId2{0}, insideId{0}, belowId{0}, outsideId{0};
};

TEST_F(ProtectedAreaMoves, ANodeLeaves)
{
    protect();
    ASSERT_TRUE(save());
    move(insideId, 0);
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ(0, parent_of(insideId));
    EXPECT_EQ("puma", text(insideId));
    EXPECT_EQ(insideId, parent_of(belowId));
    EXPECT_EQ("puma below", text(belowId));
    unlock();
    EXPECT_FALSE(with_id(rootId2).first_child());
}

TEST_F(ProtectedAreaMoves, ANodeLeavesBeforeTheFirstSaveOfTheArea)
{
    protect();
    move(belowId, 0);
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ("puma below", text(belowId));
    EXPECT_FALSE(with_id(insideId));
    unlock();
    EXPECT_EQ("puma", text(insideId));
}

TEST_F(ProtectedAreaMoves, ANodeGoesInAndUndo)
{
    protect();
    ASSERT_TRUE(save());
    for (const bool isSavedInside : {false, true}) {
        SCOPED_TRACE(isSavedInside);
        const int64_t areaId = rootId2;
        move(outsideId, areaId);
        if (isSavedInside) {
            ASSERT_TRUE(save());
            EXPECT_EQ("", sql("SELECT name FROM node WHERE name = 'outside'"));
        }
        actions()->requested_step_back();
        ASSERT_EQ(0, parent_of(outsideId));
        ASSERT_TRUE(save());
        reopen();
        EXPECT_EQ(0, parent_of(outsideId));
        EXPECT_EQ("outsidetext", text(outsideId));
        unlock();
    }
}

// Inside of the area. The parameters: to the right (or to the left), and whether a lock or a save comes first
class ProtectedAreaMovesInside : public ProtectedAreaMoves, public ::testing::WithParamInterface<std::tuple<bool, bool>> {};

TEST_P(ProtectedAreaMovesInside, MoveAndTextAreKept)
{
    const auto [isRight, isLock] = GetParam();
    // The page has the same place in the list of the area, and the same number among its siblings, before and after
    const int64_t movedId = add(with_id(isRight ? rootId2 : insideId), "moved", "moved text");
    const int64_t newParentId = isRight ? insideId : rootId2;
    protect();
    ASSERT_TRUE(save());
    reopen();
    unlock();
    type(with_id(movedId), "typed ");
    move(movedId, newParentId);
    (void)pWin->curr_buffer()->insert(pWin->curr_buffer()->begin(), "after ");
    if (isLock) lock();
    ASSERT_TRUE(pWin->file_save(false));
    reopen();
    unlock();
    EXPECT_EQ(newParentId, parent_of(movedId));
    EXPECT_EQ("after typed moved text", text(movedId));
}

INSTANTIATE_TEST_SUITE_P(ProtectedArea, ProtectedAreaMovesInside, ::testing::Combine(::testing::Bool(), ::testing::Bool()));

// Changes in an area that is locked before the next save
TEST_F(ProtectedAreaMoves, UndoWithTheListBeforeALock)
{
    protect();
    type(with_id(insideId), "typed ");
    ASSERT_TRUE(save());
    pWin->get_command_bridge()->undo(1);
    ASSERT_EQ("puma", text(insideId));
    lock();
    unlock();
    EXPECT_EQ("puma", text(insideId));
}

TEST_F(ProtectedAreaMoves, TypedAfterAnUndoneDeletionBeforeALock)
{
    protect();
    pWin->get_command_bridge()->pushNodeCommand(actions()->node_delete_build_command(with_id(insideId)));
    actions()->requested_step_back();
    ASSERT_TRUE(save());
    type(with_id(belowId), "typed ");
    lock();
    unlock();
    EXPECT_EQ("typed puma below", text(belowId));
}

TEST_F(ProtectedAreaMoves, TheAreaMovesBeforeItsFirstSave)
{
    protect();
    move(rootId2, outsideId);
    ASSERT_TRUE(save());
    expect_encrypted_in_file();
    EXPECT_EQ(outsideId, parent_of(rootId2));
}

TEST_F(ProtectedAreaMoves, TheParentOfTheAreaMovesBeforeItsFirstSave)
{
    protect();
    move(topId, outsideId);
    ASSERT_TRUE(save());
    expect_encrypted_in_file();
    EXPECT_EQ("toptext", text(topId));
}

TEST_F(ProtectedAreaMoves, TheAreaIsDeletedAndBackBeforeItsFirstSave)
{
    protect();
    pWin->get_command_bridge()->pushNodeCommand(actions()->node_delete_build_command(with_id(rootId2)));
    ASSERT_FALSE(with_id(rootId2));
    actions()->requested_step_back();
    ASSERT_TRUE(with_id(rootId2));
    ASSERT_TRUE(save());
    expect_encrypted_in_file();
}

// ---- The drawings in the page of the root, after it was locked and unlocked

class ProtectedAreaRootDrawing : public ProtectedAreaMoves
{
protected:
    void SetUp() override {
        ProtectedAreaMoves::SetUp();
        CtDrawingCanvas canvas;
        canvas.width = 70.0;
        canvas.height = 80.0;
        canvas.name = "sketch";
        CtDrawingStroke stroke;
        stroke.points = {{1.0, 2.0}, {3.0, 4.0}};
        canvas.strokes.push_back(stroke);
        const auto pModel = pWin->get_command_bridge()->getDocumentModel();
        pModel->getNodeById(rootId2)->getDrawingCanvasesMut().push_back(canvas);
        pModel->notifyNodeDrawingChanged(rootId2);
        protect();
        ASSERT_TRUE(save());
        lock();
        unlock();
    }
    std::string drawings(const int64_t nodeId) {
        std::string ret;
        for (const CtDrawingCanvas& canvas : pWin->get_node_drawing_canvases(with_id(nodeId))) ret += canvas.name + ":" + std::to_string(canvas.strokes.size()) + "|";
        return ret;
    }
};

TEST_F(ProtectedAreaRootDrawing, IsInTheTreeAndInACopy)
{
    EXPECT_EQ("sketch:1|", drawings(rootId2));
    EXPECT_EQ(1u, with_id(rootId2).get_drawing_canvases().size()) << "the exports and the AI agents read it here";
    const int64_t copyId = actions()->node_duplicate_cli(rootId2, nullptr);
    ASSERT_GT(copyId, 0);
    EXPECT_EQ("sketch:1|", drawings(copyId));
}

TEST_F(ProtectedAreaRootDrawing, SurvivesADeletionThatIsUndone)
{
    pWin->get_command_bridge()->pushNodeCommand(actions()->node_delete_build_command(with_id(rootId2)));
    actions()->requested_step_back();
    ASSERT_TRUE(with_id(rootId2));
    EXPECT_EQ("sketch:1|", drawings(rootId2));
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ("", drawings(rootId2));
    unlock();
    EXPECT_EQ("sketch:1|", drawings(rootId2));
}

// ---- The numbers of the nodes in a locked area

class ProtectedAreaNumbers : public ProtectedAreaMoves
{
protected:
    void SetUp() override {
        ProtectedAreaMoves::SetUp();
        // the highest number of the document, with links to it from inside and from outside
        lastId = add(with_id(rootId2), "last", "lasttext");
        ASSERT_EQ(lastId + 1, pWin->get_tree_store().node_id_get());
        const CtString link{"node " + std::to_string(lastId)};
        add_link(insideId, link);
        add_link(belowId, link + " the anchor");
        add_link(outsideId, link);
        pWin->get_tree_store().bookmarks_add(lastId);
        protect();
        ASSERT_TRUE(save());
    }
    void add_link(const int64_t nodeId, const CtString& link) {
        CtNodeContent content;
        content.append("link", {{CtConst::TAG_LINK, link}});
        CtWidgetDesc picture{CtAnchWidgType::ImagePng};
        picture.contentData = CtBase64::encode(fs::file_get_contents(UT::testImagePng));
        picture.setProperty("link", link);
        content.append(picture);
        CtTreeIter treeIter = with_id(nodeId);
        const CtTextBufferPtr pBuffer = pWin->get_new_text_buffer();
        buildBufferFromContent(content, pBuffer);
        treeIter.set_node_text_buffer(pBuffer, true/*isEdit*/);
        treeIter.pending_edit_db_node_buff();
    }
    std::string links(const int64_t nodeId) {
        std::string ret;
        const CtNodeContent content = buildContentFromBuffer(with_id(nodeId).get_node_text_buffer());
        for (const CtContentElement& element : content.getElements()) {
            if (element.isWidget()) ret += "picture " + element.widget.getLink() + "|";
            else if (element.textSpan.attributes.count(CtConst::TAG_LINK)) ret += element.textSpan.attributes.at(CtConst::TAG_LINK) + "|";
        }
        return ret;
    }
    int num_with_id(const int64_t nodeId) {
        int num{0};
        (void)pWin->get_tree_store().foreach([&](CtTreeIter& treeIter) { num += treeIter.get_node_id() == nodeId; return false; });
        return num;
    }
    int64_t lastId{0};
};

TEST_F(ProtectedAreaNumbers, AreNotUsedAgain)
{
    const auto f_next = [this]() { return pWin->get_tree_store().node_id_get(); };
    lock();
    EXPECT_EQ(lastId + 1, f_next()) << "locked";
    ASSERT_TRUE(save());
    EXPECT_EQ(lastId + 1, f_next()) << "locked and saved";
    reopen();
    EXPECT_EQ(lastId + 1, f_next()) << "opened";
    const int64_t newId = add(CtTreeIter{}, "new", "newtext");
    ASSERT_TRUE(save());
    unlock();
    EXPECT_EQ("lasttext", text(lastId));
    EXPECT_EQ("newtext", text(newId));
    EXPECT_FALSE(pWin->get_file_save_needed());
    lock();
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ("newtext", text(newId));
    // a new file has the number too
    const fs::path copy = tmpDoc.parent_path() / "copy_numbers.ctbx";
    actions()->node_delete_build_command(with_id(newId))->execute();
    ASSERT_TRUE(pWin->file_save_as(copy));
    EXPECT_EQ(lastId + 1, f_next()) << "saved as";
}

TEST_F(ProtectedAreaNumbers, AreInTheFileOnlyWithAnArea)
{
    const char* const NUM_TABLES = "SELECT count(*) FROM sqlite_master WHERE name = 'protected_max_id'";
    EXPECT_EQ(std::to_string(lastId) + "|", sql("SELECT node_id FROM protected_max_id"));
    CtString error;
    ASSERT_TRUE(pWin->get_protected_areas().unprotect(rootId2, "swordfish", error)) << error.raw();
    ASSERT_TRUE(save());
    EXPECT_EQ("1|", sql(NUM_TABLES)) << "there is another area";
    ASSERT_TRUE(pWin->get_protected_areas().unprotect(rootId, "swordfish", error)) << error.raw();
    ASSERT_TRUE(save());
    EXPECT_EQ("0|", sql(NUM_TABLES));
}

// A document of an older version gets the number when the area is unlocked, without a question
TEST_F(ProtectedAreaNumbers, OlderDocument)
{
    (void)sql("DROP TABLE protected_max_id");
    reopen();
    EXPECT_FALSE(pWin->get_file_save_needed());
    unlock();
    EXPECT_FALSE(pWin->get_file_save_needed());
    EXPECT_TRUE(pWin->file_save(false));
    EXPECT_EQ(std::to_string(lastId) + "|", sql("SELECT node_id FROM protected_max_id"));
    EXPECT_FALSE(pWin->file_save(false)) << "once";
}

// In a document of an older version a new node may have the number of one in the area.
// The parameters: whether the new node is saved before the area is unlocked, and whether it is deleted
class ProtectedAreaTakenNumber : public ProtectedAreaNumbers, public ::testing::WithParamInterface<std::tuple<bool, bool>> {};

TEST_P(ProtectedAreaTakenNumber, TheNodeOfTheAreaGetsAnother)
{
    const auto [isSaved, isDeleted] = GetParam();
    (void)sql("DROP TABLE protected_max_id");
    reopen();
    const int64_t newId = add(CtTreeIter{}, "new", "newtext");
    ASSERT_EQ(lastId, newId) << "the number is not taken: nothing is tested";
    if (isSaved) { ASSERT_TRUE(save()); }
    if (isDeleted) pWin->get_command_bridge()->pushNodeCommand(actions()->node_delete_build_command(with_id(newId)));
    unlock();
    if (isDeleted) actions()->requested_step_back();

    const int64_t movedId = node("last").get_node_id();
    const std::string link = "node " + std::to_string(movedId), oldLink = "node " + std::to_string(lastId);
    const auto f_expect = [&](const char* when) {
        SCOPED_TRACE(when);
        EXPECT_NE(newId, movedId);
        EXPECT_EQ(1, num_with_id(newId));
        EXPECT_EQ(1, num_with_id(movedId));
        EXPECT_EQ("newtext", text(newId));
        EXPECT_EQ("lasttext", text(movedId));
        EXPECT_EQ(link + "|picture " + link + "|", links(insideId));
        EXPECT_EQ(link + " the anchor|picture " + link + " the anchor|", links(belowId));
        EXPECT_EQ(oldLink + "|picture " + oldLink + "|", links(outsideId)) << "a page outside of the area is not changed";
        EXPECT_TRUE(pWin->get_tree_store().is_node_bookmarked(movedId));
    };
    f_expect("unlocked");
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ("newtext", text(newId));
    EXPECT_FALSE(with_id(movedId));
    unlock();
    EXPECT_EQ(movedId, node("last").get_node_id()) << "it has a number of its own now";
    f_expect("opened and unlocked");
    lock();
    EXPECT_EQ("newtext", text(newId)) << "it left with the area";
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ("newtext", text(newId));
}

INSTANTIATE_TEST_SUITE_P(SavedAndDeleted, ProtectedAreaTakenNumber, ::testing::Combine(::testing::Bool(), ::testing::Bool()));
