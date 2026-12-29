/*
 * ct_menu.h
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
class QMenuBar;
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

    void                   build_menubar(QMenuBar* pMenuBar);
    // The menus of the menu bar in one: the entries of the File menu, and then the other menus
    void                   fill_file_menu(QMenu* pMenu);
    void                   fill_help_menu(QMenu* pMenu);
    // Fills the menus of the recent documents when they are opened
    void                   set_recent_docs_filler(const FillMenu& f_fill) { _fRecentDocsMenu = f_fill; }
    void                   fill_popup_menu(QMenu* pMenu, const POPUP_MENU_TYPE popupMenuType);
    void                   show_popup_menu(const POPUP_MENU_TYPE popupMenuType, const QPoint& globalPos);
    // The entries of the first type, and then the ones of the second
    void                   show_popup_menu(const std::vector<POPUP_MENU_TYPE>& popupMenuTypes, const QPoint& globalPos);

    // The list of the configuration for a menu of the menu bar, null for another id
    static std::string* get_menubar_ui_list(CtConfig* pCtConfig, const std::string& menuId);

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
    void   _for_each_top_menu(const std::function<void(const std::string& menuId, const CtMenuAction& title, const std::string& uiList)>& func);
    QMenu* _new_submenu(QWidget* pParent, const CtMenuAction& action);

    CtMainWin* const        _pCtMainWin;
    CtConfig* const         _pCtConfig;
    std::list<CtMenuAction> _actions;
    std::unordered_map<std::string, CtMenuAction*> _byId;
    FillMenu                _fRecentDocsMenu;
};
