/*
 * ct_menu.h
 *
 * Copyright 2009-2025 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2025 Evgenii Gurianov <https://github.com/txe>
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

#pragma once

#include "ct_types.h"
#include <QKeySequence>
#include <QPoint>
#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

class CtActions;
class CtConfig;
class CtMainWin;
class QAction;
class QMenu;
class QWidget;

// A command of the program. The menus, the tool strip and the shortcut share its QAction
struct CtMenuAction
{
    std::string category;           // where the preferences list it, empty when it has no shortcut
    std::string id;
    std::string image;
    std::string name;               // with _ before the letter to press
    std::string built_in_shortcut;  // such as <control><shift>s
    std::string desc;
    std::function<void()> run_action;
    QAction* pAction{nullptr};      // null for the titles of the submenus

    const std::string& get_shortcut(const CtConfig* pCtConfig) const;
    bool is_shortcut_overridden(const CtConfig* pCtConfig) const;
};

class CtMenu
{
public:
    enum POPUP_MENU_TYPE {Node, Text, Link, Image, Latex, Anchor, EmbFile, TableCell, PopupMenuNum};
    using FillMenu = std::function<void(QMenu*)>;

    explicit CtMenu(CtMainWin* pCtMainWin);

    CtMenuAction*                  find_action(const std::string& id);
    const std::list<CtMenuAction>& get_actions() const { return _actions; }
    void                           set_sensitive(const std::string& id, const bool sensitive);
    // The shortcut as people read it, such as Ctrl+Shift+S
    CtString                       get_shortcut_text(const std::string& id);
    // Reads the shortcuts of the configuration again
    void                           update_shortcuts();

    // The entries of the File button
    void                   fill_file_menu(QMenu* pMenu);
    // The Help menu of the File button, or the default one when the user has removed it
    void                   fill_help_menu(QMenu* pMenu);
    // Fills the menus of the recent documents when they are opened
    void                   set_recent_docs_filler(const FillMenu& f_fill) { _fRecentDocsMenu = f_fill; }
    void                   fill_popup_menu(QMenu* pMenu, const POPUP_MENU_TYPE popupMenuType);
    void                   show_popup_menu(const POPUP_MENU_TYPE popupMenuType, const QPoint& globalPos);
    // The entries of the first type, and then the ones of the second
    void                   show_popup_menu(const std::vector<POPUP_MENU_TYPE>& popupMenuTypes, const QPoint& globalPos);

    // Calls the function for each item of a list such as a,separator,{SubMenu,b,c,},d
    // The items of a submenu are given together, without the braces
    static void for_each_ui_item(const std::string& uiList, const std::function<void(const std::string& item, const std::string* pSubItems)>& func);
    // An empty menu with the name of one of the program, or with one that the user has given
    QMenu*      new_submenu(QWidget* pParent, const std::string& id);
    // An item that moves the selected node into another one, whose name follows
    static constexpr const char* MOVE_TO_PARENT{"move_to_parent:"};
    static CtString move_to_parent_text(const std::string& item);
    void        move_to_parent(const std::string& item);

    static CtString     escape_mnemonic(const CtString& text);          // to show the text as it is
    static CtString     mnemonic_to_qt(const std::string& name);        // _File -> &File
    static CtString     mnemonic_remove(const std::string& name);       // _File -> File
    // The configuration writes the shortcuts as GTK does
    static QKeySequence shortcut_to_qt(const std::string& shortcut);
    static std::string  shortcut_from_qt(const QKeySequence& keySequence);

private:
    void   _init_actions(CtActions* pActions);
    void   _add(CtMenuAction action);
    void   _fill_menu(QMenu* pMenu, const std::string& uiList);

    CtMainWin* const        _pCtMainWin;
    CtConfig* const         _pCtConfig;
    std::list<CtMenuAction> _actions;
    std::unordered_map<std::string, CtMenuAction*> _byId;
    FillMenu                _fRecentDocsMenu;
};
