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
#include "ct_misc_utils.h"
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
    EXPECT_EQ("tree_add_node,tree_node_link,tree_browse_tags,tree_parse_info,separator,quit_app", config.menubarTreeUiList);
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
    EXPECT_EQ(20, config.toolStripIconSize);
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, config.toolStripHomeUiList);
    config.menubarVisible = true;
    ASSERT_TRUE(config.write_to_file(path("new.cfg")));
    CtConfig again{path("new.cfg")};
    EXPECT_TRUE(again.menubarVisible);
    // a file of before the version of the lists, that said if the strip was shown
    CtConfig shown{write("shown.cfg", "[state]\nmenubar_visible=true\ntool_strip_visible=false\n")};
    EXPECT_TRUE(shown.menubarVisible);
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
    EXPECT_EQ(CtConst::MENUBAR_SEARCH_DEFAULT, f_menu(
        "select_node,find_in_node_names,find_in_node,find_in_allnodes,find_iter_fw,find_iter_bw,separator,replace_in_node,replace_in_allnodes,replace_iter_fw,"
        "separator,tree_clear_exclude_from_search,separator,toggle_show_allmatches_dlg"));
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

// The lists of versions 1 to 5, as they were
TEST_F(ConfigTest, ListsOfOlderVersionsAreUpdatedOnce)
{
    const std::string insert{
        "handle_image,handle_table,handle_embfile,separator,new_drawing_canvas,toggle_drawing_mode,separator,"
        "handle_link,handle_anchor,insert_toc,separator,handle_latex,insert_special_char,insert_emoji,"
        "insert_timestamp,insert_horiz_line"};
    const std::string file{
        "ct_new_inst,ct_open_file,{RecentDocsSubMenu,},separator,{ImportSubMenu,"
        "import_ct_file,import_txt_file,import_txt_folder,import_html_file,import_html_folder,"
        "import_md_file,import_md_folder,},{ExportSubMenu,export_pdf,export_html,export_txt,export_ct,},"
        "separator,ct_vacuum,ct_save,ct_save_as,separator,print_page_setup,do_print,separator,"
        "{PrefSubMenu,preferences_dlg,pref_import,pref_export,open_cfg_folder,},tree_parse_info,"
        "doc_path_clip,separator,quit_app"};
    const std::string node{
        "tree_add_node,tree_add_subnode,tree_dup_node,"
        "tree_dup_node_subnodes,tree_copy_node_subnodes,tree_paste_node_subnodes,"
        "separator,tree_node_prop,tree_node_toggle_ro,tree_node_link,separator,"
        "{TreeProtectSubMenu,tree_node_protect,tree_node_change_password,tree_node_unprotect,separator,"
        "tree_lock_protected,},separator,"
        "{TreeSortSubMenu,tree_sibl_sort_asc,tree_sibl_sort_desc,separator,tree_all_sort_asc,"
        "tree_all_sort_desc,},separator,tree_node_del"};
    const std::string text{"separator,cut_rich,copy_rich,paste_rich,separator,cut_plain,copy_plain,paste_plain,separator,fmt_highlight_code"};
    const std::string link{"separator,apply_tag_link,separator,link_cut,link_copy,link_dismiss,link_delete"};
    const std::string latex{"tex_cut,tex_copy,tex_del,separator,tex_edit,tex_save"};
    const auto f_text = [&](const std::string& version) {
        return "[state]\ntool_strip_visible=true\nui_lists_version=" + version + "\n[misc]\ntool_strip_insert_ui_list=" + insert + "\nmenubar_file_ui_list=" + file +
               "\npopup_node_ui_list=" + node + "\npopup_text_ui_list=" + text + "\npopup_link_ui_list=" + link + "\npopup_latex_ui_list=" + latex + "\n";
    };
    CtConfig before{write("before.cfg", f_text("1"))};
    EXPECT_EQ(CtConst::TOOL_STRIP_INSERT_DEFAULT, before.toolStripInsertUiList);
    EXPECT_EQ(CtConst::MENUBAR_FILE_DEFAULT, before.menubarFileUiList);
    EXPECT_EQ(CtConst::POPUP_NODE_DEFAULT, before.popupNodeUiList);
    EXPECT_EQ(CtConst::POPUP_TEXT_DEFAULT, before.popupTextUiList);
    EXPECT_EQ(CtConst::POPUP_LINK_DEFAULT, before.popupLinkUiList);
    EXPECT_EQ(CtConst::POPUP_LATEX_DEFAULT, before.popupLatexUiList);
    // the file has the new number, and then the user may add what has left
    EXPECT_EQ(CtConfig::UI_LISTS_VERSION, before.uiListsVersion);
    const CtConfig again{write("again.cfg", f_text(std::to_string(CtConfig::UI_LISTS_VERSION)))};
    EXPECT_EQ(insert, again.toolStripInsertUiList);
    EXPECT_EQ(node, again.popupNodeUiList);
    EXPECT_EQ(text, again.popupTextUiList);
    // of version 9
    const std::string search9{
        "find_in_node_names,find_in_node,find_in_allnodes,find_iter_fw,find_iter_bw,"
        "separator,replace_in_node,replace_in_allnodes,replace_iter_fw,separator,"
        "tree_clear_exclude_from_search,separator,toggle_show_allmatches_dlg"};
    const std::string cell9{
        "separator,cut_rich,copy_rich,paste_rich,paste_plain,separator,table_cut,table_copy,table_delete,separator,"
        "{ColumnSubMenu,table_column_add,table_column_cut,table_column_copy,table_column_paste,"
        "table_column_delete,separator,table_column_left,table_column_right,separator,"
        "table_column_increase_width,table_column_decrease_width,},{TableRowSubMenu,table_row_add,"
        "table_row_cut,table_row_copy,table_row_paste,table_row_delete,separator,table_row_up,"
        "table_row_down,separator,table_rows_sort_ascending,table_rows_sort_descending,},separator,"
        "table_edit_properties,table_export"};
    const CtConfig ninth{write("ninth.cfg", "[state]\nui_lists_version=9\n[misc]\nmenubar_search_ui_list=" + search9 + "\npopup_table_cell_ui_list=" + cell9 + "\n")};
    EXPECT_EQ(CtConst::MENUBAR_SEARCH_DEFAULT, ninth.menubarSearchUiList);
    EXPECT_EQ(CtConst::POPUP_TABLE_CELL_DEFAULT, ninth.popupTableCellUiList);
    // of version 13
    const CtConfig thirteenth{write("thirteenth.cfg", "[state]\nui_lists_version=13\n[misc]\n"
        "tool_strip_home_ui_list=paste_rich,cut_rich,copy_rich,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,separator,fmt_color_fg,fmt_color_bg,"
        "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
        "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill,separator,spellcheck_toggle\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, thirteenth.toolStripHomeUiList);
    // of version 12
    const CtConfig twelfth{write("twelfth.cfg", "[state]\nui_lists_version=12\n[misc]\nmenubar_tools_ui_list=command_palette,toggle_agent_access,separator,ocr_all_images,reocr_all_images\n")};
    EXPECT_EQ(CtConst::MENUBAR_TOOLS_DEFAULT, twelfth.menubarToolsUiList);
    // of version 11. What the user has changed stays
    const std::string tools11{"spellcheck_toggle,separator,command_palette,toggle_agent_access,separator,ocr_all_images,reocr_all_images,separator,toggle_show_timeline_panel"};
    for (const std::string& tools : {tools11, tools11 + ",separator,act_undo"}) {
        const CtConfig eleventh{write("eleventh.cfg", "[state]\nui_lists_version=11\n[misc]\nmenubar_tools_ui_list=" + tools + "\n")};
        EXPECT_EQ(tools == tools11 ? CtConst::MENUBAR_TOOLS_DEFAULT : tools, eleventh.menubarToolsUiList);
    }
    // of version 10. The list of the first ones had no OCR
    for (const char* image10 : {"img_cut,img_copy,img_del,separator,img_edit,img_save,separator,img_link_edit,img_link_dismiss,separator,img_ocr",
                                "img_cut,img_copy,img_del,separator,img_edit,img_save,separator,img_link_edit,img_link_dismiss"}) {
        const CtConfig tenth{write("tenth.cfg", std::string{"[state]\nui_lists_version=10\n[misc]\npopup_image_ui_list="} + image10 + "\n")};
        EXPECT_EQ(CtConst::POPUP_IMAGE_DEFAULT, tenth.popupImageUiList);
    }
    // of version 8
    const std::string tree8{
        "go_node_next,go_node_prev,separator,tree_add_node,tree_add_subnode,tree_dup_node,"
        "tree_dup_node_subnodes,tree_copy_node_subnodes,tree_paste_node_subnodes,"
        "separator,tree_node_prop,tree_node_toggle_ro,tree_node_link,tree_browse_tags,tree_parse_info,separator,"
        "{TreeProtectSubMenu,tree_node_protect,tree_node_change_password,tree_node_unprotect,separator,"
        "tree_lock_protected,},separator,nodes_all_expand,nodes_all_collapse,separator,{TreeMoveSubMenu,"
        "tree_node_up,tree_node_down,tree_node_left,tree_node_right,tree_node_new_father,},"
        "{TreeSortSubMenu,tree_sibl_sort_asc,tree_sibl_sort_desc,separator,tree_all_sort_asc,"
        "tree_all_sort_desc,},separator,tree_node_del"};
    const std::string view8{
        "toggle_show_tree,toggle_show_treelines,toggle_show_menubar,toggle_show_toolbar,"
        "toggle_show_statusbar,toggle_show_timeline_panel,separator,toggle_fullscreen,separator,"
        "toggle_focus_tree_text,separator,toolbar_icons_size_p,toolbar_icons_size_m"};
    const std::string nodes8{
        "tree_add_node,tree_add_subnode,tree_dup_node,tree_node_del,separator,"
        "tree_node_up,tree_node_down,tree_sibl_sort_asc,separator,"
        "tree_node_prop,tree_node_protect,tree_browse_tags"};
    const CtConfig eighth{write("eighth.cfg", "[state]\nui_lists_version=8\n[misc]\nmenubar_tree_ui_list=" + tree8 + "\nmenubar_view_ui_list=" + view8 +
                                              "\ntool_strip_nodes_ui_list=" + nodes8 + "\n")};
    EXPECT_EQ(CtConst::MENUBAR_TREE_DEFAULT, eighth.menubarTreeUiList);
    EXPECT_EQ(CtConst::MENUBAR_VIEW_DEFAULT, eighth.menubarViewUiList);
    EXPECT_EQ(CtConst::TOOL_STRIP_NODES_DEFAULT, eighth.toolStripNodesUiList);
    // of version 7
    const std::string format7 = str::replace(str::replace(std::string{CtConst::MENUBAR_FORMAT_DEFAULT}, "fmt_h4,", "fmt_h4,fmt_h5,fmt_h6,"), "case_up,", "case_up,case_tggl,");
    const CtConfig seventh{write("seventh.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=7\n[misc]\nmenubar_format_ui_list=" + format7 + "\n[colors]\nscalable_h1=1728;;;0;0;0\n")};
    EXPECT_EQ(CtConst::MENUBAR_FORMAT_DEFAULT, seventh.menubarFormatUiList);
    for (const char* id : {"fmt_h5", "fmt_h6", "case_tggl"}) EXPECT_EQ(std::string::npos, seventh.menubarFormatUiList.find(id));
    EXPECT_DOUBLE_EQ(1.728, seventh.scalableH1.scale); // a choice of the user, as this version has the new sizes
    // of version 6
    const std::string home6{
        "paste_rich,cut_rich,copy_rich,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,separator,fmt_color_fg,fmt_color_bg,"
        "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
        "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill"};
    const std::string format6 = str::replace(format7, "fmt_indent,fmt_unindent,separator,", "fmt_indent,fmt_unindent,separator,head_expand,head_collapse,separator,");
    const CtConfig sixth{write("sixth.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=6\n[misc]\ntool_strip_home_ui_list=" + home6 + "\nmenubar_format_ui_list=" + format6 +
                                            "\n[colors]\nscalable_h1=1728;;;0;0;0\nscalable_h2=1440;;;0;0;0\nscalable_h3=1200;#ff0000;;0;0;0\nscalable_h5=1100;;;0;0;0\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, sixth.toolStripHomeUiList);
    EXPECT_EQ(CtConst::MENUBAR_FORMAT_DEFAULT, sixth.menubarFormatUiList);
    EXPECT_DOUBLE_EQ(2.4, sixth.scalableH1.scale);
    EXPECT_DOUBLE_EQ(1.9, sixth.scalableH2.scale);
    EXPECT_DOUBLE_EQ(1.2, sixth.scalableH3.scale); // the user has changed it
    EXPECT_DOUBLE_EQ(1.15, sixth.scalableH5.scale);
    // of version 5
    const std::string insertMenu{
        "handle_image,handle_table,handle_latex,handle_embfile,handle_link,handle_anchor,insert_toc,"
        "insert_timestamp,insert_special_char,insert_emoji,insert_horiz_line,{ListSubMenu,"
        "handle_bull_list,handle_num_list,handle_todo_list,},new_drawing_canvas"};
    const CtConfig fifth{write("fifth.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=5\n[misc]\nmenubar_insert_ui_list=" + insertMenu + "\n")};
    EXPECT_EQ(CtConst::MENUBAR_INSERT_DEFAULT, fifth.menubarInsertUiList);
    // of version 4
    const std::string file4 = str::replace(file, "doc_path_clip,", "");
    const std::string edit4{
        "act_undo,act_redo,separator,cut_rich,copy_rich,paste_rich,separator,cut_plain,copy_plain,"
        "paste_plain,separator,{RowSubMenu,cut_row,copy_row,dup_row,mv_up_row,mv_down_row,del_row,},"
        "separator,{TableSubMenu,table_cut,table_copy,table_delete,table_column_add,table_column_cut,"
        "table_column_copy,table_column_paste,table_column_delete,table_column_left,table_column_right,"
        "table_column_increase_width,table_column_decrease_width,table_row_add,table_row_cut,"
        "table_row_copy,table_row_paste,table_row_delete,table_row_up,table_row_down,"
        "table_rows_sort_descending,table_rows_sort_ascending,table_export,table_edit_properties,},"
        "toggle_drawing_mode"};
    const std::string tree4{
        "go_node_next,go_node_prev,separator,tree_add_node,tree_add_subnode,tree_dup_node,"
        "tree_dup_node_subnodes,tree_copy_node_subnodes,tree_paste_node_subnodes,"
        "separator,tree_node_prop,tree_node_toggle_ro,tree_node_link,tree_browse_tags,separator,"
        "{TreeProtectSubMenu,tree_node_protect,tree_node_change_password,tree_node_unprotect,separator,"
        "tree_lock_protected,},separator,nodes_all_expand,nodes_all_collapse,separator,{TreeMoveSubMenu,"
        "tree_node_up,tree_node_down,tree_node_left,tree_node_right,tree_node_new_father,},"
        "{TreeSortSubMenu,tree_sibl_sort_asc,tree_sibl_sort_desc,separator,tree_all_sort_asc,"
        "tree_all_sort_desc,},separator,tree_node_del"};
    const auto f_menus = [&](const std::string& fileList, const std::string& treeList) {
        return CtConfig{write("fourth.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=4\n[misc]\nmenubar_file_ui_list=" + fileList +
                                            "\nmenubar_edit_ui_list=" + edit4 + "\nmenubar_tree_ui_list=" + treeList + "\n")};
    };
    for (const std::string& treeList : {tree4, str::replace(tree4, "tree_paste_node_subnodes,", "tree_paste_node_subnodes,tree_node_date_root,tree_node_date_sel,")}) {
        const CtConfig fourth = f_menus(file4, treeList);
        EXPECT_EQ(CtConst::MENUBAR_FILE_DEFAULT, fourth.menubarFileUiList);
        EXPECT_EQ(CtConst::MENUBAR_EDIT_DEFAULT, fourth.menubarEditUiList);
        EXPECT_EQ(CtConst::MENUBAR_TREE_DEFAULT, fourth.menubarTreeUiList);
    }
    // Tree Info is always in one of them
    EXPECT_EQ("tree_browse_tags,tree_parse_info,tree_node_del", f_menus(file4, "tree_browse_tags,tree_node_del").menubarTreeUiList);
    EXPECT_EQ("tree_browse_tags,tree_node_del", f_menus("tree_parse_info,quit_app", "tree_browse_tags,tree_node_del").menubarTreeUiList);
    // of version 3
    const std::string insert3{
        "handle_image,handle_table,handle_embfile,toggle_drawing_mode,separator,"
        "handle_link,handle_anchor,insert_toc,separator,handle_latex,insert_special_char,"
        "insert_timestamp,insert_horiz_line"};
    const CtConfig third{write("third.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=3\n[misc]\ntool_strip_insert_ui_list=" + insert3 + "\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_INSERT_DEFAULT, third.toolStripInsertUiList);
    // of version 2
    const std::string cell = str::replace(cell9, "paste_rich,paste_plain,", "paste_rich,");
    ASSERT_NE(cell, cell9);
    const CtConfig second{write("second.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=2\n[misc]\npopup_table_cell_ui_list=" + cell + "\n")};
    EXPECT_EQ(CtConst::POPUP_TABLE_CELL_DEFAULT, second.popupTableCellUiList);
    // a list that the user has changed stays
    const CtConfig own{write("own.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=1\n[misc]\ntool_strip_insert_ui_list=new_drawing_canvas,handle_image\n")};
    EXPECT_EQ("new_drawing_canvas,handle_image", own.toolStripInsertUiList);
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
