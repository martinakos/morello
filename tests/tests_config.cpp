/*
 * tests_config.cpp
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

// A new user has 5 minutes, and a number that is in the file stays
TEST_F(ConfigTest, TimeOfTheProtectedAreas)
{
    EXPECT_EQ(5, CtConfig{path("new.cfg")}.protectedAreaLockMinutes);
    const std::string file = write("old.cfg", "[misc]\nprotected_area_lock_val=1\n");
    CtConfig config{file};
    EXPECT_EQ(1, config.protectedAreaLockMinutes);
    EXPECT_TRUE(config.write_to_file(path("copy.cfg")));
    EXPECT_EQ(1, CtConfig{path("copy.cfg")}.protectedAreaLockMinutes);
}

TEST_F(ConfigTest, FileOfDocmodel)
{
    CtConfig config{write("config.cfg",
        "[state]\ndoc_0=" + path("a b.ctbx") + "\nexpcol_0=1,True_2,False\nnodep_0=2:1\ncurs_0=17\nvscr_0=300\nsearch_0=caf\xC3\xA9\nwin_size_w=1200\n"
        "colours_user=#ff0000:#00ff00\n"
        "[editor]\nrt_style_scheme=user-1\nauto_smart_quotes=false\n"
        "[fonts]\nrt_font=Sans 14\nrt_reset_font_size=11\ncode_font=Monospace 9\n"
        "[colors]\nstyle_1_text_fg=#010203\nstyle_1_text_bg=#fafbfc\n"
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
    EXPECT_EQ(CtTheme::LIGHT, config.theme);
    EXPECT_EQ("#010203", config.get_colour(CtThemeColour::PageText));
    EXPECT_EQ("#fafbfc", config.get_colour(CtThemeColour::PageBackground));
    EXPECT_EQ("<Control>s", config.customKbShortcuts.at("save"));
}

TEST_F(ConfigTest, DarkSchemeOfDocmodel)
{
    CtConfig config{write("config.cfg", "[editor]\nrt_style_scheme=cobalt-darkened\n")};
    EXPECT_EQ(CtTheme::DARK, config.theme);
    EXPECT_TRUE(config.themeOwnColours[1].empty());
}

// The File button takes the File, Tools and Help menus of the menu bar that there was, as the user had them
TEST_F(ConfigTest, TheMenusOfTheMenuBarGoToTheFileButton)
{
    const auto f_file = [this](const std::string& lists) { return CtConfig{write("menus.cfg", "[state]\nui_lists_version=18\n[misc]\n" + lists)}.toolStripFileUiList; };
    EXPECT_EQ(CtConst::TOOL_STRIP_FILE_DEFAULT, f_file(""));
    const std::string own = f_file("menubar_file_ui_list=ct_save,{Mine,act_undo,},quit_app\nmenubar_tools_ui_list=command_palette\n");
    EXPECT_EQ(0u, own.find("ct_save,{Mine,act_undo,},quit_app,separator,{ToolsMenu,command_palette,},{HelpMenu,ct_check_newer,")) << own;
    // from then on it is a list of its own
    CtConfig config{write("menus.cfg", "[state]\nui_lists_version=18\n[misc]\nmenubar_file_ui_list=ct_save\n")};
    config.toolStripFileUiList = "quit_app";
    ASSERT_TRUE(config.write_to_file(path("new.cfg")));
    EXPECT_EQ(std::string::npos, fs::file_get_contents(path("new.cfg")).find("menubar"));
    EXPECT_EQ("quit_app", CtConfig{path("new.cfg")}.toolStripFileUiList);
    // a file of before the tool strip
    const CtConfig old{write("old.cfg", "[state]\ntoolbar_visible=false\ntoolbar_icon_size=4\n[misc]\ntoolbar_ui_list=ct_save\n")};
    EXPECT_EQ(20, old.toolStripIconSize);
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, old.toolStripHomeUiList);
}

// The lists of version 18 did not have the menus of the buttons
TEST_F(ConfigTest, TheButtonsKeepTheirMenus)
{
    const CtConfig config{write("menus.cfg", "[state]\nui_lists_version=18\n[misc]\n"
        "tool_strip_home_ui_list=paste_rich,cut_rich,copy_rich,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,case_down,separator,fmt_color_fg,fmt_color_bg,"
        "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
        "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill,"
        "tree_node_toggle_wrap,separator,spellcheck_toggle\n"
        "tool_strip_nodes_ui_list=tree_add_node,tree_add_subnode,tree_dup_node,tree_node_del,separator,tree_node_up,tree_sibl_sort_asc,separator,"
        "tree_node_prop,tree_node_toggle_ro,tree_node_protect,tree_browse_tags\n"
        "tool_strip_view_ui_list=copy_rich,zoom_in\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, config.toolStripHomeUiList);
    EXPECT_EQ(CtConst::TOOL_STRIP_NODES_DEFAULT, config.toolStripNodesUiList);
    EXPECT_EQ("{copy_rich,copy_rich,copy_plain,},zoom_in", config.toolStripViewUiList);
    // now a button without a menu is what the user wants
    EXPECT_EQ("copy_rich,zoom_in", (CtConfig{write("now.cfg", "[state]\nui_lists_version=19\n[misc]\ntool_strip_view_ui_list=copy_rich,zoom_in\n")}.toolStripViewUiList));
}

// The page and the tree had their colours before there were themes: the ones that Morello came with become the ones of
// the theme, and the ones of the user stay
TEST_F(ConfigTest, ColoursOfBeforeTheThemes)
{
    const CtConfig light{write("light.cfg", "[colors]\nrt_def_fg=#000000\nrt_def_bg=#ffffff\nrt_sel_fg=#ffffff\nrt_sel_bg=#0088ff\n"
                                            "tt_def_fg=#0b0c0c\ntt_def_bg=#E0E0E0\ntt_sel_fg=#e0e0e0\ntt_sel_bg=#5294e2\n[misc]\nicon_set=cherrytree\n")};
    EXPECT_EQ(CtTheme::LIGHT, light.theme);
    EXPECT_TRUE(light.themeOwnColours[0].empty());
    EXPECT_TRUE(light.themeOwnColours[1].empty());
    for (const char* page : {"#001b33", "#1f1b1d"}) {
        const std::string text = std::string{"#001b33"} == page ? "#ffffff" : "#eee8ea";
        const CtConfig dark{write("dark.cfg", "[colors]\nrt_def_fg=" + text + "\nrt_def_bg=" + page + "\nrt_sel_fg=#ffffff\nrt_sel_bg=#0088ff\n"
                                              "tt_def_fg=#ffffff\ntt_def_bg=#001b33\ntt_sel_fg=#001b33\ntt_sel_bg=#5294e2\n")};
        EXPECT_EQ(CtTheme::DARK, dark.theme) << page;
        EXPECT_TRUE(dark.themeOwnColours[0].empty()) << page;
        EXPECT_TRUE(dark.themeOwnColours[1].empty()) << page;
    }
    const CtConfig own{write("own.cfg", "[colors]\nrt_def_fg=#ffffff\nrt_def_bg=#001b34\nrt_sel_fg=#ffffff\nrt_sel_bg=#0088ff\n"
                                        "tt_def_fg=#0b0c0c\ntt_def_bg=#e0e0e0\ntt_sel_fg=#e0e0e0\ntt_sel_bg=#123456\n")};
    EXPECT_TRUE(own.is_dark());
    EXPECT_EQ("#001b34", own.get_colour(CtThemeColour::PageBackground));
    EXPECT_EQ("#e0e0e0", own.get_colour(CtThemeColour::TreeBackground));
    EXPECT_EQ("#123456", own.get_colour(CtThemeColour::TreeSelectedBackground));
    // the other theme has none of them
    EXPECT_EQ("#ffffff", own.get_colour(CtThemeColour::PageBackground, false/*isDark*/));
    // a new user: the program takes the theme of the desktop when it starts
    EXPECT_TRUE(CtConfig{path("missing.cfg")}.theme.empty());
}

// config.cfg has a line for each colour, as a comment until the user writes another one
TEST_F(ConfigTest, ColoursOfTheUserInTheFile)
{
    CtConfig config{path("missing.cfg")};
    config.set_dark(true);
    ASSERT_TRUE(config.write_to_file(path("one.cfg")));
    std::string data = fs::file_get_contents(path("one.cfg"));
    for (const CtTheme::Entry& entry : CtTheme::entries()) {
        EXPECT_NE(std::string::npos, data.find(std::string{"\n#"} + entry.key + "=" + entry.light + "\n")) << entry.key;
        EXPECT_NE(std::string::npos, data.find(std::string{"\n#"} + entry.key + "=" + entry.dark + "\n")) << entry.key;
    }
    EXPECT_TRUE(CtConfig{path("one.cfg")}.themeOwnColours[1].empty());

    const auto f_write = [&data](const std::string& line, const std::string& now) {
        const size_t pos = data.find(line);
        ASSERT_NE(std::string::npos, pos) << line;
        data.replace(pos, line.size(), now);
    };
    f_write(std::string{"#accent="} + CtTheme::entry(CtThemeColour::Accent).dark, "accent=#00ff00");
    f_write(std::string{"#line="} + CtTheme::entry(CtThemeColour::Line).dark, "line=no colour");
    CtConfig own{write("own.cfg", data)};
    EXPECT_EQ("#00ff00", own.get_colour(CtThemeColour::Accent));
    EXPECT_EQ(CtTheme::entry(CtThemeColour::Accent).light, own.get_colour(CtThemeColour::Accent, false/*isDark*/));
    EXPECT_EQ(CtTheme::entry(CtThemeColour::Line).dark, own.get_colour(CtThemeColour::Line));
    // what the user wrote stays in the file, also with a mistake
    ASSERT_TRUE(own.write_to_file(path("two.cfg")));
    const auto f_themes = [](const std::string& text) { return text.substr(text.find("[theme]")); };
    EXPECT_EQ(f_themes(data), f_themes(fs::file_get_contents(path("two.cfg"))));
}

// The colours of a document are for a light page
TEST_F(ConfigTest, ColoursOfADocumentInTheDarkTheme)
{
    CtConfig config{path("missing.cfg")};
    EXPECT_EQ("#ffff00", config.shown_surface("#ffff00"));
    EXPECT_EQ("#000080", config.shown_ink("#000080"));
    config.set_dark(true);
    const CtColor text{config.get_colour(CtThemeColour::PageText)}, page{config.get_colour(CtThemeColour::PageBackground)};
    EXPECT_EQ(config.get_colour(CtThemeColour::PageText), config.shown_ink("#000000"));
    EXPECT_EQ(config.get_colour(CtThemeColour::PageBackground), config.shown_surface("#ffffff"));
    EXPECT_EQ("", config.shown_ink(""));
    EXPECT_EQ("", config.shown_surface(""));
    for (const char* colour : {"#ffff00", "#ffffff", "#8ff0a4", "#ffc0cb", "#dce8f7", "#1a5fb4", "#808080", "#000000", "#ff0000"}) {
        const std::string surface = config.shown_surface(colour);
        EXPECT_GE(CtRgbUtil::get_contrast_ratio(text, CtColor{surface}), 4.5) << colour << surface;
        for (const char* ink : {"#000000", "#c00000", "#000080", "#ffffff", "#006400", "#5e5c64"}) {
            const std::string shown = config.shown_ink(ink, surface);
            EXPECT_GE(CtRgbUtil::get_contrast_ratio(CtColor{shown}, CtColor{surface}), 4.4) << ink << shown << " on " << surface;
        }
    }
    // red stays red, and what can be read stays as it is
    const CtColor red{config.shown_ink("#8b0000")};
    EXPECT_GT(red.get_red(), red.get_green() + 0.2);
    EXPECT_GT(red.get_red(), red.get_blue() + 0.2);
    EXPECT_GE(CtRgbUtil::get_contrast_ratio(red, page), 4.4);
    EXPECT_EQ("#ffa500", config.shown_ink("#ffa500"));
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
    EXPECT_EQ(str::replace(home, "paste_rich,cut_rich,copy_rich,", "{paste_rich,paste_rich,paste_plain,},{cut_rich,cut_rich,cut_plain,},{copy_rich,copy_rich,copy_plain,},"), again.toolStripHomeUiList);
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
    EXPECT_EQ(CtConst::TOOL_STRIP_FILE_DEFAULT, before.toolStripFileUiList);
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
    // of version 19
    const auto f_view = [&](const std::string& list) {
        return CtConfig{write("view.cfg", "[state]\nui_lists_version=19\n[misc]\ntool_strip_view_ui_list=" + list + "\n")}.toolStripViewUiList;
    };
    EXPECT_EQ(CtConst::TOOL_STRIP_VIEW_DEFAULT, f_view("toggle_show_tree,toggle_show_treelines,toggle_show_timeline_panel,toggle_show_statusbar,separator,"
        "zoom_in,zoom_out,zoom_reset,separator,toggle_fullscreen"));
    EXPECT_EQ("toggle_show_tree,zoom_in", f_view("toggle_show_tree,zoom_in"));
    // of version 17
    const auto f_popup = [&](const std::string& version, const std::string& list) {
        return CtConfig{write("popup.cfg", "[state]\nui_lists_version=" + version + "\n[misc]\npopup_text_ui_list=" + list + "\n")}.popupTextUiList;
    };
    EXPECT_EQ(std::string::npos, std::string{CtConst::POPUP_TEXT_DEFAULT}.find("fmt_highlight_code"));
    const std::string text17{"separator,cut_rich,copy_rich,paste_rich,paste_plain,separator,fmt_highlight_code"};
    EXPECT_EQ(CtConst::POPUP_TEXT_DEFAULT, f_popup("17", text17));
    EXPECT_EQ(text17, f_popup("18", text17)); // added again by the user
    EXPECT_EQ("cut_rich,paste_plain", f_popup("17", "cut_rich,paste_plain"));
    // of version 9
    const std::string cell9{
        "separator,cut_rich,copy_rich,paste_rich,paste_plain,separator,table_cut,table_copy,table_delete,separator,"
        "{ColumnSubMenu,table_column_add,table_column_cut,table_column_copy,table_column_paste,"
        "table_column_delete,separator,table_column_left,table_column_right,separator,"
        "table_column_increase_width,table_column_decrease_width,},{TableRowSubMenu,table_row_add,"
        "table_row_cut,table_row_copy,table_row_paste,table_row_delete,separator,table_row_up,"
        "table_row_down,separator,table_rows_sort_ascending,table_rows_sort_descending,},separator,"
        "table_edit_properties,table_export"};
    const CtConfig ninth{write("ninth.cfg", "[state]\nui_lists_version=9\n[misc]\npopup_table_cell_ui_list=" + cell9 + "\n")};
    EXPECT_EQ(CtConst::POPUP_TABLE_CELL_DEFAULT, ninth.popupTableCellUiList);
    // of version 15
    const CtConfig fifteenth{write("fifteenth.cfg", "[state]\nui_lists_version=15\n[misc]\n"
        "tool_strip_home_ui_list=paste_rich,cut_rich,copy_rich,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,separator,fmt_color_fg,fmt_color_bg,"
        "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
        "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill,"
        "tree_node_toggle_wrap,separator,spellcheck_toggle\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, fifteenth.toolStripHomeUiList);
    // of version 14
    const CtConfig fourteenth{write("fourteenth.cfg", "[state]\nui_lists_version=14\n[misc]\n"
        "tool_strip_nodes_ui_list=tree_add_node,tree_add_subnode,tree_dup_node,tree_node_del,separator,"
        "tree_node_up,tree_node_down,tree_sibl_sort_asc,separator,"
        "tree_node_prop,tree_node_toggle_ro,tree_node_protect,tree_browse_tags\n"
        "tool_strip_view_ui_list=toggle_show_tree,toggle_show_timeline_panel,toggle_show_statusbar,toggle_show_menubar,separator,"
        "zoom_in,zoom_out,zoom_reset,separator,toggle_fullscreen\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_NODES_DEFAULT, fourteenth.toolStripNodesUiList);
    EXPECT_EQ(CtConst::TOOL_STRIP_VIEW_DEFAULT, fourteenth.toolStripViewUiList);
    // of version 13
    const CtConfig thirteenth{write("thirteenth.cfg", "[state]\nui_lists_version=13\n[misc]\n"
        "tool_strip_home_ui_list=paste_rich,cut_rich,copy_rich,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,separator,fmt_color_fg,fmt_color_bg,"
        "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
        "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill,separator,spellcheck_toggle\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, thirteenth.toolStripHomeUiList);
    // of version 12
    const CtConfig twelfth{write("twelfth.cfg", "[state]\nui_lists_version=12\n[misc]\nmenubar_tools_ui_list=command_palette,toggle_agent_access,separator,ocr_all_images,reocr_all_images\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_FILE_DEFAULT, twelfth.toolStripFileUiList);
    // of version 11. What the user has changed stays
    const std::string tools11{"spellcheck_toggle,separator,command_palette,toggle_agent_access,separator,ocr_all_images,reocr_all_images,separator,toggle_show_timeline_panel"};
    for (const std::string& tools : {tools11, tools11 + ",separator,act_undo"}) {
        const CtConfig eleventh{write("eleventh.cfg", "[state]\nui_lists_version=11\n[misc]\nmenubar_tools_ui_list=" + tools + "\n")};
        if (tools == tools11) { EXPECT_EQ(CtConst::TOOL_STRIP_FILE_DEFAULT, eleventh.toolStripFileUiList); }
        else { EXPECT_NE(std::string::npos, eleventh.toolStripFileUiList.find("{ToolsMenu," + tools + ",}")); }
    }
    // of version 10. The list of the first ones had no OCR
    for (const char* image10 : {"img_cut,img_copy,img_del,separator,img_edit,img_save,separator,img_link_edit,img_link_dismiss,separator,img_ocr",
                                "img_cut,img_copy,img_del,separator,img_edit,img_save,separator,img_link_edit,img_link_dismiss"}) {
        const CtConfig tenth{write("tenth.cfg", std::string{"[state]\nui_lists_version=10\n[misc]\npopup_image_ui_list="} + image10 + "\n")};
        EXPECT_EQ(CtConst::POPUP_IMAGE_DEFAULT, tenth.popupImageUiList);
    }
    // of version 8
    const std::string nodes8{
        "tree_add_node,tree_add_subnode,tree_dup_node,tree_node_del,separator,"
        "tree_node_up,tree_node_down,tree_sibl_sort_asc,separator,"
        "tree_node_prop,tree_node_protect,tree_browse_tags"};
    const CtConfig eighth{write("eighth.cfg", "[state]\nui_lists_version=8\n[misc]\ntool_strip_nodes_ui_list=" + nodes8 + "\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_NODES_DEFAULT, eighth.toolStripNodesUiList);
    // of version 7
    const CtConfig seventh{write("seventh.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=7\n[colors]\nscalable_h1=1728;;;0;0;0\n")};
    EXPECT_DOUBLE_EQ(1.728, seventh.scalableH1.scale); // a choice of the user, as this version has the new sizes
    // of version 6
    const std::string home6{
        "paste_rich,cut_rich,copy_rich,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
        "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,separator,fmt_color_fg,fmt_color_bg,"
        "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
        "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill"};
    const CtConfig sixth{write("sixth.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=6\n[misc]\ntool_strip_home_ui_list=" + home6 +
                                            "\n[colors]\nscalable_h1=1728;;;0;0;0\nscalable_h2=1440;;;0;0;0\nscalable_h3=1200;#ff0000;;0;0;0\nscalable_h5=1100;;;0;0;0\n")};
    EXPECT_EQ(CtConst::TOOL_STRIP_HOME_DEFAULT, sixth.toolStripHomeUiList);
    EXPECT_DOUBLE_EQ(2.4, sixth.scalableH1.scale);
    EXPECT_DOUBLE_EQ(1.9, sixth.scalableH2.scale);
    EXPECT_DOUBLE_EQ(1.2, sixth.scalableH3.scale); // the user has changed it
    EXPECT_DOUBLE_EQ(1.15, sixth.scalableH5.scale);
    // of version 4
    const std::string file4 = str::replace(file, "doc_path_clip,", "");
    const auto f_file = [&](const std::string& list) {
        return CtConfig{write("fourth.cfg", "[state]\ntool_strip_visible=true\nui_lists_version=4\n[misc]\nmenubar_file_ui_list=" + list + "\n")}.toolStripFileUiList;
    };
    EXPECT_EQ(CtConst::TOOL_STRIP_FILE_DEFAULT, f_file(file4));
    EXPECT_EQ(0u, f_file("tree_parse_info,quit_app").find("tree_parse_info,quit_app,separator,{ToolsMenu,"));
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
    config.rescuedDocs[write("one_rescued_1.ctbx", "")] = document;
    config.rescuedDocs[path("gone_rescued_2.ctbx")] = document;
    config.rescuedDocs[write("two_rescued_3.ctbx", "")] = path("two.ctbx");
    config.rescuedDocs[write("without_rescued_4.ctbx", "")] = "";
    config.rescuedUntold = {path("gone_rescued_2.ctbx"), path("two_rescued_3.ctbx"), path("without_rescued_4.ctbx")};
    config.latestReplaces.push_back(CtString{" spaces "});
    config.set_dark(true);
    config.themeOwnColours[1]["page_background"] = "#123456";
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
    EXPECT_EQ((std::map<std::string, std::string>{{path("one_rescued_1.ctbx"), document}, {path("two_rescued_3.ctbx"), path("two.ctbx")},
                                                  {path("without_rescued_4.ctbx"), ""}}), again.rescuedDocs);
    EXPECT_EQ((std::set<std::string>{path("two_rescued_3.ctbx"), path("without_rescued_4.ctbx")}), again.rescuedUntold);
    EXPECT_EQ(" spaces ", again.latestReplaces.front().raw());
    EXPECT_TRUE(again.is_dark());
    EXPECT_EQ("#123456", again.get_colour(CtThemeColour::PageBackground));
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
