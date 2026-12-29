/*
 * ct_config.cc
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
#include "ct_logging.h"
#include <array>
#include <ctime>

namespace {

void read_value(const CtKeyFile& f, const char* group, const char* key, std::string& r) { if (auto v = f.get_string(group, key)) r = *v; }
void read_value(const CtKeyFile& f, const char* group, const char* key, CtString& r) { if (auto v = f.get_string(group, key)) r = *v; }
void read_value(const CtKeyFile& f, const char* group, const char* key, bool& r) { if (auto v = f.get_boolean(group, key)) r = *v; }
void read_value(const CtKeyFile& f, const char* group, const char* key, int& r) { if (auto v = f.get_integer(group, key)) r = *v; }
void read_value(const CtKeyFile& f, const char* group, const char* key, CtStringSplittable& r) { if (auto v = f.get_string(group, key)) r = CtStringSplittable{*v}; }
void read_value(const CtKeyFile& f, const char* group, const char* key, CtScalableTag& r)
{
    if (auto v = f.get_string(group, key)) {
        try { r.deserialise(v->c_str(), r.serialise().c_str()); }
        catch (std::exception&) { ctlog::warn("unexpected {}/{} = {}", group, key, *v); }
    }
}

void write_value(CtKeyFile& f, const char* group, const char* key, const std::string& v) { f.set_string(group, key, v); }
void write_value(CtKeyFile& f, const char* group, const char* key, const CtString& v) { f.set_string(group, key, v.raw()); }
void write_value(CtKeyFile& f, const char* group, const char* key, const bool& v) { f.set_boolean(group, key, v); }
void write_value(CtKeyFile& f, const char* group, const char* key, const int& v) { f.set_integer(group, key, v); }
void write_value(CtKeyFile& f, const char* group, const char* key, const CtStringSplittable& v) { f.set_string(group, key, v.item().raw()); }
void write_value(CtKeyFile& f, const char* group, const char* key, const CtScalableTag& v) { f.set_string(group, key, v.serialise()); }

// Absolute and without "..", links are kept
std::string clean_path(const std::string& filepath) { return filepath.empty() ? filepath : fs::canonical(filepath, false/*resolveSymlink*/).string(); }

std::string numbered(const char* prefix, const int i) { return prefix + std::to_string(i); }

} // namespace

template<class Visitor> void CtConfig::_for_each_state(Visitor&& visit)
{
    const char* g = "state";
    visit(g, "win_is_maximized", winIsMaximised);
    visit(g, "win_position_x", winRect[0]);
    visit(g, "win_position_y", winRect[1]);
    visit(g, "win_size_w", winRect[2]);
    visit(g, "win_size_h", winRect[3]);
    visit(g, "hpaned_right_pos", hpanedRightPos);
    visit(g, "timeline_panel_visible", timelinePanelVisible);
    visit(g, "timeline_use_day", timelineUseDay);
    visit(g, "timeline_last_open_date", timelineLastOpenDate);
    visit(g, "agent_access_enabled", agentAccessEnabled);
    visit(g, "pick_dir_import", pickDirImport);
    visit(g, "pick_dir_export", pickDirExport);
    visit(g, "pick_dir_file", pickDirFile);
    visit(g, "pick_dir_img", pickDirImg);
    visit(g, "pick_dir_csv", pickDirCsv);
}

template<class Visitor> void CtConfig::_for_each_preference(Visitor&& visit)
{
    const char* g = "state";
    visit(g, "ui_lists_version", uiListsVersion);
    visit(g, "tool_strip_page_visible", toolStripPageVisible);
    visit(g, "statusbar_visible", statusbarVisible);
    visit(g, "tree_lines_visible", treeLinesVisible);
    visit(g, "hpaned_pos", hpanedPos);
    visit(g, "tree_visible", treeVisible);
    visit(g, "menubar_visible", menubarVisible);
    visit(g, "link_type", linkType);
    visit(g, "timeline_enabled", timelineEnabled);
    visit(g, "timeline_max_use_days", timelineMaxUseDays);
    visit(g, "timeline_replay_cycles", timelineReplayCycles);
    visit(g, "timeline_highlight_color", timelineHighlightColor);
    visit(g, "timeline_show_icons", timelineShowIcons);
    visit(g, "timeline_show_visits", timelineShowVisits);
    visit(g, "agent_confirm_deletions", agentConfirmDeletions);
    visit(g, "tool_strip_icon_size", toolStripIconSize);
    visit(g, "search_multi_words", multipleWordsSearchType);
    visit(g, "fg", currColour_fg);
    visit(g, "bg", currColour_bg);
    visit(g, "nn", currColour_nn);
    visit(g, "code_languages_used", codeLanguagesUsed);

    g = "tree";
    visit(g, "nodes_icons", nodesIcons);
    visit(g, "default_icon_text", defaultIconText);
    visit(g, "last_icon_sel", lastIconSel);

    g = "editor";
    visit(g, "enable_spell_check", enableSpellCheck);
    visit(g, "spell_check_lang", spellCheckLang);
    visit(g, "latex_size_dpi", latexSizeDpi);
    visit(g, "embfile_max_size", embfileMaxSize);
    visit(g, "image_size_unit_pixels", imageSizeUnitPixels);
    visit(g, "auto_smart_quotes", autoSmartQuotes);
    visit(g, "enable_symbol_autoreplace", enableSymbolAutoreplace);
    visit(g, "special_chars", specialChars);
    visit(g, "last_special_char", lastSpecialChar);
    visit(g, "latest_tag_prop", latestTagProp);
    visit(g, "latest_tag_val", latestTagVal);
    visit(g, "timestamp_format", timestampFormat);
    visit(g, "links_relative", linksRelative);
    visit(g, "new_node_line_wrap", newNodeLineWrap);
    visit(g, "triple_click_paragraph", tripleClickParagraph);

    g = "table";
    visit(g, "table_rows", tableRows);
    visit(g, "table_columns", tableColumns);
    visit(g, "table_col_width", tableColWidthDefault);
    visit(g, "table_row_height", tableRowHeightDefault);

    g = "fonts";
    visit(g, "rt_font", rtFont);
    visit(g, "tree_font", treeFont);
    visit(g, "rt_reset_font_size", rtResetFontSize);
    visit(g, "ms_reset_font_size", msResetFontSize);

    g = "colors";
    visit(g, "rt_def_fg", rtDefFg);
    visit(g, "rt_def_bg", rtDefBg);
    visit(g, "rt_sel_fg", rtSelFg);
    visit(g, "rt_sel_bg", rtSelBg);
    visit(g, "tt_def_fg", ttDefFg);
    visit(g, "tt_def_bg", ttDefBg);
    visit(g, "tt_sel_fg", ttSelFg);
    visit(g, "tt_sel_bg", ttSelBg);
    visit(g, "scalable_h1", scalableH1);
    visit(g, "scalable_h2", scalableH2);
    visit(g, "scalable_h3", scalableH3);
    visit(g, "scalable_h4", scalableH4);
    visit(g, "scalable_h5", scalableH5);
    visit(g, "scalable_h6", scalableH6);
    visit(g, "scalable_small", scalableSmall);
    visit(g, "monospace_fg", monospaceFg);
    visit(g, "monospace_bg", monospaceBg);
    visit(g, "ms_dedic_font", msDedicatedFont);
    visit(g, "monospace_font", monospaceFont);

    g = "misc";
    visit(g, "tool_strip_home_ui_list", toolStripHomeUiList);
    visit(g, "tool_strip_insert_ui_list", toolStripInsertUiList);
    visit(g, "tool_strip_nodes_ui_list", toolStripNodesUiList);
    visit(g, "tool_strip_view_ui_list", toolStripViewUiList);
    visit(g, "menubar_top_level_order", menubarTopLevelOrder);
    visit(g, "menubar_file_ui_list", menubarFileUiList);
    visit(g, "menubar_edit_ui_list", menubarEditUiList);
    visit(g, "menubar_insert_ui_list", menubarInsertUiList);
    visit(g, "menubar_format_ui_list", menubarFormatUiList);
    visit(g, "menubar_tools_ui_list", menubarToolsUiList);
    visit(g, "menubar_tree_ui_list", menubarTreeUiList);
    visit(g, "menubar_search_ui_list", menubarSearchUiList);
    visit(g, "menubar_view_ui_list", menubarViewUiList);
    visit(g, "menubar_help_ui_list", menubarHelpUiList);
    visit(g, "popup_text_ui_list", popupTextUiList);
    visit(g, "popup_image_ui_list", popupImageUiList);
    visit(g, "popup_latex_ui_list", popupLatexUiList);
    visit(g, "popup_anchor_ui_list", popupAnchorUiList);
    visit(g, "popup_embfile_ui_list", popupEmbfileUiList);
    visit(g, "popup_link_ui_list", popupLinkUiList);
    visit(g, "popup_table_cell_ui_list", popupTableCellUiList);
    visit(g, "popup_node_ui_list", popupNodeUiList);
    visit(g, "autosave_on", autosaveOn);
    visit(g, "autosave_val", autosaveMinutes);
    visit(g, "protected_area_lock_val", protectedAreaLockMinutes);
    visit(g, "reload_doc_last", reloadDocLast);
    visit(g, "recent_docs", rememberRecentDocs);
    visit(g, "backup_copy", backupCopy);
    visit(g, "backup_num", backupNum);
    visit(g, "enable_custom_backup_dir", customBackupDirOn);
    visit(g, "custom_backup_dir", customBackupDir);
    visit(g, "icon_set", iconSet);
}

/* This is the core instance which is unique and lives with the app */
/*static*/ const CtConfig& CtConfig::defaults()
{
    static const CtConfig config{std::string{}};
    return config;
}

CtConfig::CtConfig()
 : _configFilepath{fs::get_cherrytree_config_filepath()}
 , _configFilepathTmp{_configFilepath.string() + ".tmp"}
{
    _initLoadFromFileOk = _load_from_file();
}

/* This is a temporary instance (used for e.g. import) */
CtConfig::CtConfig(const std::string filepath)
 : _configFilepath{filepath}
{
    _initLoadFromFileOk = _load_from_file();
}

/*static*/CtConfig* CtConfig::_pCtConfig{nullptr};
/*static*/std::mutex CtConfig::_getInstanceMutex;

/*static*/CtConfig* CtConfig::GetCtConfig()
{
    std::lock_guard<std::mutex> lock(_getInstanceMutex);
    if (not _pCtConfig) _pCtConfig = new CtConfig{};
    return _pCtConfig;
}

/*static*/CtColor CtConfig::_color_or(const std::string& value, const char* fallback)
{
    CtColor color;
    if (not color.set(value)) color.set(fallback);
    return color;
}

void CtConfig::move_from_tmp()
{
    if (not _configFilepathTmp.string().empty() and fs::exists(_configFilepathTmp)) {
        if (not fs::move_file(_configFilepathTmp, _configFilepath)) {
            ctlog::error("{} -> {}", _configFilepathTmp.string(), _configFilepath.string());
        }
    }
}

bool CtConfig::_load_from_file()
{
    move_from_tmp();
    CtKeyFile keyFile;
    if (not keyFile.load_from_file(_configFilepath.string())) {
        if (not _configFilepath.empty()) ctlog::warn("{} missing", _configFilepath.string());
        return false;
    }
    _read_state(keyFile);
    _read_preferences(keyFile);

    // Increment use-day counter if today is a new calendar day
    const std::time_t now = std::time(nullptr);
    char dateBuf[11];
    std::strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d", std::localtime(&now));
    if (dateBuf != timelineLastOpenDate) {
        timelineUseDay++;
        timelineLastOpenDate = dateBuf;
    }
    // Always start at 100% zoom: restore each font to its reset (default) size
    if (rtResetFontSize > 0) rtFont = CtFontUtil::get_font_str(CtFontUtil::get_font_family(rtFont), rtResetFontSize);
    if (msResetFontSize > 0) monospaceFont = CtFontUtil::get_font_str(CtFontUtil::get_font_family(monospaceFont), msResetFontSize);
    ctlog::debug("{} parsed", _configFilepath.string());
    return true;
}

bool CtConfig::write_to_file(const std::string filepath/*= ""*/)
{
    CtKeyFile keyFile;
    _write_state(keyFile);
    _write_preferences(keyFile);
    return keyFile.save_to_file(filepath.empty() ? _configFilepathTmp.string() : filepath);
}

void CtConfig::import_preferences(const CtConfig& other)
{
    CtKeyFile keyFile;
    CtConfig copy{other};
    copy._write_preferences(keyFile);
    _read_preferences(keyFile);
}

void CtConfig::_write_state(CtKeyFile& keyFile)
{
    const char* g = "state";
    if (rememberRecentDocs or reloadDocLast) {
        int i{0};
        for (const fs::path& filepath : recentDocsFilepaths) {
            keyFile.set_string(g, numbered("doc_", i), filepath.string());
            const auto mapIt = recentDocsRestore.find(filepath.string());
            if (mapIt != recentDocsRestore.end()) {
                keyFile.set_string(g, numbered("expcol_", i), mapIt->second.exp_coll_str);
                keyFile.set_string(g, numbered("nodep_", i), mapIt->second.node_path);
                keyFile.set_integer(g, numbered("curs_", i), mapIt->second.cursor_pos.value);
                keyFile.set_integer(g, numbered("vscr_", i), mapIt->second.v_adj_val);
            }
            if (not rememberRecentDocs) break;
            ++i;
        }
    }
    int i{0};
    for (const CtString& pattern : latestSearches) keyFile.set_string(g, numbered("search_", i++), pattern.raw());
    i = 0;
    for (const CtString& pattern : latestReplaces) keyFile.set_string(g, numbered("replace_", i++), pattern.raw());
    _for_each_state([&](const char* group, const char* key, auto& member) { write_value(keyFile, group, key, member); });
}

void CtConfig::_read_state(const CtKeyFile& keyFile)
{
    const char* g = "state";
    for (int i = 0; i < recentDocsFilepaths.maxSize; ++i) {
        const auto doc = keyFile.get_string(g, numbered("doc_", i));
        if (not doc) break;
        const std::string filepath = clean_path(*doc);
        recentDocsFilepaths.push_back(filepath);
        if (const auto nodePath = keyFile.get_string(g, numbered("nodep_", i))) {
            CtRecentDocRestore recentDocRestore;
            recentDocRestore.node_path = *nodePath;
            recentDocRestore.exp_coll_str = keyFile.get_string(g, numbered("expcol_", i)).value_or("");
            recentDocRestore.cursor_pos = CtFileOffset{keyFile.get_integer(g, numbered("curs_", i)).value_or(0)};
            recentDocRestore.v_adj_val = keyFile.get_integer(g, numbered("vscr_", i)).value_or(0);
            recentDocsRestore[filepath] = recentDocRestore;
        }
    }
    for (int i = 0; i < latestSearches.maxSize; ++i) {
        const auto pattern = keyFile.get_string(g, numbered("search_", i));
        if (not pattern) break;
        latestSearches.push_back(*pattern);
    }
    for (int i = 0; i < latestReplaces.maxSize; ++i) {
        const auto pattern = keyFile.get_string(g, numbered("replace_", i));
        if (not pattern) break;
        latestReplaces.push_back(*pattern);
    }
    _for_each_state([&](const char* group, const char* key, auto& member) { read_value(keyFile, group, key, member); });
    for (std::string* pDir : {&pickDirImport, &pickDirExport, &pickDirFile, &pickDirImg, &pickDirCsv}) {
        *pDir = clean_path(*pDir);
    }
}

void CtConfig::_write_preferences(CtKeyFile& keyFile)
{
    _for_each_preference([&](const char* group, const char* key, auto& member) { write_value(keyFile, group, key, member); });
    if (not coloursUserPalette.empty()) {
        std::string colours;
        for (const CtColor& colour : coloursUserPalette) {
            if (not colours.empty()) colours += ":";
            colours += CtRgbUtil::rgb_to_string_24(colour);
        }
        keyFile.set_string("state", "colours_user", colours);
    }
    for (const auto& [action, shortcut] : customKbShortcuts) keyFile.set_value("keyboard", action, shortcut);
}

void CtConfig::_read_preferences(const CtKeyFile& keyFile)
{
    if (not keyFile.has_key("colors", "rt_def_bg")) _read_docmodel_colours(keyFile);
    _for_each_preference([&](const char* group, const char* key, auto& member) { read_value(keyFile, group, key, member); });
    // the first files with a tool strip said if it was shown
    if (not keyFile.has_key("state", "ui_lists_version") and not keyFile.has_key("state", "tool_strip_visible")) _update_old_settings();
    for (const std::string& colour : str::split(keyFile.get_string("state", "colours_user").value_or(""), ":")) {
        if (not colour.empty()) coloursUserPalette.move_or_push_back(CtColor{colour});
    }
    for (const std::string& action : keyFile.get_keys("keyboard")) {
        customKbShortcuts[action] = keyFile.get_value("keyboard", action).value_or("");
    }
    const int listsVersion = keyFile.has_key("state", "ui_lists_version") ? uiListsVersion : 0;
    _update_old_ui_lists(listsVersion);
    uiListsVersion = UI_LISTS_VERSION;
    // the entries that a file of cherrytree-docmodel does not have
    ensure_ui_list_has_group(menubarTreeUiList, "tree_browse_tags", "tree_browse_tags,", "tree_node_link,");
    // it has left the menu of the files
    if (listsVersion < 5 and std::string::npos == menubarFileUiList.find("tree_parse_info")) {
        ensure_ui_list_has_group(menubarTreeUiList, "tree_parse_info", "tree_parse_info,", "tree_browse_tags,");
    }
    ensure_ui_list_has_group(menubarFormatUiList, "fmt_highlight_code", "fmt_highlight_code,", "fmt_rm,");
    ensure_ui_list_has_group(popupTextUiList, "fmt_highlight_code", "separator,fmt_highlight_code,", "paste_plain,");
}

// The lists that the program came with before become the ones of now. This is done once, because the user may add again
// what has left them. The lists that the user has changed stay as they are
void CtConfig::_update_old_ui_lists(const int version)
{
    if (version >= UI_LISTS_VERSION) return;
    const auto f_update = [](std::string& uiList, const char* now, const std::vector<std::string>& before) {
        if (vec::exists(before, uiList)) uiList = now;
    };
    // Version 13
    const std::string home13 = str::replace(std::string{CtConst::TOOL_STRIP_HOME_DEFAULT}, "tree_node_toggle_wrap,", "");
    f_update(toolStripHomeUiList, CtConst::TOOL_STRIP_HOME_DEFAULT, {home13});
    if (version >= 13) return;

    // Version 12
    const std::string tools12 = str::replace(std::string{CtConst::MENUBAR_TOOLS_DEFAULT}, "reocr_all_images", "ocr_all_images,reocr_all_images");
    f_update(menubarToolsUiList, CtConst::MENUBAR_TOOLS_DEFAULT, {tools12});
    if (version >= 12) return;

    // Version 11
    f_update(menubarToolsUiList, CtConst::MENUBAR_TOOLS_DEFAULT, {"spellcheck_toggle,separator," + tools12 + ",separator,toggle_show_timeline_panel"});
    if (version >= 11) return;

    // Version 10
    const std::string image10 = str::replace(std::string{CtConst::POPUP_IMAGE_DEFAULT}, "img_crop", "img_edit");
    f_update(popupImageUiList, CtConst::POPUP_IMAGE_DEFAULT, {image10, str::replace(image10, ",separator,img_ocr", "")});
    if (version >= 10) return;

    // Version 9
    const std::string search9 = str::replace(str::replace(std::string{CtConst::MENUBAR_SEARCH_DEFAULT},
        "find_in_allnodes,", "find_in_allnodes,find_iter_fw,find_iter_bw,"), "replace_in_allnodes,", "replace_in_allnodes,replace_iter_fw,");
    f_update(menubarSearchUiList, CtConst::MENUBAR_SEARCH_DEFAULT, {search9});
    const std::string cell9 = str::replace(std::string{CtConst::POPUP_TABLE_CELL_DEFAULT}, "table_export", "table_edit_properties,table_export");
    f_update(popupTableCellUiList, CtConst::POPUP_TABLE_CELL_DEFAULT, {cell9});
    if (version >= 9) return;

    // Version 8
    const std::string tree8 = "go_node_next,go_node_prev,separator," + str::replace(std::string{CtConst::MENUBAR_TREE_DEFAULT},
        "tree_lock_protected,},separator,", "tree_lock_protected,},separator,nodes_all_expand,nodes_all_collapse,separator,");
    f_update(menubarTreeUiList, CtConst::MENUBAR_TREE_DEFAULT, {tree8});
    f_update(menubarViewUiList, CtConst::MENUBAR_VIEW_DEFAULT, {"toggle_show_tree,toggle_show_treelines,toggle_show_menubar,toggle_show_toolbar,"
        "toggle_show_statusbar,toggle_show_timeline_panel,separator,toggle_fullscreen,separator,toggle_focus_tree_text,separator,"
        "toolbar_icons_size_p,toolbar_icons_size_m"});
    f_update(toolStripNodesUiList, CtConst::TOOL_STRIP_NODES_DEFAULT, {str::replace(std::string{CtConst::TOOL_STRIP_NODES_DEFAULT}, "tree_node_toggle_ro,", "")});
    if (version >= 8) return;

    // Version 7
    const std::string format7 = str::replace(str::replace(std::string{CtConst::MENUBAR_FORMAT_DEFAULT},
        "fmt_h4,", "fmt_h4,fmt_h5,fmt_h6,"), "case_up,", "case_up,case_tggl,");
    f_update(menubarFormatUiList, CtConst::MENUBAR_FORMAT_DEFAULT, {format7});
    if (version >= 7) return;

    // Version 6
    const std::string home6 = str::replace(home13, ",separator,spellcheck_toggle", "");
    f_update(toolStripHomeUiList, CtConst::TOOL_STRIP_HOME_DEFAULT, {home6});
    f_update(menubarFormatUiList, CtConst::MENUBAR_FORMAT_DEFAULT, {str::replace(format7,
        "fmt_unindent,separator,", "fmt_unindent,separator,head_expand,head_collapse,separator,")});
    // the headings are bigger
    const std::vector<std::tuple<CtScalableTag*, const char*, const char*>> scales{
        {&scalableH1, "1728;;;0;0;0", CtConst::SCALABLE_H1_DEFAULT}, {&scalableH2, "1440;;;0;0;0", CtConst::SCALABLE_H2_DEFAULT},
        {&scalableH3, "1200;;;0;0;0", CtConst::SCALABLE_H3_DEFAULT}, {&scalableH4, "1150;;;0;0;0", CtConst::SCALABLE_H4_DEFAULT},
        {&scalableH5, "1100;;;0;0;0", CtConst::SCALABLE_H5_DEFAULT}};
    for (const auto& [pTag, before, now] : scales) if (before == pTag->serialise()) pTag->deserialise(now);
    if (version >= 6) return;

    // Version 5
    f_update(menubarInsertUiList, CtConst::MENUBAR_INSERT_DEFAULT, {std::string{CtConst::MENUBAR_INSERT_DEFAULT} + ",new_drawing_canvas"});
    if (version >= 5) return;

    // Version 4
    const std::string file = str::replace(std::string{CtConst::MENUBAR_FILE_DEFAULT}, "separator,quit_app", "tree_parse_info,separator,quit_app");
    f_update(menubarFileUiList, CtConst::MENUBAR_FILE_DEFAULT, {file, str::replace(file, "tree_parse_info,", "tree_parse_info,doc_path_clip,")});
    f_update(menubarEditUiList, CtConst::MENUBAR_EDIT_DEFAULT, {std::string{CtConst::MENUBAR_EDIT_DEFAULT} +
        ",separator,{RowSubMenu,cut_row,copy_row,dup_row,mv_up_row,mv_down_row,del_row,},separator,{TableSubMenu,table_cut,table_copy,table_delete,"
        "table_column_add,table_column_cut,table_column_copy,table_column_paste,table_column_delete,table_column_left,table_column_right,"
        "table_column_increase_width,table_column_decrease_width,table_row_add,table_row_cut,table_row_copy,table_row_paste,table_row_delete,"
        "table_row_up,table_row_down,table_rows_sort_descending,table_rows_sort_ascending,table_export,table_edit_properties,},toggle_drawing_mode"});
    const std::string tree = str::replace(tree8, "tree_parse_info,", "");
    const std::string today{"tree_paste_node_subnodes,tree_node_date_root,tree_node_date_sel,"};
    f_update(menubarTreeUiList, CtConst::MENUBAR_TREE_DEFAULT, {tree, str::replace(tree, "tree_paste_node_subnodes,", today)});
    if (version >= 4) return;

    // Version 3
    f_update(toolStripInsertUiList, CtConst::TOOL_STRIP_INSERT_DEFAULT, {str::replace(std::string{CtConst::TOOL_STRIP_INSERT_DEFAULT}, "insert_emoji,", "")});
    if (version >= 3) return;

    // Version 2
    f_update(popupTableCellUiList, CtConst::POPUP_TABLE_CELL_DEFAULT, {str::replace(cell9, "paste_plain,", "")});
    if (version >= 2) return;

    // Version 1
    f_update(toolStripInsertUiList, CtConst::TOOL_STRIP_INSERT_DEFAULT, {str::replace(std::string{CtConst::TOOL_STRIP_INSERT_DEFAULT},
        "toggle_drawing_mode,", "separator,new_drawing_canvas,toggle_drawing_mode,")});
    const std::string popup = str::replace(std::string{CtConst::POPUP_NODE_DEFAULT}, "tree_node_del",
        "{TreeSortSubMenu,tree_sibl_sort_asc,tree_sibl_sort_desc,separator,tree_all_sort_asc,tree_all_sort_desc,},separator,tree_node_del");
    const std::string popupToday = str::replace(popup, "tree_paste_node_subnodes,", today);
    f_update(popupNodeUiList, CtConst::POPUP_NODE_DEFAULT, {popup, popupToday});
    const std::string popupText{"separator,cut_rich,copy_rich,paste_rich,separator,cut_plain,copy_plain,paste_plain"};
    f_update(popupTextUiList, CtConst::POPUP_TEXT_DEFAULT, {popupText, popupText + ",separator,fmt_highlight_code"});
    f_update(popupLinkUiList, CtConst::POPUP_LINK_DEFAULT, {"separator,apply_tag_link,separator,link_cut,link_copy,link_dismiss,link_delete"});
    f_update(popupLatexUiList, CtConst::POPUP_LATEX_DEFAULT, {std::string{CtConst::POPUP_LATEX_DEFAULT} + ",tex_save"});
    if (version >= 1) return;

    const std::string goBackForward{"go_node_prev,go_node_next,separator,"};
    const std::string home = str::replace(home6, "copy_rich,", "copy_rich,paste_plain,");
    f_update(toolStripHomeUiList, CtConst::TOOL_STRIP_HOME_DEFAULT, {home, goBackForward + home});
    const std::string expandCollapse{"nodes_all_expand,nodes_all_collapse"};
    const std::string nodes{"tree_add_node,tree_add_subnode,tree_dup_node,separator,tree_node_prop,tree_node_protect,tree_browse_tags,"
                            "tree_node_del,separator,tree_node_up,tree_node_down,tree_sibl_sort_asc"};
    f_update(toolStripNodesUiList, CtConst::TOOL_STRIP_NODES_DEFAULT, {nodes, goBackForward + nodes, nodes + ",separator," + expandCollapse});
    const std::string view = "toggle_show_tree,toggle_show_timeline_panel,toggle_show_statusbar,toggle_show_menubar,separator," + expandCollapse + ",separator,";
    f_update(toolStripViewUiList, CtConst::TOOL_STRIP_VIEW_DEFAULT, {view + "toggle_fullscreen", view + "zoom_in,zoom_out,separator,toggle_fullscreen",
                                                                     view + "zoom_in,zoom_out,zoom_reset,separator,toggle_fullscreen"});
    f_update(menubarSearchUiList, CtConst::MENUBAR_SEARCH_DEFAULT, {"select_node," + search9});
    f_update(popupNodeUiList, CtConst::POPUP_NODE_DEFAULT, {"go_node_next,go_node_prev,separator," + str::replace(popupToday, "{TreeSortSubMenu,", expandCollapse +
        ",separator,{TreeMoveSubMenu,tree_node_up,tree_node_down,tree_node_left,tree_node_right,tree_node_new_father,},{TreeSortSubMenu,")});
}

// For a file written before the tool strip. The menu bar is hidden, this once. The colours change
// when they are still the ones that the program came with
void CtConfig::_update_old_settings()
{
    menubarVisible = false;
    using Colours = std::array<std::string, 4>; // text, background, selected text and its background
    const auto f_replace = [](const Colours& old, const Colours& now, std::string& fg, std::string& bg, std::string& selFg, std::string& selBg) {
        const Colours saved{CtString{fg}.lowercase().raw(), CtString{bg}.lowercase().raw(), CtString{selFg}.lowercase().raw(), CtString{selBg}.lowercase().raw()};
        if (saved != old) return;
        fg = now[0];
        bg = now[1];
        selFg = now[2];
        selBg = now[3];
    };
    f_replace({"#0b0c0c", "#e0e0e0", "#e0e0e0", "#5294e2"},
              {CtConst::TREE_TEXT_LIGHT_FG, CtConst::TREE_TEXT_LIGHT_BG, CtConst::TREE_TEXT_LIGHT_SEL_FG, CtConst::TREE_TEXT_LIGHT_SEL_BG}, ttDefFg, ttDefBg, ttSelFg, ttSelBg);
    f_replace({"#ffffff", "#001b33", "#001b33", "#5294e2"},
              {CtConst::TREE_TEXT_DARK_FG, CtConst::TREE_TEXT_DARK_BG, CtConst::TREE_TEXT_DARK_SEL_FG, CtConst::TREE_TEXT_DARK_SEL_BG}, ttDefFg, ttDefBg, ttSelFg, ttSelBg);
    f_replace({"#ffffff", "#001b33", "#ffffff", "#0088ff"},
              {CtConst::PAGE_DARK_FG, CtConst::PAGE_DARK_BG, CtConst::PAGE_DARK_SEL_FG, CtConst::PAGE_DARK_SEL_BG}, rtDefFg, rtDefBg, rtSelFg, rtSelBg);
}

// cherrytree-docmodel has style schemes: its two user ones have their colours in config.cfg
void CtConfig::_read_docmodel_colours(const CtKeyFile& keyFile)
{
    const std::string scheme = keyFile.get_string("editor", "rt_style_scheme").value_or("");
    if (scheme.empty()) return;
    if (str::startswith(scheme, "user-")) {
        const std::string prefix = "style_" + scheme.substr(5);
        read_value(keyFile, "colors", (prefix + "_text_fg").c_str(), rtDefFg);
        read_value(keyFile, "colors", (prefix + "_text_bg").c_str(), rtDefBg);
        read_value(keyFile, "colors", (prefix + "_sel_fg").c_str(), rtSelFg);
        read_value(keyFile, "colors", (prefix + "_sel_bg").c_str(), rtSelBg);
    }
    else if (str::startswith(scheme, "cobalt") or scheme == "oblivion" or std::string::npos != scheme.find("dark")) {
        rtDefFg = CtConst::PAGE_DARK_FG;
        rtDefBg = CtConst::PAGE_DARK_BG;
        rtSelFg = CtConst::PAGE_DARK_SEL_FG;
        rtSelBg = CtConst::PAGE_DARK_SEL_BG;
    }
}

/*static*/void CtConfig::ensure_ui_list_has_group(std::string& rUiList,
                                                 const std::string& probeId,
                                                 const std::string& groupToInsert,
                                                 const std::string& afterAnchor)
{
    if (rUiList.empty()) return;                             // empty means use the default
    if (std::string::npos != rUiList.find(probeId)) return;  // already there
    const size_t anchorPos = rUiList.find(afterAnchor);
    if (std::string::npos != anchorPos) {
        rUiList.insert(anchorPos + afterAnchor.size(), groupToInsert);
    }
    else {
        if (',' != rUiList.back()) rUiList += ",";
        rUiList += groupToInsert;
    }
}
