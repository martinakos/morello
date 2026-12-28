/*
 * tests_config.cpp
 *
 * Copyright 2026
 * martinakos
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

#include "ct_config.h"
#include "ct_key_file.h"
#include "tests_common.h"
#include <QTemporaryDir>

TEST(KeyFileTest, ReadsTheFormatOfGKeyFile)
{
    CtKeyFile f;
    f.load_from_data("# comment\n\n[a]\ntext=one\\stwo\\nthree\\\\\nspaced = x\nyes=true\nno=false\nnumber=-12\nreal=1.5\nempty=\n"
                     "[b]\ntext=\xF0\x9F\x98\x80;\n");
    EXPECT_EQ("one two\nthree\\", f.get_string("a", "text").value_or("?"));
    EXPECT_EQ("x", f.get_string("a", "spaced").value_or("?"));
    EXPECT_EQ(true, f.get_boolean("a", "yes"));
    EXPECT_EQ(false, f.get_boolean("a", "no"));
    EXPECT_EQ(-12, f.get_integer("a", "number"));
    EXPECT_EQ(1.5, f.get_double("a", "real"));
    EXPECT_EQ("", f.get_string("a", "empty").value_or("?"));
    EXPECT_EQ("\xF0\x9F\x98\x80;", f.get_string("b", "text").value_or("?"));
    EXPECT_FALSE(f.get_integer("a", "text"));
    EXPECT_FALSE(f.get_boolean("a", "number"));
    EXPECT_FALSE(f.has_key("a", "missing"));
    EXPECT_FALSE(f.has_key("missing", "text"));
}

TEST(KeyFileTest, WritesWhatItReads)
{
    CtKeyFile f;
    const std::string text = "  two spaces, a tab\t, a \\ and\nlines\r\n \xF0\x9F\x98\x80 = # [x]";
    f.set_string("g", "text", text);
    f.set_double("g", "real", 0.25);
    f.set_integer("h", "number", 7);
    f.set_string("g", "text2", "");
    CtKeyFile again;
    again.load_from_data(f.to_data());
    EXPECT_EQ(text, again.get_string("g", "text").value_or("?"));
    EXPECT_EQ(0.25, again.get_double("g", "real"));
    EXPECT_EQ(7, again.get_integer("h", "number"));
    EXPECT_EQ((std::vector<std::string>{"text", "real", "text2"}), again.get_keys("g"));
    EXPECT_EQ(f.to_data(), again.to_data());
}

class ConfigTest : public ::testing::Test
{
protected:
    std::string path(const char* name) const { return dir.filePath(name).toStdString(); }
    std::string write(const char* name, const std::string& data) const
    {
        fs::file_set_contents(path(name), data);
        return path(name);
    }
    QTemporaryDir dir;
};

TEST_F(ConfigTest, FileOfDocmodel)
{
    CtConfig config{write("config.cfg",
        "[state]\ndoc_0=" + path("a b.ctbx") + "\nexpcol_0=1,True_2,False\nnodep_0=2:1\ncurs_0=17\nvscr_0=300\nsearch_0=caf\xC3\xA9\nwin_size_w=1200\n"
        "colours_user=#ff0000:#00ff00\n"
        "[editor]\nrt_style_scheme=user-1\nauto_smart_quotes=false\n"
        "[fonts]\nrt_font=Sans 14\nrt_reset_font_size=11\ncode_font=Monospace 9\n"
        "[colors]\nstyle_1_text_fg=#010203\nstyle_1_text_bg=#fafbfc\n"
        "[misc]\nmenubar_tree_ui_list=tree_add_node,tree_node_link,separator,quit_app\n"
        "[keyboard]\nsave=<Control>s\n")};
    ASSERT_TRUE(config.getInitLoadFromFileOk());
    ASSERT_EQ(1u, config.recentDocsFilepaths.size());
    const CtRecentDocRestore& restore = config.recentDocsRestore.at(path("a b.ctbx"));
    EXPECT_EQ("2:1", restore.node_path);
    EXPECT_EQ(17, restore.cursor_pos.value);
    EXPECT_EQ(300, restore.v_adj_val);
    EXPECT_EQ("caf\xC3\xA9", config.latestSearches.front().raw());
    EXPECT_EQ(1200, config.winRect[2]);
    EXPECT_FALSE(config.autoSmartQuotes);
    EXPECT_EQ(2u, config.coloursUserPalette.size());
    // the zoom is not kept
    EXPECT_EQ("Sans 11", config.rtFont.raw());
    // colours of the style scheme
    EXPECT_EQ("#010203", config.rtDefFg);
    EXPECT_EQ("#fafbfc", config.rtDefBg);
    // the new menu entries
    EXPECT_EQ("tree_add_node,tree_node_link,tree_browse_tags,separator,quit_app", config.menubarTreeUiList);
    EXPECT_EQ("<Control>s", config.customKbShortcuts.at("save"));
}

TEST_F(ConfigTest, DarkSchemeOfDocmodel)
{
    CtConfig config{write("config.cfg", "[editor]\nrt_style_scheme=cobalt-darkened\n")};
    EXPECT_EQ(CtConst::PAGE_DARK_BG, config.rtDefBg);
    EXPECT_EQ(CtConst::PAGE_DARK_FG, config.rtDefFg);
}

// The menu bar is hidden the first time that the tool strip is there, and then as the user wants
TEST_F(ConfigTest, MenuBarIsHiddenOnce)
{
    CtConfig config{write("old.cfg", "[state]\nmenubar_visible=true\ntoolbar_visible=false\ntoolbar_icon_size=4\n[misc]\ntoolbar_ui_list=ct_save\n")};
    EXPECT_FALSE(config.menubarVisible);
    EXPECT_TRUE(config.toolStripVisible);
    EXPECT_EQ(20, config.toolStripIconSize);
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, config.toolStripHomeUiList);
    config.menubarVisible = true;
    config.toolStripVisible = false;
    ASSERT_TRUE(config.write_to_file(path("new.cfg")));
    CtConfig again{path("new.cfg")};
    EXPECT_TRUE(again.menubarVisible);
    EXPECT_FALSE(again.toolStripVisible);
    // never both hidden
    CtConfig none{write("none.cfg", "[state]\nmenubar_visible=false\ntool_strip_visible=false\n")};
    EXPECT_TRUE(none.toolStripVisible);
}

// The colours that Morello came with before the tool strip become the new ones, and the ones of the user stay
TEST_F(ConfigTest, OldDefaultColours)
{
    CtConfig light{write("light.cfg", "[colors]\nrt_def_bg=#ffffff\ntt_def_fg=#0b0c0c\ntt_def_bg=#E0E0E0\ntt_sel_fg=#e0e0e0\ntt_sel_bg=#5294e2\n")};
    EXPECT_EQ(CtConst::TREE_TEXT_LIGHT_FG, light.ttDefFg);
    EXPECT_EQ(CtConst::TREE_TEXT_LIGHT_BG, light.ttDefBg);
    EXPECT_EQ(CtConst::TREE_TEXT_LIGHT_SEL_FG, light.ttSelFg);
    EXPECT_EQ(CtConst::TREE_TEXT_LIGHT_SEL_BG, light.ttSelBg);
    EXPECT_EQ("#ffffff", light.rtDefBg);
    CtConfig dark{write("dark.cfg", "[colors]\nrt_def_fg=#ffffff\nrt_def_bg=#001b33\nrt_sel_fg=#ffffff\nrt_sel_bg=#0088ff\n"
                                    "tt_def_fg=#ffffff\ntt_def_bg=#001b33\ntt_sel_fg=#001b33\ntt_sel_bg=#5294e2\n")};
    EXPECT_EQ(CtConst::TREE_TEXT_DARK_BG, dark.ttDefBg);
    EXPECT_EQ(CtConst::TREE_TEXT_DARK_SEL_FG, dark.ttSelFg);
    EXPECT_EQ(CtConst::PAGE_DARK_BG, dark.rtDefBg);
    CtConfig own{write("own.cfg", "[colors]\nrt_def_fg=#ffffff\nrt_def_bg=#001b34\ntt_def_fg=#0b0c0c\ntt_def_bg=#e0e0e0\ntt_sel_fg=#e0e0e0\ntt_sel_bg=#123456\n")};
    EXPECT_EQ("#001b34", own.rtDefBg);
    EXPECT_EQ("#e0e0e0", own.ttDefBg);
    EXPECT_EQ("#0b0c0c", own.ttDefFg);
    EXPECT_EQ("#123456", own.ttSelBg);
    // only once: in a file of the new version they have been chosen
    CtConfig again{write("again.cfg", "[state]\ntool_strip_visible=true\n[colors]\nrt_def_bg=#ffffff\ntt_def_fg=#0b0c0c\ntt_def_bg=#e0e0e0\ntt_sel_fg=#e0e0e0\ntt_sel_bg=#5294e2\n")};
    EXPECT_EQ("#e0e0e0", again.ttDefBg);
}

// Go Back and Go Forward were in Nodes, and then in Home. The lists that the user has changed stay
TEST_F(ConfigTest, GoBackAndForwardLeaveTheTabs)
{
    const std::string home{
        "paste_rich,cut_rich,copy_rich,paste_plain,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,separator,fmt_color_fg,fmt_color_bg,fmt_clone,"
        "fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,fmt_unindent,"
        "separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill"};
    const std::string nodes{
        "go_node_prev,go_node_next,separator,tree_add_node,tree_add_subnode,tree_dup_node,separator,tree_node_prop,"
        "tree_node_protect,tree_browse_tags,tree_node_del,separator,tree_node_up,tree_node_down,tree_sibl_sort_asc"};
    const auto f_text = [](const std::string& homeList, const std::string& nodesList) {
        return "[state]\ntool_strip_visible=true\n[misc]\ntool_strip_home_ui_list=" + homeList + "\ntool_strip_nodes_ui_list=" + nodesList + "\n";
    };
    CtConfig config{write("config.cfg", f_text(home, nodes))};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, config.toolStripHomeUiList);
    EXPECT_EQ(CtConst::TOOL_STRIP_NODES_DEFAULT, config.toolStripNodesUiList);
    for (const std::string& list : {config.toolStripHomeUiList, config.toolStripNodesUiList}) EXPECT_EQ(std::string::npos, list.find("go_node"));
    CtConfig later{write("later.cfg", f_text("go_node_prev,go_node_next,separator," + home, "tree_add_node"))};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, later.toolStripHomeUiList);
    EXPECT_EQ("tree_add_node", later.toolStripNodesUiList);
    CtConfig own{write("own.cfg", f_text("go_node_prev,fmt_bold", "go_node_prev,tree_add_node"))};
    EXPECT_EQ("go_node_prev,fmt_bold", own.toolStripHomeUiList);
    EXPECT_EQ("go_node_prev,tree_add_node", own.toolStripNodesUiList);
}

// Expand All and Collapse All were in View, and then in Nodes. They are above the tree
TEST_F(ConfigTest, ExpandAndCollapseLeaveTheTabs)
{
    const std::string viewBefore{"toggle_show_tree,toggle_show_timeline_panel,toggle_show_statusbar,toggle_show_menubar,"
                                 "separator,nodes_all_expand,nodes_all_collapse,separator,zoom_in,zoom_out,zoom_reset,separator,toggle_fullscreen"};
    const std::string nodesBefore{"tree_add_node,tree_add_subnode,tree_dup_node,separator,tree_node_prop,tree_node_protect,tree_browse_tags,"
                                  "tree_node_del,separator,tree_node_up,tree_node_down,tree_sibl_sort_asc"};
    const auto f_lists = [this](const std::string& view, const std::string& nodes) {
        const CtConfig config{write("config.cfg", "[state]\ntool_strip_visible=true\n[misc]\ntool_strip_view_ui_list=" + view + "\ntool_strip_nodes_ui_list=" + nodes + "\n")};
        return std::pair<std::string, std::string>{config.toolStripViewUiList, config.toolStripNodesUiList};
    };
    const auto f_pair = [](const std::string& view, const std::string& nodes) { return std::pair<std::string, std::string>{view, nodes}; };
    const auto now = f_pair(CtConst::TOOL_STRIP_VIEW_DEFAULT, CtConst::TOOL_STRIP_NODES_DEFAULT);
    EXPECT_EQ(now, f_lists(viewBefore, nodesBefore));
    EXPECT_EQ(now, f_lists(viewBefore, "go_node_prev,go_node_next,separator," + nodesBefore));
    EXPECT_EQ(now, f_lists(CtConst::TOOL_STRIP_VIEW_DEFAULT, nodesBefore + ",separator,nodes_all_expand,nodes_all_collapse"));
    for (const std::string& list : {now.first, now.second}) EXPECT_EQ(std::string::npos, list.find("nodes_all_"));
    // the lists that the user has changed stay
    EXPECT_EQ(f_pair(CtConst::TOOL_STRIP_VIEW_DEFAULT, "nodes_all_expand,tree_add_node"), f_lists(viewBefore, "nodes_all_expand,tree_add_node"));
    EXPECT_EQ(f_pair("nodes_all_expand,toggle_fullscreen", "tree_add_node"), f_lists("nodes_all_expand,toggle_fullscreen", "tree_add_node"));
}

// The field above the tree does what this entry did
TEST_F(ConfigTest, QuickNodeSelectionLeavesTheSearchMenu)
{
    const auto f_menu = [this](const std::string& list) {
        return CtConfig{write("config.cfg", "[misc]\nmenubar_search_ui_list=" + list + "\n")}.menubarSearchUiList;
    };
    EXPECT_EQ(std::string::npos, std::string{CtConst::MENUBAR_SEARCH_DEFAULT}.find("select_node"));
    EXPECT_EQ(CtConst::MENUBAR_SEARCH_DEFAULT, f_menu(std::string{"select_node,"} + CtConst::MENUBAR_SEARCH_DEFAULT));
    // a menu that the user has changed stays
    EXPECT_EQ("select_node,find_in_node", f_menu("select_node,find_in_node"));
}

// Done once: the user may add them again
TEST_F(ConfigTest, FewerEntriesInHomeAndInTheMenuOfTheNodes)
{
    const std::string home{
        "paste_rich,cut_rich,copy_rich,paste_plain,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,separator,fmt_color_fg,fmt_color_bg,"
        "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
        "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill"};
    const std::string popup{
        "go_node_next,go_node_prev,separator,tree_add_node,tree_add_subnode,tree_dup_node,"
        "tree_dup_node_subnodes,tree_copy_node_subnodes,tree_paste_node_subnodes,tree_node_date_root,"
        "tree_node_date_sel,separator,tree_node_prop,tree_node_toggle_ro,tree_node_link,separator,"
        "{TreeProtectSubMenu,tree_node_protect,tree_node_change_password,tree_node_unprotect,separator,"
        "tree_lock_protected,},separator,nodes_all_expand,nodes_all_collapse,separator,{TreeMoveSubMenu,"
        "tree_node_up,tree_node_down,tree_node_left,tree_node_right,tree_node_new_father,},"
        "{TreeSortSubMenu,tree_sibl_sort_asc,tree_sibl_sort_desc,separator,tree_all_sort_asc,"
        "tree_all_sort_desc,},separator,tree_node_del"};
    const auto f_text = [](const std::string& homeList, const std::string& popupList, const std::string& version) {
        return "[state]\ntool_strip_visible=true\n" + version + "[misc]\ntool_strip_home_ui_list=" + homeList + "\npopup_node_ui_list=" + popupList + "\n";
    };
    const CtConfig before{write("before.cfg", f_text(home, popup, ""))};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, before.toolStripHomeUiList);
    EXPECT_EQ(CtConst::POPUP_NODE_DEFAULT, before.popupNodeUiList);
    const CtConfig again{write("again.cfg", f_text(home, popup, "ui_lists_version=1\n"))};
    EXPECT_EQ(home, again.toolStripHomeUiList);
    EXPECT_EQ(popup, again.popupNodeUiList);
    const CtConfig own{write("own.cfg", f_text("paste_plain,fmt_bold", "go_node_prev,tree_node_del", ""))};
    EXPECT_EQ("paste_plain,fmt_bold", own.toolStripHomeUiList);
    EXPECT_EQ("go_node_prev,tree_node_del", own.popupNodeUiList);
}

TEST_F(ConfigTest, ZoomButtonsAreAddedToView)
{
    const auto f_view = [this](const std::string& list) {
        return CtConfig{write("config.cfg", "[state]\ntool_strip_visible=true\n[misc]\ntool_strip_view_ui_list=" + list + "\n")}.toolStripViewUiList;
    };
    EXPECT_EQ(CtConst::TOOL_STRIP_VIEW_DEFAULT, f_view("toggle_show_tree,toggle_show_timeline_panel,toggle_show_statusbar,toggle_show_menubar,"
                                                       "separator,nodes_all_expand,nodes_all_collapse,separator,toggle_fullscreen"));
    EXPECT_EQ(CtConst::TOOL_STRIP_VIEW_DEFAULT, f_view("toggle_show_tree,toggle_show_timeline_panel,toggle_show_statusbar,toggle_show_menubar,"
                                                       "separator,nodes_all_expand,nodes_all_collapse,separator,zoom_in,zoom_out,separator,toggle_fullscreen"));
    EXPECT_EQ("", f_view("")); // which means the default
    EXPECT_EQ("toggle_fullscreen", f_view("toggle_fullscreen"));
}

TEST_F(ConfigTest, RoundTrip)
{
    CtConfig config{path("missing.cfg")};
    EXPECT_FALSE(config.getInitLoadFromFileOk());
    const std::string document = path("one.ctbx");
    config.recentDocsFilepaths.push_back(fs::path{document});
    config.recentDocsRestore[document].node_path = "3";
    config.recentDocsRestore[document].cursor_pos = CtFileOffset{5};
    config.latestReplaces.push_back(CtString{" spaces "});
    config.rtDefBg = "#123456";
    config.tableRows = 9;
    EXPECT_FALSE(config.newNodeLineWrap);
    config.newNodeLineWrap = true;
    config.codeLanguagesUsed = "C++;Python";
    config.customKbShortcuts["save"] = "";
    config.scalableH1.scale = 2.25;
    config.coloursUserPalette.move_or_push_back(CtColor{"#0000ff"});
    ASSERT_TRUE(config.write_to_file(path("one.cfg")));
    CtConfig again{path("one.cfg")};
    EXPECT_EQ(5, again.recentDocsRestore.at(document).cursor_pos.value);
    EXPECT_EQ(" spaces ", again.latestReplaces.front().raw());
    EXPECT_EQ("#123456", again.rtDefBg);
    EXPECT_TRUE(again.newNodeLineWrap);
    EXPECT_EQ(9, again.tableRows);
    EXPECT_EQ("C++;Python", again.codeLanguagesUsed);
    EXPECT_EQ(1u, again.customKbShortcuts.count("save"));
    EXPECT_EQ(config.scalableH1.serialise(), again.scalableH1.serialise());
    // a second round changes nothing
    ASSERT_TRUE(again.write_to_file(path("two.cfg")));
    CtConfig third{path("two.cfg")};
    ASSERT_TRUE(third.write_to_file(path("three.cfg")));
    EXPECT_EQ(fs::file_get_contents(path("two.cfg")), fs::file_get_contents(path("three.cfg")));
}

TEST_F(ConfigTest, ImportPreferencesLeavesTheDocuments)
{
    CtConfig mine{write("mine.cfg", "[state]\ndoc_0=" + path("mine.ctbx") + "\nwin_size_w=1000\n[table]\ntable_rows=4\n")};
    CtConfig other{write("other.cfg", "[state]\ndoc_0=/tmp/other.ctbx\nwin_size_w=500\n[table]\ntable_rows=8\n[keyboard]\nsave=<Control>s\n")};
    mine.import_preferences(other);
    EXPECT_EQ(8, mine.tableRows);
    EXPECT_EQ(1000, mine.winRect[2]);
    EXPECT_EQ(path("mine.ctbx"), mine.recentDocsFilepaths.front().string());
    EXPECT_EQ("<Control>s", mine.customKbShortcuts.at("save"));
}
