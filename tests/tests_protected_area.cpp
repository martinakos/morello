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
#include "ct_agent_server.h"
#include "ct_command_bridge.h"
#include "ct_clipboard.h"
#include "ct_dialogs.h"
#include "ct_drawing.h"
#include "ct_image.h"
#include "ct_status_bar.h"
#include "ct_imports.h"
#include "ct_buffer_converter.h"
#include "ct_text_commands.h"
#include "ct_node_commands.h"

#include <tuple>
#include <sqlite3.h>
#ifndef _WIN32
#include <unistd.h>
#endif // !_WIN32
#include <filesystem>
#include <fstream>
#include <map>
#include <algorithm>
#include <iterator>
#include <random>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPrintDialog>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QWheelEvent>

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
            auto pBox = qobject_cast<QMessageBox*>(pDialog);
            if (pBox and pBox->button(QMessageBox::Yes) and *password) return pBox->button(QMessageBox::Yes)->click(); // the copy is not encrypted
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

// The file that the first save after the protection replaces has the text without encryption, and it becomes a backup
TEST_F(ProtectedAreaLocked, BackupsStillHaveTheText)
{
    CtConfig* const pConfig = pWin->get_ct_config();
    const auto backupCopy = pConfig->backupCopy;
    const auto customBackupDirOn = pConfig->customBackupDirOn;
    pConfig->backupCopy = true;
    pConfig->customBackupDirOn = false;
    const auto f_num_backups_with = [this](const std::string& text) {
        int num{0};
        for (const auto& entry : std::filesystem::directory_iterator{tmpDoc.parent_path().string()}) {
            if (std::string::npos == entry.path().filename().string().find('~')) continue;
            std::ifstream file{entry.path(), std::ios::binary};
            if (std::string::npos != std::string{std::istreambuf_iterator<char>{file}, {}}.find(text)) ++num;
        }
        return num;
    };
    pWin->get_tree_view().set_cursor_safe(node("d"));
    type(node("d"), "backuptext");
    ASSERT_TRUE(pWin->file_save(false));
    ASSERT_EQ(0, f_num_backups_with("backuptext"));
    QString note;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (not pDialog) return;
        for (const QLabel* pLabel : pDialog->findChildren<QLabel*>()) note += pLabel->text();
        for (QLineEdit* pField : pDialog->findChildren<QLineEdit*>()) pField->setText("swordfish");
        pDialog->accept();
    });
    timer.start(10);
    CtDialogs::set_no_gui(false);
    pWin->get_ct_actions()->node_protect();
    timer.stop();
    CtDialogs::set_no_gui(true);
    ASSERT_TRUE(pWin->get_protected_areas().is_protected_root(node("d").get_node_id()));
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_TRUE(QTest::qWaitFor([&]() { return 1 == f_num_backups_with("backuptext"); }, 5000)) << "the documentation and the window say that it is there";
    EXPECT_TRUE(note.contains("The backups of the document")) << note.toStdString();
    pConfig->backupCopy = backupCopy;
    pConfig->customBackupDirOn = customBackupDirOn;
}

// The parameter: what brings the area back or selects it
enum class StepWay { Undo, List, Redo };
class ProtectedAreaBackLocked : public ProtectedAreaLocked, public ::testing::WithParamInterface<StepWay>
{
protected:
    void SetUp() override {
        ProtectedAreaLocked::SetUp();
        ask_for_the_password();
        pWin->resize(900, 700);
        pWin->show();
        CtActions* const pActions = pWin->get_ct_actions();
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        if (StepWay::Redo == GetParam()) {
            pActions->node_move_after(with_id(rootId), node("e"));
            ASSERT_TRUE(bridge.undo());
        }
        else {
            CtString error;
            ASSERT_TRUE(pWin->get_protected_areas().unlock(rootId, "swordfish", error)) << error.raw();
            bridge.pushNodeCommand(pActions->node_delete_build_command(with_id(rootId)));
            pWin->get_protected_areas().lock_all();
            ASSERT_FALSE(with_id(rootId));
        }
        pWin->get_tree_view().set_cursor_safe(node("e")); // not read only
        with_password("", [this]() { step(); });
        EXPECT_EQ(0, numQuestions) << "the user has not opened the area";
        ASSERT_TRUE(with_id(rootId));
        EXPECT_TRUE(is_locked());
        EXPECT_EQ(rootId, pWin->curr_tree_iter().get_node_id());
        EXPECT_EQ("", page());
        EXPECT_EQ(with_id(rootId).get_node_text_buffer(), pWin->get_text_view().get_buffer());
    }
    void step() {
        if (StepWay::Undo == GetParam()) return pWin->get_ct_actions()->requested_step_back();
        if (StepWay::Redo == GetParam()) return pWin->get_ct_actions()->requested_step_ahead();
        for (QMenu* const pMenu : pWin->findChildren<QMenu*>()) {
            Q_EMIT pMenu->aboutToShow();
            for (QAction* const pAction : pMenu->actions()) if (pAction->text().contains("Delete node")) return pAction->trigger();
        }
        ADD_FAILURE() << "no list of the steps";
    }
    void click(const int64_t nodeId) {
        CtTreeView& tree = pWin->get_tree_view();
        QTest::mouseClick(tree.viewport(), Qt::LeftButton, Qt::NoModifier, tree.visualRect(pWin->get_tree_store().to_index(with_id(nodeId))).center());
    }
    bool is_locked() { return pWin->get_protected_areas().is_locked(rootId); }
    std::string page() { return pWin->curr_buffer()->get_text().raw(); }
};

TEST_P(ProtectedAreaBackLocked, AClickAsks)
{
    with_password("", [this]() { click(rootId); });
    EXPECT_EQ(1, numQuestions);
    EXPECT_TRUE(is_locked());
    EXPECT_EQ(rootId, pWin->curr_tree_iter().get_node_id());
    with_password("swordfish", [this]() { click(rootId); });
    EXPECT_EQ(1, numQuestions);
    ASSERT_FALSE(is_locked());
    EXPECT_NE("", page());
    EXPECT_FALSE(with_id(rootId).get_children_node_ids().empty());
    with_password("swordfish", [this]() { click(rootId); });
    EXPECT_EQ(0, numQuestions) << "it is open";
    // what is typed now is a step
    const std::string before = page();
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    GuiEventSimulator::simulate_text_typed(&pWin->get_text_view(), "new");
    EXPECT_EQ("new" + before, page());
    pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(before, page());
}

TEST_P(ProtectedAreaBackLocked, EnterInTheTreeAsks)
{
    with_password("swordfish", [this]() { QTest::keyClick(&pWin->get_tree_view(), Qt::Key_Return); });
    EXPECT_EQ(1, numQuestions);
    EXPECT_FALSE(is_locked());
}

// After another node was shown it asks as always, and once
TEST_P(ProtectedAreaBackLocked, AnotherNodeFirst)
{
    const int64_t otherId = node("e").get_node_id();
    with_password("", [this, otherId]() { click(otherId); });
    EXPECT_EQ(0, numQuestions);
    EXPECT_EQ(otherId, pWin->curr_tree_iter().get_node_id());
    with_password("", [this]() { click(rootId); });
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(otherId, pWin->curr_tree_iter().get_node_id());
}

TEST_P(ProtectedAreaBackLocked, NothingIsTyped)
{
    const std::string before = node("e").get_node_text_buffer()->get_text().raw();
    const size_t numSteps = pWin->get_command_bridge()->getUndoStackDescriptions().size();
    GuiEventSimulator::simulate_text_typed(&pWin->get_text_view(), "new");
    pWin->text_undo_point(pWin->get_text_view());
    EXPECT_EQ("", page());
    EXPECT_EQ(before, node("e").get_node_text_buffer()->get_text().raw());
    EXPECT_EQ(numSteps, pWin->get_command_bridge()->getUndoStackDescriptions().size());
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_NE(std::string::npos, area_in_file(tmpDoc).find(childName.raw() + ":"));
}

// The other direction works while the locked node is the one that is shown
TEST_P(ProtectedAreaBackLocked, TheNextStep)
{
    CtActions* const pActions = pWin->get_ct_actions();
    const bool isRedo = StepWay::Redo == GetParam();
    with_password("", [&]() { isRedo ? pActions->requested_step_back() : pActions->requested_step_ahead(); });
    EXPECT_EQ(0, numQuestions);
    if (isRedo) EXPECT_NE(node("e").get_node_id(), with_id(rootId).parent() ? with_id(rootId).parent().get_node_id() : 0);
    else EXPECT_FALSE(with_id(rootId));
}

INSTANTIATE_TEST_SUITE_P(Steps, ProtectedAreaBackLocked, ::testing::Values(StepWay::Undo, StepWay::List, StepWay::Redo),
                         [](const auto& info) { return StepWay::Undo == info.param ? "Undo" : StepWay::List == info.param ? "List" : "Redo"; });

// After a lock the first page of the area is the selected one already
TEST_F(ProtectedAreaLocked, AClickAfterTheLockAsks)
{
    ask_for_the_password();
    pWin->resize(900, 700);
    pWin->show();
    CtString error;
    ASSERT_TRUE(pWin->get_protected_areas().unlock(rootId, "swordfish", error)) << error.raw();
    pWin->get_tree_view().set_cursor_safe(node(childName));
    pWin->get_protected_areas().lock_all();
    ASSERT_EQ(rootId, pWin->curr_tree_iter().get_node_id());
    CtTreeView& tree = pWin->get_tree_view();
    with_password("swordfish", [&]() {
        QTest::mouseClick(tree.viewport(), Qt::LeftButton, Qt::NoModifier, tree.visualRect(pWin->get_tree_store().to_index(with_id(rootId))).center());
    });
    EXPECT_EQ(1, numQuestions);
    EXPECT_FALSE(pWin->get_protected_areas().is_locked(rootId));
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
    pWin->get_ct_actions()->requested_step_back();
    const auto f_expect_locked = [&]() {
        ASSERT_TRUE(root());
        EXPECT_TRUE(areas.is_locked(rootId));
        EXPECT_TRUE(root().get_node_text_buffer()->get_text().empty());
        EXPECT_FALSE(root().first_child());
    };
    f_expect_locked();
    // The page of node d is read only: not with the action of the user
    CtCommandBridge& bridge = *pWin->get_command_bridge();
    EXPECT_TRUE(bridge.undo());
    f_expect_locked();
    EXPECT_NE(0u, node("d").get_node_text_buffer()->get_text().raw().find("outside")) << "the other changes can still be undone";
    EXPECT_FALSE(bridge.undo());
    bridge.redo(2);
    EXPECT_EQ(0u, node("d").get_node_text_buffer()->get_text().raw().find("outside"));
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
    EXPECT_EQ("warning ", f_export(NODE)) << "the page of the root alone is not encrypted";
    for (const int radio : {NODE_AND_SUBNODES, ALL_TREE}) EXPECT_EQ("file ", f_export(radio)) << "unlocked, " << radio;
    lock(rootId);
    ASSERT_EQ(rootId, pWin->curr_tree_iter().get_node_id());
    EXPECT_EQ("warning ", f_export(NODE));
    for (const int radio : {NODE_AND_SUBNODES, ALL_TREE}) EXPECT_EQ("file ", f_export(radio)) << "locked, " << radio;
}

// Files without encryption get the text of an open area only when the user agrees, and he is asked once
TEST_F(ProtectedAreaExport, QuestionForFilesWithoutEncryption)
{
    ASSERT_TRUE(pWin->file_save(false));
    close_window(pWin);
    pWin = _app.create_window(false/*no_gui*/);
    ASSERT_TRUE(pWin->file_open(tmpDoc, "d", ""));
    CtActions* const pActions = pWin->get_ct_actions();
    // Chooses what to export and answers the questions. Cancels the choice of the file, the folder or the printer
    QString question;
    const auto f_export = [&](const std::function<void()>& f_action, const int radio, const bool is_yes) {
        std::string seen;
        question.clear();
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                seen += "question ";
                question += pBox->text();
                pBox->button(is_yes ? QMessageBox::Yes : QMessageBox::No)->click();
            }
            else if (qobject_cast<QFileDialog*>(pModal) or qobject_cast<QPrintDialog*>(pModal)) {
                seen += "file ";
                static_cast<QDialog*>(pModal)->reject();
            }
            else if (auto pDialog = qobject_cast<QDialog*>(pModal)) {
                pDialog->findChildren<QRadioButton*>().at(radio)->setChecked(true);
                pDialog->accept();
            }
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f_action();
        CtDialogs::set_no_gui(true);
        return seen;
    };
    constexpr int SELECTED_TEXT{0}, NODE{1}, NODE_AND_SUBNODES{2}, ALL_TREE{3};
    CtString error;
    ASSERT_TRUE(areas().unlock(rootId, "swordfish", error)) << error.raw();
    const std::vector<std::pair<const char*, std::function<void()>>> exports{
        {"pdf", [=]() { pActions->export_to_pdf(); }},
#ifndef __APPLE__
        // the system draws the window of the printer there, and it waits for the user
        {"print", [=]() { pActions->export_print(); }},
#endif // !__APPLE__
        {"html", [=]() { pActions->export_to_html(); }}, {"txt", [=]() { pActions->export_to_txt(); }}};
    for (const auto& [name, f_action] : exports) {
        SCOPED_TRACE(name);
#ifdef _WIN32
        // the system draws the window of the printer, and Qt does not see it
        const std::string file{std::string{"print"} == name ? "" : "file "};
#else // !_WIN32
        const std::string file{"file "};
#endif // !_WIN32
        pWin->get_tree_view().set_cursor_safe(node("d"));
        for (const int radio : {NODE, NODE_AND_SUBNODES}) EXPECT_EQ(file, f_export(f_action, radio, false)) << "a node outside of the area, " << radio;
        EXPECT_EQ("question ", f_export(f_action, ALL_TREE, false));
        EXPECT_TRUE(question.contains("\t• b")) << question.toStdString();
        EXPECT_EQ("question " + file, f_export(f_action, ALL_TREE, true));
        for (const char* node_name : {"b", INSIDE}) {
            pWin->get_tree_view().set_cursor_safe(node(node_name));
            pWin->curr_buffer()->select_range(pWin->curr_buffer()->begin(), pWin->curr_buffer()->end());
            for (const int radio : {SELECTED_TEXT, NODE, NODE_AND_SUBNODES}) {
                EXPECT_EQ("question ", f_export(f_action, radio, false)) << node_name << radio;
                EXPECT_TRUE(question.contains("\t• b")) << question.toStdString();
                EXPECT_EQ("question " + file, f_export(f_action, radio, true)) << node_name << radio;
            }
        }
    }
    // A Morello file keeps the encryption of a whole area, but not of a part of it
    const auto f_morello = [=]() { pActions->export_to_ct(); };
    pWin->get_tree_view().set_cursor_safe(node("b"));
    EXPECT_EQ("question ", f_export(f_morello, NODE, false));
    for (const int radio : {NODE_AND_SUBNODES, ALL_TREE}) EXPECT_EQ("file ", f_export(f_morello, radio, false)) << radio;
    pWin->get_tree_view().set_cursor_safe(node(INSIDE));
    for (const int radio : {NODE, NODE_AND_SUBNODES}) EXPECT_EQ("question ", f_export(f_morello, radio, false)) << radio;
    EXPECT_EQ("question file ", f_export(f_morello, NODE, true));
    EXPECT_EQ("file ", f_export(f_morello, ALL_TREE, false));
    // The text of a table
    pActions->object_insert(CtTableOps::make_table(1, 1, 50), "Insert table");
    for (const bool is_inside : {true, false}) {
        if (not is_inside) {
            pWin->get_tree_view().set_cursor_safe(node("d"));
            pActions->object_insert(CtTableOps::make_table(1, 1, 50), "Insert table");
        }
        pActions->curr_table_anchor = nullptr;
        for (const CtChildAnchorPtr& pAnchor : pWin->curr_buffer()->get_child_anchors()) {
            if (auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pWin->curr_buffer()->get_iter_at_child_anchor(pAnchor)))) pActions->curr_table_anchor = pTable;
        }
        ASSERT_TRUE(pActions->curr_table_anchor);
        const auto f_csv = [=]() { pActions->table_export(); };
        EXPECT_EQ(is_inside ? "question " : "file ", f_export(f_csv, 0, false));
        EXPECT_EQ(is_inside ? "question file " : "file ", f_export(f_csv, 0, true));
    }
    // and a locked area is not in the files
    lock(rootId);
    EXPECT_EQ("question file ", f_export(exports.front().second, ALL_TREE, true));
    EXPECT_FALSE(question.isEmpty());
}

// In the command line there is never an open area, also when the document is open in a window with the area unlocked
TEST_F(ProtectedAreaExport, CommandLineHasNoOpenArea)
{
    ASSERT_TRUE(pWin->file_save(false));
    ASSERT_TRUE(areas().is_unlocked(rootId));
    const fs::path dir = tmpDoc.parent_path() / "cli";
    const CtCliReply reply = _app.run_command_line({{"--export_to_txt_dir", "cli", "--export_to_html_dir", "cli", "--export_to_pdf_dir", "cli", "--export_single_file",
                                                    QString::fromStdString(tmpDoc.string())}, QString::fromStdString(tmpDoc.parent_path().string())});
    EXPECT_EQ(0, reply.status) << reply.err;
    const std::string txt = read_whole_file(dir / (tmpDoc.filename().string() + ".txt"));
    EXPECT_NE(std::string::npos, txt.find("second rich")) << txt;
    EXPECT_EQ(std::string::npos, txt.find("ocelot"));
    EXPECT_EQ(std::string::npos, txt.find("puma"));
    EXPECT_TRUE(areas().is_unlocked(rootId));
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

// The key would be computed for hours
TEST_F(ProtectedAreaMoves, DamagedNumberOfKeySteps)
{
    protect();
    ASSERT_TRUE(save());
    for (const char* number : {"-5", "4294967291", "0", "4295567296", "10000001"}) { // the fourth one is 2^32 + 600000
        SCOPED_TRACE(number);
        sql(std::string{"UPDATE protected_area SET kdf_iters="} + number);
        reopen();
        CtString error;
        EXPECT_FALSE(pWin->get_protected_areas().unlock(rootId2, "swordfish", error));
        EXPECT_EQ("Failed to restore the content of the area.", error.raw());
        EXPECT_TRUE(pWin->get_protected_areas().is_locked(rootId2));
    }
    sql("UPDATE protected_area SET kdf_iters=600000");
    reopen();
    unlock();
    EXPECT_EQ("puma", text(insideId));
}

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

// ---- The lock and the list of steps: no text is lost, and no step brings back what is protected

class ProtectedAreaSteps : public ProtectedAreaMoves
{
protected:
    void SetUp() override {
        ProtectedAreaMoves::SetUp();
        manager().clear();
    }
    CtCommandManager& manager() { return pWin->get_command_bridge()->getCommandManager(); }
    CtProtectedAreas& areas() { return pWin->get_protected_areas(); }
    void protect_node(const int64_t nodeId) {
        CtString error;
        ASSERT_TRUE(areas().protect(with_id(nodeId), "swordfish", error)) << error.raw();
    }
    void unlock_node(const int64_t nodeId) {
        CtString error;
        ASSERT_TRUE(areas().unlock(nodeId, "swordfish", error)) << error.raw();
    }
    void delete_node(const int64_t nodeId) { pWin->get_command_bridge()->pushNodeCommand(actions()->node_delete_build_command(with_id(nodeId))); }
    void undo() { actions()->requested_step_back(); }
    void redo() { actions()->requested_step_ahead(); }
    void undo_all() { for (int i = 0; i < 20; ++i) undo(); }
    void redo_all() { for (int i = 0; i < 20; ++i) redo(); }
    void show(const int64_t nodeId) { pWin->get_tree_view().set_cursor_safe(with_id(nodeId)); }
};

// The parameter: whether the inner area is locked, and only a save comes after the undo
class ProtectedAreaNested : public ProtectedAreaSteps, public ::testing::WithParamInterface<bool> {};

TEST_P(ProtectedAreaNested, UndoOfAMovePutsNoAreaInAnother)
{
    const bool isInnerLocked = GetParam();
    const int64_t workId = add(CtTreeIter{}, "work", "worktext"); // with a higher number than the area
    move(rootId2, workId);
    protect();
    if (isInnerLocked) lock();
    move(rootId2, 0);
    protect_node(workId);
    show(outsideId);
    undo();
    EXPECT_EQ(0, parent_of(rootId2));
    if (not isInnerLocked) areas().lock_all();
    ASSERT_TRUE(save());
    reopen();
    unlock_node(workId);
    ASSERT_TRUE(with_id(rootId2));
    unlock();
    EXPECT_EQ("areatext", text(rootId2));
    EXPECT_EQ("puma", text(insideId));
    EXPECT_EQ("puma below", text(belowId));
}

INSTANTIATE_TEST_SUITE_P(IsInnerLocked, ProtectedAreaNested, ::testing::Bool());

TEST_F(ProtectedAreaSteps, UndoOfADeletionPutsNoAreaInAnother)
{
    const int64_t workId = add(CtTreeIter{}, "work", "worktext");
    move(rootId2, workId);
    protect();
    delete_node(rootId2);
    protect_node(workId);
    show(outsideId);
    undo();
    EXPECT_FALSE(with_id(rootId2));
    // without the protection it is possible again
    CtString error;
    ASSERT_TRUE(areas().unprotect(workId, "swordfish", error)) << error.raw();
    undo();
    ASSERT_EQ(workId, parent_of(rootId2));
    ASSERT_TRUE(save());
    reopen();
    unlock();
    EXPECT_EQ("puma", text(insideId));
}

TEST_F(ProtectedAreaSteps, UndoDoesNotTakeAPageOutWithoutAQuestion)
{
    move(outsideId, rootId2);
    protect();
    show(topId);
    undo(); // the question is answered with no
    EXPECT_EQ(rootId2, parent_of(outsideId));
    ASSERT_TRUE(save());
    EXPECT_EQ("", sql("SELECT name FROM node WHERE name = 'outside' OR txt LIKE '%outsidetext%'"));

    // and now with yes
    int numQuestions{0};
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&numQuestions]() {
        if (auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { ++numQuestions; pBox->button(QMessageBox::Yes)->click(); }
    });
    timer.start(10);
    CtDialogs::set_no_gui(false);
    undo();
    CtDialogs::set_no_gui(true);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(0, parent_of(outsideId));
    ASSERT_TRUE(save());
    EXPECT_EQ("outside|", sql("SELECT name FROM node WHERE name = 'outside'"));
}

// The parameters: whether the area is locked before it is deleted, and whether the document is saved after the deletion
class ProtectedAreaNumberOfADeletedOne : public ProtectedAreaSteps, public ::testing::WithParamInterface<std::tuple<bool, bool>> {};

TEST_P(ProtectedAreaNumberOfADeletedOne, IsNotUsedAgain)
{
    const auto [isLocked, isSaved] = GetParam();
    const int64_t testId = add(CtTreeIter{}, "test", "testtext");
    protect_node(testId);
    ASSERT_TRUE(save());
    delete_node(testId);
    if (isLocked) areas().lock_all();
    if (isSaved) { ASSERT_TRUE(save()); }
    // with its content, as a copy
    show(topId);
    actions()->node_subnodes_duplicate();
    const int64_t newId = pWin->curr_tree_iter().get_node_id();
    ASSERT_NE(topId, newId);
    EXPECT_NE(testId, newId);
    EXPECT_EQ(0, areas().enclosing_area_id(with_id(newId)));
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ("toptext", text(newId));
    EXPECT_EQ(3u, with_id(newId).get_children_node_ids().size());
}

INSTANTIATE_TEST_SUITE_P(LockedAndSaved, ProtectedAreaNumberOfADeletedOne, ::testing::Combine(::testing::Bool(), ::testing::Bool()));

// The parameter: whether the document is saved between the undo and the redo
class ProtectedAreaInANewNode : public ProtectedAreaSteps, public ::testing::WithParamInterface<bool> {};

TEST_P(ProtectedAreaInANewNode, IsKept)
{
    const int64_t privateId = add(CtTreeIter{}, "private", "");
    const int64_t bankId = add(with_id(privateId), "bank", "banktext");
    protect_node(bankId);
    areas().lock_all();
    show(topId);
    undo_all();
    if (GetParam()) { ASSERT_TRUE(save()); }
    redo_all();
    ASSERT_TRUE(save());
    reopen();
    ASSERT_TRUE(with_id(bankId));
    EXPECT_EQ(privateId, parent_of(bankId));
    unlock_node(bankId);
    EXPECT_EQ("banktext", text(bankId));
}

TEST_P(ProtectedAreaInANewNode, APlainPageFromTheAreaIsKept)
{
    protect();
    const int64_t publicId = add(CtTreeIter{}, "public", "publictext");
    move(insideId, publicId);
    lock();
    show(topId);
    undo_all();
    if (GetParam()) { ASSERT_TRUE(save()); }
    redo_all();
    EXPECT_EQ("puma", text(insideId));
    EXPECT_EQ("puma below", text(belowId));
    ASSERT_TRUE(save());
    reopen();
    EXPECT_EQ("puma", text(insideId));
    EXPECT_EQ("puma below", text(belowId));
}

INSTANTIATE_TEST_SUITE_P(IsSaved, ProtectedAreaInANewNode, ::testing::Bool());

TEST_F(ProtectedAreaSteps, TwoMovesOutOfTheAreaMakeNoCircle)
{
    protect();
    move(belowId, 0);
    move(insideId, belowId);
    lock();
    show(topId);
    undo_all();
    const auto pModel = pWin->get_command_bridge()->getDocumentModel();
    for (const int64_t nodeId : {insideId, belowId}) {
        ASSERT_TRUE(with_id(nodeId));
        ASSERT_TRUE(pModel->getNodeById(nodeId)->getParent());
        EXPECT_EQ(parent_of(nodeId), pModel->getNodeById(nodeId)->getParent()->getNodeId());
    }
    EXPECT_EQ(belowId, parent_of(insideId));
    EXPECT_EQ(0, parent_of(belowId));
}

// The step of the deletion was made while the area was locked
TEST_F(ProtectedAreaSteps, DeletedAgainAfterTheUnlock)
{
    protect();
    lock();
    show(outsideId);
    delete_node(topId);
    undo();
    ASSERT_TRUE(with_id(rootId2));
    unlock();
    show(outsideId);
    redo();
    ASSERT_FALSE(with_id(topId));
    undo();
    ASSERT_TRUE(with_id(rootId2));
    EXPECT_EQ("areatext", text(rootId2));
    EXPECT_EQ("puma", text(insideId));
    ASSERT_TRUE(save());
    reopen();
    unlock();
    EXPECT_EQ("areatext", text(rootId2));
    EXPECT_EQ("puma", text(insideId));
    EXPECT_EQ("puma below", text(belowId));
}

// The parameters: whether there is a change of the area that is not saved, and whether the document is saved after the lock
class ProtectedAreaInADeletedNode : public ProtectedAreaSteps, public ::testing::WithParamInterface<std::tuple<bool, bool>> {};

TEST_P(ProtectedAreaInADeletedNode, IsBackWithThePlainPages)
{
    const auto [isTyped, isSaved] = GetParam();
    protect();
    ASSERT_TRUE(save());
    if (isTyped) type(with_id(insideId), "typed ");
    show(outsideId);
    delete_node(topId);
    areas().lock_all();
    if (isSaved) { ASSERT_TRUE(save()); }
    undo();
    ASSERT_TRUE(with_id(topId)) << "the plain page is lost";
    EXPECT_EQ("toptext", text(topId));
    ASSERT_TRUE(with_id(rootId2)) << "the area is lost";
    EXPECT_TRUE(areas().is_locked(rootId2));
    EXPECT_EQ("", text(rootId2));
    EXPECT_FALSE(with_id(insideId));
    ASSERT_TRUE(save());
    reopen();
    unlock();
    EXPECT_EQ("areatext", text(rootId2));
    EXPECT_EQ(isTyped ? "typed puma" : "puma", text(insideId));
    EXPECT_EQ("puma below", text(belowId));
}

INSTANTIATE_TEST_SUITE_P(TypedAndSaved, ProtectedAreaInADeletedNode, ::testing::Combine(::testing::Bool(), ::testing::Bool()));

TEST_F(ProtectedAreaSteps, DeletedPageOfAStepWithThePagesOfAnArea)
{
    // one step makes the four pages
    show(topId);
    actions()->node_subnodes_duplicate();
    const int64_t copyId = pWin->curr_tree_iter().get_node_id();
    const std::vector<int64_t> ids = with_id(copyId).get_children_node_ids();
    ASSERT_EQ(3u, ids.size());
    protect_node(ids[2]);
    move(ids[1], 0);
    delete_node(ids[0]);
    ASSERT_FALSE(with_id(ids[0]));
    areas().lock_all();
    show(outsideId);
    undo();
    ASSERT_TRUE(with_id(ids[0])) << "the plain page is lost";
    EXPECT_EQ("areatext", text(ids[0]));
}

// Any order of changes, locks, saves, undo and redo, for each seed the same ones. The text of each page has words
// that no other page has
class ProtectedAreaRandomSteps : public ProtectedAreaSteps, public ::testing::WithParamInterface<unsigned>
{
protected:
    struct Page {
        int64_t parentId{0};
        int     position{0};
        std::string name, text;
        bool operator==(const Page& other) const { return parentId == other.parentId and name == other.name and text == other.text; }
    };
    using Pages = std::map<int64_t, Page>;

    int random(const int count) { return static_cast<int>(_engine() % static_cast<unsigned>(count)); }
    std::string new_word() { return "word" + std::to_string(++_numWords) + "x"; }

    // What the user sees. The document model must have the same tree
    Pages pages() {
        Pages ret;
        const auto pModel = pWin->get_command_bridge()->getDocumentModel();
        pWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
            const int64_t nodeId = treeIter.get_node_id();
            ret[nodeId] = Page{parent_of(nodeId), treeIter.get_position(), treeIter.get_node_name().raw(), text(nodeId)};
            const auto pNode = pModel->getNodeById(nodeId);
            EXPECT_TRUE(pNode and pNode->getParent() and pNode->getParent()->getNodeId() == ret[nodeId].parentId) << nodeId;
            return false; /* continue */
        });
        for (const int64_t areaId : areaIds) if (areas().is_unlocked(areaId) and ret.count(areaId)) lastSeen[areaId] = area_of(ret, areaId);
        return ret;
    }
    static std::string str(const Pages& pages, const bool withPositions = false) {
        std::string ret;
        for (const auto& [nodeId, page] : pages) {
            ret += std::to_string(nodeId) + " below " + std::to_string(page.parentId) + (withPositions ? " at " + std::to_string(page.position) : "") +
                   " " + page.name + ": " + page.text + "\n";
        }
        return ret;
    }
    static bool is_below(const Pages& pages, int64_t nodeId, const int64_t topId) {
        for (auto it = pages.find(nodeId); pages.end() != it; it = pages.find(it->second.parentId)) if (it->second.parentId == topId) return true;
        return false;
    }
    // The root and the pages below it
    static Pages area_of(const Pages& pages, const int64_t areaId) {
        Pages ret;
        for (const auto& [nodeId, page] : pages) if (nodeId == areaId or is_below(pages, nodeId, areaId)) ret[nodeId] = page;
        if (ret.count(areaId)) { ret[areaId].parentId = 0; ret[areaId].position = 0; } // the area can be moved
        return ret;
    }
    static Pages with_locked(Pages pages, const int64_t areaId) {
        for (const auto& [nodeId, page] : area_of(pages, areaId)) {
            if (nodeId == areaId) pages[nodeId].text.clear();
            else pages.erase(nodeId);
        }
        return pages;
    }
    int64_t any_page(const std::function<bool(int64_t)>& f_is_right = {}) {
        std::vector<int64_t> ids;
        for (const auto& [nodeId, page] : pages()) if (not areas().is_locked(nodeId) and (not f_is_right or f_is_right(nodeId))) ids.push_back(nodeId);
        return ids.empty() ? 0 : ids[static_cast<size_t>(random(static_cast<int>(ids.size())))];
    }
    bool has_area(const int64_t nodeId) {
        const std::vector<int64_t> below = with_id(nodeId).get_children_node_ids();
        return areas().is_protected_root(nodeId) or std::any_of(below.begin(), below.end(), [this](const int64_t id) { return areas().is_protected_root(id); });
    }
    std::vector<std::string> words(const Pages& pages) {
        std::vector<std::string> ret;
        for (const auto& [nodeId, page] : pages) for (const std::string& word : str::split(page.text, " ")) if (str::startswith(word, "word")) ret.push_back(word);
        return ret;
    }

    // Undone and done again, it changes nothing
    void expect_undo_and_redo(const std::string& before, const std::string& after, const bool withPositions) {
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        ASSERT_TRUE(bridge.undo());
        ASSERT_EQ(before, str(pages(), withPositions));
        ASSERT_TRUE(bridge.redo());
        ASSERT_EQ(after, str(pages(), withPositions));
    }
    // Each step that is on the list can be undone and done again
    void expect_all_steps() {
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        const std::string before = str(pages(), true);
        std::set<int64_t> lockedIds;
        for (const int64_t areaId : areaIds) if (areas().is_locked(areaId) and with_id(areaId)) lockedIds.insert(areaId);
        int num{0};
        for (; bridge.canUndo(); ++num) {
            const std::string description = manager().getUndoStackDescriptions().at(0);
            ASSERT_TRUE(bridge.undo()) << "refused: " << description;
            for (const int64_t areaId : lockedIds) { ASSERT_TRUE(with_id(areaId)) << "the locked area is gone: " << description; }
        }
        for (; num > 0; --num) { ASSERT_TRUE(bridge.redo()) << "refused: " << manager().getRedoStackDescriptions().at(0); }
        ASSERT_EQ(before, str(pages(), true));
    }
    void change(const char* name, const std::function<void()>& f_change) {
        log += std::string{name} + ", ";
        const Pages before = pages();
        f_change();
        const Pages after = pages();
        if (str(before, true) == str(after, true)) return;
        for (const auto& [nodeId, page] : after) {
            if (before.count(nodeId)) continue;
            for (const auto& [areaId, area] : lastSeen) { ASSERT_FALSE(area.count(nodeId) and not before.count(areaId)) << "used again: " << nodeId; }
            for (const auto& [areaId, area] : hidden) { ASSERT_FALSE(area.count(nodeId) and areas().is_locked(areaId)) << "used again: " << nodeId; }
        }
        expect_undo_and_redo(str(before, true), str(after, true), true);
        lastBefore = before;
        lastAfter = after;
    }
    void lock_area(const int64_t areaId) {
        if (not areas().is_unlocked(areaId)) return;
        log += "lock " + std::to_string(areaId) + ", ";
        const Pages before = pages();
        hidden[areaId] = lastSeen[areaId];
        CtString error;
        ASSERT_TRUE(areas().lock(areaId, error)) << error.raw();
        ASSERT_EQ(str(with_locked(before, areaId)), str(pages()));
        for (const auto& [lockedId, area] : hidden) {
            if (not areas().is_locked(lockedId)) continue;
            for (const std::string& word : words(area)) {
                for (const auto& descriptions : {manager().getUndoStackDescriptions(), manager().getRedoStackDescriptions()}) {
                    for (const std::string& description : descriptions) ASSERT_EQ(std::string::npos, description.find(word)) << description;
                }
            }
        }
        // The last change can still be undone when it was not in the area
        if (lastAfter.empty()) return expect_all_steps();
        const bool wasThere = lastBefore.count(areaId), isStill = lastAfter.count(areaId);
        const bool isTheSame = not wasThere or not isStill or str(area_of(lastBefore, areaId)) == str(area_of(lastAfter, areaId));
        const bool isMovedArea = wasThere and isStill and lastBefore[areaId].parentId != lastAfter[areaId].parentId;
        const bool isAddedArea = not wasThere and isStill;
        if (isTheSame and not isMovedArea and not isAddedArea) {
            expect_undo_and_redo(str(with_locked(lastBefore, areaId), true), str(with_locked(lastAfter, areaId), true), true);
            lastBefore = with_locked(lastBefore, areaId);
            lastAfter = with_locked(lastAfter, areaId);
        }
        else lastAfter.clear();
        expect_all_steps();
    }
    void unlock_area(const int64_t areaId) {
        if (not areas().is_locked(areaId) or not with_id(areaId)) return;
        log += "unlock " + std::to_string(areaId) + ", ";
        const Pages before = pages();
        unlock_node(areaId);
        const Pages after = pages();
        ASSERT_EQ(str(hidden[areaId]), str(area_of(after, areaId)));
        ASSERT_EQ(str(before), str(with_locked(after, areaId)));
        lastAfter.clear();
    }
    void step(const bool isUndo) {
        log += isUndo ? "undo, " : "redo, ";
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        const Pages before = pages();
        const auto f_run = [&](const bool isUndone) { return isUndone ? bridge.undo() : bridge.redo(); };
        const bool canRun = isUndo ? bridge.canUndo() : bridge.canRedo();
        if (not f_run(isUndo)) {
            ASSERT_EQ(str(before, true), str(pages(), true));
            ASSERT_FALSE(canRun) << "refused";
            return;
        }
        const Pages after = pages();
        for (const auto& [nodeId, page] : before) {
            if (isUndo and areas().is_locked(nodeId)) { ASSERT_TRUE(after.count(nodeId)) << "the locked area is gone"; }
        }
        ASSERT_TRUE(f_run(not isUndo));
        ASSERT_EQ(str(before, true), str(pages(), true));
        ASSERT_TRUE(f_run(isUndo));
        ASSERT_EQ(str(after, true), str(pages(), true));
        lastAfter.clear();
    }
    void save_document() {
        log += "save, ";
        ASSERT_TRUE(save());
        const std::string bytes = read_whole_file(tmpDoc);
        const Pages all = pages();
        // A copy of a page has the same words, and can be outside of the area
        Pages plain = all;
        for (const int64_t areaId : areaIds) plain = with_locked(plain, areaId);
        const std::vector<std::string> plainWords = words(plain);
        for (const int64_t areaId : areaIds) {
            for (const std::string& word : words(areas().is_locked(areaId) ? hidden[areaId] : area_of(all, areaId))) {
                if (plainWords.end() != std::find(plainWords.begin(), plainWords.end(), word)) continue;
                ASSERT_EQ(std::string::npos, bytes.find(word)) << "not encrypted: " << word;
            }
        }
    }
    void reopen_document() {
        save_document();
        log += "reopen, ";
        Pages expected = pages();
        for (const int64_t areaId : areaIds) {
            if (areas().is_unlocked(areaId)) hidden[areaId] = lastSeen[areaId];
            expected = with_locked(expected, areaId);
        }
        reopen();
        lastAfter.clear();
        ASSERT_EQ(str(expected, true), str(pages(), true));
    }

    std::mt19937 _engine{GetParam()};
    int _numWords{0};
    std::vector<int64_t> areaIds;
    std::map<int64_t, Pages> lastSeen; // the areas that are not locked, also when they are deleted now
    std::map<int64_t, Pages> hidden;   // what is in the areas that are locked
    Pages lastBefore, lastAfter; // of the last change, nothing when there is another step on the list
    std::string log;
};

TEST_P(ProtectedAreaRandomSteps, NothingIsLost)
{
    protect();
    areaIds = {rootId, rootId2};
    const auto f_is_free = [this](const int64_t nodeId) { return not has_area(nodeId); };
    for (int i = 0; i < 70 and not HasFatalFailure(); ++i) {
        const int64_t pageId = any_page();
        if (0 == pageId) break;
        switch (random(17)) {
            case 0: case 1: case 2:
                change("type", [&]() { type(with_id(pageId), (new_word() + " ").c_str()); });
                break;
            case 3: case 4:
                change("add", [&]() {
                    const std::string name = "node" + std::to_string(i);
                    (void)actions()->node_child_exist_or_create(0 == random(3) ? CtTreeIter{} : with_id(pageId), name);
                });
                break;
            case 5: case 6:
                change("delete", [&]() { delete_node(pageId); });
                break;
            case 7: case 8: case 9: {
                const int64_t parentId = 0 == random(4) ? 0 : any_page([&](const int64_t nodeId) {
                    return nodeId != pageId and not is_below(pages(), nodeId, pageId) and (f_is_free(pageId) or 0 == areas().enclosing_area_id(with_id(nodeId)));
                });
                change("move", [&]() { if (parentId != parent_of(pageId)) move(pageId, parentId); });
                break;
            }
            case 10:
                change("duplicate", [&]() {
                    if (not f_is_free(pageId) or pages().size() > 40u) return;
                    show(pageId);
                    actions()->node_subnodes_duplicate();
                });
                break;
            case 11:
                change("import", [&]() {
                    CtImportedNode imported{"imported.txt", "imported" + std::to_string(i)};
                    const auto f_fill = [this](CtImportedNode& node) {
                        node.xml_content->create_root_node("root")->add_child("rich_text")->set_child_text(new_word());
                    };
                    f_fill(imported);
                    imported.children.push_back(std::make_unique<CtImportedNode>("below.txt", "below" + std::to_string(i)));
                    f_fill(*imported.children.back());
                    actions()->import_nodes(imported, with_id(pageId));
                });
                break;
            case 12:
                change("replace", [&]() {
                    auto pCommand = std::make_unique<CompoundCommand>("Replace all");
                    const auto pModel = pWin->get_command_bridge()->getDocumentModel();
                    for (const int64_t nodeId : std::set<int64_t>{pageId, any_page(), any_page()}) {
                        const CtNodeContent before = buildContentFromBuffer(with_id(nodeId).get_node_text_buffer());
                        CtNodeContent after = before;
                        after.insertText(0, new_word() + " ", {});
                        pCommand->addCommand(std::make_unique<TextEditCommand>(pModel, nodeId, before, after, 0, 0, "Replace all"));
                    }
                    pCommand->setNodeId(pageId);
                    pWin->get_command_bridge()->executeInNodes(std::move(pCommand));
                });
                break;
            case 13:
                lock_area(areaIds[static_cast<size_t>(random(2))]);
                break;
            case 14:
                unlock_area(areaIds[static_cast<size_t>(random(2))]);
                break;
            case 15:
                save_document();
                break;
            default: {
                const bool isUndo = 0 != random(3);
                for (int num = 1 + random(4); num > 0 and not HasFatalFailure(); --num) step(isUndo);
            }
        }
    }
    if (not HasFatalFailure()) reopen_document();
    for (const int64_t areaId : areaIds) if (not HasFatalFailure()) unlock_area(areaId);
    if (HasFailure()) ADD_FAILURE() << log;
}

INSTANTIATE_TEST_SUITE_P(Seeds, ProtectedAreaRandomSteps, ::testing::Range(1u, 11u));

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

// ---- The log

// The log of a program that was started from the desktop is kept by the system, without encryption
TEST_F(ProtectedAreaMoves, NoTextIsWrittenToTheLog)
{
    const fs::path logFile = pWin->get_ct_tmp()->getHiddenDirPath("UT_LOG") / "all.log";
    ctlog::set_file(logFile.string());
    ctlog::set_level(ctlog::Level::trace);
    const auto on_exit = scope_guard([](void*) {
        ctlog::set_level(ctlog::Level::info);
        ctlog::set_file("");
    });
    protect();
    CtTextView& view = pWin->get_text_view();
    pWin->get_tree_view().set_cursor_safe(with_id(insideId));
    GuiEventSimulator::simulate_text_typed(&view, "zebrapin quokkaword\n");
    pWin->text_undo_point(view);
    pWin->curr_buffer()->select_range(pWin->curr_buffer()->get_iter_at_offset(0), pWin->curr_buffer()->get_iter_at_offset(5));
    actions()->apply_tag_bold();
    actions()->object_insert(CtImageAnchor::make_desc("zebraanchor"), "Insert anchor");
    CtTableRich* const pTable = insert_rich_table(pWin, {{CtCellContent{}, CtCellContent{}}}, 60, 0);
    pTable->set_current_row_column(0, 0);
    pTable->grab_focus();
    GuiEventSimulator::simulate_text_typed(&pTable->curr_cell_text_view(), "zebracell ");
    for (int i = 0; i < 8; ++i) actions()->requested_step_back();
    for (int i = 0; i < 8; ++i) actions()->requested_step_ahead();
    const int64_t newId = add(with_id(rootId2), "zebranode", "zebratext");
    const CtNodeProps oldProps = nodePropsFromIter(with_id(newId));
    CtNodeProps newProps = oldProps;
    newProps.name = "zebraname";
    CtCommandBridge& bridge = *pWin->get_command_bridge();
    bridge.pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), newId, oldProps, newProps));
    actions()->requested_step_back();
    actions()->requested_step_ahead();
    // A formula with an error, and a search
    ASSERT_TRUE(save());
    actions()->object_insert(CtImageLatex::make_desc("\\zebraformula{"), "Insert LaTeX");
    QTest::qWait(300);
    actions()->find_text_in_all_nodes("zebratext");
    EXPECT_EQ(1u, actions()->find_state().matches.size());
    // A link has an address, and an error can have the name of the page
    const std::shared_ptr<CtDocumentModel> pModel = bridge.getDocumentModel();
    pWin->get_tree_view().set_cursor_safe(with_id(newId));
    bridge.executeCommand(std::make_unique<ApplyFormatCommand>(pModel, newId, 0, 3, CtConst::TAG_LINK, "webs https://zebra.org"));
    actions()->requested_step_back();
    CtTreeIter unreadable = with_id(add(CtTreeIter{}, "zebraplain", "zebratext"));
    const CtTextBufferPtr pBuffer = unreadable.get_node_text_buffer();
    pWin->get_tree_view().set_cursor_safe(with_id(outsideId));
    unreadable.set_node_text_buffer(CtTextBufferPtr{});
    CtString saveError;
    EXPECT_FALSE(pWin->get_ct_storage()->save(false, saveError));
    EXPECT_FALSE(std::unique_ptr<CtStorageControl>{CtStorageControl::save_as(pWin, tmpDoc.parent_path() / "zz.ctbx", saveError, CtExporting::ALL_TREE)});
    EXPECT_NE(std::string::npos, saveError.find("zebraplain")) << saveError.raw();
    unreadable.set_node_text_buffer(pBuffer);
    lock();
    ASSERT_TRUE(save());
    reopen();
    const std::string log = read_whole_file(logFile);
    EXPECT_FALSE(log.empty());
    for (const char* const word : {"zebra", "quokka", "puma"}) {
        const size_t at = log.find(word);
        EXPECT_EQ(std::string::npos, at) << log.substr(std::max<size_t>(at, 150u) - 150u, 300u);
    }
}

// ---- The time without activity, and what the user is in the middle of

class ProtectedAreaIdle : public ProtectedAreaSteps
{
protected:
    static constexpr int MINUTE{300}; // milliseconds

    void SetUp() override {
        ProtectedAreaSteps::SetUp();
        pWin->resize(900, 700);
        pWin->show();
        protect();
        ASSERT_TRUE(save());
        areas().msPerMinute = MINUTE;
        areas().timer_restart();
    }
    bool is_locked() { return areas().is_locked(rootId2); }
    // It is locked some time after the user has stopped
    bool is_locked_soon() {
        QElapsedTimer timer;
        timer.start();
        while (not is_locked() and timer.elapsed() < 8 * MINUTE) QTest::qWait(20);
        return is_locked();
    }
    // While the user does this again and again
    void expect_open_during(const std::function<void()>& f_do) {
        areas().timer_restart();
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 3 * MINUTE) {
            f_do();
            QTest::qWait(MINUTE / 10);
            ASSERT_FALSE(is_locked()) << "after " << timer.elapsed() << " ms";
        }
        EXPECT_TRUE(is_locked_soon());
    }
    // An action whose windows stay open for longer than the time of the lock. As in the program, it runs in an event loop.
    // The answers are for the windows one after the other, and the last one is for the rest too
    void with_windows(const std::function<void()>& f_action, const std::vector<std::function<void(QDialog*)>>& answers) {
        QPointer<QDialog> pLast;
        QElapsedTimer opened;
        size_t num{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QDialog* pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            for (QWidget* const pWidget : QApplication::topLevelWidgets()) {
                if (not pDialog and pWidget->isVisible()) pDialog = qobject_cast<QDialog*>(pWidget);
            }
            if (not pDialog) return;
            if (pDialog != pLast) {
                pLast = pDialog;
                opened.start();
            }
            if (opened.elapsed() < 3 * MINUTE) return;
            wasOpen = wasOpen and not is_locked();
            pLast = nullptr;
            answers[std::min(num++, answers.size() - 1u)](pDialog);
        });
        timer.start(10);
        numWindows = 0;
        wasOpen = true;
        CtDialogs::set_no_gui(false);
        areas().timer_restart();
        QEventLoop loop;
        QTimer::singleShot(0, &loop, [&]() {
            f_action();
            loop.quit();
        });
        loop.exec();
        CtDialogs::set_no_gui(true);
        numWindows = num;
        EXPECT_TRUE(wasOpen) << "the area was locked behind the window";
    }
    static void accept(QDialog* pDialog) { pDialog->accept(); }
    static std::function<void(QDialog*)> write(const char* text) {
        return [text](QDialog* pDialog) {
            pDialog->findChild<QLineEdit*>()->setText(text);
            pDialog->accept();
        };
    }
    static std::function<void(QDialog*)> file(const fs::path& filepath) {
        return [filepath](QDialog* pDialog) {
            pDialog->findChild<QLineEdit*>("fileNameEdit")->setText(QString::fromStdString(filepath.string()));
            pDialog->accept();
        };
    }
    static void yes(QDialog* pDialog) { qobject_cast<QMessageBox*>(pDialog)->button(QMessageBox::Yes)->click(); }
    std::string anchor_at(const int offset) {
        auto pAnchor = dynamic_cast<CtImageAnchor*>(get_anchored_widget(pWin->curr_buffer()->get_iter_at_offset(offset)));
        return pAnchor ? pAnchor->get_anchor_name().raw() : "none";
    }
    fs::path new_folder(const char* name) { return pWin->get_ct_tmp()->getHiddenDirPath(name); }
    bool   wasOpen{true};
    size_t numWindows{0};
};

TEST_F(ProtectedAreaIdle, Typing)
{
    show(insideId);
    expect_open_during([this]() { GuiEventSimulator::simulate_char_typed(&pWin->get_text_view(), 'a'); });
}

TEST_F(ProtectedAreaIdle, InputMethod)
{
    show(insideId);
    expect_open_during([this]() {
        QInputMethodEvent composing{"ka", {}};
        QApplication::sendEvent(&pWin->get_text_view(), &composing);
        QInputMethodEvent final;
        final.setCommitString("か");
        QApplication::sendEvent(&pWin->get_text_view(), &final);
    });
}

TEST_F(ProtectedAreaIdle, Scrolling)
{
    show(insideId);
    expect_open_during([this]() {
        QWidget* const pViewport = pWin->get_text_view().viewport();
        const QPointF at{50, 50};
        QWheelEvent wheel{at, pViewport->mapToGlobal(at), {}, {0, -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
        QApplication::sendEvent(pViewport, &wheel);
    });
}

TEST_F(ProtectedAreaIdle, WindowOfTheSearch)
{
    show(insideId);
    actions()->find_in_multiple_nodes_act("nothing");
    expect_open_during([this]() { QTest::keyClicks(actions()->find_state().pDialog->findChild<QComboBox*>("search_for"), "a"); });
}

TEST_F(ProtectedAreaIdle, AnotherWindowOfTheProgram)
{
    CtMainWin* const pOther = new_window();
    pOther->show();
    areas().timer_restart();
    QElapsedTimer timer;
    timer.start();
    while (not is_locked() and timer.elapsed() < 8 * MINUTE) {
        QTest::mouseClick(pOther->get_text_view().viewport(), Qt::LeftButton);
        QTest::qWait(20);
    }
    EXPECT_TRUE(is_locked());
    close_window(pOther);
}

// The full time since the last activity, and not since the last minute
TEST_F(ProtectedAreaIdle, TimeOfThePreferences)
{
    int& minutes = pWin->get_ct_config()->protectedAreaLockMinutes;
    const int before = std::exchange(minutes, 3);
    const auto on_exit = scope_guard([&](void*) { minutes = before; });
    show(insideId);
    areas().timer_restart();
    QTest::qWait(MINUTE * 9 / 10);
    QElapsedTimer timer;
    timer.start();
    GuiEventSimulator::simulate_char_typed(&pWin->get_text_view(), 'a');
    while (not is_locked() and timer.elapsed() < 8 * MINUTE) QTest::qWait(5);
    EXPECT_TRUE(is_locked());
    EXPECT_GE(timer.elapsed(), 3 * MINUTE);
    EXPECT_LE(timer.elapsed(), 5 * MINUTE);
}

// ---- A window that is open

TEST_F(ProtectedAreaIdle, ChangeInAWindow)
{
    show(insideId);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    actions()->object_insert(CtImageAnchor::make_desc("old"), "Insert anchor");
    ASSERT_EQ("old", anchor_at(0));
    actions()->curr_anchor_anchor = dynamic_cast<CtImageAnchor*>(get_anchored_widget(pWin->curr_buffer()->begin()));
    with_windows([this]() { actions()->anchor_edit(); }, {write("new")});
    EXPECT_EQ(1u, numWindows);
    EXPECT_EQ("new", anchor_at(0));
    EXPECT_TRUE(is_locked_soon());
}

TEST_F(ProtectedAreaIdle, NewObject)
{
    show(rootId2);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    with_windows([this]() { actions()->anchor_handle(); }, {write("new")});
    EXPECT_TRUE(is_locked_soon());
    unlock();
    show(rootId2);
    EXPECT_EQ("new", anchor_at(0));
}

TEST_F(ProtectedAreaIdle, NewNode)
{
    show(insideId);
    with_windows([this]() { actions()->node_add(); }, {write("fresh")});
    const CtTreeIter fresh = node("fresh");
    ASSERT_TRUE(fresh);
    EXPECT_EQ(rootId2, parent_of(fresh.get_node_id()));
}

TEST_F(ProtectedAreaIdle, DeletedNode)
{
    show(belowId);
    with_windows([this]() { actions()->node_delete(); }, {yes});
    ASSERT_TRUE(with_id(insideId));
    EXPECT_FALSE(with_id(belowId));
    undo();
    EXPECT_EQ("puma below", text(belowId));
}

TEST_F(ProtectedAreaIdle, PropertiesOfANode)
{
    show(insideId);
    with_windows([this]() { actions()->node_edit(); }, {write("renamed")});
    ASSERT_TRUE(with_id(insideId));
    EXPECT_EQ("renamed", with_id(insideId).get_node_name().raw());
}

TEST_F(ProtectedAreaIdle, NewParent)
{
    show(belowId);
    with_windows([this]() { actions()->node_change_father(); }, {[this](QDialog* pDialog) {
        pDialog->findChild<CtTreeView*>()->set_cursor_safe(with_id(outsideId));
        pDialog->accept();
    }, yes});
    EXPECT_EQ(2u, numWindows);
    EXPECT_EQ(outsideId, parent_of(belowId));
    EXPECT_EQ(topId, parent_of(rootId2));
}

TEST_F(ProtectedAreaIdle, ParentOfAnImport)
{
    const fs::path filepath = new_folder("UT_IDLE") / "imported.txt";
    ASSERT_TRUE(fs::file_set_contents(filepath.string(), "imported text"));
    show(insideId);
    with_windows([this]() { actions()->import_node_from_plaintext_file(); }, {file(filepath), [](QDialog* pDialog) {
        pDialog->findChildren<QRadioButton*>().at(1)->setChecked(true);
        pDialog->accept();
    }});
    EXPECT_EQ(2u, numWindows);
    ASSERT_TRUE(node("imported"));
    EXPECT_EQ(insideId, parent_of(node("imported").get_node_id()));
}

// The steps for the undo must not have the text of the page
TEST_F(ProtectedAreaIdle, Link)
{
    for (const bool isCancelled : {true, false}) {
        show(rootId2);
        pWin->curr_buffer()->select_range(pWin->curr_buffer()->get_iter_at_offset(0), pWin->curr_buffer()->get_iter_at_offset(4));
        with_windows([this]() { actions()->apply_tag_link(); }, {[isCancelled](QDialog* pDialog) {
            for (QLineEdit* const pEdit : pDialog->findChildren<QLineEdit*>()) if (pEdit->isVisible()) pEdit->setText("https://www.example.org");
            isCancelled ? pDialog->reject() : pDialog->accept();
        }});
        ASSERT_TRUE(is_locked_soon());
        show(outsideId);
        EXPECT_FALSE(manager().canUndo());
        undo();
        EXPECT_EQ("", text(rootId2));
        unlock();
        EXPECT_EQ("areatext", text(rootId2));
        EXPECT_EQ(not isCancelled, with_id(rootId2).get_node_text_buffer()->begin().get_attributes().count("link") > 0);
        areas().timer_restart();
    }
}

// The area is locked by another way in the middle of a change
TEST_F(ProtectedAreaIdle, LockInTheMiddleOfAChange)
{
    show(rootId2);
    pWin->text_change(pWin->get_text_view(), CtMainWin::TextChange::Other, "Insert link", [this]() { lock(); });
    show(outsideId);
    EXPECT_FALSE(manager().canUndo());
    undo();
    EXPECT_EQ("", text(rootId2));
}

TEST_F(ProtectedAreaIdle, PictureInAFile)
{
    show(insideId);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    QImage image{40, 30, QImage::Format_ARGB32};
    image.fill(Qt::red);
    actions()->object_insert(CtImagePng::make_desc(std::make_shared<CtPixbuf>(image)), "Insert image");
    actions()->curr_image_anchor = dynamic_cast<CtImagePng*>(get_anchored_widget(pWin->curr_buffer()->begin()));
    ASSERT_TRUE(actions()->curr_image_anchor);
    const fs::path filepath = new_folder("UT_IDLE") / "picture.png";
    with_windows([this]() { actions()->image_save(); }, {file(filepath)});
    EXPECT_EQ(QSize(40, 30), QImage{QString::fromStdString(filepath.string())}.size());
}

// The widget of the picture goes away while the window is open
TEST_F(ProtectedAreaIdle, PictureOfAPageThatIsShownAgain)
{
    show(outsideId);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    QImage image{40, 30, QImage::Format_ARGB32};
    image.fill(Qt::red);
    actions()->object_insert(CtImagePng::make_desc(std::make_shared<CtPixbuf>(image)), "Insert image");
    actions()->curr_image_anchor = dynamic_cast<CtImagePng*>(get_anchored_widget(pWin->curr_buffer()->begin()));
    const fs::path filepath = new_folder("UT_IDLE") / "picture.png";
    QTimer::singleShot(MINUTE, pWin, [this]() { pWin->re_load_current_buffer(); });
    with_windows([this]() { actions()->image_save(); }, {file(filepath)});
    EXPECT_FALSE(actions()->curr_image_anchor);
    EXPECT_EQ(QSize(40, 30), QImage{QString::fromStdString(filepath.string())}.size());
}

TEST_F(ProtectedAreaIdle, Export)
{
    const fs::path filepath = new_folder("UT_IDLE") / "exported.txt";
    with_windows([this]() { actions()->export_to_txt(); }, {[](QDialog* pDialog) {
        for (QRadioButton* const pRadio : pDialog->findChildren<QRadioButton*>()) pRadio->setChecked(true); // the last one is all the tree
        for (QCheckBox* const pCheck : pDialog->findChildren<QCheckBox*>()) pCheck->setChecked(true);
        pDialog->accept();
    }, yes, file(filepath)});
    EXPECT_EQ(3u, numWindows);
    const std::string exported = read_whole_file(filepath);
    EXPECT_NE(std::string::npos, exported.find("areatext")) << exported;
    EXPECT_NE(std::string::npos, exported.find("puma below")) << exported;
}

// Such as the download of the pictures of a page that is pasted
TEST_F(ProtectedAreaIdle, LoopWithoutAWindow)
{
    show(insideId);
    bool wasLocked{true};
    with_windows([&]() {
        QEventLoop loop;
        QTimer::singleShot(4 * MINUTE, &loop, &QEventLoop::quit);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        wasLocked = is_locked();
    }, {accept});
    EXPECT_FALSE(wasLocked);
    EXPECT_TRUE(is_locked_soon());
}

TEST_F(ProtectedAreaIdle, OpenMenu)
{
    QMenu menu{pWin};
    menu.addAction("one");
    menu.popup(pWin->mapToGlobal(QPoint{20, 20}));
    ASSERT_EQ(&menu, QApplication::activePopupWidget());
    QTest::qWait(4 * MINUTE);
    EXPECT_FALSE(is_locked());
    menu.close();
    EXPECT_TRUE(is_locked_soon());
}

// Another program writes the document while a window is open
TEST_F(ProtectedAreaIdle, DocumentWrittenByAnotherProgram)
{
    show(outsideId);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    actions()->object_insert(CtImageAnchor::make_desc("old"), "Insert anchor");
    ASSERT_TRUE(save());
    actions()->curr_anchor_anchor = dynamic_cast<CtImageAnchor*>(get_anchored_widget(pWin->curr_buffer()->begin()));
    std::filesystem::last_write_time(tmpDoc.string(), std::filesystem::last_write_time(tmpDoc.string()) + std::chrono::seconds{5});
    QTimer::singleShot(MINUTE, pWin, [this]() { pWin->mod_time_check(); });
    with_windows([this]() { actions()->anchor_edit(); }, {write("new")});
    EXPECT_EQ("new", anchor_at(0));
}

// ---- A drawing

class ProtectedAreaIdleDrawing : public ProtectedAreaIdle
{
protected:
    void SetUp() override {
        ProtectedAreaIdle::SetUp();
        show(rootId2);
        pOverlay = pWin->get_drawing_overlay();
        pOverlay->setDrawingMode(true);
        ASSERT_TRUE(pOverlay->isDrawingMode());
        drag({60, 60}, {460, 360});
        ASSERT_EQ("0 ", drawn());
        pOverlay->setCurrentTool(CtDrawingTool::Pencil);
        drag({100, 100}, {150, 150});
        ASSERT_EQ("1 ", drawn());
    }
    void press(const QPoint& at) { QTest::mousePress(pOverlay, Qt::LeftButton, Qt::NoModifier, at); }
    void release(const QPoint& at) { QTest::mouseRelease(pOverlay, Qt::LeftButton, Qt::NoModifier, at); }
    void move_to(const QPoint& to) {
        QMouseEvent event{QEvent::MouseMove, QPointF{to}, QPointF{pOverlay->mapToGlobal(to)}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(pOverlay, &event);
    }
    void drag(const QPoint& from, const QPoint& to) {
        press(from);
        for (int i = 1; i <= 4; ++i) move_to(from + (to - from) * i / 4);
        release(to);
    }
    // The number of strokes in each canvas
    std::string drawn() {
        std::string ret;
        for (const CtDrawingCanvas& canvas : pWin->get_node_drawing_canvases(with_id(rootId2))) ret += std::to_string(canvas.strokes.size()) + " ";
        return ret;
    }
    CtDrawingOverlay* pOverlay{nullptr};
};

TEST_F(ProtectedAreaIdleDrawing, IsActivity)
{
    expect_open_during([this]() { drag({100, 200}, {150, 210}); });
}

TEST_F(ProtectedAreaIdleDrawing, OneLongStroke)
{
    press({100, 200});
    for (int i = 0; i < 8; ++i) {
        QTest::qWait(MINUTE / 2);
        move_to({110 + 5 * i, 200});
    }
    EXPECT_FALSE(is_locked());
    QTest::qWait(3 * MINUTE); // the button is still down
    EXPECT_FALSE(is_locked());
    release({150, 200});
    EXPECT_EQ("2 ", drawn());
    EXPECT_TRUE(is_locked_soon());
    unlock();
    EXPECT_EQ("2 ", drawn());
}

TEST_F(ProtectedAreaIdleDrawing, TextInAWindow)
{
    pOverlay->setCurrentTool(CtDrawingTool::Text);
    press({200, 200});
    with_windows([this]() { release({200, 200}); }, {write("label")});
    EXPECT_EQ(1u, numWindows);
    EXPECT_EQ("2 ", drawn());
}

TEST_F(ProtectedAreaIdleDrawing, TheLockEndsIt)
{
    ASSERT_TRUE(save());
    ASSERT_TRUE(is_locked_soon());
    EXPECT_FALSE(pOverlay->isDrawingMode());
    pOverlay->setDrawingMode(true);
    drag({100, 100}, {400, 300});
    EXPECT_EQ("", drawn()) << "it would be in no file";
    undo_all();
    redo_all();
    EXPECT_EQ("", drawn());
    unlock();
    EXPECT_EQ("1 ", drawn());
}

// The user locks it in the middle of a drag, and with a half drawn line
TEST_F(ProtectedAreaIdleDrawing, LockInTheMiddle)
{
    ASSERT_TRUE(save());
    press({100, 200});
    move_to({200, 200});
    actions()->tree_lock_protected_areas();
    ASSERT_TRUE(is_locked());
    move_to({250, 200});
    release({250, 200});
    EXPECT_EQ("", drawn());
    unlock();
    EXPECT_EQ("1 ", drawn());
}

TEST_F(ProtectedAreaIdleDrawing, ReadOnlyEndsIt)
{
    actions()->node_toggle_read_only();
    EXPECT_FALSE(pOverlay->isDrawingMode());
    drag({100, 200}, {150, 210});
    EXPECT_EQ("1 ", drawn());
}

// ---- The matches of a search

TEST_F(ProtectedAreaIdle, MatchesOfALockedArea)
{
    show(outsideId);
    actions()->find_text_in_all_nodes("text");
    CtFindState& state = actions()->find_state();
    const auto f_nodes = [&state]() {
        std::set<int64_t> ret;
        for (const CtFindMatch& match : state.matches) ret.insert(match.node_id);
        return ret;
    };
    EXPECT_EQ((std::set<int64_t>{topId, rootId2, outsideId}), f_nodes());
    actions()->find_text_in_all_nodes("puma");
    EXPECT_EQ((std::set<int64_t>{insideId, belowId}), f_nodes());
    ASSERT_TRUE(state.pDialog);
    auto pList = state.pDialog->findChild<QTreeView*>("matches");
    EXPECT_EQ(2, pList->model()->rowCount());
    lock();
    EXPECT_TRUE(state.matches.empty());
    EXPECT_EQ(0, pList->model()->rowCount());
    EXPECT_TRUE(state.skippedLocked) << "the window says that something is missing";
    actions()->find_allmatchesdialog_restore();
    EXPECT_EQ(0, pList->model()->rowCount());

    // The ones of other pages stay, with their ticks
    unlock();
    actions()->find_text_in_all_nodes("text");
    state.pDialog->findChild<QToolButton*>("replace_mode")->setChecked(true);
    QAbstractItemModel* const pModel = pList->model();
    ASSERT_EQ(3, pModel->rowCount());
    ASSERT_TRUE(pModel->setData(pModel->index(2, 0), Qt::Unchecked, Qt::CheckStateRole));
    lock();
    EXPECT_EQ((std::set<int64_t>{topId, outsideId}), f_nodes());
    ASSERT_EQ(2, pModel->rowCount());
    EXPECT_EQ(Qt::Checked, pModel->index(0, 0).data(Qt::CheckStateRole).toInt());
    EXPECT_EQ(Qt::Unchecked, pModel->index(1, 0).data(Qt::CheckStateRole).toInt());
}

// The user locks the area while the search is going on
TEST_F(ProtectedAreaIdle, LockDuringASearch)
{
    show(outsideId);
    CtFindState& state = actions()->find_state();
    state.busyAfter = 0;
    for (int i = 0; i < 20; ++i) add(with_id(rootId2), ("page" + std::to_string(i)).c_str(), "text");
    show(outsideId);
    // the bar shows how many were found: the ones of "top", of the first page of the area and of some of its pages
    auto pBar = pWin->get_status_bar().findChild<QProgressBar*>();
    ASSERT_TRUE(pBar);
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() { if (state.isRunning and pBar->format().toInt() > 3) lock(); });
    timer.start(0);
    actions()->find_text_in_all_nodes("text");
    timer.stop();
    ASSERT_TRUE(is_locked());
    for (const CtFindMatch& match : state.matches) EXPECT_TRUE(topId == match.node_id or outsideId == match.node_id);
    EXPECT_TRUE(state.skippedLocked);
}

// A click on a match in the first page of the area, and Cancel at the question for the password
TEST_F(ProtectedAreaIdle, MatchWithoutThePassword)
{
    CtFindMatch match;
    match.node_id = rootId2;
    match.start = 2;
    match.end = 6;
    lock();
    ASSERT_TRUE(save());
    close_window(pWin);
    pWin = _app.create_window(false/*no_gui*/);
    ASSERT_TRUE(pWin->file_open(tmpDoc, "outside", ""));
    ASSERT_EQ(outsideId, pWin->curr_tree_iter().get_node_id());
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    QTimer timer;
    int numQuestions{0};
    QObject::connect(&timer, &QTimer::timeout, [&numQuestions]() {
        if (auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) { ++numQuestions; pDialog->reject(); }
    });
    timer.start(10);
    CtDialogs::set_no_gui(false);
    actions()->find_show_match(match);
    CtDialogs::set_no_gui(true);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(outsideId, pWin->curr_tree_iter().get_node_id());
    EXPECT_FALSE(pWin->curr_buffer()->get_has_selection());
}

// ---- The attached files that are open in another program

// The parameter: whether the file is in the first page of the area
class ProtectedAreaAttachedFile : public ProtectedAreaIdle, public ::testing::WithParamInterface<bool>
{
protected:
    void SetUp() override {
        ProtectedAreaIdle::SetUp();
        areas().msPerMinute = 600 * 1000;
        areas().timer_restart();
        nodeId = GetParam() ? rootId2 : insideId;
        show(nodeId);
        pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
        actions()->object_insert(CtImageEmbFile::make_desc("sheet.txt", "first", 1), "Insert attached file");
        ASSERT_TRUE(save());
        open_file();
        const std::string name = std::to_string(nodeId) + "-1-" + std::to_string(QCoreApplication::applicationPid()) + "-sheet.txt";
        copy = pWin->get_ct_tmp()->getHiddenFilePath(name);
        ASSERT_EQ("first", on_disk());
    }
    CtImageEmbFile* attached() { return dynamic_cast<CtImageEmbFile*>(get_anchored_widget(pWin->curr_buffer()->begin())); }
    void open_file() {
        ASSERT_TRUE(attached());
        actions()->curr_file_anchor = attached();
        actions()->embfile_open();
    }
    std::string on_disk() { return fs::is_regular_file(copy) ? read_whole_file(copy) : "no file"; }
    // The other program
    void write_file(const char* content) {
        const bool isThere = fs::is_regular_file(copy);
        const auto before = isThere ? std::filesystem::last_write_time(copy.string()) : std::filesystem::file_time_type::clock::now();
        ASSERT_TRUE(fs::file_set_contents(copy.string(), content));
        std::filesystem::last_write_time(copy.string(), before + std::chrono::seconds{5});
    }
    std::string in_page() {
        show(nodeId);
        return attached() ? attached()->get_raw_blob() : "no attached file";
    }
    // Answers with yes or no, and gives the number of the questions
    int with_messages(const bool isYes, const std::function<void()>& f_do) {
        int num{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox) return;
            ++num;
            lastMessage = pBox->text().toStdString();
            if (QAbstractButton* const pButton = pBox->button(isYes ? QMessageBox::Yes : QMessageBox::No)) pButton->click();
            else pBox->accept();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f_do();
        CtDialogs::set_no_gui(true);
        return num;
    }
    static constexpr int CHECK{1300}; // two rounds of the timer of the files
    int64_t  nodeId{0};
    fs::path copy;
    std::string lastMessage;
};

TEST_P(ProtectedAreaAttachedFile, ChangeWhileItIsLocked)
{
    lock();
    write_file("second");
    QTest::qWait(CHECK);
    EXPECT_EQ("second", on_disk());
    unlock();
    QTest::qWait(CHECK);
    EXPECT_EQ("second", in_page());
    ASSERT_TRUE(save());
    reopen();
    unlock();
    EXPECT_EQ("second", in_page());
}

TEST_P(ProtectedAreaAttachedFile, ChangeJustBeforeTheLock)
{
    write_file("second");
    lock();
    EXPECT_EQ("no file", on_disk());
    unlock();
    EXPECT_EQ("second", in_page());
}

TEST_P(ProtectedAreaAttachedFile, OpenedAgainBeforeTheChangeIsTaken)
{
    lock();
    write_file("second");
    QTest::qWait(CHECK);
    unlock();
    show(nodeId);
    open_file();
    EXPECT_EQ("second", on_disk());
    QTest::qWait(CHECK);
    EXPECT_EQ("second", in_page());
}

TEST_P(ProtectedAreaAttachedFile, TheCopyGoesAtTheLock)
{
    lock();
    EXPECT_EQ("no file", on_disk());
    unlock();
    show(nodeId);
    open_file();
    EXPECT_EQ("first", on_disk());
    write_file("second");
    QTest::qWait(CHECK);
    EXPECT_EQ("second", in_page());
    lock();
    EXPECT_EQ("no file", on_disk());
}

// LibreOffice has a file beside the one that is open, and cannot save when the open one is not there any more
TEST_P(ProtectedAreaAttachedFile, TheCopyStaysWhileAnotherProgramHasIt)
{
    const fs::path lockFile = copy.parent_path() / (".~lock." + copy.filename().string() + "#");
    ASSERT_TRUE(fs::file_set_contents(lockFile.string(), "user"));
    lock();
    EXPECT_EQ("first", on_disk());
    QTest::qWait(CHECK);
    EXPECT_EQ("first", on_disk());
    write_file("second");
    (void)fs::remove(lockFile);
    QTest::qWait(CHECK);
    EXPECT_EQ("second", on_disk()) << "the change is not in the page yet";
    unlock();
    QTest::qWait(CHECK);
    EXPECT_EQ("second", in_page());

    ASSERT_TRUE(fs::file_set_contents(lockFile.string(), "user"));
    lock();
    (void)fs::remove(lockFile);
    QTest::qWait(CHECK);
    EXPECT_EQ("no file", on_disk());
}

TEST_P(ProtectedAreaAttachedFile, TheUserIsTold)
{
    lock();
    EXPECT_EQ(0, with_messages(true, []() { QTest::qWait(CHECK); }));
    write_file("second");
    EXPECT_EQ(1, with_messages(true, []() { QTest::qWait(2 * CHECK); }));
    EXPECT_NE(std::string::npos, lastMessage.find("'area'")) << lastMessage;
    EXPECT_EQ(std::string::npos, lastMessage.find("sheet")) << "the name of the file is protected too";
    unlock();
    EXPECT_EQ(0, with_messages(true, []() { QTest::qWait(CHECK); }));
    EXPECT_EQ("second", in_page());
}

TEST_P(ProtectedAreaAttachedFile, QuestionBeforeTheChangeIsLost)
{
    areas().forget_new_saved_areas(); // the question about the backups is not for here
    lock();
    bool canClose{false};
    EXPECT_EQ(1, with_messages(true, [&]() { canClose = pWin->file_save_ask_user(); })) << "without a change, only the question about the other programs";
    EXPECT_TRUE(canClose);
    write_file("second");
    QTest::qWait(CHECK);
    pWin->update_window_save_not_needed();
    EXPECT_GE(with_messages(false, [&]() { canClose = pWin->file_save_ask_user(); }), 1);
    EXPECT_FALSE(canClose);
    EXPECT_EQ(2, with_messages(true, [&]() { canClose = pWin->file_save_ask_user(); }));
    EXPECT_NE(std::string::npos, lastMessage.find("'area'")) << lastMessage;
    EXPECT_TRUE(canClose);
}

TEST_P(ProtectedAreaAttachedFile, TheCopyGoesWithTheDocument)
{
    reopen();
    EXPECT_EQ("no file", on_disk());
}

// It was opened in a plain page, and moved into the area
TEST_P(ProtectedAreaAttachedFile, MovedIntoTheArea)
{
    show(outsideId);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    actions()->object_insert(CtImageEmbFile::make_desc("plain.txt", "first", 1), "Insert attached file");
    open_file();
    copy = pWin->get_ct_tmp()->getHiddenFilePath(std::to_string(outsideId) + "-2-" + std::to_string(QCoreApplication::applicationPid()) + "-plain.txt");
    ASSERT_EQ("first", on_disk());
    actions()->curr_file_anchor = attached();
    actions()->embfile_cut();
    show(nodeId);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    CtClipboard{pWin}.paste(pWin->get_text_view());
    ASSERT_EQ("plain.txt", attached()->get_file_name().string());
    // a change just before the lock
    write_file("second");
    lock();
    EXPECT_EQ("no file", on_disk());
    unlock();
    EXPECT_EQ("second", in_page());
    // a change while it is locked
    open_file();
    ASSERT_EQ("second", on_disk());
    lock();
    write_file("third");
    const auto f_wait = []() { QTest::qWait(CHECK); };
    EXPECT_EQ(1, with_messages(true, f_wait));
    EXPECT_EQ(std::string::npos, lastMessage.find("plain.txt")) << lastMessage;
    unlock();
    QTest::qWait(CHECK);
    EXPECT_EQ("third", in_page());
}

// It was opened in the area, and moved out of it
TEST_P(ProtectedAreaAttachedFile, MovedOutOfTheArea)
{
    show(nodeId);
    actions()->curr_file_anchor = attached();
    actions()->embfile_cut();
    show(outsideId);
    pWin->curr_buffer()->place_cursor(pWin->curr_buffer()->begin());
    CtClipboard{pWin}.paste(pWin->get_text_view());
    ASSERT_TRUE(attached());
    lock();
    write_file("second");
    EXPECT_EQ(0, with_messages(true, []() { QTest::qWait(CHECK); }));
    show(outsideId);
    ASSERT_TRUE(attached());
    EXPECT_EQ("second", attached()->get_raw_blob());
}

INSTANTIATE_TEST_SUITE_P(IsInTheFirstPage, ProtectedAreaAttachedFile, ::testing::Bool());

// ---- Copies without encryption

// The hidden pages are named by their area: nobody can see them, and the list of the question cannot show them
TEST_F(ProtectedAreaSteps, DeleteAboveALockedAreaTellsOfTheHiddenPages)
{
    QString text;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (not pBox) return;
        text = pBox->text();
        pBox->button(QMessageBox::No)->click();
    });
    const auto f_question = [&]() {
        text.clear();
        show(topId);
        timer.start(10);
        CtDialogs::set_no_gui(false);
        actions()->node_delete();
        CtDialogs::set_no_gui(true);
        timer.stop();
        EXPECT_TRUE(with_id(topId));
        EXPECT_TRUE(text.contains(QString::fromStdString(with_id(topId).get_node_name().raw()))) << text.toStdString();
        return text.contains("hidden");
    };
    EXPECT_FALSE(f_question());
    protect();
    ASSERT_TRUE(save());
    EXPECT_FALSE(f_question()) << "every page is in the list";
    // The area is not among the first ones of the list
    for (int i = 0; i < 20; ++i) (void)add(with_id(topId), ("page " + std::to_string(i)).c_str(), "");
    move(rootId2, outsideId);
    move(rootId2, topId);
    lock();
    EXPECT_TRUE(f_question());
    EXPECT_TRUE(text.contains(QString::fromStdString(with_id(rootId2).get_node_name().raw()))) << text.toStdString();
    // No hidden page when the area is elsewhere
    show(outsideId);
    unlock();
    move(rootId2, outsideId);
    lock();
    EXPECT_FALSE(f_question());
}

TEST_F(ProtectedAreaSteps, AnAgentCannotDeleteAboveALockedArea)
{
    protect();
    lock();
    CtAgentServer::reset_session();
    CtAgentServer::set_confirm_hook([](const std::string&, const std::vector<std::string>&) { return 1; /*allow*/ });
    bool isError{false};
    const std::string result = CtAgentServer::call_tool(pWin, "delete_node", ct_format("{{\"id\":{}}}", topId), isError);
    CtAgentServer::set_confirm_hook(nullptr);
    CtAgentServer::reset_session();
    EXPECT_TRUE(isError) << result;
    EXPECT_NE(std::string::npos, result.find("locked")) << result;
    EXPECT_TRUE(with_id(topId));
}

TEST_F(ProtectedAreaSteps, ACopyOutsideAsksFirst)
{
    protect();
    ASSERT_TRUE(save());
    int numQuestions{0};
    bool isYes{false};
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (not pBox) return;
        ++numQuestions;
        pBox->button(isYes ? QMessageBox::Yes : QMessageBox::No)->click();
    });
    timer.start(10);
    const auto f_num_nodes = [this]() {
        int num{0};
        pWin->get_tree_store().foreach([&num](CtTreeIter&) { ++num; return false; });
        return num;
    };
    const auto f_do = [&](const std::function<void()>& f_copy) {
        const int before = f_num_nodes();
        numQuestions = 0;
        CtDialogs::set_no_gui(false);
        f_copy();
        CtDialogs::set_no_gui(true);
        return std::to_string(numQuestions) + " " + std::to_string(f_num_nodes() - before);
    };
    const auto f_one = [&]() { return f_do([this]() { actions()->node_duplicate(); }); };
    const auto f_branch = [&]() { return f_do([this]() { actions()->node_subnodes_duplicate(); }); };
    for (const bool yes : {false, true}) {
        isYes = yes;
        show(rootId2);
        EXPECT_EQ(yes ? "1 1" : "1 0", f_one());
        show(rootId2);
        EXPECT_EQ(yes ? "1 " + std::to_string(1u + with_id(rootId2).get_children_node_ids().size()) : "1 0", f_branch());
        // a page of the area, copied to the end of the tree
        EXPECT_EQ(yes ? "1 2" : "1 0", f_do([this]() {
            show(outsideId);
            actions()->node_subnodes_paste2(with_id(insideId), pWin);
        }));
        // a node with the area below it
        show(topId);
        EXPECT_EQ(0u, f_branch().find("1 "));
        // no question when nothing leaves the area
        show(insideId);
        EXPECT_EQ("0 1", f_one());
        show(insideId);
        EXPECT_EQ("0 2", f_branch());
        show(outsideId);
        EXPECT_EQ("0 1", f_one());
    }
}

// ---- The backups from before the protection

class ProtectedAreaBackups : public ProtectedAreaSteps
{
protected:
    void SetUp() override {
        ProtectedAreaSteps::SetUp();
        CtConfig& config = *pWin->get_ct_config();
        before = {config.backupCopy, config.customBackupDirOn, config.backupNum, config.customBackupDir};
        config.backupCopy = true;
        config.customBackupDirOn = false;
        config.backupNum = 3;
        folder = tmpDoc.parent_path();
        // the last two of the three do not have the page
        ASSERT_TRUE(save());
        ASSERT_TRUE(fs::copy_file(tmpDoc, folder / ".saves.ctbx.agent-backup"));
    }
    void TearDown() override {
        CtConfig& config = *pWin->get_ct_config();
        std::tie(config.backupCopy, config.customBackupDirOn, config.backupNum, config.customBackupDir) = before;
        ProtectedAreaSteps::TearDown();
    }
    enum class Answer { Yes, No, Escape };
    // Gives the texts of the messages
    std::string with_answer(const Answer answer, const std::function<void()>& f, const std::function<void()>& f_during = {}) {
        std::string texts;
        numQuestions = 0;
        QTimer timer;
        QPointer<QMessageBox> pAnswered; // macOS takes a moment to close it
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (not pBox or pBox == pAnswered) return;
            pAnswered = pBox;
            texts += pBox->text().toStdString() + "\n";
            if (not pBox->button(QMessageBox::Yes)) return pBox->accept();
            ++numQuestions;
            EXPECT_EQ(pBox->button(QMessageBox::No), pBox->defaultButton());
            if (f_during) f_during();
            if (Answer::Escape == answer) QTest::keyClick(pBox, Qt::Key_Escape);
            else pBox->button(Answer::Yes == answer ? QMessageBox::Yes : QMessageBox::No)->click();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        f();
        QTest::qWait(30);
        CtDialogs::set_no_gui(true);
        return texts;
    }
    std::string save_with(const Answer answer) { return with_answer(answer, [this]() { actions()->file_save(); }); }
    // The files with the text of the area, without the document
    std::set<std::string> plain_files(const fs::path& path) {
        (void)pWin->get_ct_storage()->get_backup_files(); // waits for the last one
        std::set<std::string> names;
        for (const auto& entry : std::filesystem::directory_iterator{path.string()}) {
            if (entry.is_regular_file() and std::string::npos != read_whole_file(fs::path{entry.path().string()}).find("puma")) names.insert(entry.path().filename().string());
        }
        return names;
    }
    void expect_the_document() {
        EXPECT_TRUE(fs::is_regular_file(tmpDoc));
        EXPECT_EQ(std::string::npos, read_whole_file(tmpDoc).find("puma"));
        reopen();
        unlock();
        EXPECT_EQ("puma", text(insideId));
        EXPECT_EQ("puma below", text(belowId));
    }
    const std::set<std::string> allPlain{".saves.ctbx~", ".saves.ctbx~~", ".saves.ctbx.agent-backup"};
    std::tuple<bool, bool, int, std::string> before;
    fs::path folder;
    int numQuestions{0};
};

TEST_F(ProtectedAreaBackups, Deleted)
{
    // Files that are no backups of this document, with the same content
    const std::set<std::string> others{".saves2.ctbx~", ".other.ctbx~", ".saves.ctbx~copy", ".saves.ctb~", ".saves.ctbx.agent-backup~", "saves_rescued_2026-12-31_10-00-00-000.ctbx",
                                       "saves.ctbx~", "my saves.ctbx", ".my saves.ctbx~", "Saves.ctbx.agent-backup"};
    for (const std::string& name : others) ASSERT_TRUE(fs::copy_file(tmpDoc, folder / name));
    protect();
    const std::string texts = save_with(Answer::Yes);
    EXPECT_EQ(1, numQuestions) << texts;
    EXPECT_NE(std::string::npos, texts.find(": 3\n")) << texts;
    EXPECT_NE(std::string::npos, texts.find(fs::to_show(folder) + "\n")) << texts;
    EXPECT_EQ(others, plain_files(folder));
    EXPECT_TRUE(fs::is_regular_file(folder / ".saves.ctbx~~~")) << "it is from before the node";
    type(with_id(outsideId), "more ");
    EXPECT_EQ("", save_with(Answer::Yes));
    expect_the_document();
}

TEST_F(ProtectedAreaBackups, NothingIsDeletedWithoutYes)
{
    protect();
    for (const Answer answer : {Answer::No, Answer::Escape}) {
        (void)save_with(answer);
        EXPECT_EQ(1, numQuestions) << "one for each new protection";
        const std::set<std::string> plain = plain_files(folder);
        EXPECT_GE(plain.size(), 2u);
        if (Answer::No == answer) { EXPECT_EQ(allPlain, plain); }
        CtString error;
        ASSERT_TRUE(areas().change_password(rootId2, "swordfish", error)) << error.raw();
        pWin->update_window_save_needed(CtSaveNeededUpdType::book);
        EXPECT_EQ("", save_with(Answer::Yes));
        ASSERT_TRUE(areas().unprotect(rootId2, "swordfish", error)) << error.raw();
        EXPECT_EQ("", save_with(Answer::Yes));
        protect();
    }
}

TEST_F(ProtectedAreaBackups, NoOlderOnes)
{
    pWin->get_ct_config()->backupCopy = false;
    for (const fs::path& filepath : pWin->get_ct_storage()->get_backup_files()) fs::remove(filepath);
    ASSERT_TRUE(save()); // makes none
    protect();
    EXPECT_EQ("", save_with(Answer::Yes));
    EXPECT_FALSE(pWin->get_file_save_needed());
}

TEST_F(ProtectedAreaBackups, ProtectionRemovedBeforeTheSave)
{
    protect();
    CtString error;
    ASSERT_TRUE(areas().unprotect(rootId2, "swordfish", error)) << error.raw();
    EXPECT_EQ("", save_with(Answer::Yes));
    EXPECT_TRUE(fs::is_regular_file(folder / ".saves.ctbx.agent-backup"));
}

// The question waits for the user. The backups that were made meanwhile are encrypted, and stay
TEST_F(ProtectedAreaBackups, AfterAnAutosave)
{
    protect();
    EXPECT_EQ("", with_answer(Answer::Yes, [this]() { pWin->file_autosave_due(); }));
    ASSERT_FALSE(pWin->get_file_save_needed());
    EXPECT_EQ(allPlain, plain_files(folder));
    type(with_id(outsideId), "more ");
    EXPECT_EQ("", with_answer(Answer::Yes, [this]() { pWin->file_autosave_due(); }));
    lock();
    // nothing is new for the file
    (void)save_with(Answer::Yes);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
    EXPECT_TRUE(fs::is_regular_file(folder / ".saves.ctbx~"));
    expect_the_document();
}

TEST_F(ProtectedAreaBackups, AutosaveBehindTheQuestion)
{
    protect();
    (void)with_answer(Answer::Yes, [this]() { actions()->file_save(); }, [this]() {
        type(with_id(outsideId), "more ");
        pWin->file_autosave_due();
    });
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
    EXPECT_TRUE(fs::is_regular_file(folder / ".saves.ctbx~"));
}

TEST_F(ProtectedAreaBackups, AtTheCloseAndNotAtTheLogout)
{
    protect();
    ASSERT_TRUE(pWin->file_save(false)); // as an autosave
    ASSERT_FALSE(pWin->get_file_save_needed());
    pWin->show();
    pWin->user_activity();
    EXPECT_EQ("", with_answer(Answer::Yes, [this]() {
        pWin->file_save_without_questions();
        EXPECT_TRUE(pWin->file_save_ask_user());
    }));
    EXPECT_EQ(allPlain, plain_files(folder));
    pWin->user_activity(); // the end of the session was stopped
    (void)with_answer(Answer::Yes, [this]() { EXPECT_TRUE(pWin->file_save_ask_user()); });
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
}

TEST_F(ProtectedAreaBackups, BothFolders)
{
    CtConfig& config = *pWin->get_ct_config();
    const fs::path custom = folder / "custom";
    ASSERT_TRUE(fs::mkdir_with_parents(custom.string()));
    config.customBackupDir = custom.string();
    config.customBackupDirOn = true;
    std::string first;
    CtStorageControl::get_first_backup_file_or_dir(first, tmpDoc.string(), &config);
    const fs::path inCustom = fs::path{first}.parent_path();
    ASSERT_NE(folder.string(), inCustom.string());
    protect();
    const std::string texts = save_with(Answer::Yes);
    EXPECT_NE(std::string::npos, texts.find(fs::to_show(folder) + "\n")) << texts;
    EXPECT_NE(std::string::npos, texts.find(fs::to_show(inCustom) + "\n")) << texts;
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
    EXPECT_EQ(std::set<std::string>{}, plain_files(inCustom));
}

TEST_F(ProtectedAreaBackups, TheUserIsToldWhatIsLeft)
{
#ifndef _WIN32
    if (0u == ::getuid()) GTEST_SKIP() << "root writes everything";
#endif // !_WIN32
    CtConfig& config = *pWin->get_ct_config();
    const fs::path custom = folder / "custom";
    ASSERT_TRUE(fs::mkdir_with_parents(custom.string()));
    config.customBackupDir = custom.string();
    config.customBackupDirOn = true;
    std::string first;
    CtStorageControl::get_first_backup_file_or_dir(first, tmpDoc.string(), &config);
    config.customBackupDirOn = false;
    ASSERT_TRUE(fs::copy_file(tmpDoc, first));
    { std::ofstream damaged{first + "~", std::ios::binary}; damaged << "puma, no document any more"; }
    const std::filesystem::path inCustom{fs::path{first}.parent_path().string()};
    protect();
#ifdef _WIN32
    // files that another program has open cannot be deleted
    std::ifstream firstOpen{first, std::ios::binary}, secondOpen{first + "~", std::ios::binary};
    ASSERT_TRUE(firstOpen and secondOpen);
#else // !_WIN32
    std::filesystem::permissions(inCustom, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
#endif // !_WIN32
    const std::string texts = save_with(Answer::Yes);
#ifndef _WIN32
    std::filesystem::permissions(inCustom, std::filesystem::perms::owner_all);
#endif // !_WIN32
    EXPECT_EQ(1, numQuestions);
    EXPECT_NE(std::string::npos, texts.find(fs::to_show(first) + "\n")) << texts;
    EXPECT_NE(std::string::npos, texts.find(fs::to_show(first + "~") + "\n")) << texts;
    EXPECT_EQ(2u, plain_files(inCustom.string()).size());
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
}

// Another program has put an old version in the place of the document: the backups can be the only ones with the area
TEST_F(ProtectedAreaBackups, NotWithoutTheAreaInTheFile)
{
    ASSERT_TRUE(fs::copy_file(tmpDoc, folder / "old"));
    protect();
    ASSERT_TRUE(pWin->file_save(false));
    ASSERT_TRUE(write_over(tmpDoc, fs::file_get_contents((folder / "old").string())));
    fs::remove(folder / "old");
    std::set<std::string> plain = plain_files(folder);
    EXPECT_EQ("", save_with(Answer::Yes));
    EXPECT_EQ(plain, plain_files(folder));
    // damaged
    { std::ofstream damaged{tmpDoc.string(), std::ios::binary}; damaged << "nothing"; }
    plain.erase("saves.ctbx");
    EXPECT_EQ("", save_with(Answer::Yes));
    EXPECT_EQ(plain, plain_files(folder));
}

TEST_F(ProtectedAreaBackups, NotAfterASaveThatFails)
{
#ifndef _WIN32
    if (0u == ::getuid()) GTEST_SKIP() << "root writes everything";
#endif // !_WIN32
    protect();
    std::filesystem::permissions(tmpDoc.string(), std::filesystem::perms::owner_read);
    const std::string texts = save_with(Answer::Yes);
    std::filesystem::permissions(tmpDoc.string(), std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
    EXPECT_EQ(0, numQuestions) << texts;
    EXPECT_TRUE(fs::is_regular_file(folder / ".saves.ctbx.agent-backup"));
    (void)save_with(Answer::Yes);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
}

// The whole document is written over the version of another program, and opened again
TEST_F(ProtectedAreaBackups, AfterMyChangesOverAnotherVersion)
{
    protect();
    ASSERT_TRUE(pWin->file_save_as(tmpDoc));
    (void)save_with(Answer::Yes);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
    expect_the_document();
}

// It is not encrypted in the document either
TEST_F(ProtectedAreaBackups, APageThatHasLeftTheArea)
{
    protect();
    move(insideId, 0);
    (void)save_with(Answer::No);
    EXPECT_EQ(1, numQuestions);
    protect_node(insideId);
    (void)save_with(Answer::Yes);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
}

// Two protections before one save are one question
TEST_F(ProtectedAreaBackups, TwoAreas)
{
    protect();
    protect_node(outsideId);
    (void)save_with(Answer::Yes);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ(std::set<std::string>{}, plain_files(folder));
    EXPECT_EQ("", save_with(Answer::Yes));
}
