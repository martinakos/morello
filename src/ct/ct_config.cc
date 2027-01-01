/*
 * ct_config.cc
 *
 * Copyright 2009-2026 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2026 Evgenii Gurianov <https://github.com/txe>
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 * Changed for CherryTree DocModel and Morello in 2026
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
#include <map>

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

// The defaults until version 18, when the lists of the tabs did not say which buttons have a menu
const std::string HOME_18{
    "paste_rich,cut_rich,copy_rich,separator,strip_style,fmt_bold,fmt_italic,fmt_underline,"
    "fmt_strikethrough,fmt_monospace,fmt_superscript,fmt_subscript,case_down,separator,fmt_color_fg,fmt_color_bg,"
    "fmt_clone,fmt_latest,fmt_rm,separator,handle_bull_list,handle_num_list,handle_todo_list,fmt_indent,"
    "fmt_unindent,separator,fmt_justify_left,fmt_justify_center,fmt_justify_right,fmt_justify_fill,"
    "tree_node_toggle_wrap,separator,spellcheck_toggle"};
const std::string NODES_18{
    "tree_add_node,tree_add_subnode,tree_dup_node,tree_node_del,separator,"
    "tree_node_up,tree_sibl_sort_asc,separator,"
    "tree_node_prop,tree_node_toggle_ro,tree_node_protect,tree_browse_tags"};

// Until version 18 these buttons always had a menu. Now it is in the list
void give_menus_to_buttons(std::string& uiList)
{
    static const std::map<std::string, std::string> menus{
        {"paste_rich", "{paste_rich,paste_rich,paste_plain,}"},
        {"cut_rich", "{cut_rich,cut_rich,cut_plain,}"},
        {"copy_rich", "{copy_rich,copy_rich,copy_plain,}"},
        {"case_down", "{ChangeCaseSubMenu,case_down,case_up,}"},
        {"tree_dup_node", "{tree_dup_node,tree_dup_node,tree_dup_node_subnodes,separator,tree_copy_node_subnodes,tree_paste_node_subnodes,}"},
        {"tree_node_up", "{TreeMoveSubMenu,tree_node_up,tree_node_down,tree_node_left,tree_node_right,separator,tree_node_new_father,}"},
        {"tree_sibl_sort_asc", "{TreeSortSubMenu,tree_sibl_sort_asc,tree_sibl_sort_desc,separator,tree_all_sort_asc,tree_all_sort_desc,}"},
        {"tree_node_prop", "{tree_node_prop,tree_node_prop,tree_parse_info,separator,tree_node_link,}"},
        {"tree_node_protect", "{tree_node_protect,tree_node_protect,tree_node_change_password,tree_node_unprotect,separator,tree_lock_protected,}"}};
    if (std::string::npos != uiList.find('{')) return;
    std::vector<std::string> items = str::split(uiList, ",");
    for (std::string& item : items) {
        const auto it = menus.find(item);
        if (it != menus.end()) item = it->second;
    }
    uiList = str::join(items, ",");
}

// Until version 18 the File button had the File, Tools and Help menus of the menu bar. The ones that the program
// came with become the ones of now
std::string file_list_of_menu_bar(const CtKeyFile& keyFile, const int version)
{
    const std::string file{
        "ct_new_inst,ct_open_file,{RecentDocsSubMenu,},separator,{ImportSubMenu,"
        "import_ct_file,import_txt_file,import_txt_folder,import_html_file,import_html_folder,"
        "import_md_file,import_md_folder,},{ExportSubMenu,export_pdf,export_html,export_txt,export_ct,},"
        "separator,ct_vacuum,ct_save,ct_save_as,separator,print_page_setup,do_print,separator,"
        "{PrefSubMenu,preferences_dlg,pref_import,pref_export,open_cfg_folder,},separator,quit_app"};
    const std::string tools{"command_palette,toggle_agent_access,separator,reocr_all_images"};
    const std::string help{"ct_check_newer,separator,ct_homepage,ct_github,ct_issues,ct_help,separator,ct_about"};
    const std::string file4 = str::replace(file, "separator,quit_app", "tree_parse_info,separator,quit_app");
    const std::string tools12 = str::replace(tools, "reocr_all_images", "ocr_all_images,reocr_all_images");
    const auto f_list = [&keyFile](const char* key, const std::string& now, const std::vector<std::string>& before) {
        const std::string saved = keyFile.get_string("misc", key).value_or("");
        return saved.empty() or vec::exists(before, saved) ? now : saved;
    };
    using Lists = std::vector<std::string>;
    return f_list("menubar_file_ui_list", file, version <= 4 ? Lists{file4, str::replace(file4, "tree_parse_info,", "tree_parse_info,doc_path_clip,")} : Lists{}) +
           ",separator,{ToolsMenu," +
           f_list("menubar_tools_ui_list", tools, version <= 11 ? Lists{tools12, "spellcheck_toggle,separator," + tools12 + ",separator,toggle_show_timeline_panel"} :
                                                  version <= 12 ? Lists{tools12} : Lists{}) +
           ",},{HelpMenu," + f_list("menubar_help_ui_list", help, {}) + ",}";
}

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
    visit(g, "page_border", pageBorder);
    visit(g, "tree_lines_visible", treeLinesVisible);
    visit(g, "hpaned_pos", hpanedPos);
    visit(g, "tree_visible", treeVisible);
    visit(g, "link_type", linkType);
    visit(g, "timeline_enabled", timelineEnabled);
    visit(g, "timeline_max_use_days", timelineMaxUseDays);
    visit(g, "timeline_replay_cycles", timelineReplayCycles);
    visit(g, "timeline_highlight_color", timelineHighlightColor);
    visit(g, "timeline_show_icons", timelineShowIcons);
    visit(g, "timeline_font_size", timelineFontSize);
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
    visit(g, "tool_strip_file_ui_list", toolStripFileUiList);
    visit(g, "tool_strip_home_ui_list", toolStripHomeUiList);
    visit(g, "tool_strip_insert_ui_list", toolStripInsertUiList);
    visit(g, "tool_strip_nodes_ui_list", toolStripNodesUiList);
    visit(g, "tool_strip_view_ui_list", toolStripViewUiList);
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

std::string CtConfig::get_colour(const CtThemeColour colour, const bool isDark) const
{
    const CtTheme::Entry& entry = CtTheme::entry(colour);
    const std::map<std::string, std::string>& own = themeOwnColours[isDark];
    const auto it = own.find(entry.key);
    if (it != own.end() and CtColor{}.set(it->second)) return it->second;
    return isDark ? entry.dark : entry.light;
}

std::string CtConfig::shown_surface(const std::string& colour) const
{
    return is_dark() ? _shown_on_dark(colour, "", true/*isSurface*/) : colour;
}

std::string CtConfig::shown_ink(const std::string& colour, const std::string& behind/*= ""*/) const
{
    return is_dark() ? _shown_on_dark(colour, behind, false/*isSurface*/) : colour;
}

std::string CtConfig::_shown_on_dark(const std::string& colour, const std::string& behind, const bool isSurface) const
{
    const std::string text = get_colour(CtThemeColour::PageText);
    const std::string page = get_colour(CtThemeColour::PageBackground);
    const std::string key = (isSurface ? "s" : "i") + colour + "/" + behind + "/" + text + "/" + page;
    const auto it = _shownColours.find(key);
    if (it != _shownColours.end()) return it->second;
    CtColor stored;
    if (colour.empty() or not stored.set(colour)) return colour;
    const CtColor shown = isSurface ? CtTheme::on_dark_surface(stored, CtColor{text}, CtColor{page}) :
                                      CtTheme::on_dark_ink(stored, CtColor{text}, CtColor{page}, CtColor{behind.empty() ? page : behind});
    if (_shownColours.size() > 5000u) _shownColours.clear();
    return _shownColours[key] = CtRgbUtil::rgb_to_string_24(shown);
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

std::optional<std::string> CtConfig::get_original_of_rescued(const fs::path& filepath) const
{
    for (const auto& [rescued, original] : rescuedDocs) {
        if (filepath == fs::path{rescued} or fs::is_same_file(filepath, rescued)) return original;
    }
    return std::nullopt;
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
    for (const auto& [rescued, original] : rescuedDocs) {
        const bool isUntold = rescuedUntold.count(rescued) > 0;
        if ((not isUntold and not rememberRecentDocs and not reloadDocLast) or not fs::exists(rescued)) continue;
        keyFile.set_string(g, numbered("rescued_", i), rescued);
        keyFile.set_string(g, numbered("rescued_of_", i), original);
        keyFile.set_boolean(g, numbered("rescued_untold_", i++), isUntold);
    }
    i = 0;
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
    for (int i = 0; ; ++i) {
        const auto rescued = keyFile.get_string(g, numbered("rescued_", i));
        const auto original = keyFile.get_string(g, numbered("rescued_of_", i));
        if (not rescued or not original) break;
        const std::string filepath = clean_path(*rescued);
        rescuedDocs[filepath] = clean_path(*original);
        if (keyFile.get_boolean(g, numbered("rescued_untold_", i)).value_or(false)) rescuedUntold.insert(filepath);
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
    keyFile.set_string("theme", "theme", theme);
    for (const bool isDark : {false, true}) {
        const std::string group = std::string{"theme_"} + (isDark ? CtTheme::DARK : CtTheme::LIGHT);
        keyFile.add_comment(group, " To change a colour: close Morello, take away the # at the start of its line, and write another colour");
        const std::map<std::string, std::string>& own = themeOwnColours[isDark];
        for (const CtTheme::Entry& entry : CtTheme::entries()) {
            const auto it = own.find(entry.key);
            if (it != own.end()) keyFile.set_string(group, entry.key, it->second);
            else keyFile.add_comment(group, std::string{entry.key} + "=" + (isDark ? entry.dark : entry.light));
        }
    }
    for (const auto& [action, shortcut] : customKbShortcuts) keyFile.set_value("keyboard", action, shortcut);
}

void CtConfig::_read_preferences(const CtKeyFile& keyFile)
{
    _read_themes(keyFile);
    _for_each_preference([&](const char* group, const char* key, auto& member) { read_value(keyFile, group, key, member); });
    for (const std::string& colour : str::split(keyFile.get_string("state", "colours_user").value_or(""), ":")) {
        if (not colour.empty()) coloursUserPalette.move_or_push_back(CtColor{colour});
    }
    for (const std::string& action : keyFile.get_keys("keyboard")) {
        customKbShortcuts[action] = keyFile.get_value("keyboard", action).value_or("");
    }
    const int listsVersion = keyFile.has_key("state", "ui_lists_version") ? uiListsVersion : 0;
    if (not keyFile.has_key("misc", "tool_strip_file_ui_list")) toolStripFileUiList = file_list_of_menu_bar(keyFile, listsVersion);
    _update_old_ui_lists(listsVersion);
    if (listsVersion < 19) {
        for (std::string* pUiList : {&toolStripHomeUiList, &toolStripInsertUiList, &toolStripNodesUiList, &toolStripViewUiList}) give_menus_to_buttons(*pUiList);
    }
    uiListsVersion = UI_LISTS_VERSION;
}

// The lists that the program came with before become the ones of now. This is done once, because the user may add again
// what has left them. The lists that the user has changed stay as they are
void CtConfig::_update_old_ui_lists(const int version)
{
    const auto f_update = [](std::string& uiList, const std::string& now, const std::vector<std::string>& before) {
        if (vec::exists(before, uiList)) uiList = now;
    };
    // Version 19
    f_update(toolStripViewUiList, CtConst::TOOL_STRIP_VIEW_DEFAULT, {str::replace(std::string{CtConst::TOOL_STRIP_VIEW_DEFAULT},
        "toggle_show_tree,", "toggle_show_tree,toggle_show_treelines,")});
    if (version >= 18) return;

    // Version 17
    f_update(popupTextUiList, CtConst::POPUP_TEXT_DEFAULT, {std::string{CtConst::POPUP_TEXT_DEFAULT} + ",separator,fmt_highlight_code"});
    if (version >= 16) return;

    // Version 15
    const std::string home15 = str::replace(HOME_18, "case_down,", "");
    f_update(toolStripHomeUiList, HOME_18, {home15});
    if (version >= 15) return;

    // Version 14
    const std::string nodes14 = str::replace(NODES_18, "tree_node_up,", "tree_node_up,tree_node_down,");
    f_update(toolStripNodesUiList, NODES_18, {nodes14});
    f_update(toolStripViewUiList, CtConst::TOOL_STRIP_VIEW_DEFAULT, {str::replace(std::string{CtConst::TOOL_STRIP_VIEW_DEFAULT},
        "toggle_show_statusbar,", "toggle_show_statusbar,toggle_show_menubar,")});
    if (version >= 14) return;

    // Version 13
    const std::string home13 = str::replace(home15, "tree_node_toggle_wrap,", "");
    f_update(toolStripHomeUiList, HOME_18, {home13});
    if (version >= 11) return;

    // Version 10
    const std::string image10 = str::replace(std::string{CtConst::POPUP_IMAGE_DEFAULT}, "img_crop", "img_edit");
    f_update(popupImageUiList, CtConst::POPUP_IMAGE_DEFAULT, {image10, str::replace(image10, ",separator,img_ocr", "")});
    if (version >= 10) return;

    // Version 9
    const std::string cell9 = str::replace(std::string{CtConst::POPUP_TABLE_CELL_DEFAULT}, "table_export", "table_edit_properties,table_export");
    f_update(popupTableCellUiList, CtConst::POPUP_TABLE_CELL_DEFAULT, {cell9});
    if (version >= 9) return;

    // Version 8
    f_update(toolStripNodesUiList, NODES_18, {str::replace(nodes14, "tree_node_toggle_ro,", "")});
    if (version >= 7) return;

    // Version 6
    const std::string home6 = str::replace(home13, ",separator,spellcheck_toggle", "");
    f_update(toolStripHomeUiList, HOME_18, {home6});
    // the headings are bigger
    const std::vector<std::tuple<CtScalableTag*, const char*, const char*>> scales{
        {&scalableH1, "1728;;;0;0;0", CtConst::SCALABLE_H1_DEFAULT}, {&scalableH2, "1440;;;0;0;0", CtConst::SCALABLE_H2_DEFAULT},
        {&scalableH3, "1200;;;0;0;0", CtConst::SCALABLE_H3_DEFAULT}, {&scalableH4, "1150;;;0;0;0", CtConst::SCALABLE_H4_DEFAULT},
        {&scalableH5, "1100;;;0;0;0", CtConst::SCALABLE_H5_DEFAULT}};
    for (const auto& [pTag, before, now] : scales) if (before == pTag->serialise()) pTag->deserialise(now);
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
    const std::string popupToday = str::replace(popup, "tree_paste_node_subnodes,", "tree_paste_node_subnodes,tree_node_date_root,tree_node_date_sel,");
    f_update(popupNodeUiList, CtConst::POPUP_NODE_DEFAULT, {popup, popupToday});
    const std::string popupText{"separator,cut_rich,copy_rich,paste_rich,separator,cut_plain,copy_plain,paste_plain"};
    f_update(popupTextUiList, CtConst::POPUP_TEXT_DEFAULT, {popupText, popupText + ",separator,fmt_highlight_code"});
    f_update(popupLinkUiList, CtConst::POPUP_LINK_DEFAULT, {"separator,apply_tag_link,separator,link_cut,link_copy,link_dismiss,link_delete"});
    f_update(popupLatexUiList, CtConst::POPUP_LATEX_DEFAULT, {std::string{CtConst::POPUP_LATEX_DEFAULT} + ",tex_save"});
    if (version >= 1) return;

    const std::string goBackForward{"go_node_prev,go_node_next,separator,"};
    const std::string home = str::replace(home6, "copy_rich,", "copy_rich,paste_plain,");
    f_update(toolStripHomeUiList, HOME_18, {home, goBackForward + home});
    const std::string expandCollapse{"nodes_all_expand,nodes_all_collapse"};
    const std::string nodes{"tree_add_node,tree_add_subnode,tree_dup_node,separator,tree_node_prop,tree_node_protect,tree_browse_tags,"
                            "tree_node_del,separator,tree_node_up,tree_node_down,tree_sibl_sort_asc"};
    f_update(toolStripNodesUiList, NODES_18, {nodes, goBackForward + nodes, nodes + ",separator," + expandCollapse});
    const std::string view = "toggle_show_tree,toggle_show_timeline_panel,toggle_show_statusbar,toggle_show_menubar,separator," + expandCollapse + ",separator,";
    f_update(toolStripViewUiList, CtConst::TOOL_STRIP_VIEW_DEFAULT, {view + "toggle_fullscreen", view + "zoom_in,zoom_out,separator,toggle_fullscreen",
                                                                     view + "zoom_in,zoom_out,zoom_reset,separator,toggle_fullscreen"});
    f_update(popupNodeUiList, CtConst::POPUP_NODE_DEFAULT, {"go_node_next,go_node_prev,separator," + str::replace(popupToday, "{TreeSortSubMenu,", expandCollapse +
        ",separator,{TreeMoveSubMenu,tree_node_up,tree_node_down,tree_node_left,tree_node_right,tree_node_new_father,},{TreeSortSubMenu,")});
}

void CtConfig::_read_themes(const CtKeyFile& keyFile)
{
    for (auto& own : themeOwnColours) own.clear();
    theme = keyFile.get_string("theme", "theme").value_or("");
    if (theme != CtTheme::LIGHT and theme != CtTheme::DARK) {
        theme.clear();
        _read_old_colours(keyFile);
    }
    for (const bool isDark : {false, true}) {
        const std::string group = std::string{"theme_"} + (isDark ? CtTheme::DARK : CtTheme::LIGHT);
        for (const CtTheme::Entry& entry : CtTheme::entries()) {
            const auto value = keyFile.get_string(group, entry.key);
            if (not value) continue;
            themeOwnColours[isDark][entry.key] = *value;
            if (not CtColor{}.set(*value)) ctlog::warn("{}/{}: {} is not a colour", group, entry.key, *value);
        }
    }
}

// Before there were themes, the page and the tree had their colours on their own. The theme is the one that the page
// looks like, with the colours that the user chose
void CtConfig::_read_old_colours(const CtKeyFile& keyFile)
{
    using Colours = std::array<std::string, 4>; // text, background, selected text and its background
    Colours page, tree;
    const std::array<const char*, 4> keys{"def_fg", "def_bg", "sel_fg", "sel_bg"};
    for (size_t i = 0; i < keys.size(); ++i) {
        page[i] = keyFile.get_string("colors", std::string{"rt_"} + keys[i]).value_or("");
        tree[i] = keyFile.get_string("colors", std::string{"tt_"} + keys[i]).value_or("");
    }
    // cherrytree-docmodel has style schemes: its two user ones have their colours in config.cfg
    const std::string scheme = keyFile.get_string("editor", "rt_style_scheme").value_or("");
    bool isDark{false};
    if (page[1].empty() and str::startswith(scheme, "user-")) {
        const std::array<const char*, 4> schemeKeys{"_text_fg", "_text_bg", "_sel_fg", "_sel_bg"};
        for (size_t i = 0; i < schemeKeys.size(); ++i) page[i] = keyFile.get_string("colors", "style_" + scheme.substr(5) + schemeKeys[i]).value_or("");
    }
    else if (page[1].empty()) {
        if (scheme.empty()) return;
        isDark = str::startswith(scheme, "cobalt") or scheme == "oblivion" or std::string::npos != scheme.find("dark");
    }
    CtColor background;
    if (background.set(page[1])) isDark = CtRgbUtil::get_relative_luminance(background) < 0.18;
    set_dark(isDark);

    // The ones that the program came with are not a choice of the user
    const std::vector<Colours> pages{{"#000000", "#ffffff", "#ffffff", "#0088ff"}, {"#ffffff", "#001b33", "#ffffff", "#0088ff"}, {"#eee8ea", "#1f1b1d", "#ffffff", "#0088ff"}};
    const std::vector<Colours> trees{{"#0b0c0c", "#e0e0e0", "#e0e0e0", "#5294e2"}, {"#ffffff", "#001b33", "#001b33", "#5294e2"},
                                     {"#231c1f", "#f7f5f6", "#231c1f", "#f6e1e7"}, {"#eee8ea", "#181517", "#eee8ea", "#47222e"}};
    const auto f_own = [this, isDark](Colours colours, const std::vector<Colours>& defaults, const std::array<CtThemeColour, 4>& themeColours) {
        for (std::string& colour : colours) colour = CtString{colour}.lowercase().raw();
        if (vec::exists(defaults, colours)) return;
        for (size_t i = 0; i < colours.size(); ++i) {
            const CtTheme::Entry& entry = CtTheme::entry(themeColours[i]);
            if (CtColor{}.set(colours[i]) and colours[i] != (isDark ? entry.dark : entry.light)) themeOwnColours[isDark][entry.key] = colours[i];
        }
    };
    f_own(page, pages, {CtThemeColour::PageText, CtThemeColour::PageBackground, CtThemeColour::PageSelectedText, CtThemeColour::PageSelectedBackground});
    f_own(tree, trees, {CtThemeColour::TreeText, CtThemeColour::TreeBackground, CtThemeColour::TreeSelectedText, CtThemeColour::TreeSelectedBackground});
}
