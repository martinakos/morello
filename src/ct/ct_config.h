/*
 * ct_config.h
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

#pragma once

#include "ct_const.h"
#include "ct_types.h"
#include "ct_filesystem.h"
#include "ct_key_file.h"
#include <map>
#include <mutex>
#include <string>

class CtConfig
{
public:
    static constexpr int UI_LISTS_VERSION{12}; // one more when the default buttons or menu entries change

    static CtConfig* GetCtConfig(); /* This is the core instance which is unique and lives with the app */
    static const CtConfig& defaults(); // the default values, without any file
    CtConfig(const std::string filepath); /* This is a temporary instance (used for e.g. import) */

    bool getInitLoadFromFileOk() { return _initLoadFromFileOk; }
    bool write_to_file(const std::string filepath = "");

    // A saved menu layout wins over the default, so an entry added by a new version would not
    // be seen by who already has a config file. This puts a missing group in after an anchor entry
    static void ensure_ui_list_has_group(std::string& rUiList,
                                         const std::string& probeId,
                                         const std::string& groupToInsert,
                                         const std::string& afterAnchor);
    void move_from_tmp();

    // Takes over the preferences of another file, and leaves the documents, searches and
    // window position of this one
    void import_preferences(const CtConfig& other);

    CtColor get_rt_bg_color() const { return _color_or(rtDefBg, CtConst::PAGE_LIGHT_BG); }
    CtColor get_rt_fg_color() const { return _color_or(rtDefFg, CtConst::PAGE_LIGHT_FG); }

    // [state]
    CtRecentDocsRestore                         recentDocsRestore;
    CtRecentDocsFilepaths                       recentDocsFilepaths;
    CtLatestSearches                            latestSearches;
    CtLatestSearches                            latestReplaces;
    int                                         uiListsVersion{UI_LISTS_VERSION}; // of the lists of buttons and of menu entries
    bool                                        toolStripPageVisible{true}; // else only the tabs
    bool                                        statusbarVisible{true};
    bool                                        treeLinesVisible{false};
    bool                                        winIsMaximised{true};
    int                                         winRect[4]{10, 10, 963, 630};
    int                                         hpanedPos{349};
    bool                                        treeVisible{true};
    bool                                        menubarVisible{false}; // its menus are in the tool strip too
    bool                                        timelinePanelVisible{false};
    int                                         hpanedRightPos{555};
    std::string                                 pickDirImport;
    std::string                                 pickDirExport;
    std::string                                 pickDirFile;
    std::string                                 pickDirImg;
    std::string                                 pickDirCsv;
    std::string                                 linkType{CtConst::LINK_TYPE_WEBS};
    bool                                        timelineEnabled{true};
    int                                         timelineMaxUseDays{30};
    int                                         timelineReplayCycles{3};
    std::string                                 timelineHighlightColor{"#f9f06b"};
    bool                                        timelineShowIcons{true};
    bool                                        timelineShowVisits{true};
    int                                         timelineUseDay{0};
    std::string                                 timelineLastOpenDate;
    bool                                        agentAccessEnabled{false};
    bool                                        agentConfirmDeletions{true};
    int                                         toolStripIconSize{20}; // pixels
    int                                         multipleWordsSearchType{0}; // 0: exact match, 1: disregard order (AND), 2: match any (OR)
    CtString                                    currColour_fg;
    CtString                                    currColour_bg;
    CtString                                    currColour_nn;
    CtColoursUserPalette                        coloursUserPalette;
    std::string                                 codeLanguagesUsed; // Highlight as Code, the last one first, separated by ;

    // [tree]
    std::string                                 nodesIcons{CtConst::NODE_ICON_TYPE_CHERRY};
    int                                         defaultIconText{CtConst::NODE_ICON_BULLET_ID};
    int                                         lastIconSel{CtConst::NODE_ICON_SEL_DEFAULT};

    // [editor]
    bool                                        enableSpellCheck{false};
    std::string                                 spellCheckLang{"en_GB"};
    int                                         latexSizeDpi{200};
    int                                         embfileMaxSize{10};
    bool                                        imageSizeUnitPixels{true};
    bool                                        autoSmartQuotes{true};
    bool                                        enableSymbolAutoreplace{true};
    CtStringSplittable                          specialChars{CtConst::SPECIAL_CHARS_DEFAULT};
    CtString                                    lastSpecialChar{};
    std::string                                 latestTagProp;
    std::string                                 latestTagVal;
    CtString                                    timestampFormat{CtConst::TIMESTAMP_FORMAT_DEFAULT};
    bool                                        linksRelative{false};
    bool                                        newNodeLineWrap{false};
    bool                                        tripleClickParagraph{false}; // otherwise the line, as it is on the screen

    // [table]
    int                                         tableRows{3};
    int                                         tableColumns{3};
    int                                         tableColWidthDefault{200};
    int                                         tableRowHeightDefault{25};

    // [fonts]
    CtString                                    rtFont{CtConst::FONT_RT_DEFAULT};
    int                                         rtResetFontSize{12};
    CtString                                    treeFont{CtConst::FONT_TREE_DEFAULT};
    int                                         treeResetFontSize{0};
    CtString                                    fallbackFontFamily{"Sans"};
    bool                                        msDedicatedFont{false};
    CtString                                    monospaceFont{CtConst::FONT_MS_DEFAULT};
    int                                         msResetFontSize{0};

    // [colors]
    std::string                                 rtDefFg{CtConst::PAGE_LIGHT_FG};
    std::string                                 rtDefBg{CtConst::PAGE_LIGHT_BG};
    std::string                                 rtSelFg{CtConst::PAGE_LIGHT_SEL_FG};
    std::string                                 rtSelBg{CtConst::PAGE_LIGHT_SEL_BG};
    std::string                                 ttDefFg{CtConst::TREE_TEXT_LIGHT_FG};
    std::string                                 ttDefBg{CtConst::TREE_TEXT_LIGHT_BG};
    std::string                                 ttSelFg{CtConst::TREE_TEXT_LIGHT_SEL_FG};
    std::string                                 ttSelBg{CtConst::TREE_TEXT_LIGHT_SEL_BG};
    std::string                                 monospaceFg{CtConst::DEFAULT_MONOSPACE_FG};
    std::string                                 monospaceBg;
    CtScalableTag                               scalableH1{CtConst::SCALABLE_H1_DEFAULT};
    CtScalableTag                               scalableH2{CtConst::SCALABLE_H2_DEFAULT};
    CtScalableTag                               scalableH3{CtConst::SCALABLE_H3_DEFAULT};
    CtScalableTag                               scalableH4{CtConst::SCALABLE_H4_DEFAULT};
    CtScalableTag                               scalableH5{CtConst::SCALABLE_H5_DEFAULT};
    CtScalableTag                               scalableH6{CtConst::SCALABLE_H6_DEFAULT};
    CtScalableTag                               scalableSmall{CtConst::SCALABLE_SMALL_DEFAULT};

    // [misc]
    std::string                                 toolStripHomeUiList{CtConst::TOOL_STRIP_HOME_DEFAULT};
    std::string                                 toolStripInsertUiList{CtConst::TOOL_STRIP_INSERT_DEFAULT};
    std::string                                 toolStripNodesUiList{CtConst::TOOL_STRIP_NODES_DEFAULT};
    std::string                                 toolStripViewUiList{CtConst::TOOL_STRIP_VIEW_DEFAULT};
    std::string                                 menubarTopLevelOrder{CtConst::MENUBAR_TOP_LEVEL_DEFAULT};
    std::string                                 menubarFileUiList{CtConst::MENUBAR_FILE_DEFAULT};
    std::string                                 menubarEditUiList{CtConst::MENUBAR_EDIT_DEFAULT};
    std::string                                 menubarInsertUiList{CtConst::MENUBAR_INSERT_DEFAULT};
    std::string                                 menubarFormatUiList{CtConst::MENUBAR_FORMAT_DEFAULT};
    std::string                                 menubarToolsUiList{CtConst::MENUBAR_TOOLS_DEFAULT};
    std::string                                 menubarTreeUiList{CtConst::MENUBAR_TREE_DEFAULT};
    std::string                                 menubarSearchUiList{CtConst::MENUBAR_SEARCH_DEFAULT};
    std::string                                 menubarViewUiList{CtConst::MENUBAR_VIEW_DEFAULT};
    std::string                                 menubarHelpUiList{CtConst::MENUBAR_HELP_DEFAULT};
    std::string                                 popupTextUiList{CtConst::POPUP_TEXT_DEFAULT};
    std::string                                 popupImageUiList{CtConst::POPUP_IMAGE_DEFAULT};
    std::string                                 popupLatexUiList{CtConst::POPUP_LATEX_DEFAULT};
    std::string                                 popupAnchorUiList{CtConst::POPUP_ANCHOR_DEFAULT};
    std::string                                 popupEmbfileUiList{CtConst::POPUP_EMBFILE_DEFAULT};
    std::string                                 popupLinkUiList{CtConst::POPUP_LINK_DEFAULT};
    std::string                                 popupTableCellUiList{CtConst::POPUP_TABLE_CELL_DEFAULT};
    std::string                                 popupNodeUiList{CtConst::POPUP_NODE_DEFAULT};
    bool                                        autosaveOn{true};
    int                                         autosaveMinutes{10};
    int                                         protectedAreaLockMinutes{1};
    bool                                        reloadDocLast{true};
    bool                                        rememberRecentDocs{true};
    bool                                        backupCopy{true};
    int                                         backupNum{3};
    bool                                        customBackupDirOn{false};
    std::string                                 customBackupDir{""};
    std::string                                 iconSet{"light"}; // light, dark or cherrytree

    // [keyboard]
    std::map<std::string, std::string>          customKbShortcuts;

    // Fixed values
    static constexpr int                        textMarginLeft{7};
    static constexpr int                        textMarginRight{7};
    static constexpr int                        tabsWidth{4};
    static constexpr int                        scrollBeyondLastLine{400}; // pixels
    static constexpr int                        anchorSize{20};
    static constexpr int                        embfileIconSize{48};
    static constexpr int                        wrappingIndent{-14};
    static constexpr bool                       tableLineWrapping{false}; // of the tables without a choice of their own
    static inline const CtStringSplittable      charsListbul{CtConst::CHARS_LISTBUL_DEFAULT};
    static inline const CtStringSplittable      charsTodo{CtConst::CHARS_TODO_DEFAULT};
    static inline const CtStringSplittable      chars_smart_dquote{CtConst::CHARS_SMART_DQUOTE_DEFAULT};
    static inline const CtStringSplittable      chars_smart_squote{CtConst::CHARS_SMART_SQUOTE_DEFAULT};
    static inline const std::string             colLinkWebs{CtConst::COLOR_48_LINK_WEBS};
    static inline const std::string             colLinkNode{CtConst::COLOR_48_LINK_NODE};
    static inline const std::string             colLinkFile{CtConst::COLOR_48_LINK_FILE};
    static inline const std::string             colLinkFold{CtConst::COLOR_48_LINK_FOLD};

    // helpers
    const std::array<CtScalableTag*,7>          scalablesTags{&scalableH1, &scalableH2, &scalableH3,
                                                              &scalableH4, &scalableH5, &scalableH6,
                                                              &scalableSmall};

protected:
    CtConfig(); /* This is the core instance which is unique and lives with the app */

private:
    // Calls visitor(group, key, member) for every setting that is one line of the file
    template<class Visitor> void _for_each_state(Visitor&& visitor);
    template<class Visitor> void _for_each_preference(Visitor&& visitor);

    void _read_preferences(const CtKeyFile& keyFile);
    void _read_docmodel_colours(const CtKeyFile& keyFile);
    void _update_old_settings();
    void _update_old_ui_lists(const int version);
    void _read_state(const CtKeyFile& keyFile);
    void _write_preferences(CtKeyFile& keyFile);
    void _write_state(CtKeyFile& keyFile);
    bool _load_from_file();
    static CtColor _color_or(const std::string& value, const char* fallback);

    static CtConfig* _pCtConfig;
    static std::mutex _getInstanceMutex;

    bool _initLoadFromFileOk{false};
    const fs::path _configFilepath;
    const fs::path _configFilepathTmp;
};
