/*
 * tests_command_descriptions.cpp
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

// What the timeline and the list of the Undo button say about the changes
class CommandDescriptions : public GuiTest
{
protected:
    void SetUp() override
    {
        _pWin = open_shown(UT::testCtbDocPath);
        select("b");
    }
    void select(const char* name)
    {
        const CtTreeIter treeIter = _pWin->get_tree_store().get_node_from_node_name(name);
        ASSERT_TRUE(treeIter);
        _pWin->get_tree_view().set_cursor_safe(treeIter);
    }
    CtTextView& view() { return _pWin->get_text_view(); }
    // The newest one first
    std::vector<std::string> descriptions()
    {
        std::vector<std::string> ret;
        for (const auto& description : _pWin->get_command_bridge()->getUndoStackDescriptions()) {
            ret.emplace_back(description);
            EXPECT_EQ('[', ret.back().at(0)) << "starts with the number of the node: " << ret.back();
            EXPECT_EQ(std::string::npos, ret.back().find("Type \"\"")) << ret.back();
        }
        return ret;
    }
    CtMainWin* _pWin{nullptr};
};

TEST_F(CommandDescriptions, Typing)
{
    view().moveCursor(QTextCursor::End);
    GuiEventSimulator::simulate_text_typed(&view(), "Hello World");
    select("html"); // ends the edit
    ASSERT_FALSE(descriptions().empty());
    EXPECT_NE(std::string::npos, descriptions()[0].find("Type")) << descriptions()[0];
}

TEST_F(CommandDescriptions, CutAndPasteAreOneStepEach)
{
    view().selectAll();
    _pWin->get_ct_actions()->cut_rich_text();
    ASSERT_EQ(1u, descriptions().size());
    EXPECT_NE(std::string::npos, descriptions()[0].find("Cut")) << descriptions()[0];
    _pWin->get_ct_actions()->paste_rich_text();
    ASSERT_EQ(2u, descriptions().size());
    EXPECT_NE(std::string::npos, descriptions()[0].find("Paste")) << descriptions()[0];
}
