/*
 * ct_menu.cc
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

#include "ct_menu.h"
#include "ct_actions.h"
#include "ct_config.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <QToolBar>
#include <QToolButton>
#include <algorithm>
#include <array>

const std::string& CtMenuAction::get_shortcut(const CtConfig* pCtConfig) const
{
    const auto it = pCtConfig->customKbShortcuts.find(id);
    return it != pCtConfig->customKbShortcuts.end() ? it->second : built_in_shortcut;
}

bool CtMenuAction::is_shortcut_overridden(const CtConfig* pCtConfig) const
{
    const auto it = pCtConfig->customKbShortcuts.find(id);
    return it != pCtConfig->customKbShortcuts.end() and it->second != built_in_shortcut;
}

namespace {

// Where the name that GTK gives to a key is not the one of Qt
const std::vector<std::pair<const char*, const char*>> KEY_NAMES {
    {"greater", ">"}, {"less", "<"}, {"comma", ","}, {"period", "."}, {"slash", "/"}, {"backslash", "\\"},
    {"plus", "+"}, {"minus", "-"}, {"equal", "="}, {"semicolon", ";"}, {"colon", ":"}, {"apostrophe", "'"},
    {"quotedbl", "\""}, {"grave", "`"}, {"asciitilde", "~"}, {"bracketleft", "["}, {"bracketright", "]"},
    {"braceleft", "{"}, {"braceright", "}"}, {"parenleft", "("}, {"parenright", ")"}, {"underscore", "_"},
    {"asterisk", "*"}, {"ampersand", "&"}, {"percent", "%"}, {"dollar", "$"}, {"numbersign", "#"}, {"at", "@"},
    {"exclam", "!"}, {"question", "?"}, {"bar", "|"}, {"asciicircum", "^"}, {"space", "Space"},
    {"Escape", "Esc"}, {"BackSpace", "Backspace"}, {"Delete", "Del"}, {"Insert", "Ins"},
    {"Page_Up", "PgUp"}, {"Page_Down", "PgDown"}, {"Prior", "PgUp"}, {"Next", "PgDown"}, {"Return", "Return"},
    {"ISO_Left_Tab", "Tab"}, {"KP_Add", "+"}, {"KP_Subtract", "-"}, {"KP_Enter", "Enter"},
};

// Calls the function for each item of a list such as a,separator,{SubMenu,b,c,},d
// The items of a submenu are given together, without the braces
void for_each_ui_item(const std::string& uiList, const std::function<void(const std::string& item, const std::string* pSubItems)>& func)
{
    size_t pos = 0;
    while (pos < uiList.size()) {
        if ('{' == uiList[pos]) {
            int depth = 0;
            size_t end = pos;
            for (; end < uiList.size(); ++end) {
                if ('{' == uiList[end]) ++depth;
                else if ('}' == uiList[end] and 0 == --depth) break;
            }
            const std::string inside = uiList.substr(pos + 1, end - pos - 1);
            const size_t comma = inside.find(',');
            const std::string subItems = std::string::npos == comma ? "" : inside.substr(comma + 1);
            func(str::trim(inside.substr(0, comma)), &subItems);
            pos = end + 1;
        }
        else {
            const size_t end = std::min(uiList.find(',', pos), uiList.size());
            const std::string item = str::trim(uiList.substr(pos, end - pos));
            if (not item.empty() and "}" != item) func(item, nullptr);
            pos = end + 1;
        }
    }
}

const std::string& or_default(const std::string& uiList, const std::string& defaultList)
{
    return uiList.empty() ? defaultList : uiList;
}

} // namespace

/*static*/ CtString CtMenu::escape_mnemonic(const CtString& text)
{
    QString ret = text;
    ret.replace('&', "&&");
    return ret;
}

/*static*/ CtString CtMenu::mnemonic_to_qt(const std::string& name)
{
    const QString from = QString::fromStdString(name);
    QString ret;
    bool done{false};
    for (int i = 0; i < from.size(); ++i) {
        if ('&' == from[i]) ret += "&&";
        else if ('_' != from[i]) ret += from[i];
        else if (i + 1 < from.size() and '_' == from[i + 1]) { ret += '_'; ++i; }
        else if (not done) { ret += '&'; done = true; }
    }
    return ret;
}

/*static*/ CtString CtMenu::mnemonic_remove(const std::string& name)
{
    QString ret;
    const QString from = QString::fromStdString(name);
    for (int i = 0; i < from.size(); ++i) {
        if ('_' != from[i]) ret += from[i];
        else if (i + 1 < from.size() and '_' == from[i + 1]) { ret += '_'; ++i; }
    }
    return ret;
}

/*static*/ QKeySequence CtMenu::shortcut_to_qt(const std::string& shortcut)
{
    QString ret;
    size_t pos = 0;
    while (pos < shortcut.size() and '<' == shortcut[pos]) {
        const size_t end = shortcut.find('>', pos);
        if (std::string::npos == end) break;
        const std::string modifier = CtString{shortcut.substr(pos + 1, end - pos - 1)}.lowercase();
        if ("control" == modifier or "ctrl" == modifier or "primary" == modifier) ret += "Ctrl+";
        else if ("shift" == modifier) ret += "Shift+";
        else if ("alt" == modifier or "mod1" == modifier) ret += "Alt+";
        else if ("meta" == modifier or "super" == modifier or "mod4" == modifier) ret += "Meta+";
        pos = end + 1;
    }
    const std::string key = shortcut.substr(pos);
    if (key.empty()) return {};
    for (const auto& [gtkName, qtName] : KEY_NAMES) {
        if (key == gtkName) return QKeySequence::fromString(ret + qtName, QKeySequence::PortableText);
    }
    return QKeySequence::fromString(ret + QString::fromStdString(key), QKeySequence::PortableText);
}

/*static*/ std::string CtMenu::shortcut_from_qt(const QKeySequence& keySequence)
{
    if (keySequence.isEmpty()) return "";
    const QKeyCombination combination = keySequence[0];
    std::string ret;
    if (combination.keyboardModifiers() & Qt::ControlModifier) ret += "<control>";
    if (combination.keyboardModifiers() & Qt::ShiftModifier) ret += "<shift>";
    if (combination.keyboardModifiers() & Qt::AltModifier) ret += "<alt>";
    if (combination.keyboardModifiers() & Qt::MetaModifier) ret += "<meta>";
    const std::string key = QKeySequence{combination.key()}.toString(QKeySequence::PortableText).toStdString();
    for (const auto& [gtkName, qtName] : KEY_NAMES) {
        if (key == qtName) return ret + gtkName;
    }
    return ret + (1 == key.size() ? CtString{key}.lowercase().raw() : key);
}

CtMenu::CtMenu(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
 , _pCtConfig{pCtMainWin->get_ct_config()}
{
    _init_actions(pCtMainWin->get_ct_actions());
    update_shortcuts();
}

void CtMenu::_add(CtMenuAction action)
{
    _actions.push_back(std::move(action));
    CtMenuAction& added = _actions.back();
    _byId[added.id] = &added;
    if (not added.run_action) return;
    added.pAction = new QAction{mnemonic_to_qt(added.name), _pCtMainWin};
    if ("toggle_drawing_mode" == added.id) added.pAction->setCheckable(true);
    added.pAction->setIcon(CtIcons::icon(added.image));
    added.pAction->setObjectName(QString::fromStdString(added.id));
    added.pAction->setStatusTip(QString::fromStdString(added.desc));
    QObject::connect(added.pAction, &QAction::triggered, _pCtMainWin, [&added](){ added.run_action(); });
    // with this the shortcut works also when the command is in no menu, and with the menu bar hidden
    _pCtMainWin->addAction(added.pAction);
}

CtMenuAction* CtMenu::find_action(const std::string& id)
{
    const auto it = _byId.find(id);
    return it != _byId.end() ? it->second : nullptr;
}

void CtMenu::set_sensitive(const std::string& id, const bool sensitive)
{
    CtMenuAction* pAction = find_action(id);
    if (pAction and pAction->pAction) pAction->pAction->setEnabled(sensitive);
}

CtString CtMenu::get_shortcut_text(const std::string& id)
{
    const CtMenuAction* pAction = find_action(id);
    return pAction ? CtString{shortcut_to_qt(pAction->get_shortcut(_pCtConfig)).toString(QKeySequence::NativeText)} : CtString{};
}

void CtMenu::update_shortcuts()
{
    for (CtMenuAction& action : _actions) {
        if (not action.pAction) continue;
        const QKeySequence shortcut = shortcut_to_qt(action.get_shortcut(_pCtConfig));
        action.pAction->setShortcut(shortcut);
        QString toolTip = QString::fromStdString(action.desc);
        if (not shortcut.isEmpty()) toolTip += " (" + shortcut.toString(QKeySequence::NativeText) + ")";
        action.pAction->setToolTip(toolTip);
        action.pAction->setIcon(CtIcons::icon(action.image));
    }
}

QMenu* CtMenu::_new_submenu(QWidget* pParent, const CtMenuAction& action)
{
    auto pMenu = new QMenu{mnemonic_to_qt(action.name), pParent};
    pMenu->setObjectName(QString::fromStdString(action.id));
    if (not action.image.empty()) pMenu->setIcon(CtIcons::icon(action.image));
    return pMenu;
}

void CtMenu::_fill_menu(QMenu* pMenu, const std::string& uiList)
{
    static const std::string MOVE_TO_PARENT{"move_to_parent:"};
    for_each_ui_item(uiList, [&](const std::string& item, const std::string* pSubItems){
        if (pSubItems) {
            const CtMenuAction* pTitle = find_action(item);
            if (pTitle and pTitle->run_action) return;
            // without a title it is a submenu that the user made in the preferences
            QMenu* pSubMenu = pTitle ? _new_submenu(pMenu, *pTitle) : new QMenu{escape_mnemonic(item), pMenu};
            if ("RecentDocsSubMenu" == item) {
                _pRecentDocsMenu = pSubMenu;
            }
            else {
                _fill_menu(pSubMenu, *pSubItems);
                const auto actions = pSubMenu->actions();
                if (std::all_of(actions.begin(), actions.end(), [](const QAction* pAction) { return pAction->isSeparator(); })) {
                    delete pSubMenu;
                    return;
                }
            }
            pMenu->addMenu(pSubMenu);
        }
        else if ("separator" == item) {
            pMenu->addSeparator();
        }
        else if (str::startswith(item, MOVE_TO_PARENT)) {
            const CtString nodeName = item.substr(MOVE_TO_PARENT.size());
            QAction* pAction = pMenu->addAction(CtIcons::icon("ct_go-jump"), escape_mnemonic(str::format(_("Move to '%s'"), nodeName.toStdString())));
            QObject::connect(pAction, &QAction::triggered, _pCtMainWin, [this, nodeName](){ _pCtMainWin->get_ct_actions()->move_to_parent(nodeName); });
        }
        else if (const CtMenuAction* pAction = find_action(item)) {
            if ("toggle_show_timeline_panel" == item and not _pCtConfig->timelineEnabled) return;
            if (pAction->pAction) pMenu->addAction(pAction->pAction);
        }
        // the lists may name commands of cherrytree that are not here
    });
}

/*static*/ std::string* CtMenu::get_menubar_ui_list(CtConfig* pCtConfig, const std::string& menuId)
{
    if ("FileMenu" == menuId) return &pCtConfig->menubarFileUiList;
    if ("EditMenu" == menuId) return &pCtConfig->menubarEditUiList;
    if ("InsertMenu" == menuId) return &pCtConfig->menubarInsertUiList;
    if ("FormatMenu" == menuId) return &pCtConfig->menubarFormatUiList;
    if ("ToolsMenu" == menuId) return &pCtConfig->menubarToolsUiList;
    if ("TreeMenu" == menuId) return &pCtConfig->menubarTreeUiList;
    if ("SearchMenu" == menuId) return &pCtConfig->menubarSearchUiList;
    if ("ViewMenu" == menuId) return &pCtConfig->menubarViewUiList;
    if ("HelpMenu" == menuId) return &pCtConfig->menubarHelpUiList;
    return nullptr;
}

void CtMenu::build_menubar(QMenuBar* pMenuBar)
{
    pMenuBar->clear();
    _pRecentDocsMenu = nullptr;
    qDeleteAll(pMenuBar->findChildren<QMenu*>(QString{}, Qt::FindDirectChildrenOnly));
    const CtConfig& defaults = CtConfig::defaults();
    for_each_ui_item(or_default(_pCtConfig->menubarTopLevelOrder, defaults.menubarTopLevelOrder), [&](const std::string& menuId, const std::string*){
        const std::string* pUiList = get_menubar_ui_list(_pCtConfig, menuId);
        const CtMenuAction* pTitle = find_action(menuId);
        if (not pUiList or not pTitle) return;
        QMenu* pMenu = _new_submenu(pMenuBar, *pTitle);
        _fill_menu(pMenu, or_default(*pUiList, *get_menubar_ui_list(const_cast<CtConfig*>(&defaults), menuId)));
        pMenuBar->addMenu(pMenu);
    });
}

std::vector<QToolBar*> CtMenu::build_toolbars(QWidget* pParent,
                                              const FillMenu& f_undo_menu,
                                              const FillMenu& f_redo_menu,
                                              const FillMenu& f_recent_docs_menu)
{
    static constexpr std::array<int, 6> ICON_SIZES{16, 16, 16, 24, 32, 48}; // pixels for each toolbarIconSize
    const int iconSize = ICON_SIZES.at(static_cast<size_t>(std::clamp(_pCtConfig->toolbarIconSize, 0, 5)));
    std::vector<QToolBar*> toolbars;
    auto f_new_toolbar = [&](){
        auto pToolBar = new QToolBar{_("Toolbar"), pParent};
        pToolBar->setObjectName("toolbar_" + QString::number(toolbars.size()));
        pToolBar->setMovable(false);
        pToolBar->setFloatable(false);
        pToolBar->setContextMenuPolicy(Qt::PreventContextMenu);
        pToolBar->setIconSize(QSize{iconSize, iconSize});
        toolbars.push_back(pToolBar);
        return pToolBar;
    };
    // a button that has also a list to choose from
    auto f_add_with_menu = [&](QToolBar* pToolBar, QAction* pAction, const FillMenu& f_fill){
        auto pButton = new QToolButton{pToolBar};
        pButton->setDefaultAction(pAction);
        pButton->setIconSize(pToolBar->iconSize());
        pButton->setPopupMode(QToolButton::MenuButtonPopup);
        pButton->setAutoRaise(true);
        pButton->setFocusPolicy(Qt::NoFocus);
        auto pMenu = new QMenu{pButton};
        QObject::connect(pMenu, &QMenu::aboutToShow, pMenu, [pMenu, f_fill](){
            pMenu->clear();
            f_fill(pMenu);
        });
        pButton->setMenu(pMenu);
        pToolBar->addWidget(pButton);
    };
    QToolBar* pToolBar = f_new_toolbar();
    const std::string defaultList = CtConst::TOOLBAR_VEC_DEFAULT;
    for_each_ui_item(or_default(_pCtConfig->toolbarUiList, defaultList), [&](const std::string& item, const std::string*){
        if (CtConst::TOOLBAR_SPLIT == item) {
            pToolBar = f_new_toolbar();
        }
        else if ("separator" == item) {
            pToolBar->addSeparator();
        }
        else if (CtConst::CHAR_STAR == item) {
            if (CtMenuAction* pAction = find_action("ct_open_file")) f_add_with_menu(pToolBar, pAction->pAction, f_recent_docs_menu);
        }
        else if (CtMenuAction* pAction = find_action(item); pAction and pAction->pAction) {
            if ("toggle_show_timeline_panel" == item and not _pCtConfig->timelineEnabled) return;
            if ("act_undo" == item) f_add_with_menu(pToolBar, pAction->pAction, f_undo_menu);
            else if ("act_redo" == item) f_add_with_menu(pToolBar, pAction->pAction, f_redo_menu);
            else pToolBar->addAction(pAction->pAction);
        }
    });
    return toolbars;
}

void CtMenu::fill_popup_menu(QMenu* pMenu, const POPUP_MENU_TYPE popupMenuType)
{
    const CtConfig& defaults = CtConfig::defaults();
    auto f_list = [&](std::string CtConfig::* pList) -> const std::string& { return or_default(_pCtConfig->*pList, defaults.*pList); };
    switch (popupMenuType) {
        case Node: _fill_menu(pMenu, f_list(&CtConfig::popupNodeUiList)); break;
        case Text: _fill_menu(pMenu, f_list(&CtConfig::popupTextUiList)); break;
        case Link: _fill_menu(pMenu, f_list(&CtConfig::popupLinkUiList)); break;
        case Image: _fill_menu(pMenu, f_list(&CtConfig::popupImageUiList)); break;
        case Latex: _fill_menu(pMenu, f_list(&CtConfig::popupLatexUiList)); break;
        case Anchor: _fill_menu(pMenu, f_list(&CtConfig::popupAnchorUiList)); break;
        case EmbFile: _fill_menu(pMenu, f_list(&CtConfig::popupEmbfileUiList)); break;
        case TableCell: _fill_menu(pMenu, f_list(&CtConfig::popupTableCellUiList)); break;
        case PopupMenuNum: break;
    }
}

void CtMenu::show_popup_menu(const POPUP_MENU_TYPE popupMenuType, const QPoint& globalPos)
{
    show_popup_menu(std::vector<POPUP_MENU_TYPE>{popupMenuType}, globalPos);
}

void CtMenu::show_popup_menu(const std::vector<POPUP_MENU_TYPE>& popupMenuTypes, const QPoint& globalPos)
{
    auto pMenu = new QMenu{_pCtMainWin};
    pMenu->setAttribute(Qt::WA_DeleteOnClose);
    for (const POPUP_MENU_TYPE popupMenuType : popupMenuTypes) fill_popup_menu(pMenu, popupMenuType);
    if (pMenu->isEmpty()) delete pMenu;
    else pMenu->popup(globalPos);
}
