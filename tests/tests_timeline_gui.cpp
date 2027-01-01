/*
 * tests_timeline_gui.cpp
 *
 * Integration tests for the timeline panel: entry creation, offset
 * adjustment, grouping, flash, and persistence.
 * Cross-comparison tests: every undo/redo operation produces a matching
 * timeline entry, and clicking that entry triggers a bounding box flash.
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
#include "ct_drawing.h"
#include "ct_drawing_commands.h"
#include "ct_dialogs.h"
#include "ct_image.h"
#include "ct_menu.h"
#include "ct_node_commands.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include "ct_table_ops.h"
#include "ct_timeline_panel.h"
#include "ct_timeline_storage.h"
#include <sqlite3.h>
#include <QComboBox>
#include <QFontInfo>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <set>

class TimelineGuiTest : public GuiTest {};

static void drainEvents() { QApplication::processEvents(); }

// The row of an action in the timeline: the actions of all the entries counted
// newest first, as get_all_entries() lists them
static QModelIndex timeline_action_index(CtTimelinePanel* panel, const size_t actionIdx)
{
    const CtTimelineModel& model = panel->getModel();
    size_t idx{0};
    for (int row = 0; row < model.rowCount(); ++row) {
        const QModelIndex group = model.index(row, 0);
        const size_t num = static_cast<size_t>(model.rowCount(group));
        if (actionIdx < idx + num) return model.index(static_cast<int>(actionIdx - idx), 0, group);
        idx += num;
    }
    return {};
}

// The entries of the list, the newest first
struct TimelineRows
{
    CtTimelinePanel* const panel;
    QModelIndex index(const size_t row, const int column = 0) const { return panel->getModel().index(static_cast<int>(row), column); }
    size_t size() const { return static_cast<size_t>(panel->getModel().rowCount()); }
    size_t num_actions(const size_t row) const { return static_cast<size_t>(panel->getModel().rowCount(index(row))); }
    int64_t node_id(const size_t row) const { return panel->getModel().group_at(index(row))->nodeId; }
    CtString text(const size_t row, const int column) const { return index(row, column).data().toString(); }
    CtString name(const size_t row) const { return text(row, CtTimelineModel::ColNode); }
    CtString tooltip(const size_t row) const { return index(row, CtTimelineModel::ColNode).data(Qt::ToolTipRole).toString(); }
    bool unfolded(const size_t row) const { return panel->getTreeView().isExpanded(index(row)); }
    void activate(const size_t row) const { panel->activate_row(index(row)); }
};

TEST_F(TimelineGuiTest, AllTests)
{
    CtMainWin* pWin = open_shown(fs::path(UT::unitTestsDataDir) / "test_document.ctb");
    auto* panel = pWin->get_timeline_panel();
    const TimelineRows rows{panel};
    auto* pBridge = pWin->get_command_bridge();
    ASSERT_TRUE(pBridge);
    ASSERT_TRUE(pBridge->isActive());


    // Enable the timeline for all tests (disabled by default)
    pWin->get_ct_config()->timelineEnabled = true;

    ctlog::info("=== Timeline Panel Tests ===");

    // Select a node first
    auto ctIter = pWin->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(ctIter);
    pWin->get_tree_view().set_cursor_safe((ctIter));
    drainEvents();

    // --- TimelineEntry_AddAndRetrieve ---
    {
        ctlog::info("TimelineEntry_AddAndRetrieve");
        panel->clear();
        drainEvents();

        auto treeIter = pWin->curr_tree_iter();
        ASSERT_TRUE(treeIter);
        int64_t nodeId = treeIter.get_node_id();

        CtTimelineEntry e;
        e.nodeId = nodeId;
        e.timestamp = 5000;
        e.actionDescription = "Type 'hello'";
        e.actionType = "INS";
        e.regionOffset = CtFileOffset{10};
        e.regionLength = 5;
        e.cursorPos = CtFileOffset{15};
        e.scrollPos = 0;
        e.useDay = 1;
        panel->add_entry(e);
        drainEvents();

        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 1u);
        EXPECT_EQ(entries[0].nodeId, nodeId);
        EXPECT_EQ(entries[0].actionType, "INS");
        EXPECT_EQ(entries[0].actionDescription, "Type 'hello'");
        EXPECT_EQ(entries[0].regionOffset.value, 10);
        EXPECT_EQ(entries[0].regionLength, 5);

        panel->clear();
        drainEvents();
    }

    // --- Chronological_NewestOnTopNodesRepeated ---
    {
        ctlog::info("Chronological_NewestOnTopNodesRepeated");
        panel->clear();
        drainEvents();

        auto f_entry = [](int64_t nodeId, int64_t ts, const char* desc) {
            CtTimelineEntry e;
            e.nodeId = nodeId;
            e.timestamp = ts;
            e.actionDescription = desc;
            e.actionType = "INS";
            e.regionOffset = CtFileOffset{0};
            e.regionLength = 1;
            e.useDay = 1;
            return e;
        };
        // node A, then node B, then node A again
        panel->add_entry(f_entry(12345, 1000, "A first"));
        panel->add_entry(f_entry(54321, 2000, "B"));
        panel->add_entry(f_entry(12345, 3000, "A second"));

        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 3u);
        EXPECT_EQ(entries[0].actionDescription, "A second");
        EXPECT_EQ(entries[1].actionDescription, "B");
        EXPECT_EQ(entries[2].actionDescription, "A first");

        // going back to a node starts a new entry: three entries of one action each
        EXPECT_EQ(rows.size(), 3u) << "an entry for each run of actions on one node";
        for (size_t i = 0; i < rows.size(); ++i) EXPECT_EQ(rows.num_actions(i), 1u);

        panel->clear();
        drainEvents();
    }

    // --- Chronological_LoadSortsGroupedFile ---
    {
        ctlog::info("Chronological_LoadSortsGroupedFile");
        panel->clear();
        drainEvents();

        // timeline files written when entries were grouped by node
        std::vector<CtTimelineEntry> grouped(3);
        grouped[0].nodeId = 12345; grouped[0].timestamp = 3000; grouped[0].actionDescription = "A second";
        grouped[1].nodeId = 12345; grouped[1].timestamp = 1000; grouped[1].actionDescription = "A first";
        grouped[2].nodeId = 54321; grouped[2].timestamp = 2000; grouped[2].actionDescription = "B";
        for (auto& e : grouped) { e.actionType = "INS"; e.useDay = pWin->get_ct_config()->timelineUseDay; }
        panel->load_entries(grouped);

        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 3u);
        EXPECT_EQ(entries[0].actionDescription, "A second");
        EXPECT_EQ(entries[1].actionDescription, "B");
        EXPECT_EQ(entries[2].actionDescription, "A first");

        panel->clear();
        drainEvents();
    }

    // --- OffsetAdjust_E2E_InsertShiftsOlder ---
    {
        ctlog::info("OffsetAdjust_E2E_InsertShiftsOlder");
        panel->clear();
        drainEvents();

        int64_t testNodeId = 54321;

        CtTimelineEntry e1;
        e1.nodeId = testNodeId;
        e1.timestamp = 1000;
        e1.actionDescription = "Older entry";
        e1.actionType = "INS";
        e1.regionOffset = CtFileOffset{20};
        e1.regionLength = 5;
        e1.useDay = 1;
        panel->add_entry(e1);

        // Simulate an insert at offset 5 with length 10 shifting older entries
        std::vector<CtCommand::OffsetShift> shifts = {{5, 10}};
        panel->adjustOffsetsForNode(testNodeId, shifts);

        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 1u);
        EXPECT_EQ(entries[0].regionOffset.value, 30)
            << "Insert at 5 (+10) should shift entry at 20 to 30";

        panel->clear();
        drainEvents();
    }

    // --- OffsetAdjust_E2E_DeleteShiftsOlder ---
    {
        ctlog::info("OffsetAdjust_E2E_DeleteShiftsOlder");
        panel->clear();
        drainEvents();

        int64_t testNodeId = 54322;

        CtTimelineEntry e1;
        e1.nodeId = testNodeId;
        e1.timestamp = 1000;
        e1.actionDescription = "Older entry";
        e1.actionType = "INS";
        e1.regionOffset = CtFileOffset{20};
        e1.regionLength = 5;
        e1.useDay = 1;
        panel->add_entry(e1);

        std::vector<CtCommand::OffsetShift> shifts = {{0, -5}};
        panel->adjustOffsetsForNode(testNodeId, shifts);

        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 1u);
        EXPECT_EQ(entries[0].regionOffset.value, 15)
            << "Delete at 0 (-5) should shift entry at 20 to 15";

        panel->clear();
        drainEvents();
    }

    // --- OffsetAdjust_E2E_ManyActions ---
    {
        ctlog::info("OffsetAdjust_E2E_ManyActions");
        panel->clear();
        drainEvents();

        int64_t testNodeId = 99999;

        for (int i = 0; i < 5; ++i) {
            CtTimelineEntry e;
            e.nodeId = testNodeId;
            e.timestamp = 1000 + i;
            e.actionDescription = "Action " + std::to_string(i);
            e.actionType = "INS";
            e.regionOffset = CtFileOffset{i * 10};
            e.regionLength = 3;
            e.useDay = 1;
            panel->add_entry(e);
        }

        auto entries = panel->get_all_entries();
        EXPECT_EQ(entries.size(), 5u) << "5 actions in same node should all be stored";

        panel->clear();
        drainEvents();
    }

    // --- LoadEntries_PruneByUseDay ---
    {
        ctlog::info("LoadEntries_PruneByUseDay");

        auto* config = pWin->get_ct_config();
        int savedUseDay = config->timelineUseDay;
        int savedMax = config->timelineMaxUseDays;

        config->timelineUseDay = 50;
        config->timelineMaxUseDays = 10;

        std::vector<CtTimelineEntry> entries;

        CtTimelineEntry old_entry;
        old_entry.nodeId = 1;
        old_entry.timestamp = 1000;
        old_entry.actionDescription = "Old action";
        old_entry.actionType = "INS";
        old_entry.regionOffset = CtFileOffset{5};
        old_entry.useDay = 30; // 50 - 30 = 20 > maxUseDays(10) → pruned
        entries.push_back(old_entry);

        CtTimelineEntry recent_entry;
        recent_entry.nodeId = 2;
        recent_entry.timestamp = 2000;
        recent_entry.actionDescription = "Recent action";
        recent_entry.actionType = "DEL";
        recent_entry.regionOffset = CtFileOffset{10};
        recent_entry.useDay = 45; // 50 - 45 = 5 <= maxUseDays(10) → kept
        entries.push_back(recent_entry);

        panel->load_entries(entries);
        drainEvents();

        auto loaded = panel->get_all_entries();
        EXPECT_EQ(loaded.size(), 1u) << "Only entries within maxUseDays should survive pruning";
        if (!loaded.empty()) {
            EXPECT_EQ(loaded[0].actionDescription, "Recent action");
        }

        config->timelineUseDay = savedUseDay;
        config->timelineMaxUseDays = savedMax;
        panel->clear();
        drainEvents();
    }

    // --- UpdateCursorScroll ---
    {
        ctlog::info("UpdateCursorScroll");
        panel->clear();
        drainEvents();

        int64_t testNodeId = 77777;

        CtTimelineEntry e1;
        e1.nodeId = testNodeId;
        e1.timestamp = 1000;
        e1.actionDescription = "Test";
        e1.actionType = "INS";
        e1.regionOffset = CtFileOffset{5};
        e1.cursorPos = CtFileOffset{10};
        e1.scrollPos = 100;
        e1.useDay = 1;
        panel->add_entry(e1);

        panel->updateCursorScroll(testNodeId, CtFileOffset{42}, 200);

        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 1u);
        EXPECT_EQ(entries[0].cursorPos.value, 42);
        EXPECT_EQ(entries[0].scrollPos, 200);

        panel->clear();
        drainEvents();
    }

    // --- Grouping: the actions in a row on one node are one entry ---
    {
        ctlog::info("Grouping_ConsecutiveActionsOneEntry");
        auto f_entry = [](int64_t nodeId, int64_t ts, const char* desc) {
            CtTimelineEntry e;
            e.nodeId = nodeId;
            e.timestamp = ts;
            e.actionDescription = desc;
            e.actionType = "INS";
            e.useDay = 1;
            return e;
        };
        // the entries newest first: their node, number of actions, and whether unfolded
        auto f_check = [&](const std::vector<std::tuple<int64_t, size_t, bool>>& expected) {
            ASSERT_EQ(rows.size(), expected.size());
            for (size_t i = 0; i < expected.size(); ++i) {
                EXPECT_EQ(rows.node_id(i), std::get<0>(expected[i])) << "entry " << i;
                EXPECT_EQ(rows.num_actions(i), std::get<1>(expected[i])) << "entry " << i;
                EXPECT_EQ(rows.unfolded(i), std::get<2>(expected[i])) << "entry " << i;
            }
        };

        // A, A, B, A: going back to A starts a new entry, and only the newest is unfolded
        panel->clear();
        panel->add_entry(f_entry(111, 1000, "A1"));
        panel->add_entry(f_entry(111, 1001, "A2"));
        f_check({{111, 2u, true}});
        panel->add_entry(f_entry(222, 2000, "B1"));
        f_check({{222, 1u, true}, {111, 2u, false}});
        panel->add_entry(f_entry(111, 3000, "A3"));
        f_check({{111, 1u, true}, {222, 1u, false}, {111, 2u, false}});
        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 4u);
        EXPECT_EQ(entries[0].actionDescription, "A3");
        EXPECT_EQ(entries[1].actionDescription, "B1");
        EXPECT_EQ(entries[2].actionDescription, "A2");
        EXPECT_EQ(entries[3].actionDescription, "A1");

        // unfolding an older entry folds the others
        rows.activate(2);
        f_check({{111, 1u, false}, {222, 1u, false}, {111, 2u, true}});
        rows.activate(1);
        f_check({{111, 1u, false}, {222, 1u, true}, {111, 2u, false}});
        // a new entry is unfolded, also when an older one was
        panel->add_entry(f_entry(333, 4000, "C1"));
        f_check({{333, 1u, true}, {111, 1u, false}, {222, 1u, false}, {111, 2u, false}});
        entries = panel->get_all_entries();
        ASSERT_EQ(5u, entries.size());
        entries.erase(entries.begin()); // without C

        // the same entries from a saved timeline
        panel->load_entries(entries);
        f_check({{111, 1u, true}, {222, 1u, false}, {111, 2u, false}});
        EXPECT_EQ(panel->get_all_entries().size(), 4u);

        // without B in between, the two entries of A become one
        ASSERT_EQ(222, entries[1].nodeId);
        entries.erase(entries.begin() + 1);
        panel->load_entries(entries);
        f_check({{111, 3u, true}});
        entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 3u);
        EXPECT_EQ(entries[0].actionDescription, "A3");
        EXPECT_EQ(entries[2].actionDescription, "A1");

        panel->clear();
        drainEvents();
    }

    // --- The node icons show only when the preferences say so ---
    {
        ctlog::info("ShowIcons_Preference");
        auto f_visible = [&]() { return not panel->getTreeView().isColumnHidden(CtTimelineModel::ColIcon); };
        const bool showIcons = pWin->get_ct_config()->timelineShowIcons;
        EXPECT_EQ(f_visible(), showIcons);
        pWin->get_ct_config()->timelineShowIcons = true;
        panel->update_show_icons();
        EXPECT_TRUE(f_visible());
        pWin->get_ct_config()->timelineShowIcons = false;
        panel->update_show_icons();
        EXPECT_FALSE(f_visible());
        pWin->get_ct_config()->timelineShowIcons = showIcons;
        panel->update_show_icons();
    }

    // --- Visits: opening a node adds an entry, when the preferences say so ---
    {
        ctlog::info("Visits_OpeningNodesAddsEntries");
        panel->clear();
        drainEvents();
        CtTreeIter iterB = pWin->get_tree_store().get_node_from_node_name("b");
        ASSERT_TRUE(iterB);
        CtTreeIter iterOther = pWin->get_tree_store().get_ct_iter_first();
        ASSERT_TRUE(iterOther);
        ASSERT_NE(iterOther.get_node_id(), iterB.get_node_id());
        auto f_select = [&](CtTreeIter iter) {
            pWin->get_tree_view().set_cursor_safe((iter));
            drainEvents();
        };
        auto f_operation = [&](size_t idx) { return rows.text(idx, CtTimelineModel::ColOperation); };
        auto f_node_id = [&](size_t idx) { return rows.node_id(idx); };
        CtConfig* pConfig = pWin->get_ct_config();
        const bool showVisits = pConfig->timelineShowVisits;

        pConfig->timelineShowVisits = false;
        f_select(iterOther);
        f_select(iterB);
        EXPECT_EQ(rows.size(), 0u) << "no visits unless the preferences say so";

        pConfig->timelineShowVisits = true;
        f_select(iterOther);
        f_select(iterB);
        f_select(iterOther);
        ASSERT_EQ(rows.size(), 3u);
        for (size_t i = 0; i < 3; ++i) EXPECT_EQ(f_operation(i), "Visited") << "entry " << i;
        EXPECT_EQ(f_node_id(0), iterOther.get_node_id());
        EXPECT_EQ(f_node_id(1), iterB.get_node_id());
        EXPECT_EQ(f_node_id(2), iterOther.get_node_id());

        // an action on the node visited joins its entry, which unfolds
        CtTimelineEntry e;
        e.nodeId = iterOther.get_node_id();
        e.timestamp = std::time(nullptr);
        e.actionDescription = "Insert 1 chars";
        e.actionType = "INS";
        e.useDay = pConfig->timelineUseDay;
        panel->add_entry(e);
        ASSERT_EQ(rows.size(), 3u);
        EXPECT_EQ(f_operation(0), "1 action");
        EXPECT_TRUE(rows.unfolded(0));

        // saved and loaded again: the same entries
        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 4u);
        EXPECT_EQ(entries[0].actionType, "INS");
        EXPECT_EQ(entries[1].actionType, CtTimelinePanel::VISIT_ACTION_TYPE);
        EXPECT_EQ(entries[1].nodeName, iterOther.get_node_name());
        panel->load_entries(entries);
        ASSERT_EQ(rows.size(), 3u);
        EXPECT_EQ(f_operation(0), "1 action");
        EXPECT_EQ(f_operation(1), "Visited");
        EXPECT_EQ(f_operation(2), "Visited");
        EXPECT_EQ(panel->get_all_entries().size(), 4u);

        // opening a node from the timeline is not a visit
        rows.activate(1);
        drainEvents();
        drainEvents();
        EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), iterB.get_node_id());
        EXPECT_EQ(rows.size(), 3u);

        pConfig->timelineShowVisits = showVisits;
        f_select(iterB);
        panel->clear();
        drainEvents();
    }

    // --- Grouping: an entry of a deleted node shows the name stored with its actions ---
    {
        ctlog::info("Grouping_DeletedNodeName");
        panel->clear();
        CtTimelineEntry e;
        e.nodeId = 99999999; // no such node
        e.timestamp = 1000;
        e.actionDescription = "Delete node";
        e.actionType = "NDe";
        e.useDay = 1;
        e.nodeName = "Medical";
        e.nodePath = "Health & Care / Medical";
        panel->add_entry(e);
        ASSERT_EQ(rows.size(), 1u);
        EXPECT_EQ(rows.name(0), "Medical (deleted)");
        EXPECT_EQ(rows.tooltip(0), "<span>Health &amp; Care / Medical</span>");
        std::string storedName, storedPath;
        ASSERT_TRUE(panel->find_node_name(99999999, storedName, storedPath));
        EXPECT_EQ(storedPath, "Health & Care / Medical");

        // without a stored name
        panel->clear();
        e.nodeName.clear();
        e.nodePath.clear();
        panel->add_entry(e);
        EXPECT_EQ(rows.name(0), "(deleted)");
        panel->clear();
        drainEvents();
    }

    // --- Grouping: a click on an entry opens its node and unfolds it, without a replay ---
    {
        ctlog::info("Grouping_EntryClickOpensNode");
        panel->clear();
        drainEvents();
        CtTreeIter iterB = pWin->get_tree_store().get_node_from_node_name("b");
        ASSERT_TRUE(iterB);
        CtTreeIter iterOther = pWin->get_tree_store().get_ct_iter_first();
        ASSERT_TRUE(iterOther);
        ASSERT_NE(iterOther.get_node_id(), iterB.get_node_id());
        CtTimelineEntry e;
        e.timestamp = 1000;
        e.actionDescription = "Other";
        e.actionType = "INS";
        e.regionOffset = CtFileOffset{0};
        e.regionLength = 1;
        e.useDay = 1;
        e.nodeId = iterOther.get_node_id();
        panel->add_entry(e);
        e.timestamp = 2000;
        e.actionDescription = "B";
        e.nodeId = iterB.get_node_id();
        panel->add_entry(e);
        pWin->get_tree_view().set_cursor_safe((iterB));
        drainEvents();

        ASSERT_EQ(rows.size(), 2u);
        EXPECT_EQ(rows.name(1), iterOther.get_node_name());
        EXPECT_FALSE(panel->getModel().index(0, CtTimelineModel::ColNode, panel->getModel().index(1, 0)).data().isValid()) << "the actions have no name";
        EXPECT_FALSE(rows.unfolded(1));
        rows.activate(1);
        drainEvents();
        drainEvents();
        EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), iterOther.get_node_id());
        EXPECT_TRUE(rows.unfolded(1));
        EXPECT_FALSE(rows.unfolded(0)) << "only one entry unfolded at a time";
        // clicking it again folds it, and the node stays open
        rows.activate(1);
        drainEvents();
        EXPECT_FALSE(rows.unfolded(1));
        EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), iterOther.get_node_id());
        EXPECT_FALSE(panel->isReplaying());
        EXPECT_FALSE(panel->isReplaying()) << "a click on an entry must not replay";

        pWin->get_tree_view().set_cursor_safe((iterB));
        panel->clear();
        drainEvents();
    }

    // ═══════════════════════════════════════════════════════════════════════
    // Cross-comparison tests: every undoable operation creates a matching
    // timeline entry with correct actionType/regionOffset, and clicking
    // the entry triggers a bounding box flash.
    // ═══════════════════════════════════════════════════════════════════════

    auto* pActions = pWin->get_ct_actions();

    // Helper: simulate clicking a timeline panel row and drain idle callbacks
    auto activateFirstEntry = [&](CtTimelinePanel* p) {
        p->activate_row(timeline_action_index(p, 0));
        drainEvents();
        drainEvents();
        drainEvents();
    };

    // --- InsertText creates timeline entry with INS and flashes ---
    {
        ctlog::info("CrossCompare: InsertText");
        panel->clear();
        drainEvents();

        auto treeIter = pWin->curr_tree_iter();
        ASSERT_TRUE(treeIter);
        int64_t nodeId = treeIter.get_node_id();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);
        int initialUndoCount = pBridge->getUndoStackDescriptions().size();

        // Type text — this goes through the edit session
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("TEST");
        drainEvents();
        // End the edit session to commit
        pBridge->onCursorMoved();
        drainEvents();

        int newUndoCount = pBridge->getUndoStackDescriptions().size();
        EXPECT_GT(newUndoCount, initialUndoCount) << "Typing should create an undo entry";

        auto entries = panel->get_all_entries();
        ASSERT_GE(entries.size(), 1u) << "Typing should create a timeline entry";

        // Find entry for this node — latest should be INS
        bool foundINS = false;
        for (const auto& e : entries) {
            if (e.nodeId == nodeId && e.actionType == "INS") {
                foundINS = true;
                EXPECT_GE(e.regionOffset.value, 0) << "INS entry should have valid regionOffset";
                EXPECT_GT(e.regionLength, 0) << "INS entry should have regionLength > 0";
                break;
            }
        }
        EXPECT_TRUE(foundINS) << "Should find an INS entry for the typed text";

        // Test flash: activate the entry and verify flash is active
        activateFirstEntry(panel);
        EXPECT_TRUE(panel->isReplaying()) << "Clicking INS entry should trigger replay";
        panel->clear();

        // Undo the typing
        pActions->requested_step_back();
        drainEvents();
    }

    // --- DeleteText creates timeline entry with DEL and flashes ---
    {
        ctlog::info("CrossCompare: DeleteText");
        panel->clear();
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);
        auto treeIter = pWin->curr_tree_iter();
        int64_t nodeId = treeIter.get_node_id();

        // Insert text first, then delete
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("DELME");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        panel->clear();
        drainEvents();

        // Select and delete "DELME"
        auto iterStart = buffer->begin();
        auto iterEnd = buffer->get_iter_at_offset(5);
        buffer->erase(iterStart, iterEnd);
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        auto entries = panel->get_all_entries();
        bool foundDEL = false;
        for (const auto& e : entries) {
            if (e.nodeId == nodeId && e.actionType == "DEL") {
                foundDEL = true;
                EXPECT_GE(e.regionOffset.value, 0) << "DEL entry should have valid regionOffset";
                break;
            }
        }
        EXPECT_TRUE(foundDEL) << "Deleting text should create a DEL entry";

        activateFirstEntry(panel);
        EXPECT_TRUE(panel->isReplaying()) << "Clicking DEL entry should trigger replay";
        panel->clear();

        // Undo both operations
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
    }

    // --- Format (bold) creates timeline entry with FMT and flashes ---
    {
        ctlog::info("CrossCompare: FormatBold");
        panel->clear();
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);
        auto treeIter = pWin->curr_tree_iter();
        int64_t nodeId = treeIter.get_node_id();

        // Need some text to format
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("BOLDME");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        panel->clear();
        drainEvents();

        // Select text and apply bold
        auto iterStart = buffer->begin();
        auto iterEnd = buffer->get_iter_at_offset(6);
        buffer->select_range(iterStart, iterEnd);
        drainEvents();

        pActions->apply_tag_bold();
        drainEvents();

        auto entries = panel->get_all_entries();
        bool foundFMT = false;
        for (const auto& e : entries) {
            if (e.nodeId == nodeId && (e.actionType == "FMT" || e.actionType == "RFM")) {
                foundFMT = true;
                EXPECT_GE(e.regionOffset.value, 0) << "FMT entry should have valid regionOffset";
                EXPECT_GT(e.regionLength, 0) << "FMT entry should have regionLength > 0";
                break;
            }
        }
        EXPECT_TRUE(foundFMT) << "Bold formatting should create a FMT/RFM entry";

        activateFirstEntry(panel);
        EXPECT_TRUE(panel->isReplaying()) << "Clicking FMT entry should trigger replay";
        panel->clear();

        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
    }

    // --- Undo creates a timeline entry ---
    {
        ctlog::info("CrossCompare: UndoCreatesEntry");
        panel->clear();
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);

        // Create an undoable action
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("UNDOME");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        size_t entriesBeforeUndo = panel->get_all_entries().size();

        // Undo
        pActions->requested_step_back();
        drainEvents();

        auto entries = panel->get_all_entries();
        EXPECT_GT(entries.size(), entriesBeforeUndo)
            << "Undo should create a new timeline entry";

        panel->clear();
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
    }

    // --- An undo entry records what the undo did, so replaying older entries is right ---
    {
        ctlog::info("CrossCompare: UndoEntryReplaysCorrectly");
        panel->clear();
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("ABCDEF ");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        // format, then delete a character and undo the deletion
        buffer->select_range(buffer->begin(), buffer->get_iter_at_offset(6));
        pActions->apply_tag_bold();
        drainEvents();
        const CtString textNow = buffer->get_text();
        buffer->erase(buffer->get_iter_at_offset(1), buffer->get_iter_at_offset(2));
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();
        pActions->requested_step_back();
        drainEvents();
        ASSERT_EQ(buffer->get_text(), textNow);

        auto entries = panel->get_all_entries();
        ASSERT_GE(entries.size(), 3u);
        EXPECT_EQ(entries[0].actionDescription.rfind("Undo: ", 0), 0u) << entries[0].actionDescription;
        int fmtRow{-1};
        for (size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].actionType == "FMT") { fmtRow = static_cast<int>(i); break; }
        }
        ASSERT_GE(fmtRow, 1);
        EXPECT_EQ(entries[fmtRow].regionOffset.value, 0) << "the deletion and its undo must leave the format entry in place";

        // replaying the format must show this text, only bold or not
        panel->activate_row(timeline_action_index(panel, static_cast<size_t>(fmtRow)));
        bool sawReplay{false};
        int wrongText{0};
        const int64_t deadline = ct_monotonic_usec() + 10000000;
        while (ct_monotonic_usec() < deadline) {
            QApplication::processEvents();
            if (panel->isReplaying()) {
                sawReplay = true;
                if (pWin->curr_buffer()->get_text() != textNow) ++wrongText;
            }
            else if (sawReplay) break;
            QTest::qSleep(1);
        }
        drainEvents();
        EXPECT_TRUE(sawReplay);
        EXPECT_EQ(wrongText, 0) << "the replay showed text the node never had at that point";
        EXPECT_EQ(pWin->curr_buffer()->get_text(), textNow);

        panel->clear();
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
    }

    // --- Redo creates a timeline entry ---
    {
        ctlog::info("CrossCompare: RedoCreatesEntry");
        panel->clear();
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);

        // Create an undoable action, then undo it
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("REDOME");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        pActions->requested_step_back();
        drainEvents();

        size_t entriesBeforeRedo = panel->get_all_entries().size();

        // Redo
        pActions->requested_step_ahead();
        drainEvents();

        auto entries = panel->get_all_entries();
        EXPECT_GT(entries.size(), entriesBeforeRedo)
            << "Redo should create a new timeline entry";

        panel->clear();
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
    }

    // --- Undo stack count matches timeline entry count ---
    {
        ctlog::info("CrossCompare: UndoStackMatchesTimeline");
        panel->clear();
        drainEvents();

        // Clear undo stack by undoing everything
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
        panel->clear();
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);

        // Perform 3 distinct operations
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("AAA");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        buffer->insert_at_cursor("BBB");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        buffer->insert_at_cursor("CCC");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        size_t undoCount = pBridge->getUndoStackDescriptions().size();
        size_t timelineCount = panel->get_all_entries().size();

        EXPECT_GE(timelineCount, undoCount)
            << "Timeline should have at least as many entries as the undo stack "
               "(undo/redo also creates entries)";

        panel->clear();
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
    }

    // --- Every entry has a non-empty actionType ---
    {
        ctlog::info("CrossCompare: AllEntriesHaveActionType");
        panel->clear();
        drainEvents();

        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
        panel->clear();
        drainEvents();

        auto buffer = pWin->curr_buffer();
        ASSERT_TRUE(buffer);

        // Type, delete, format — all through the bridge
        buffer->place_cursor(buffer->begin());
        buffer->insert_at_cursor("TYPED");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        auto iterS = buffer->begin();
        auto iterE = buffer->get_iter_at_offset(2);
        buffer->erase(iterS, iterE);
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        auto entries = panel->get_all_entries();
        for (size_t i = 0; i < entries.size(); ++i) {
            EXPECT_FALSE(entries[i].actionType.empty())
                << "Entry " << i << " ('" << entries[i].actionDescription
                << "') has empty actionType";
        }

        panel->clear();
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
    }

    // --- Model replay requires valid deltaData ---
    {
        ctlog::info("CrossCompare: ReplayRequiresDeltaData");
        panel->clear();
        drainEvents();

        auto treeIter = pWin->curr_tree_iter();
        int64_t nodeId = treeIter.get_node_id();

        // Entries without deltaData should trigger fallback highlight (not model-based replay)
        std::vector<std::string> contentTypes = {
            "INS", "DEL", "FMT", "RFM", "TED", "WIns", "WMod", "TCel", "RCel", "CBed"
        };

        for (const auto& aType : contentTypes) {
            panel->clear();
            drainEvents();

            CtTimelineEntry e;
            e.nodeId = nodeId;
            e.timestamp = std::time(nullptr);
            e.actionDescription = "Test " + aType;
            e.actionType = aType;
            e.regionOffset = CtFileOffset{0};
            e.regionLength = 1;
            e.useDay = 1;
            panel->add_entry(e);
            drainEvents();

            activateFirstEntry(panel);
            // Fallback highlight fires (timeout connected) but no model replay
            EXPECT_TRUE(panel->isReplaying())
                << "Fallback highlight should fire for " << aType << " without deltaData";
        }
        panel->clear();
        drainEvents();
    }

    // --- Node operations: NPr, NAd, NMv create entries (no crash on click) ---
    {
        ctlog::info("CrossCompare: NodeOpsCreateEntries");

        auto treeIter = pWin->curr_tree_iter();
        int64_t nodeId = treeIter.get_node_id();

        std::vector<std::string> nodeOpTypes = {"NPr", "NAd", "NMv"};

        for (const auto& aType : nodeOpTypes) {
            panel->clear();
            drainEvents();

            CtTimelineEntry e;
            e.nodeId = nodeId;
            e.timestamp = std::time(nullptr);
            e.actionDescription = "Test " + aType;
            e.actionType = aType;
            e.regionOffset = CtFileOffset{-1};
            e.regionLength = 0;
            e.useDay = 1;
            panel->add_entry(e);
            drainEvents();

            // Click should not crash and should trigger tree row flash
            activateFirstEntry(panel);
            EXPECT_TRUE(panel->isReplaying())
                << "Flash should fire for node actionType=" << aType;
        }
        panel->clear();
        drainEvents();
    }

    // --- A deleted node: its entry keeps the node's name and path ---
    {
        ctlog::info("CrossCompare: DeleteNodeKeepsName");
        panel->clear();
        drainEvents();
        // a leaf node other than the one the tests work in
        const int64_t workNodeId = pWin->curr_tree_iter().get_node_id();
        CtTreeIter leafIter;
        std::function<void(CtTreeIter)> f_find_leaf = [&](CtTreeIter iter) {
            for (; iter and not leafIter; ++iter) {
                if (not iter.first_child() and iter.get_node_id() != workNodeId and not iter.get_node_read_only()) {
                    leafIter = iter;
                }
                else f_find_leaf(iter.first_child());
            }
        };
        f_find_leaf(pWin->get_tree_store().get_ct_iter_first());
        ASSERT_TRUE(leafIter);
        const int64_t leafId = leafIter.get_node_id();
        const std::string leafName = leafIter.get_node_name();
        const std::string leafPath = CtMiscUtil::get_node_hierarchical_name(leafIter, " / ", false/*for_filename*/);

        pBridge->pushNodeCommand(pActions->node_delete_build_command(leafIter));
        drainEvents();
        ASSERT_FALSE(pWin->get_tree_store().get_node_from_node_id(leafId)) << "the node should be deleted";
        auto entries = panel->get_all_entries();
        ASSERT_FALSE(entries.empty());
        EXPECT_EQ(entries[0].actionType, "NDe");
        EXPECT_EQ(entries[0].nodeId, leafId);
        EXPECT_EQ(entries[0].nodeName, leafName);
        EXPECT_EQ(entries[0].nodePath, leafPath);
        CtString shownName;
        shownName = rows.name(0);
        EXPECT_EQ(shownName, leafName + " (deleted)");
        
        pActions->requested_step_back(); // the node back
        drainEvents();
        EXPECT_TRUE(pWin->get_tree_store().get_node_from_node_id(leafId));
        pWin->get_tree_view().set_cursor_safe((
            pWin->get_tree_store().get_node_from_node_id(workNodeId)));
        panel->clear();
        drainEvents();
    }

    // --- DeltaData_PopulatedForINS ---
    {
        ctlog::info("DeltaData_PopulatedForINS");
        auto* config = pWin->get_ct_config();
        bool savedEnabled = config->timelineEnabled;
        config->timelineEnabled = true;
        panel->clear();
        drainEvents();

        auto rBuffer = pWin->curr_buffer();
        ASSERT_TRUE(rBuffer);

        rBuffer->place_cursor(rBuffer->end());
        rBuffer->insert_at_cursor("DELTATEST");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        auto entries = panel->get_all_entries();
        bool foundINS = false;
        for (const auto& e : entries) {
            if (e.actionType == "INS" && !e.deltaData.empty()) {
                EXPECT_TRUE(e.deltaData.find("INS|") == 0)
                    << "INS deltaData should start with 'INS|', got: " << e.deltaData.substr(0, 20);
                foundINS = true;
                break;
            }
        }
        EXPECT_TRUE(foundINS) << "Should find an INS entry with deltaData";

        // Undo the typing
        pActions->requested_step_back();
        drainEvents();
        config->timelineEnabled = savedEnabled;
        panel->clear();
        drainEvents();
    }

    // --- DeltaData_PopulatedForDEL ---
    {
        ctlog::info("DeltaData_PopulatedForDEL");
        auto* config = pWin->get_ct_config();
        bool savedEnabled = config->timelineEnabled;
        config->timelineEnabled = true;
        panel->clear();
        drainEvents();

        auto rBuffer = pWin->curr_buffer();
        ASSERT_TRUE(rBuffer);

        // First insert some text
        rBuffer->place_cursor(rBuffer->end());
        rBuffer->insert_at_cursor("DELME");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        // Now delete it
        int len = rBuffer->get_char_count();
        auto iterS = rBuffer->get_iter_at_offset(len - 5);
        auto iterE = rBuffer->end();
        rBuffer->place_cursor(iterS);
        rBuffer->erase(iterS, iterE);
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        auto entries = panel->get_all_entries();
        bool foundDEL = false;
        for (const auto& e : entries) {
            if (e.actionType == "DEL" && !e.deltaData.empty()) {
                EXPECT_TRUE(e.deltaData.find("DEL|") == 0)
                    << "DEL deltaData should start with 'DEL|'";
                foundDEL = true;
                break;
            }
        }
        EXPECT_TRUE(foundDEL) << "Should find a DEL entry with deltaData";

        // Undo the delete and insert
        pActions->requested_step_back();
        pActions->requested_step_back();
        drainEvents();
        config->timelineEnabled = savedEnabled;
        panel->clear();
        drainEvents();
    }

    // --- DeltaData_LargeDeltas ---
    {
        ctlog::info("DeltaData_LargeDeltas");
        auto* config = pWin->get_ct_config();
        bool savedEnabled = config->timelineEnabled;
        config->timelineEnabled = true;
        panel->clear();
        drainEvents();

        auto rBuffer = pWin->curr_buffer();
        ASSERT_TRUE(rBuffer);

        // Insert a very large string (>64KB) — delta should still be populated
        CtString bigText(70000, 'X');
        rBuffer->place_cursor(rBuffer->end());
        rBuffer->insert_at_cursor(bigText);
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        auto entries = panel->get_all_entries();
        for (const auto& e : entries) {
            if (e.actionType == "INS") {
                EXPECT_FALSE(e.deltaData.empty())
                    << "Large delta should still be serialized for replay";
            }
        }

        // Undo
        pActions->requested_step_back();
        drainEvents();
        config->timelineEnabled = savedEnabled;
        panel->clear();
        drainEvents();
    }

    // --- EnableDisable_ControlsTimelineCreation ---
    {
        ctlog::info("EnableDisable_ControlsTimelineCreation");
        auto* config = pWin->get_ct_config();
        bool savedEnabled = config->timelineEnabled;
        config->timelineEnabled = false;
        panel->clear();
        drainEvents();

        auto rBuffer = pWin->curr_buffer();
        ASSERT_TRUE(rBuffer);

        // Edit with the timeline disabled — no entries should be created via bridge
        rBuffer->place_cursor(rBuffer->end());
        rBuffer->insert_at_cursor("disabled");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        auto entries = panel->get_all_entries();
        EXPECT_EQ(entries.size(), 0u) << "No entries should be created when the timeline is disabled";

        // Undo
        pActions->requested_step_back();
        drainEvents();

        // Enable and edit — entries should appear
        config->timelineEnabled = true;
        rBuffer->place_cursor(rBuffer->end());
        rBuffer->insert_at_cursor("enabled");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        entries = panel->get_all_entries();
        EXPECT_GT(entries.size(), 0u) << "Entries should be created when the timeline is enabled";

        // Disable again — no new entries
        size_t countBefore = entries.size();
        config->timelineEnabled = false;
        rBuffer->place_cursor(rBuffer->end());
        rBuffer->insert_at_cursor("disabled2");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();

        entries = panel->get_all_entries();
        EXPECT_EQ(entries.size(), countBefore)
            << "No new entries should appear after disabling";

        // Undo both inserts
        config->timelineEnabled = true;
        pActions->requested_step_back();
        pActions->requested_step_back();
        drainEvents();
        config->timelineEnabled = savedEnabled;
        panel->clear();
        drainEvents();
    }

    // --- DeltaData_StoredAndRetrievedFromPanel ---
    {
        ctlog::info("DeltaData_StoredAndRetrievedFromPanel");
        panel->clear();
        drainEvents();

        auto treeIter = pWin->curr_tree_iter();
        ASSERT_TRUE(treeIter);
        int64_t nodeId = treeIter.get_node_id();

        CtTimelineEntry e;
        e.nodeId = nodeId;
        e.timestamp = 9000;
        e.actionDescription = "Test delta storage";
        e.actionType = "INS";
        e.regionOffset = CtFileOffset{0};
        e.regionLength = 4;
        e.deltaData = "INS|0|dGVzdA==|";
        panel->add_entry(e);
        drainEvents();

        auto entries = panel->get_all_entries();
        ASSERT_EQ(entries.size(), 1u);
        EXPECT_EQ(entries[0].deltaData, "INS|0|dGVzdA==|")
            << "deltaData should round-trip through the panel";

        panel->clear();
        drainEvents();
    }

    // ═══════════════════════════════════════════════════════════════════════
    // Section A: Delta serialization completeness — every document model
    // operation produces a timeline entry with correctly-prefixed deltaData.
    // ═══════════════════════════════════════════════════════════════════════

    // --- DeltaData_PopulatedForFMT ---
    {
        ctlog::info("DeltaData_PopulatedForFMT");
        auto* config = pWin->get_ct_config();
        bool savedEnabled = config->timelineEnabled;
        config->timelineEnabled = true;
        panel->clear();
        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
        panel->clear();
        drainEvents();

        auto rBuffer = pWin->curr_buffer();
        ASSERT_TRUE(rBuffer);

        rBuffer->place_cursor(rBuffer->begin());
        rBuffer->insert_at_cursor("FORMAT");
        drainEvents();
        pBridge->onCursorMoved();
        drainEvents();
        panel->clear();
        drainEvents();

        auto iterS = rBuffer->begin();
        auto iterE = rBuffer->get_iter_at_offset(6);
        rBuffer->select_range(iterS, iterE);
        drainEvents();
        pActions->apply_tag_bold();
        drainEvents();

        auto entries = panel->get_all_entries();
        bool found = false;
        for (const auto& e : entries) {
            if ((e.actionType == "FMT" || e.actionType == "RFM") && !e.deltaData.empty()) {
                EXPECT_TRUE(e.deltaData.find("FMT|") == 0 || e.deltaData.find("RFM|") == 0)
                    << "Format deltaData should start with FMT| or RFM|";
                found = true;
                break;
            }
        }
        EXPECT_TRUE(found) << "Bold format should produce FMT/RFM entry with deltaData";

        while (pBridge->canUndo()) pActions->requested_step_back();
        drainEvents();
        config->timelineEnabled = savedEnabled;
        panel->clear();
        drainEvents();
    }

    // --- DeltaData_PopulatedForTED ---
    {
        ctlog::info("DeltaData_PopulatedForTED");
        auto* config = pWin->get_ct_config();
        bool savedEnabled = config->timelineEnabled;
        config->timelineEnabled = true;
        panel->clear();
        drainEvents();

        auto treeIter = pWin->curr_tree_iter();
        int64_t nodeId = treeIter.get_node_id();
        auto rBuffer = pWin->curr_buffer();
        ASSERT_TRUE(rBuffer);

        pBridge->endTextEditSession();
        pBridge->beginPaste(nodeId);
        rBuffer->place_cursor(rBuffer->begin());
        rBuffer->insert_at_cursor("PASTED");
        drainEvents();
        pBridge->endPaste();
        drainEvents();

        auto entries = panel->get_all_entries();
        bool found = false;
        for (const auto& e : entries) {
            if (e.actionType == "TED" && !e.deltaData.empty()) {
                EXPECT_TRUE(e.deltaData.find("RPL|") == 0)
                    << "Paste deltaData should start with 'RPL|'";
                found = true;
                break;
            }
        }
        EXPECT_TRUE(found) << "Paste should produce TED entry with deltaData";

        pActions->requested_step_back();
        drainEvents();
        config->timelineEnabled = savedEnabled;
        panel->clear();
        drainEvents();
    }

    // --- DeltaData_PopulatedForWIns and RCel ---
    {
        panel->clear();
        while (pBridge->canUndo()) pActions->requested_step_back();
        panel->clear();
        auto rBuffer = pWin->curr_buffer();
        rBuffer->place_cursor(rBuffer->end());
        const int offset = rBuffer->end().get_offset();
        CtCellContent cell;
        cell.textSpans.emplace_back("cell");
        pWin->text_change(pWin->get_text_view(), CtMainWin::TextChange::Other, "Insert table", [&]() {
            (void)insertObject(rBuffer, rBuffer->end(), CtTableOps::make_table({{cell, cell}, {cell, cell}}, 60));
        });
        drainEvents();
        ASSERT_FALSE(panel->get_all_entries().empty());
        EXPECT_FALSE(panel->get_all_entries().at(0).deltaData.empty());
        EXPECT_FALSE(panel->get_all_entries().at(0).actionType.empty());

        auto* pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(rBuffer->get_iter_at_offset(offset)));
        ASSERT_TRUE(pTable);
        pWin->activateWindow();
        (void)QTest::qWaitForWindowActive(pWin);
        GuiEventSimulator::simulate_text_typed(pTable->get_cell_view(0, 1), "edited ");
        pWin->get_text_view().setFocus();
        pBridge->onCursorMoved();
        pBridge->endWidgetEdit();
        drainEvents();
        const auto entries = panel->get_all_entries();
        const auto itEntry = std::find_if(entries.begin(), entries.end(), [](const CtTimelineEntry& e) { return "RCel" == e.actionType; });
        ASSERT_NE(itEntry, entries.end()) << "Table cell edit should produce RCel entry";
        EXPECT_EQ(itEntry->deltaData.rfind("CRpl|", 0), 0u) << itEntry->deltaData;

        while (pBridge->canUndo()) pActions->requested_step_back();
        panel->clear();
        drainEvents();
    }




    close_window(pWin);
}

// Replays an action of the list, and calls f_sample all the time while it lasts
static bool replay_action(CtTimelinePanel* panel, const size_t actionIdx, const std::function<void()>& f_sample)
{
    panel->activate_row(timeline_action_index(panel, actionIdx));
    const int64_t deadline = ct_monotonic_usec() + 10000000;
    const bool started = panel->isReplaying();
    while (panel->isReplaying() and ct_monotonic_usec() < deadline) {
        f_sample();
        drainEvents();
        QTest::qSleep(2);
    }
    EXPECT_FALSE(panel->isReplaying()) << "the replay should finish";
    drainEvents();
    return started;
}

// The replays, in a window of this size
class TimelineReplayTest : public GuiTest
{
protected:
    CtMainWin* open_window(const char* filename = "test_document.ctb", const QSize size = QSize{800, 600})
    {
        CtMainWin* pWin = open_document(fs::path{filename}.is_absolute() ? fs::path{filename} : fs::path{UT::unitTestsDataDir} / filename);
        pWin->resize(size);
        pWin->show();
        drainEvents();
        pWin->get_ct_config()->timelineEnabled = true;
        return pWin;
    }
    static void select(CtMainWin* pWin, const int64_t nodeId)
    {
        pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_id(nodeId));
        drainEvents();
    }
    static void make_bold(CtMainWin* pWin, const int start, const int end)
    {
        const CtTextBufferPtr pBuffer = pWin->curr_buffer();
        pBuffer->select_range(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
        pWin->get_ct_actions()->apply_tag_bold();
        drainEvents();
    }
    static bool is_bold(const CtTextBufferPtr& pBuffer, const int offset)
    {
        for (const auto& tag : pBuffer->get_iter_at_offset(offset).get_tags()) {
            if (CtString{tag->property_name()} == "weight_heavy") return true;
        }
        return false;
    }
    static void add_text(CtMainWin* pWin, const CtString& text)
    {
        const CtTextBufferPtr pBuffer = pWin->curr_buffer();
        pBuffer->place_cursor(pBuffer->end());
        pBuffer->insert_at_cursor(text);
        drainEvents();
        pWin->get_command_bridge()->onCursorMoved();
        drainEvents();
    }
    static CtString many_lines(const char* text, const int num)
    {
        CtString lines;
        for (int i = 0; i < num; ++i) lines += std::string{text} + " " + std::to_string(i) + "\n";
        return lines;
    }
    // In page coordinates, as the highlight
    static bool highlight_covers(CtMainWin* pWin, const int offset)
    {
        const CtTextView& view = pWin->get_text_view();
        const QPoint centre = view.get_iter_rect(view.get_buffer()->get_iter_at_offset(offset)).center() + view.scroll_offset().toPoint();
        const std::vector<QRect>& rects = pWin->get_drawing_overlay()->getHighlightRegion();
        return std::any_of(rects.begin(), rects.end(), [centre](const QRect& rect) { return rect.contains(centre); });
    }
    QTemporaryDir _tmpDir;
    void close(CtMainWin* pWin)
    {
        pWin->get_timeline_panel()->clear();
        drainEvents();
        close_window(pWin);
    }
};

// The view goes to the change and stays there, and what is painted never jumps
TEST_F(TimelineReplayTest, CentresOnChange)
{
    CtMainWin* pWin = open_window();
    auto* panel = pWin->get_timeline_panel();
    CtTextView& view = pWin->get_text_view();
    select(pWin, 2);
    add_text(pWin, many_lines("scroll test line", 300));
    QScrollBar* const pScrollBar = view.verticalScrollBar();
    ASSERT_GT(pScrollBar->maximum(), 1000) << "node must be long enough to scroll";

    // bold a word far down the node, then scroll back to the top
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    const int changeOffset = pBuffer->get_iter_at_line(200).get_offset();
    panel->clear();
    make_bold(pWin, changeOffset, changeOffset + 6);
    pScrollBar->setValue(0);
    drainEvents();
    ASSERT_FALSE(panel->get_all_entries().empty());
    EXPECT_EQ(panel->get_all_entries().at(0).regionOffset, pBuffer->to_file_offset(changeOffset));

    std::set<int> scrolls;
    int maxOffCentre{0};
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        scrolls.insert(pScrollBar->value());
        const QRect rect = view.get_iter_rect(view.get_buffer()->get_iter_at_offset(changeOffset));
        maxOffCentre = std::max(maxOffCentre, std::abs(rect.center().y() - view.viewport()->height() / 2));
    }));
    ASSERT_EQ(scrolls.size(), 1u) << "scroll moved during replay";
    EXPECT_GT(*scrolls.begin(), 1000) << "the view should have scrolled down to the change";
    EXPECT_LE(maxOffCentre, 30) << "the change should be centred in the view";
    EXPECT_NEAR(pScrollBar->value(), *scrolls.begin(), 1) << "scroll should stay on the change after replay";
    pScrollBar->setValue(0);
    drainEvents();
    EXPECT_EQ(pScrollBar->value(), 0) << "the view must scroll freely again";
    close(pWin);
}

// A click on another action while one is shown must not replay from a model that has not been
// read yet: that would blank the node
TEST_F(TimelineReplayTest, AnotherActionDuringReplayKeepsContent)
{
    CtMainWin* pWin = open_window("test_document.ctb", QSize{1200, 800});
    auto* panel = pWin->get_timeline_panel();
    select(pWin, 1); // a node without timeline entries, as after opening the document
    const auto f_state = [&](const int64_t nodeId) {
        return buildContentFromBuffer(pWin->get_tree_store().get_node_from_node_id(nodeId).get_node_text_buffer());
    };
    const CtNodeContent before2 = f_state(2);
    const CtNodeContent before5 = f_state(5);
    ASSERT_FALSE(objects_of(pWin->get_tree_store().get_node_from_node_id(2)).empty());
    ASSERT_FALSE(objects_of(pWin->get_tree_store().get_node_from_node_id(5)).empty());
    ASSERT_FALSE(pWin->get_file_save_needed());

    // entries as loaded from the timeline file of a previous session
    const auto f_entry = [pWin](const int64_t nodeId, const int64_t timestamp) {
        CtTimelineEntry e;
        e.nodeId = nodeId;
        e.timestamp = timestamp;
        e.useDay = pWin->get_ct_config()->timelineUseDay;
        e.actionType = "FMT";
        e.actionDescription = "Format (bold)";
        e.regionOffset = CtFileOffset{0};
        e.regionLength = 3;
        e.deltaData = "FMT|0|3|weight|heavy|0,3,";
        return e;
    };
    panel->load_entries({f_entry(2, 2000), f_entry(5, 1000)});
    panel->activate_row(timeline_action_index(panel, 0));
    drainEvents();
    ASSERT_TRUE(panel->isReplaying());
    ASSERT_EQ(pWin->curr_tree_iter().get_node_id(), 2);
    // while node 2 is still changing
    ASSERT_TRUE(replay_action(panel, 1, [&]() { EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), 5); }));
    EXPECT_TRUE(f_state(2) == before2);
    EXPECT_TRUE(f_state(5) == before5) << "the replayed node lost its content";
    EXPECT_FALSE(pWin->get_file_save_needed()) << "browsing the timeline must not mark the document modified";
    close(pWin);
}

// A save during a replay writes the page as it is now, not the past content on the screen
TEST_F(TimelineReplayTest, SaveDuringReplayKeepsContent)
{
    CtMainWin* pWin = open_window();
    const fs::path path = fs::path{pWin->get_ct_tmp()->getHiddenDirPath("UT_REPLAY_SAVE")} / "replay.ctbx";
    ASSERT_TRUE(pWin->file_save_as(path));
    select(pWin, 1);
    pWin->get_command_bridge()->beginTextEditSession(1);
    add_text(pWin, "\nnew words\n");
    const CtString now = pWin->curr_buffer()->get_text();
    CtTimelinePanel* const panel = pWin->get_timeline_panel();
    panel->activate_row(timeline_action_index(panel, 0));
    ASSERT_TRUE(panel->isReplaying());
    ASSERT_NE(now, pWin->curr_buffer()->get_text());
    pWin->get_ct_actions()->file_save();
    EXPECT_FALSE(panel->isReplaying());
    EXPECT_FALSE(pWin->get_file_save_needed());
    EXPECT_EQ(now, pWin->curr_buffer()->get_text());
    close(pWin);

    pWin = open_window(path.string().c_str());
    EXPECT_EQ(now, pWin->get_tree_store().get_node_from_node_id(1).get_node_text_buffer()->get_text());
    close(pWin);
}

// A change of only the format of a cell goes into the file
TEST_F(TimelineReplayTest, FormatOfACellIsSaved)
{
    CtMainWin* pWin = open_window();
    const fs::path path = fs::path{pWin->get_ct_tmp()->getHiddenDirPath("UT_CELL_FORMAT")} / "cell.ctbx";
    ASSERT_TRUE(pWin->file_save_as(path));
    const auto f_table = [&pWin]() {
        for (CtAnchoredWidget* pWidget : get_anchored_widgets(pWin->curr_buffer(), 0, pWin->curr_buffer()->get_char_count())) {
            auto pTable = dynamic_cast<CtTableRich*>(pWidget);
            if (pTable and pTable->get_num_columns() > 1) return pTable;
        }
        return static_cast<CtTableRich*>(nullptr);
    };
    for (const bool bold : {true, false}) { // and then without it again
        select(pWin, 5);
        ASSERT_TRUE(f_table());
        CtTextView* const pCell = f_table()->get_cell_view(0, 0);
        pCell->setFocus();
        pWin->view_got_focus(*pCell);
        pCell->get_buffer()->select_range(pCell->get_buffer()->begin(), pCell->get_buffer()->end());
        pWin->get_ct_actions()->apply_tag_bold();
        drainEvents();
        ASSERT_EQ(bold, is_bold(pCell->get_buffer(), 0));
        pWin->get_ct_actions()->file_save();
        close(pWin);

        pWin = open_window(path.string().c_str());
        select(pWin, 5);
        ASSERT_TRUE(f_table());
        EXPECT_EQ(bold, is_bold(f_table()->get_cell_view(0, 0)->get_buffer(), 0));
    }
    close(pWin);
}

// Closing asks to save only when the file would get something new
TEST_F(TimelineReplayTest, UndoneChangesNeedNoSave)
{
    // the first one has a plain table, that is converted when it is read
    const QTemporaryDir dir;
    const fs::path byDocmodel = fs::path{dir.path().toStdString()} / "older.ctbx";
    ASSERT_TRUE(fs::copy_file(fs::path{UT::unitTestsDataDir}.parent_path() / "reference" / "saved_by_docmodel.ctbx", byDocmodel));
    sqlite3* pDb{nullptr};
    ASSERT_EQ(SQLITE_OK, sqlite3_open(byDocmodel.string().c_str(), &pDb));
    EXPECT_EQ(SQLITE_OK, sqlite3_exec(pDb, "UPDATE grid SET txt='<table col_widths=\"0,0\"><row><cell>a b</cell><cell></cell></row><row><cell>c</cell><cell>d</cell></row></table>',"
                                           " ts_creation=0, ts_lastsave=0 WHERE node_id=17", nullptr, nullptr, nullptr));
    sqlite3_close(pDb);
    int tables{0};
    for (const bool older : {true, false}) {
        CtMainWin* const pWin = older ? open_window(byDocmodel.string().c_str()) : open_window();
        if (not older) {
            ASSERT_TRUE(pWin->file_save_as(fs::path{pWin->get_ct_tmp()->getHiddenDirPath("UT_UNDONE")} / "undone.ctbx"));
        }
        const CtStorageControl* const pStorage = pWin->get_ct_storage();
        CtActions* const pActions = pWin->get_ct_actions();
        const auto f_bold_and_undo = [&](const std::string& what) {
            pActions->apply_tag_bold();
            drainEvents();
            EXPECT_TRUE(pStorage->has_real_changes()) << what;
            pActions->requested_step_back();
            drainEvents();
            EXPECT_TRUE(pWin->get_file_save_needed()) << what;
            EXPECT_FALSE(pStorage->has_real_changes()) << what;
        };
        std::vector<int64_t> nodeIds;
        (void)pWin->get_tree_store().foreach([&](CtTreeIter& iter) {
            if (not iter.get_node_read_only() and not pWin->get_protected_areas().is_protected_root(iter.get_node_id())) nodeIds.push_back(iter.get_node_id());
            return false;
        });
        for (const int64_t nodeId : nodeIds) {
            const std::string what = std::to_string(nodeId) + (older ? " older" : "");
            select(pWin, nodeId);
            const CtTextBufferPtr pBuffer = pWin->curr_buffer();
            const std::u32string text = pBuffer->get_text().toStdU32String();
            const size_t start = text.find_first_not_of(U" \n");
            if (0 == start) {
                pBuffer->select_range(pBuffer->get_iter_at_offset(static_cast<int>(start)), pBuffer->get_iter_at_offset(static_cast<int>(start) + 1));
                f_bold_and_undo(what);
            }
            for (CtAnchoredWidget* pWidget : get_anchored_widgets(pBuffer, 0, pBuffer->get_char_count())) {
                auto pTable = dynamic_cast<CtTableRich*>(pWidget);
                if (not pTable or 0 == pTable->get_cell_view(0, 0)->get_buffer()->get_char_count()) continue;
                CtTextView* const pCell = pTable->get_cell_view(0, 0);
                pCell->setFocus();
                pWin->view_got_focus(*pCell);
                pCell->get_buffer()->select_range(pCell->get_buffer()->begin(), pCell->get_buffer()->end());
                f_bold_and_undo(what + " table");
                ++tables;
                break; // the undo may have built the others again
            }
            pWin->get_text_view().setFocus();
            pWin->view_got_focus(pWin->get_text_view());
        }
        EXPECT_GT(nodeIds.size(), 3u);
        EXPECT_TRUE(pWin->file_save_ask_user()); // no question
        // a name is not compared: it asks
        CtTreeIter iter = pWin->curr_tree_iter();
        pWin->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &iter);
        EXPECT_TRUE(pStorage->has_real_changes());
        close(pWin);
    }
    EXPECT_GT(tables, 1);
}

// Another node in the tree stops the replay at once, with the replayed node back as it was
TEST_F(TimelineReplayTest, StopsOnNodeSwitch)
{
    CtMainWin* pWin = open_window();
    auto* panel = pWin->get_timeline_panel();
    CtDrawingOverlay* const pOverlay = pWin->get_drawing_overlay();
    select(pWin, 2);
    panel->clear();
    make_bold(pWin, 0, 4);
    const CtTextBufferPtr pBuffer2 = pWin->curr_buffer();
    select(pWin, 1);
    const CtNodeContent before = buildContentFromBuffer(pBuffer2);
    ASSERT_FALSE(pBuffer2->get_modified());

    for (const int wait_ms : {0, 100, 800}) {
        panel->activate_row(timeline_action_index(panel, 0));
        QTest::qWait(wait_ms);
        ASSERT_TRUE(panel->isReplaying());
        EXPECT_FALSE(pOverlay->getHighlightRegion().empty());
        EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), 2);

        pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_id(1));
        EXPECT_FALSE(panel->isReplaying()) << "the replay should stop as soon as the node changes";
        EXPECT_TRUE(pOverlay->getHighlightRegion().empty()) << "the highlight should be removed with the replay";
        drainEvents();
        EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), 1);
        EXPECT_TRUE(buildContentFromBuffer(pBuffer2) == before) << "the replayed node should be back as it was";
        EXPECT_FALSE(pBuffer2->get_modified()) << "a replay stopped by a node change is not an edit";
    }
    // the same with a click on the row of an entry
    panel->activate_row(timeline_action_index(panel, 0));
    ASSERT_TRUE(panel->isReplaying());
    panel->activate_row(panel->getModel().index(0, 0));
    EXPECT_FALSE(panel->isReplaying());
    EXPECT_TRUE(buildContentFromBuffer(pBuffer2) == before);
    // and what is written afterwards can be undone
    add_text(pWin, "written after");
    pWin->get_ct_actions()->requested_step_back();
    EXPECT_TRUE(buildContentFromBuffer(pBuffer2) == before);
    close(pWin);
}

// A change in view keeps the view where it is, and at the bottom of a node a shorter "before"
// state does not move the view on every cycle
TEST_F(TimelineReplayTest, ScrollsAsLittleAsPossible)
{
    CtMainWin* pWin = open_window();
    auto* panel = pWin->get_timeline_panel();
    CtTextView& view = pWin->get_text_view();
    QScrollBar* const pScrollBar = view.verticalScrollBar();
    select(pWin, 2);
    add_text(pWin, many_lines("scroll test line", 300));

    // --- a change in view: no scrolling
    pScrollBar->setValue(pScrollBar->maximum() / 2);
    drainEvents();
    const int scrollBefore = pScrollBar->value();
    const int offset = view.get_iter_at(QPoint{5, view.viewport()->height() / 2}).get_offset();
    panel->clear();
    make_bold(pWin, offset, offset + 6);
    std::set<int> scrolls;
    ASSERT_TRUE(replay_action(panel, 0, [&]() { scrolls.insert(pScrollBar->value()); }));
    ASSERT_EQ(scrolls.size(), 1u) << "the view moved during the replay";
    EXPECT_NEAR(*scrolls.begin(), scrollBefore, 1) << "a change already in view should not scroll";

    // --- lines added at the bottom, view at the bottom
    panel->clear();
    add_text(pWin, many_lines("added at the bottom", 30));
    ASSERT_FALSE(panel->get_all_entries().empty());
    pScrollBar->setValue(pScrollBar->maximum());
    drainEvents();
    scrolls.clear();
    ASSERT_TRUE(replay_action(panel, 0, [&]() { scrolls.insert(pScrollBar->value()); }));
    EXPECT_EQ(scrolls.size(), 1u) << "the view moved during the replay";
    close(pWin);
}

// The text below a table does not jump when the states are built
TEST_F(TimelineReplayTest, TablesKeepTheirPlace)
{
    CtMainWin* pWin = open_window("test_rich_table.ctbx", QSize{800, 1000});
    auto* panel = pWin->get_timeline_panel();
    CtTextView& view = pWin->get_text_view();
    pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_name("rich_table_test"));
    drainEvents();
    ASSERT_FALSE(objects_of(pWin->curr_tree_iter()).empty());
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    panel->clear();
    pBuffer->select_range(pBuffer->begin(), pBuffer->get_iter_at_offset(4));
    pWin->get_ct_actions()->apply_tag_underline();
    drainEvents();
    std::set<int> bottoms;
    std::set<int> widgets;
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        bottoms.insert(view.get_iter_rect(view.get_buffer()->end()).top());
        for (CtAnchoredWidget* pWidget : get_anchored_widgets(view.get_buffer())) {
            if (pWidget->isVisible()) widgets.insert(pWidget->y());
        }
    }));
    EXPECT_EQ(bottoms.size(), 1u) << "what is below the table moved during the replay";
    EXPECT_EQ(widgets.size(), 1u) << "the table moved during the replay";
    close(pWin);
}

// The area of the change is highlighted, with its shape, in the colour of the preferences
TEST_F(TimelineReplayTest, HighlightsTextChange)
{
    CtMainWin* pWin = open_window();
    auto* panel = pWin->get_timeline_panel();
    CtDrawingOverlay* const pOverlay = pWin->get_drawing_overlay();
    pWin->get_ct_config()->timelineHighlightColor = "#00ff00";
    select(pWin, 2);

    // --- a word made bold: the highlight covers the word
    panel->clear();
    make_bold(pWin, 0, 4);
    size_t samples{0};
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        ++samples;
        EXPECT_TRUE(highlight_covers(pWin, 0));
        EXPECT_TRUE(highlight_covers(pWin, 3));
        EXPECT_EQ(pOverlay->getHighlightColor(), "#00ff00");
        EXPECT_TRUE(pOverlay->isVisible());
    }));
    EXPECT_GT(samples, 0u);
    EXPECT_TRUE(pOverlay->getHighlightRegion().empty()) << "the highlight should be removed after the replay";
    EXPECT_FALSE(pOverlay->isVisible());

    // --- lines added: one rectangle per line, which make one shape with steps
    panel->clear();
    add_text(pWin, "\nfirst added line\nsecond added line, longer than the first\nthird");
    size_t sawLines{0}, sawPlace{0};
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        const size_t numRects = pOverlay->getHighlightRegion().size();
        const auto& outlines = pOverlay->getHighlightOutlines();
        if (1u == numRects) ++sawPlace;
        if (numRects < 3u) return;
        ++sawLines;
        EXPECT_LT(outlines.size(), numRects) << "the lines of the change should make one shape";
        EXPECT_TRUE(std::any_of(outlines.begin(), outlines.end(), [](const auto& loop) { return loop.size() > 4u; })) << "the shape should follow the lines";
    }));
    EXPECT_GT(sawLines, 0u) << "a change over several lines should be highlighted line by line";
    EXPECT_GT(sawPlace, 0u) << "without the lines, the place where they go";
    EXPECT_TRUE(pOverlay->getHighlightOutlines().empty());
    close(pWin);
}

// A change in a cell is highlighted on its text, and not on the whole table
TEST_F(TimelineReplayTest, HighlightsCellChange)
{
    CtMainWin* pWin = open_window("test_rich_table.ctbx", QSize{800, 1000});
    auto* panel = pWin->get_timeline_panel();
    CtDrawingOverlay* const pOverlay = pWin->get_drawing_overlay();
    pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_name("rich_table_test"));
    drainEvents();
    const CtTreeIter treeIter = pWin->curr_tree_iter();
    const auto f_table = [&]() {
        for (CtAnchoredWidget* pWidget : get_anchored_widgets(pWin->curr_buffer())) {
            if (auto pTable = dynamic_cast<CtTableRich*>(pWidget)) return pTable;
        }
        return static_cast<CtTableRich*>(nullptr);
    };
    ASSERT_TRUE(f_table());
    const int offset = f_table()->getOffset();
    const CtCellContent oldCell = f_table()->to_widget_desc(offset).richTableData.at(0).at(0);
    ASSERT_FALSE(oldCell.textSpans.empty());
    CtCellContent newCell = oldCell;
    newCell.textSpans[0].attributes["weight"] = "heavy";
    ASSERT_FALSE(newCell == oldCell);
    pWin->get_command_bridge()->applyRichCellInPlace(treeIter.get_node_id(), offset, 0, 0, newCell);
    drainEvents();
    CtTimelineEntry entry;
    entry.nodeId = treeIter.get_node_id();
    entry.timestamp = 1000;
    entry.useDay = pWin->get_ct_config()->timelineUseDay;
    entry.actionType = "RCel";
    entry.actionDescription = "Format (bold)";
    entry.regionOffset = pWin->curr_buffer()->to_file_offset(offset);
    entry.regionLength = 1;
    entry.deltaData = "RCel|" + std::to_string(entry.regionOffset.value) + "|0|0|" + CtBase64::encode(oldCell.toXml()) + "|" + CtBase64::encode(newCell.toXml());
    panel->load_entries({entry});

    std::set<bool> bold;
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        CtTableRich* const pTable = f_table();
        ASSERT_TRUE(pTable);
        bold.insert(is_bold(pTable->get_cell_buffer(0, 0), 2));
        ASSERT_FALSE(pOverlay->getHighlightRegion().empty());
        QRect whole;
        for (const QRect& rect : pOverlay->getHighlightRegion()) whole |= rect;
        const QRect tableRect = pTable->geometry().translated(pWin->get_text_view().scroll_offset().toPoint());
        EXPECT_TRUE(tableRect.adjusted(-40, -40, 40, 40).contains(whole)) << "the highlight should be on the table";
        EXPECT_LT(whole.width() * whole.height(), tableRect.width() * tableRect.height()) << "the highlight should cover the changed text";
    }));
    EXPECT_EQ(bold.size(), 2u) << "the replay should show the cell before and after the change";
    EXPECT_TRUE(pOverlay->getHighlightRegion().empty());
    EXPECT_TRUE(f_table()->to_widget_desc(offset).richTableData.at(0).at(0) == newCell);
    close(pWin);
}

// A stroke: the canvas without it and with it, with the stroke highlighted. For an added canvas,
// the whole canvas
TEST_F(TimelineReplayTest, DrawingChange)
{
    CtMainWin* pWin = open_window();
    auto* pBridge = pWin->get_command_bridge();
    auto* panel = pWin->get_timeline_panel();
    CtDrawingOverlay* const pOverlay = pWin->get_drawing_overlay();
    const int64_t nodeId{1};
    select(pWin, nodeId);
    const auto pNode = pBridge->getDocumentModel()->getNodeById(nodeId);
    ASSERT_TRUE(pNode);
    const size_t canvasIdx = pNode->getDrawingCanvases().size();

    panel->clear();
    CtDrawingCanvas canvas;
    canvas.x = 40;
    canvas.y = 40;
    canvas.width = 300;
    canvas.height = 250;
    pBridge->executeCommand(std::make_unique<AddCanvasCommand>(pBridge->getDocumentModel(), nodeId, canvas));
    CtDrawingStroke stroke;
    stroke.type = CtDrawingElementType::Line;
    stroke.points = {{50, 50}, {120, 90}};
    pBridge->executeCommand(std::make_unique<DrawStrokeCommand>(pBridge->getDocumentModel(), nodeId, canvasIdx, stroke));
    drainEvents();
    const auto entries = panel->get_all_entries();
    ASSERT_EQ(entries.size(), 2u);
    ASSERT_EQ(entries[0].actionType, "DSt");
    ASSERT_EQ(entries[1].actionType, "ACv");

    const double zoom = pWin->get_rt_zoom_scale_factor();
    const auto f_covers = [&](const double x, const double y) {
        const auto& rects = pOverlay->getHighlightRegion();
        const QPoint point{static_cast<int>(x * zoom), static_cast<int>(y * zoom)};
        return std::any_of(rects.begin(), rects.end(), [point](const QRect& rect) { return rect.contains(point); });
    };
    std::set<size_t> strokeCounts;
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        ASSERT_GT(pNode->getDrawingCanvases().size(), canvasIdx);
        strokeCounts.insert(pNode->getDrawingCanvases()[canvasIdx].strokes.size());
        EXPECT_TRUE(f_covers(canvas.x + 85, canvas.y + 70)) << "the highlight should cover the stroke";
        EXPECT_FALSE(f_covers(canvas.x + 250, canvas.y + 200)) << "and not the whole canvas";
    }));
    EXPECT_EQ(strokeCounts, (std::set<size_t>{0u, 1u})) << "the replay should show the canvas without and with the stroke";
    EXPECT_EQ(pNode->getDrawingCanvases().at(canvasIdx).strokes.size(), 1u) << "the canvas should be back as it was";
    EXPECT_TRUE(pOverlay->getHighlightRegion().empty());

    std::set<size_t> canvasCounts;
    ASSERT_TRUE(replay_action(panel, 1, [&]() {
        canvasCounts.insert(pNode->getDrawingCanvases().size());
        EXPECT_TRUE(f_covers(canvas.x + 2, canvas.y + 2) and f_covers(canvas.x + canvas.width - 2, canvas.y + canvas.height - 2));
    }));
    EXPECT_EQ(canvasCounts, (std::set<size_t>{canvasIdx, canvasIdx + 1}));
    EXPECT_EQ(pNode->getDrawingCanvases().size(), canvasIdx + 1) << "the canvas should be back after the replay";
    close(pWin);
}

// An edited image: the old and the new one in turns, and the new one at the end
TEST_F(TimelineReplayTest, ImageEdit)
{
    CtMainWin* pWin = open_window();
    auto* pBridge = pWin->get_command_bridge();
    auto* panel = pWin->get_timeline_panel();
    select(pWin, 1);
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    const auto f_image = [](const int width, const int height) {
        const CtPixbufPtr pixbuf = CtPixbuf::create(width, height);
        CtWidgetDesc desc;
        desc.type = CtAnchWidgType::ImagePng;
        desc.contentData = CtBase64::encode(pixbuf->to_png());
        return desc;
    };
    const size_t imagesBefore = objects_of(pWin->curr_tree_iter()).size();
    add_text(pWin, "\n");
    const int offset = pBuffer->end().get_offset();
    pWin->text_change(pWin->get_text_view(), CtMainWin::TextChange::Other, "Insert image", [&]() { (void)insertObject(pBuffer, pBuffer->end(), f_image(40, 20)); });
    drainEvents();
    ASSERT_EQ(objects_of(pWin->curr_tree_iter()).size(), imagesBefore + 1);
    const auto f_width = [&]() {
        auto pImage = dynamic_cast<CtImagePng*>(get_anchored_widget(pBuffer->get_iter_at_offset(offset)));
        return pImage ? CtImagePng::display_size_of(pImage->to_widget_desc(offset)).width() : 0;
    };
    ASSERT_EQ(f_width(), 40);
    const CtChildAnchorPtr pAnchor = pBuffer->get_iter_at_offset(offset).get_child_anchor();
    const CtWidgetDesc oldDesc = pAnchor->widget_desc(offset);
    change_object(pAnchor, f_image(80, 30));
    pBridge->commitWidgetModification(1, offset, oldDesc, pAnchor->widget_desc(offset), "Edit image");
    drainEvents();
    ASSERT_EQ(panel->get_all_entries().at(0).actionType, "WMod");

    std::set<int> widths;
    ASSERT_TRUE(replay_action(panel, 0, [&]() { widths.insert(f_width()); }));
    EXPECT_EQ(widths, (std::set<int>{40, 80})) << "the replay should show the old and the new image";
    EXPECT_EQ(f_width(), 80) << "the replay should end on the new image";
    EXPECT_EQ(objects_of(pWin->curr_tree_iter()).size(), imagesBefore + 1);
    close(pWin);
}

// An action without the data to replay it, from an older timeline file, highlights its place
TEST_F(TimelineReplayTest, HighlightsThePlaceWithoutData)
{
    CtMainWin* pWin = open_window();
    auto* panel = pWin->get_timeline_panel();
    CtDrawingOverlay* const pOverlay = pWin->get_drawing_overlay();
    pWin->get_ct_config()->timelineHighlightColor = "#00ff00";
    select(pWin, 2);
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    const CtString textBefore = pBuffer->get_text();
    ASSERT_FALSE(pBuffer->get_modified());
    CtTimelineEntry entry;
    entry.nodeId = 2;
    entry.timestamp = 1000;
    entry.useDay = pWin->get_ct_config()->timelineUseDay;
    entry.actionType = "INS";
    entry.actionDescription = "Insert text";
    entry.regionOffset = CtFileOffset{0};
    entry.regionLength = 4;
    panel->load_entries({entry});

    const int64_t start = ct_monotonic_usec();
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        EXPECT_EQ(pBuffer->get_text(), textBefore) << "the node should not change";
        EXPECT_TRUE(highlight_covers(pWin, 0) and highlight_covers(pWin, 3));
        EXPECT_EQ(pOverlay->getHighlightColor(), "#00ff00");
    }));
    const double seconds = static_cast<double>(ct_monotonic_usec() - start) / 1000000.0;
    EXPECT_GT(seconds, 1.5) << "the highlight should stay for a moment";
    EXPECT_LT(seconds, 5.0);
    EXPECT_TRUE(pOverlay->getHighlightRegion().empty());
    EXPECT_FALSE(pBuffer->get_modified());
    EXPECT_FALSE(pWin->get_file_save_needed());
    close(pWin);
}

// An autosave during a replay waits, so that the past state on display is not what gets saved
TEST_F(TimelineReplayTest, AutosaveWaits)
{
    QTemporaryDir tmpDir;
    const fs::path filepath = fs::path{tmpDir.path().toStdString()} / "autosave.ctbx";
    {
        CtMainWin* pWin = open_window();
        pWin->file_save_as(filepath);
        close(pWin);
    }
    CtMainWin* pWin = open_window(filepath.string().c_str());
    auto* panel = pWin->get_timeline_panel();
    select(pWin, 2);
    panel->clear();
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    ASSERT_FALSE(is_bold(pBuffer, 1));
    make_bold(pWin, 0, 4);
    ASSERT_TRUE(pWin->get_file_save_needed());

    // the autosave falls due while the "before" state, not bold, is on display
    bool isDue{false};
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        if (not isDue and not is_bold(pBuffer, 1)) {
            pWin->file_autosave_due();
            isDue = true;
        }
        EXPECT_TRUE(pWin->get_file_save_needed()) << "the autosave should wait for the replay to finish";
    }));
    ASSERT_TRUE(isDue) << "the replay did not show the state before the change";
    EXPECT_TRUE(QTest::qWaitFor([&]() { return not pWin->get_file_save_needed(); }, 5000)) << "the autosave should happen once the replay has finished";
    close_window(pWin);

    CtMainWin* pWin2 = open_window(filepath.string().c_str());
    EXPECT_TRUE(is_bold(pWin2->get_tree_store().get_node_from_node_id(2).get_node_text_buffer(), 1)) << "the saved node should have the change";
    close(pWin2);
}

// With the mouse: a click on an action replays it, another click on the tree takes over
TEST_F(TimelineReplayTest, MouseClicks)
{
    CtMainWin* pWin = open_window("test_document.ctb", QSize{1200, 800});
    auto* panel = pWin->get_timeline_panel();
    pWin->get_ct_config()->timelineShowVisits = true;
    pWin->show_hide_timeline_panel(true);
    drainEvents();
    panel->clear();
    select(pWin, 2);
    make_bold(pWin, 0, 4);
    select(pWin, 5);
    make_bold(pWin, 0, 4);
    // newest on top: each entry lists its actions and then the visit that started it
    const auto entries = panel->get_all_entries();
    ASSERT_EQ(entries.size(), 4u);
    EXPECT_EQ(entries.at(0).nodeId, 5);
    EXPECT_EQ(entries.at(1).actionType, CtTimelinePanel::VISIT_ACTION_TYPE);
    EXPECT_EQ(entries.at(2).nodeId, 2);
    EXPECT_EQ(entries.at(3).actionType, CtTimelinePanel::VISIT_ACTION_TYPE);

    const auto f_click = [](QAbstractItemView& view, const QModelIndex& index) {
        const QRect rect = view.visualRect(index);
        QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint{rect.left() + 40, rect.center().y()});
    };
    QTreeView& timelineView = panel->getTreeView();
    CtTreeView& treeView = pWin->get_tree_view();
    ASSERT_TRUE(timelineView.isExpanded(panel->getModel().index(0, 0)));
    f_click(timelineView, timeline_action_index(panel, 0));
    EXPECT_TRUE(panel->isReplaying());
    f_click(timelineView, panel->getModel().index(1, 0)); // the entry of node 2: opens it and unfolds
    EXPECT_FALSE(panel->isReplaying());
    EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), 2);
    ASSERT_TRUE(timelineView.isExpanded(panel->getModel().index(1, 0)));
    f_click(timelineView, timeline_action_index(panel, 1));
    EXPECT_TRUE(panel->isReplaying());
    f_click(treeView, pWin->get_tree_store().to_index(pWin->get_tree_store().get_node_from_node_id(1)));
    EXPECT_FALSE(panel->isReplaying());
    EXPECT_EQ(pWin->curr_tree_iter().get_node_id(), 1);
    close(pWin);
}

// Real steps in a page: what is grouped, that a group is replayed, and the size of the file
TEST_F(TimelineReplayTest, StepsOfTheSameKindAreOneEntry)
{
    CtMainWin* pWin = open_window();
    const fs::path copy = fs::path{_tmpDir.path().toStdString()} / "copy.ctbx";
    ASSERT_TRUE(pWin->file_save_as(copy));
    auto* pBridge = pWin->get_command_bridge();
    auto* panel = pWin->get_timeline_panel();
    CtActions* const pActions = pWin->get_ct_actions();
    select(pWin, 1);
    CtTextView& view = pWin->get_text_view();
    view.setFocus();
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    pBuffer->place_cursor(pBuffer->end());
    panel->clear();
    const auto f_shown = [&]() {
        pBridge->endTextEditSession();
        pBridge->beginTextEditSession(1);
        CtString ret;
        const auto entries = panel->get_all_entries();
        for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
            if (CtTimelinePanel::VISIT_ACTION_TYPE != it->actionType) ret += (ret.empty() ? "" : ", ") + it->actionDescription;
        }
        panel->clear();
        return ret;
    };
    for (int i = 0; i < 20; ++i) QTest::keyClick(&view, Qt::Key_Return);
    EXPECT_EQ("Newline × 20", f_shown().raw());
    for (int i = 0; i < 12; ++i) QTest::keyClick(&view, Qt::Key_Backspace);
    EXPECT_EQ("Delete 12 chars", f_shown().raw());
    const auto f_num = [&]() { pBridge->endTextEditSession(); pBridge->beginTextEditSession(1); size_t num{0}; for (const auto& e : panel->get_all_entries()) num += CtTimelinePanel::VISIT_ACTION_TYPE != e.actionType; panel->clear(); return num; };
    QTest::keyClicks(&view, "one two three four five six seven ");
    EXPECT_EQ(7u, f_num());

    // a picture of about 200 kB: 100 copies of it would be 20 MB
    QImage image{300, 240, QImage::Format_RGB32};
    uint32_t noise{1};
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) { noise = noise * 1103515245u + 12345u; image.setPixel(x, y, noise >> 8); }
    }
    const uintmax_t sizeBefore = fs::file_size(CtTimelineStorage::get_timeline_file_path(copy));
    pActions->object_insert(CtImagePng::make_desc(CtPixbuf::create(image)), "Insert image");
    drainEvents();
    CtImagePng* pImage{nullptr};
    for (CtAnchoredWidget* pWidget : get_anchored_widgets(pBuffer)) {
        if (auto pPicture = dynamic_cast<CtImagePng*>(pWidget); pPicture and pPicture->get_orig_pixbuf()->get_width() == 300) pImage = pPicture;
    }
    ASSERT_TRUE(pImage);
    panel->clear();
    pActions->curr_image_anchor = pImage;
    for (int i = 0; i < 100; ++i) pActions->image_set_size(QSize{150 + i, 150});
    ASSERT_EQ("Image size × 100", panel->get_all_entries().front().actionDescription);
    ASSERT_TRUE(pWin->file_save(false));
    EXPECT_LE(fs::file_size(CtTimelineStorage::get_timeline_file_path(copy)), sizeBefore + 10000u);
    pImage = pActions->curr_image_anchor;
    ASSERT_TRUE(pImage);
    EXPECT_EQ(249, pImage->get_display_size().width());

    // the group shows its first size and its last one
    const int offset = pImage->getOffset();
    std::set<int> widths;
    ASSERT_TRUE(replay_action(panel, 0, [&]() {
        if (auto pShown = dynamic_cast<CtImagePng*>(get_anchored_widget(pBuffer->get_iter_at_offset(offset)))) widths.insert(pShown->get_display_size().width());
    }));
    EXPECT_EQ(widths, (std::set<int>{249, 300}));

    // the steps are still there for the undo, one by one
    pActions->requested_step_back();
    drainEvents();
    auto pUndone = dynamic_cast<CtImagePng*>(get_anchored_widget(pBuffer->get_iter_at_offset(offset)));
    ASSERT_TRUE(pUndone);
    EXPECT_EQ(248, pUndone->get_display_size().width());
    close(pWin);
}

// Four turns give the picture back, and each one is a step
TEST_F(TimelineReplayTest, TurnsOfAPicture)
{
    CtMainWin* pWin = open_window();
    CtActions* const pActions = pWin->get_ct_actions();
    select(pWin, 1);
    QImage image{40, 20, QImage::Format_RGB32};
    image.fill(Qt::red);
    image.setPixel(0, 0, qRgb(0, 0, 255));
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    pBuffer->place_cursor(pBuffer->end());
    const int offset = pBuffer->end().get_offset();
    pActions->object_insert(CtImagePng::make_desc(CtPixbuf::create(image)), "Insert image");
    drainEvents();
    const auto f_picture = [&]() { return dynamic_cast<CtImagePng*>(get_anchored_widget(pBuffer->get_iter_at_offset(offset))); };
    ASSERT_TRUE(f_picture());
    pActions->curr_image_anchor = f_picture();
    pActions->image_set_size(QSize{80, 40});
    pActions->image_turn(true/*clockwise*/);
    EXPECT_EQ((QSize{40, 80}), f_picture()->get_display_size());
    EXPECT_EQ(qRgb(0, 0, 255), f_picture()->get_orig_pixbuf()->image().pixel(19, 0));
    for (int i = 0; i < 3; ++i) pActions->image_turn(true/*clockwise*/);
    EXPECT_EQ((QSize{80, 40}), f_picture()->get_display_size());
    EXPECT_EQ(image, f_picture()->get_orig_pixbuf()->image().convertToFormat(QImage::Format_RGB32));
    pActions->image_flip(true/*horizontal*/);
    EXPECT_EQ(qRgb(0, 0, 255), f_picture()->get_orig_pixbuf()->image().pixel(39, 0));
    pActions->requested_step_back();
    drainEvents();
    EXPECT_EQ(qRgb(0, 0, 255), f_picture()->get_orig_pixbuf()->image().pixel(0, 0));

    // not on a page that is read only
    pActions->curr_image_anchor = f_picture();
    CtTreeIter treeIter = pWin->curr_tree_iter();
    treeIter.set_node_read_only(true);
    pActions->image_set_size(QSize{10, 10});
    pActions->image_turn(true);
    EXPECT_EQ((QSize{80, 40}), f_picture()->get_display_size());
    treeIter.set_node_read_only(false);
    close(pWin);
}

// The places of the older entries follow the text, also after emoji
class TimelinePlacesTest : public TimelineReplayTest
{
protected:
    void SetUp() override
    {
        _pWin = open_window();
        select(_pWin, 2);
        _pWin->curr_buffer()->set_text(EMOJI + EMOJI + " hello world and more");
        _pWin->get_command_bridge()->onCursorMoved();
        _pWin->get_timeline_panel()->clear();
        const int start = world();
        make_bold(_pWin, start, start + 5);
        expect_on_world("bold");
    }
    void TearDown() override { close(_pWin); }
    int world() const
    {
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        CtTextIter iter = pBuffer->begin();
        while ('w' != iter.get_char() and iter.forward_char()) {}
        return iter.get_offset();
    }
    CtTimelineEntry entry(const char* type) const
    {
        const auto entries = _pWin->get_timeline_panel()->get_all_entries();
        const auto it = std::find_if(entries.begin(), entries.end(), [type](const CtTimelineEntry& e) { return type == e.actionType; });
        EXPECT_NE(it, entries.end()) << type;
        return it != entries.end() ? *it : CtTimelineEntry{};
    }
    void expect_on_world(const char* when) const
    {
        const CtTimelineEntry format = entry("FMT");
        EXPECT_EQ(_pWin->curr_buffer()->to_file_offset(world()).value, format.regionOffset.value) << when;
        EXPECT_EQ(5, format.regionLength) << when;
    }
    void expect_on_world_after_undo_and_redo() const
    {
        expect_on_world("change");
        _pWin->get_ct_actions()->requested_step_back();
        drainEvents();
        expect_on_world("undo");
        _pWin->get_ct_actions()->requested_step_ahead();
        drainEvents();
        expect_on_world("redo");
    }
    void paste(const int start, const int end, const CtString& text) const
    {
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Paste, "Paste clipboard", [&]() {
            (void)pBuffer->erase(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
            pBuffer->place_cursor(pBuffer->insert(pBuffer->get_iter_at_offset(start), text));
        });
        drainEvents();
    }
    const CtString EMOJI{"\xF0\x9F\x98\x80"};
    CtMainWin* _pWin{nullptr};
};

TEST_F(TimelinePlacesTest, Paste)
{
    paste(5, 5, "0123" + EMOJI + "56789");
    const CtTimelineEntry pasted = entry("TED");
    EXPECT_EQ(3, pasted.regionOffset.value);
    EXPECT_EQ(10, pasted.regionLength);
    expect_on_world_after_undo_and_redo();
}

TEST_F(TimelinePlacesTest, PasteOverASelection)
{
    paste(5, 9, "0123" + EMOJI + "56789");
    expect_on_world_after_undo_and_redo();
}

TEST_F(TimelinePlacesTest, InsertedObject)
{
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
    _pWin->get_ct_actions()->horiz_line_insert();
    drainEvents();
    EXPECT_EQ(0, entry("WIns").regionOffset.value);
    expect_on_world_after_undo_and_redo();
}

TEST_F(TimelinePlacesTest, TypedAndDeleted)
{
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    pBuffer->insert(pBuffer->get_iter_at_offset(5), EMOJI + "ab");
    _pWin->get_command_bridge()->onCursorMoved();
    EXPECT_EQ(3, entry("INS").regionOffset.value);
    EXPECT_EQ(3, entry("INS").regionLength);
    expect_on_world_after_undo_and_redo();
    pBuffer->erase(pBuffer->get_iter_at_offset(5), pBuffer->get_iter_at_offset(7));
    _pWin->get_command_bridge()->onCursorMoved();
    EXPECT_EQ(3, entry("DEL").regionOffset.value);
    expect_on_world_after_undo_and_redo();
}

// An entry without the data to replay it only has its place
TEST_F(TimelinePlacesTest, HighlightWithoutAReplay)
{
    paste(5, 5, "0123" + EMOJI + "56789");
    CtTimelineEntry format = entry("FMT");
    format.deltaData.clear();
    CtTimelinePanel* const panel = _pWin->get_timeline_panel();
    panel->clear();
    panel->load_entries({format});
    drainEvents();
    panel->activate_row(timeline_action_index(panel, 0));
    drainEvents();
    const int start = world();
    // the highlight has a margin
    EXPECT_FALSE(highlight_covers(_pWin, start - 4));
    EXPECT_TRUE(highlight_covers(_pWin, start));
    EXPECT_TRUE(highlight_covers(_pWin, start + 4));
    EXPECT_FALSE(highlight_covers(_pWin, start + 8));
    panel->stop_replay();
}

// ---- What the user does during a replay: it ends first

class TimelineInterruptedReplayTest : public TimelineReplayTest
{
protected:
    void SetUp() override {
        TimelineReplayTest::SetUp();
        _pWin = open_window();
        select(_pWin, 1);
        _pWin->get_command_bridge()->beginTextEditSession(1);
        add_text(_pWin, "\nolder words ");
        add_text(_pWin, "newer words ");
        _now = text();
    }
    void TearDown() override { close(_pWin); }
    CtTimelinePanel* panel() { return _pWin->get_timeline_panel(); }
    CtTreeIter node() { return _pWin->get_tree_store().get_node_from_node_id(1); }
    std::string text() { return node().get_node_text_buffer()->get_text().raw(); }
    // The page has the text of before the first action
    void start_replay() {
        panel()->activate_row(timeline_action_index(panel(), 1));
        drainEvents();
        ASSERT_TRUE(panel()->isReplaying());
        ASSERT_EQ(std::string::npos, text().find("older"));
    }
    void trigger(const char* command) {
        _pWin->get_ct_menu().find_action(command)->pAction->trigger();
        drainEvents();
    }
    static void turn_wheel(QWidget* pWidget, const int delta, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        const QPointF pos = pWidget->rect().center();
        QWheelEvent wheel{pos, pWidget->mapToGlobal(pos), QPoint{}, QPoint{0, delta}, Qt::NoButton, modifiers, Qt::NoScrollPhase, false};
        QApplication::sendEvent(pWidget, &wheel);
        drainEvents();
    }
    void wait_for_the_end() { EXPECT_TRUE(QTest::qWaitFor([&]() { return not panel()->isReplaying(); }, 10000)); }
    CtMainWin*  _pWin{nullptr};
    std::string _now;
};

TEST_F(TimelineInterruptedReplayTest, TypedText)
{
    start_replay();
    CtTextView& view = _pWin->get_text_view();
    GuiEventSimulator::simulate_key_press(&view, Qt::Key_Shift, Qt::ShiftModifier);
    EXPECT_TRUE(panel()->isReplaying()) << "a key that does nothing";
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
    GuiEventSimulator::simulate_text_typed(&view, "typed");
    wait_for_the_end();
    std::string typed = text();
    const size_t pos = typed.find("typed");
    ASSERT_NE(std::string::npos, pos) << "the typed text is lost";
    EXPECT_EQ(_now, typed.erase(pos, 5));
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(_now, text());
}

TEST_F(TimelineInterruptedReplayTest, ClickInThePage)
{
    start_replay();
    QTest::mouseClick(_pWin->get_text_view().viewport(), Qt::LeftButton, Qt::NoModifier, QPoint{30, 30});
    EXPECT_FALSE(panel()->isReplaying());
    EXPECT_EQ(_now, text());
}

TEST_F(TimelineInterruptedReplayTest, Undo)
{
    start_replay();
    trigger("act_undo");
    wait_for_the_end();
    EXPECT_NE(std::string::npos, text().find("older words "));
    EXPECT_EQ(std::string::npos, text().find("newer words "));
}

TEST_F(TimelineInterruptedReplayTest, Format)
{
    CtCommandBridge* const pBridge = _pWin->get_command_bridge();
    const auto stepsBefore = pBridge->getUndoStackDescriptions();
    start_replay();
    _pWin->curr_buffer()->select_range(_pWin->curr_buffer()->get_iter_at_offset(0), _pWin->curr_buffer()->get_iter_at_offset(3));
    trigger("fmt_bold");
    wait_for_the_end();
    EXPECT_EQ(_now, text());
    if (pBridge->getUndoStackDescriptions().size() > stepsBefore.size()) pBridge->undo(1);
    EXPECT_EQ(stepsBefore, pBridge->getUndoStackDescriptions()) << "steps that the user did not make";
    EXPECT_EQ(_now, text());
}

TEST_F(TimelineInterruptedReplayTest, DuplicateNode)
{
    start_replay();
    trigger("tree_dup_node");
    ASSERT_NE(1, _pWin->curr_tree_iter().get_node_id());
    EXPECT_EQ(_now, _pWin->curr_buffer()->get_text().raw());
}

// Another program saves the attached file
TEST_F(TimelineInterruptedReplayTest, AttachedFile)
{
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    pBuffer->place_cursor(pBuffer->begin());
    CtActions* const pActions = _pWin->get_ct_actions();
    pActions->object_insert(CtImageEmbFile::make_desc("attached.txt", "first", 1), "Insert attached file");
    const auto f_file = [&]() { return dynamic_cast<CtImageEmbFile*>(get_anchored_widget(pBuffer->begin())); };
    ASSERT_TRUE(f_file());
    pActions->curr_file_anchor = f_file();
    pActions->embfile_open();
    // older than the file
    panel()->activate_row(timeline_action_index(panel(), 2));
    drainEvents();
    ASSERT_TRUE(panel()->isReplaying());
    ASSERT_FALSE(f_file());
    const std::string path = _pWin->get_ct_tmp()->getHiddenFilePath("1-1-" + std::to_string(QCoreApplication::applicationPid()) + "-attached.txt").string();
    ASSERT_TRUE(fs::is_regular_file(path));
    ASSERT_TRUE(fs::file_set_contents(path, "second"));
    std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) + std::chrono::seconds{5});
    wait_for_the_end();
    QTest::qWait(700);
    ASSERT_TRUE(f_file());
    EXPECT_EQ("second", f_file()->get_raw_blob());
}

TEST_F(TimelineInterruptedReplayTest, DrawnStroke)
{
    CtCommandBridge* const pBridge = _pWin->get_command_bridge();
    CtDrawingOverlay* const pOverlay = _pWin->get_drawing_overlay();
    const auto pNode = pBridge->getDocumentModel()->getNodeById(1);
    CtDrawingCanvas canvas;
    canvas.x = 40;
    canvas.y = 40;
    canvas.width = 300;
    canvas.height = 250;
    const size_t canvasIdx = pNode->getDrawingCanvases().size();
    pBridge->executeCommand(std::make_unique<AddCanvasCommand>(pBridge->getDocumentModel(), 1, canvas));
    for (const double y : {50.0, 80.0}) {
        CtDrawingStroke stroke;
        stroke.type = CtDrawingElementType::Line;
        stroke.points = {{50, y}, {120, y}};
        pBridge->executeCommand(std::make_unique<DrawStrokeCommand>(pBridge->getDocumentModel(), 1, canvasIdx, stroke));
    }
    const auto f_strokes = [&]() { return pNode->getDrawingCanvases().at(canvasIdx).strokes.size(); };
    _pWin->text_scroll_to(0);
    pOverlay->setDrawingMode(true);
    pOverlay->setCurrentTool(CtDrawingTool::Pencil);
    drainEvents();
    panel()->activate_row(timeline_action_index(panel(), 0));
    drainEvents();
    ASSERT_TRUE(panel()->isReplaying());
    ASSERT_EQ(1u, f_strokes());
    QTest::mousePress(pOverlay, Qt::LeftButton, Qt::NoModifier, {100, 180});
    for (int x = 110; x <= 160; x += 10) {
        QMouseEvent move{QEvent::MouseMove, QPointF{QPoint{x, 180}}, QPointF{pOverlay->mapToGlobal(QPoint{x, 180})}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(pOverlay, &move);
    }
    QTest::mouseRelease(pOverlay, Qt::LeftButton, Qt::NoModifier, {160, 180});
    wait_for_the_end();
    ASSERT_EQ(3u, f_strokes()) << "the stroke is lost";
    pOverlay->setDrawingMode(false);
    pBridge->undo(1);
    ASSERT_EQ(2u, f_strokes());
    EXPECT_EQ(80.0, pNode->getDrawingCanvases().at(canvasIdx).strokes.at(1).points.at(0).y);
}

// With the question of the program, answered with yes
TEST_F(TimelineInterruptedReplayTest, DeletedNode)
{
    start_replay();
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, []() {
        if (auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) pBox->button(QMessageBox::Yes)->click();
    });
    timer.start(10);
    CtDialogs::set_no_gui(false);
    trigger("tree_node_del");
    CtDialogs::set_no_gui(true);
    ASSERT_FALSE(node());
    _pWin->get_command_bridge()->undo(1);
    ASSERT_TRUE(node());
    EXPECT_EQ(_now, text());
}

// ---- Scrolling during a replay

class TimelineScrolledReplayTest : public TimelineInterruptedReplayTest
{
protected:
    void SetUp() override {
        TimelineInterruptedReplayTest::SetUp();
        std::string lines;
        for (int i = 0; i < 200; ++i) lines += "line " + std::to_string(i) + "\n";
        lines += std::string(500, 'w');
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        (void)pBuffer->insert(pBuffer->begin(), lines);
        _pWin->get_command_bridge()->endTextEditSession();
        _pWin->get_command_bridge()->beginTextEditSession(1);
        pBuffer->place_cursor(pBuffer->begin());
        add_text(_pWin, "typed last ");
        _now = text();
        _pWin->text_scroll_to(0);
        _cycles = _pWin->get_ct_config()->timelineReplayCycles;
        _pWin->get_ct_config()->timelineReplayCycles = 3;
        panel()->activate_row(timeline_action_index(panel(), 0));
        drainEvents();
        ASSERT_TRUE(panel()->isReplaying());
        ASSERT_NE(_now, text());
    }
    void TearDown() override {
        _pWin->get_ct_config()->timelineReplayCycles = _cycles;
        TimelineInterruptedReplayTest::TearDown();
    }
    QScrollBar* bar() { return _pWin->get_text_view().verticalScrollBar(); }
    // The page stays where the user has put it, until the end of the replay and after it
    void expect_goes_on_here(const char* how) {
        EXPECT_TRUE(panel()->isReplaying()) << how;
        const int pos = bar()->value();
        EXPECT_GT(pos, 100) << how;
        std::set<std::string> texts;
        while (panel()->isReplaying()) {
            QTest::qWait(20);
            texts.insert(text());
            ASSERT_NEAR(pos, bar()->value(), 30) << how;
        }
        EXPECT_EQ(2u, texts.size()) << "the states of the replay";
        EXPECT_EQ(_now, text());
        EXPECT_NEAR(pos, bar()->value(), 30) << how;
        // and the page can be used as before
        _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->begin());
        GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), "after");
        EXPECT_EQ("after" + _now, text());
    }
    int _cycles{0};
};

TEST_F(TimelineScrolledReplayTest, Wheel)
{
    for (int i = 0; i < 5; ++i) turn_wheel(_pWin->get_text_view().viewport(), -240);
    expect_goes_on_here("wheel");
}

// A touchpad sends the pixels
TEST_F(TimelineScrolledReplayTest, Touchpad)
{
    QWidget* const pViewport = _pWin->get_text_view().viewport();
    for (int i = 0; i < 20; ++i) {
        QWheelEvent wheel{QPointF{50, 50}, pViewport->mapToGlobal(QPointF{50, 50}), QPoint{0, -30}, QPoint{0, -60}, Qt::NoButton, Qt::NoModifier,
                          0 == i ? Qt::ScrollBegin : Qt::ScrollUpdate, false};
        QApplication::sendEvent(pViewport, &wheel);
    }
    drainEvents();
    expect_goes_on_here("touchpad");
}

TEST_F(TimelineScrolledReplayTest, ClickOnTheScrollBar)
{
    QTest::mouseClick(bar(), Qt::LeftButton, Qt::NoModifier, QPoint{bar()->width() / 2, bar()->height() / 2});
    expect_goes_on_here("click");
}

// The states change while the button is down
TEST_F(TimelineScrolledReplayTest, DragOfTheScrollBar)
{
    const int x = bar()->width() / 2;
    QTest::mousePress(bar(), Qt::LeftButton, Qt::NoModifier, QPoint{x, 60});
    int last = bar()->value();
    const std::string shown = text();
    bool isOther{false};
    for (int y = 70; y <= 260; y += 10) {
        QMouseEvent move{QEvent::MouseMove, QPointF{QPoint{x, y}}, QPointF{bar()->mapToGlobal(QPoint{x, y})}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(bar(), &move);
        EXPECT_GT(bar()->value(), last) << y;
        last = bar()->value();
        QTest::qWait(50);
        isOther = isOther or shown != text();
    }
    EXPECT_TRUE(isOther);
    QTest::mouseRelease(bar(), Qt::LeftButton, Qt::NoModifier, QPoint{x, 260});
    expect_goes_on_here("drag");
}

// The wheel with Ctrl changes the size of the text on the screen, and nothing of the page
TEST_F(TimelineScrolledReplayTest, Zoom)
{
    CtConfig* const pConfig = _pWin->get_ct_config();
    const std::string font = pConfig->rtFont;
    turn_wheel(_pWin->get_text_view().viewport(), -240);
    turn_wheel(_pWin->get_text_view().viewport(), -240);
    turn_wheel(_pWin->get_text_view().viewport(), 120, Qt::ControlModifier);
    EXPECT_NE(font, pConfig->rtFont);
    expect_goes_on_here("zoom");
    turn_wheel(_pWin->get_text_view().viewport(), -120, Qt::ControlModifier);
    EXPECT_EQ(font, pConfig->rtFont);
}

// A page with long lines
TEST_F(TimelineScrolledReplayTest, ToTheSide)
{
    CtTreeIter treeIter = node();
    treeIter.set_node_line_wrap(false);
    _pWin->get_text_view().set_line_wrap(false);
    drainEvents();
    QScrollBar* const pBar = _pWin->get_text_view().horizontalScrollBar();
    ASSERT_GT(pBar->maximum(), 100);
    for (int i = 0; i < 5; ++i) turn_wheel(_pWin->get_text_view().viewport(), -240);
    turn_wheel(pBar, -480);
    const int pos = pBar->value();
    EXPECT_GT(pos, 20);
    while (panel()->isReplaying()) {
        QTest::qWait(20);
        ASSERT_EQ(pos, pBar->value());
    }
    EXPECT_EQ(pos, pBar->value());
    EXPECT_EQ(_now, text());
}

// The canvases change, and the page stays
TEST_F(TimelineScrolledReplayTest, Drawing)
{
    panel()->stop_replay();
    CtDrawingCanvas canvas;
    canvas.width = 300;
    canvas.height = 250;
    CtCommandBridge* const pBridge = _pWin->get_command_bridge();
    pBridge->executeCommand(std::make_unique<AddCanvasCommand>(pBridge->getDocumentModel(), 1, canvas));
    _now = text();
    panel()->activate_row(timeline_action_index(panel(), 0));
    drainEvents();
    ASSERT_TRUE(panel()->isReplaying());
    for (int i = 0; i < 5; ++i) turn_wheel(_pWin->get_text_view().viewport(), -240);
    EXPECT_TRUE(panel()->isReplaying());
    const int pos = bar()->value();
    EXPECT_GT(pos, 100);
    while (panel()->isReplaying()) {
        QTest::qWait(20);
        ASSERT_EQ(pos, bar()->value());
    }
    EXPECT_EQ(pos, bar()->value());
}

// Down to the end, where only one of the states has text
TEST_F(TimelineScrolledReplayTest, ToTheEnd)
{
    bar()->setValue(bar()->maximum());
    drainEvents();
    expect_goes_on_here("end");
}

TEST_F(TimelineScrolledReplayTest, KeysAndClicksStillEndIt)
{
    turn_wheel(_pWin->get_text_view().viewport(), -240);
    ASSERT_TRUE(panel()->isReplaying());
    QTest::mouseClick(_pWin->get_text_view().viewport(), Qt::LeftButton, Qt::NoModifier, QPoint{30, 30});
    EXPECT_FALSE(panel()->isReplaying());
    EXPECT_EQ(_now, text());
}

// It changes the text there, and does not scroll
TEST_F(TimelineScrolledReplayTest, WheelOverTheStyleOfTheText)
{
    auto pStyle = _pWin->findChild<QComboBox*>("strip_style");
    ASSERT_TRUE(pStyle);
    const std::string before = buildContentFromBuffer(_pWin->curr_buffer()).toXml().raw();
    turn_wheel(pStyle, -120);
    const bool isApplied = before != buildContentFromBuffer(_pWin->curr_buffer()).toXml().raw();
    EXPECT_TRUE(isApplied);
    EXPECT_FALSE(panel()->isReplaying());
    EXPECT_EQ(_now, text());
    EXPECT_NE(std::string::npos, buildContentFromBuffer(_pWin->curr_buffer()).toXml().raw().find("scale=\"h1\"")) << "the heading is lost";
}

// ---- Pictures in the page: a step keeps what it changes, and not the pictures around it

namespace {

// One that has 4 bytes for each pixel also in a PNG file
CtWidgetDesc noise_picture(const int seed, const int size = 300)
{
    QImage image{size, size, QImage::Format_RGB32};
    QRandomGenerator{static_cast<quint32>(seed)}.fillRange(reinterpret_cast<quint32*>(image.bits()), size * size);
    return CtImagePng::make_desc(CtPixbuf::create(image));
}

size_t size_of_timeline(const CtTimelinePanel* panel)
{
    size_t size{0};
    for (const CtTimelineEntry& entry : panel->get_all_entries()) size += entry.deltaData.size();
    return size;
}

// 0 where it is not known
size_t used_memory()
{
#ifdef __GLIBC__
    const struct mallinfo2 info = mallinfo2();
    return info.uordblks + info.hblkhd;
#else
    return 0;
#endif
}

} // namespace

class PicturesInStepsTest : public TimelineReplayTest
{
protected:
    void SetUp() override {
        TimelineReplayTest::SetUp();
        _pWin = open_window();
        select(_pWin, 1);
        panel()->clear();
    }
    void TearDown() override {
        close(_pWin);
        TimelineReplayTest::TearDown();
    }
    CtTimelinePanel* panel() { return _pWin->get_timeline_panel(); }
    CtTextBufferPtr buffer() { return _pWin->curr_buffer(); }
    // All that is in the page but the times of the last change, in little space
    size_t page() {
        static const QRegularExpression times{" ts_lastsave=\"[0-9]*\""};
        return qHash(QString{buildContentFromBuffer(buffer()).toXml()}.remove(times));
    }
    void change(const std::function<void()>& f_change) {
        _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Paste, "Paste clipboard", f_change);
        _pages.push_back(page());
    }
    // Each step undone, done again, and shown in the timeline
    void expect_steps() {
        ASSERT_EQ(_pages.back(), page());
        for (size_t i = _pages.size() - 1u; i > 0u; --i) {
            _pWin->get_ct_actions()->requested_step_back();
            ASSERT_EQ(_pages[i - 1u], page()) << i;
        }
        for (size_t i = 1u; i < _pages.size(); ++i) {
            _pWin->get_ct_actions()->requested_step_ahead();
            ASSERT_EQ(_pages[i], page()) << i;
        }
    }
    void expect_little(const char* what, const size_t memoryBefore, const size_t picture, const size_t pictures, const size_t steps) {
        // the data is base64 in the page, and once more in the timeline
        EXPECT_LT(size_of_timeline(panel()), pictures * picture * 3u / 2u + steps * 2000u) << what;
#if defined(__GLIBC__) && !defined(__SANITIZE_ADDRESS__)
        // the picture, the one in the timeline and some room for how it is shown
        EXPECT_LT(used_memory() - memoryBefore, pictures * picture * 4u + steps * 50000u) << what;
#else
        (void)memoryBefore;
#endif
    }
    CtMainWin*          _pWin{nullptr};
    std::vector<size_t> _pages;
};

TEST_F(PicturesInStepsTest, PastedOneAfterTheOther)
{
    constexpr int NUM{12};
    _pages.push_back(page());
    const size_t picture = noise_picture(0).getContent().size();
    const size_t before = used_memory();
    for (int i = 0; i < NUM; ++i) change([&]() { (void)insertObject(buffer(), buffer()->end(), noise_picture(i)); });
    expect_little("pasted", before, picture, NUM, NUM);
    expect_steps();
}

TEST_F(PicturesInStepsTest, WordsInACell)
{
    constexpr int NUM{20};
    CtCellContent cell;
    cell.embeddedWidgets.push_back(noise_picture(1));
    cell.embeddedWidgets.back().setProperty("char_offset", "0");
    change([&]() { (void)insertObject(buffer(), buffer()->begin(), CtTableOps::make_table({{cell, CtCellContent{}}}, 100)); });
    panel()->clear();
    auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(buffer()->begin()));
    ASSERT_TRUE(pTable);
    pTable->set_current_row_column(0, 0);
    pTable->grab_focus();
    drainEvents();
    _pages.back() = page();
    const size_t before = used_memory();
    for (int i = 0; i < NUM; ++i) {
        CtTextView& view = pTable->curr_cell_text_view();
        _pWin->text_change(view, CtMainWin::TextChange::Other, "Word", [&]() { (void)view.get_buffer()->insert(view.get_buffer()->end(), "word "); });
    }
    expect_little("cell", before, cell.embeddedWidgets[0].getContent().size(), 0, NUM);
    _pages.push_back(page());
    for (int i = 0; i < NUM; ++i) _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(_pages[0], page());
    for (int i = 0; i < NUM; ++i) _pWin->get_ct_actions()->requested_step_ahead();
    EXPECT_EQ(_pages[1], page());
}

// A row more in a table with a picture, text over a selection with pictures, and a picture that moves
TEST_F(PicturesInStepsTest, OtherChanges)
{
    CtCellContent cell;
    cell.embeddedWidgets.push_back(noise_picture(1));
    change([&]() {
        (void)buffer()->insert(buffer()->begin(), "one two three");
        (void)insertObject(buffer(), buffer()->begin(), CtTableOps::make_table({{cell, CtCellContent{}}}, 100));
        (void)insertObject(buffer(), buffer()->get_iter_at_offset(5), noise_picture(2));
    });
    panel()->clear();
    const size_t picture = noise_picture(1).getContent().size(), before = used_memory();
    change([&]() {
        buffer()->erase(buffer()->get_iter_at_offset(1), buffer()->get_iter_at_offset(3));
        (void)buffer()->insert(buffer()->get_iter_at_offset(8), "more");
    });
    auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(buffer()->begin()));
    ASSERT_TRUE(pTable);
    const CtChildAnchorPtr pAnchor = buffer()->begin().get_child_anchor();
    const CtWidgetDesc oldDesc = pAnchor->widget_desc(0);
    CtWidgetDesc newDesc = oldDesc;
    newDesc.richTableData.emplace_back(2u);
    change_object(pAnchor, newDesc);
    _pWin->get_command_bridge()->commitWidgetModification(1, 0, oldDesc, pAnchor->widget_desc(0), "Add row");
    _pages.push_back(page());
    EXPECT_EQ(2u, panel()->get_all_entries().size());
    expect_little("others", before, picture, 1, 2);
    // the timeline shows each one
    for (const size_t i : {0u, 1u}) {
        std::set<size_t> shown;
        ASSERT_TRUE(replay_action(panel(), i, [&]() { shown.insert(page()); }));
        EXPECT_TRUE(shown == (std::set<size_t>{_pages[_pages.size() - 1u - i], _pages[_pages.size() - 2u - i]})) << i;
    }
    expect_steps();
}

// The size of the text of the timeline, as the one of the tree
TEST_F(PicturesInStepsTest, SizeOfTheTimeline)
{
    CtConfig* const pConfig = _pWin->get_ct_config();
    const auto on_scope_exit = scope_guard([pConfig](void*) { pConfig->timelineFontSize = 0; });
    pConfig->timelineFontSize = 0;
    panel()->apply_zoom();
    add_text(_pWin, "word ");
    _pWin->show_hide_timeline_panel(true);
    drainEvents();
    QTreeView& view = panel()->getTreeView();
    const auto f_sizes = [&view]() {
        drainEvents();
        return std::vector<int>{QFontInfo{view.font()}.pointSize(), view.visualRect(view.model()->index(0, 1)).height(), view.header()->height(), view.iconSize().width(),
                                view.header()->sectionSize(0), view.header()->sectionSize(1), view.header()->sectionSize(2)};
    };
    const std::string page = pConfig->rtFont.raw(), tree = pConfig->treeFont.raw();
    const std::vector<int> normal = f_sizes();
    const auto f_wheel = [&view](const int delta) {
        QWidget* const pViewport = view.viewport();
        QWheelEvent wheel{QPointF{20, 20}, pViewport->mapToGlobal(QPointF{20, 20}), QPoint{}, QPoint{0, delta}, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false};
        QApplication::sendEvent(pViewport, &wheel);
    };
    // the header is high enough for a few sizes more
    for (int i = 0; i < 16; ++i) f_wheel(120);
    const std::vector<int> large = f_sizes();
    EXPECT_EQ(normal[0] + 16, large[0]);
    for (size_t i = 1; i < normal.size(); ++i) EXPECT_GT(large[i], normal[i]) << i;
    EXPECT_EQ(normal[0] + 16, pConfig->timelineFontSize) << "for the next start";

    // another window has it too
    CtMainWin* const pOther = new_window();
    EXPECT_EQ(large[0], QFontInfo{pOther->get_timeline_panel()->getTreeView().font()}.pointSize());
    for (int i = 0; i < 18; ++i) f_wheel(-120);
    EXPECT_EQ(normal[0] - 2, f_sizes()[0]);
    EXPECT_EQ(normal[0] - 2, QFontInfo{pOther->get_timeline_panel()->getTreeView().font()}.pointSize());
    close_window(pOther);

    // the keys, when it has the focus
    view.setFocus();
    QTest::keyClick(&view, Qt::Key_Plus, Qt::ControlModifier);
    EXPECT_EQ(normal[0] - 1, f_sizes()[0]);
    QTest::keyClick(&view, Qt::Key_Minus, Qt::ControlModifier);
    EXPECT_EQ(normal[0] - 2, f_sizes()[0]);
    QTest::keyClick(&view, Qt::Key_0, Qt::ControlModifier);
    const std::vector<int> back = f_sizes();
    for (size_t i = 0; i < normal.size(); ++i) EXPECT_NEAR(normal[i], back[i], 2) << i;
    EXPECT_EQ(0, pConfig->timelineFontSize);
    EXPECT_EQ(page, pConfig->rtFont.raw());
    EXPECT_EQ(tree, pConfig->treeFont.raw());
    // in the tree the same keys are for the tree
    _pWin->get_tree_view().setFocus();
    QTest::keyClick(&_pWin->get_tree_view(), Qt::Key_Plus, Qt::ControlModifier);
    EXPECT_EQ(page, pConfig->rtFont.raw()) << "TREE KEYS";
    EXPECT_NE(tree, pConfig->treeFont.raw()) << "TREE KEYS";
    QTest::keyClick(&_pWin->get_tree_view(), Qt::Key_Minus, Qt::ControlModifier);
}
