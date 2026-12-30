/*
 * ct_pref_dlg_menus.cc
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

#include "ct_pref_dlg.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_tool_strip.h"
#include <QComboBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace {

const std::string SEPARATOR{"separator"};
const std::string MOVE_TO_PARENT{CtMenu::MOVE_TO_PARENT};

// The entries of a menu, or the buttons of a tab of the toolbar, in the order they have. The user drags them, also
// into the submenus. In the toolbar a submenu is a button that opens it, and a command may have a menu too
class UiListEditor : public QTreeWidget
{
public:
    explicit UiListEditor(CtMenu* pCtMenu)
     : _pCtMenu{pCtMenu}
    {
        setHeaderHidden(true);
        setIconSize(QSize{20, 20});
        setDragDropMode(QAbstractItemView::InternalMove);
        setMinimumHeight(300);
        invisibleRootItem()->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
    }

    // Shows this list, which it changes from now on
    void set_list(std::string* pUiList, const bool forToolbar) {
        _pUiList = pUiList;
        _forToolbar = forToolbar;
        clear();
        QTreeWidgetItem* pParent = invisibleRootItem();
        for (const std::string& token : str::split(*_pUiList, ",")) {
            if (token.empty()) continue;
            if ("}" == token) {
                if (pParent == invisibleRootItem()) continue;
                QTreeWidgetItem* const pSubmenu = pParent;
                pParent = pParent->parent() ? pParent->parent() : invisibleRootItem();
                if (_has_only_unknown(pSubmenu)) delete pSubmenu;
            }
            else if ('{' == token.front()) {
                const CtMenuAction* const pAction = _pCtMenu->find_action(token.substr(1));
                const bool isCommand = forToolbar and pAction and pAction->run_action;
                pParent = _new_item(pParent, nullptr, isCommand ? token.substr(1) : token);
            }
            else if (_is_known(token)) _new_item(pParent, nullptr, token);
            else pParent->setData(0, HAD_UNKNOWN_ROLE, true);
        }
        _update_flags();
        expandAll();
        if (topLevelItemCount() > 0) setCurrentItem(topLevelItem(0));
    }
    // After the selected one, or inside of it when it is a submenu without entries
    void add(const std::string& key) {
        QTreeWidgetItem* const pCurrent = currentItem();
        const bool isInside = _is_empty_submenu(pCurrent);
        QTreeWidgetItem* const pParent = isInside ? pCurrent : pCurrent and pCurrent->parent() ? pCurrent->parent() : invisibleRootItem();
        setCurrentItem(_new_item(pParent, isInside ? nullptr : pCurrent, key));
        changed();
    }
    // For the selected button. The first entry is what the button does
    void add_menu() {
        QTreeWidgetItem* const pCurrent = currentItem();
        QTreeWidgetItem* const pFirst = _new_item(pCurrent, nullptr, _key(pCurrent));
        pCurrent->setExpanded(true);
        setCurrentItem(pFirst);
        changed();
    }
    void remove_selected() {
        delete currentItem();
        changed();
    }
    // What is added now would be a button of the toolbar
    bool adds_buttons() const { return _forToolbar and not _is_empty_submenu(currentItem()) and not (currentItem() and currentItem()->parent()); }
    // The selected button runs a command and has no menu
    bool can_add_menu() const {
        const QTreeWidgetItem* const pItem = currentItem();
        if (not _forToolbar or not pItem or pItem->parent() or pItem->childCount() > 0) return false;
        const CtMenuAction* const pAction = _pCtMenu->find_action(_key(pItem));
        return pAction and pAction->run_action;
    }
    CtString selected_text() const { return currentItem()->text(0); }
    std::vector<std::string> buttons() const {
        std::vector<std::string> ret;
        for (int i = 0; i < topLevelItemCount(); ++i) ret.push_back(_key(topLevelItem(i)));
        return ret;
    }
    void changed() {
        _update_flags();
        *_pUiList = _to_list(invisibleRootItem());
        if (onChanged) onChanged();
    }

    std::function<void()> onChanged;

protected:
    void dropEvent(QDropEvent* pEvent) override {
        QTreeWidget::dropEvent(pEvent);
        if (_forToolbar) _take_out_of_menus();
        expandAll();
        changed();
    }
    void keyPressEvent(QKeyEvent* pEvent) override {
        if (Qt::Key_Delete == pEvent->key() and currentItem()) remove_selected();
        else QTreeWidget::keyPressEvent(pEvent);
    }

private:
    // The lists of CherryTree DocModel have commands that are not here
    bool _is_known(const std::string& key) const {
        return SEPARATOR == key or CtConst::TOOL_STRIP_STYLE == key or str::startswith(key, MOVE_TO_PARENT) or _pCtMenu->find_action(key);
    }
    static bool _has_only_unknown(const QTreeWidgetItem* pSubmenu) {
        if (not pSubmenu->data(0, HAD_UNKNOWN_ROLE).toBool()) return false;
        for (int i = 0; i < pSubmenu->childCount(); ++i) {
            if (SEPARATOR != _key(pSubmenu->child(i))) return false;
        }
        return true;
    }
    static constexpr int HAD_UNKNOWN_ROLE{Qt::UserRole + 1};

    static bool _is_empty_submenu(const QTreeWidgetItem* pItem) { return pItem and 0 == pItem->childCount() and '{' == _key(pItem).front(); }
    // Entries can be dropped into the submenus, and into the buttons that have a menu
    void _update_flags() {
        const QSignalBlocker blocker{this};
        for (QTreeWidgetItemIterator it{this}; *it; ++it) {
            const bool isMenu = '{' == _key(*it).front() or (*it)->childCount() > 0;
            (*it)->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | (isMenu ? Qt::ItemIsDropEnabled : Qt::NoItemFlags));
        }
    }
    // Two things are only for the toolbar itself. The list of styles that was dropped into a menu goes after it,
    // and a button with a menu leaves its entries there
    void _take_out_of_menus() {
        std::vector<QTreeWidgetItem*> inside;
        for (QTreeWidgetItemIterator it{this}; *it; ++it) if ((*it)->parent()) inside.push_back(*it);
        for (QTreeWidgetItem* pItem : inside) {
            QTreeWidgetItem* pParent = pItem->parent();
            const int row = pParent->indexOfChild(pItem);
            if (CtConst::TOOL_STRIP_STYLE == _key(pItem)) {
                QTreeWidgetItem* pTop = pParent;
                while (pTop->parent()) pTop = pTop->parent();
                insertTopLevelItem(indexOfTopLevelItem(pTop) + 1, pParent->takeChild(row));
            }
            else if ('{' != _key(pItem).front() and pItem->childCount() > 0) {
                const QList<QTreeWidgetItem*> children = pItem->takeChildren();
                pParent->insertChildren(row + 1, children);
                // it is one of its own entries
                if (std::any_of(children.begin(), children.end(), [pItem](const QTreeWidgetItem* pChild) { return _key(pChild) == _key(pItem); })) delete pItem;
            }
        }
    }

    static std::string _key(const QTreeWidgetItem* pItem) { return pItem->data(0, Qt::UserRole).toString().toStdString(); }

    QTreeWidgetItem* _new_item(QTreeWidgetItem* pParent, QTreeWidgetItem* pAfter, const std::string& key) {
        auto pItem = pAfter ? new QTreeWidgetItem{pParent, pAfter} : new QTreeWidgetItem{pParent};
        std::string icon;
        CtString text{key};
        const bool isSubmenu = '{' == key.front();
        if (SEPARATOR == key) text = CtConst::TAG_SEPARATOR_ANSI_REPR;
        else if (CtConst::TOOL_STRIP_STYLE == key) {
            icon = "ct_fonts";
            text = _("Style of the Text");
        }
        else if (str::startswith(key, MOVE_TO_PARENT)) {
            icon = "ct_go-jump";
            text = CtMenu::move_to_parent_text(key);
        }
        else if (const CtMenuAction* pAction = _pCtMenu->find_action(isSubmenu ? key.substr(1) : key)) {
            icon = pAction->image;
            text = pAction->desc.empty() ? CtMenu::mnemonic_remove(pAction->name) : CtString{pAction->desc};
        }
        else if (isSubmenu) text = key.substr(1);
        pItem->setText(0, text);
        pItem->setData(0, Qt::UserRole, QString::fromStdString(key));
        if (not icon.empty()) pItem->setIcon(0, CtIcons::command_icon(icon, isSubmenu ? key.substr(1) : key));
        return pItem;
    }
    std::string _to_list(const QTreeWidgetItem* pParent) const {
        std::string ret;
        for (int i = 0; i < pParent->childCount(); ++i) {
            const std::string key = _key(pParent->child(i));
            const bool isMenu = '{' == key.front() or pParent->child(i)->childCount() > 0;
            if (not ret.empty()) ret += ',';
            if (isMenu and '{' != key.front()) ret += '{';
            ret += key;
            if (isMenu) {
                const std::string inside = _to_list(pParent->child(i));
                ret += ',' + inside + (inside.empty() ? "}" : ",}");
            }
        }
        return ret;
    }

    CtMenu* const _pCtMenu;
    bool          _forToolbar{false};
    std::string*  _pUiList{nullptr};
};

} // namespace

static void add_editor(QVBoxLayout* pPage, UiListEditor* pEditor, QToolButton* pAdd, QToolButton* pRemove, QToolButton* pReset)
{
    pPage->setContentsMargins(0, 0, 0, 0);
    pPage->setSpacing(1);
    auto pRow = new QHBoxLayout;
    pRow->setSpacing(0);
    auto pLine = new QFrame;
    pLine->setFrameShape(QFrame::VLine);
    pLine->setFixedWidth(1);
    auto pButtons = new QVBoxLayout;
    pButtons->setContentsMargins(1, 0, 1, 1);
    pButtons->setSpacing(1);
    pButtons->addWidget(pAdd);
    pButtons->addWidget(pRemove);
    pButtons->addStretch();
    pButtons->addWidget(pReset);
    pEditor->setFrameShape(QFrame::NoFrame);
    pRow->addWidget(pEditor, 1);
    pRow->addWidget(pLine);
    pRow->addLayout(pButtons);
    pPage->addLayout(pRow, 1);
    pAdd->setObjectName("add");
    pRemove->setObjectName("remove");
    pReset->setObjectName("reset");
    QObject::connect(pRemove, &QToolButton::clicked, pEditor, [pEditor]() { if (pEditor->currentItem()) pEditor->remove_selected(); });
    pRemove->setEnabled(pEditor->currentItem());
    QObject::connect(pEditor, &QTreeWidget::currentItemChanged, pRemove, [pRemove](QTreeWidgetItem* pItem) { pRemove->setEnabled(pItem); });
}

// Adds what the user chooses
static void add_entry(QWidget& parent, CtMainWin* pCtMainWin, UiListEditor& editor)
{
    static const std::string NEW_SUBMENU{"{"};
    static const std::string MENU_OF_BUTTON{"{}"};
    const bool forToolbar = editor.adds_buttons();
    std::vector<CtDialogs::CtChooseItem> items;
    std::vector<std::string> keys;
    const auto f_add = [&](const std::string& icon, const std::string& key, const CtString& text) {
        items.push_back({icon, text, key});
        keys.push_back(key);
    };
    const std::vector<std::string> present = editor.buttons();
    f_add("ct_add", NEW_SUBMENU, _("New Submenu..."));
    if (editor.can_add_menu()) f_add("ct_add", MENU_OF_BUTTON, str::format(_("Menu for the Button '%s'"), editor.selected_text()));
    f_add("ct_go-jump", MOVE_TO_PARENT, _("Move to Parent..."));
    f_add("", SEPARATOR, CtConst::TAG_SEPARATOR_ANSI_REPR);
    if (forToolbar and not vec::exists(present, std::string{CtConst::TOOL_STRIP_STYLE})) f_add("ct_fonts", CtConst::TOOL_STRIP_STYLE, _("Style of the Text"));
    for (const CtMenuAction& action : pCtMainWin->get_ct_menu().get_actions()) {
        if (not action.run_action or action.desc.empty()) continue;
        if (forToolbar and action.category.empty()) continue;
        if (forToolbar and vec::exists(present, action.id)) continue; // a button is there once
        f_add(action.image, action.id, action.desc);
    }
    const auto chosen = CtDialogs::choose_item_dialog(parent, _("Select Element to Add"), items, 0u, false/*as_grid*/, true/*with_filter*/);
    if (not chosen) return;
    const std::string key = keys.at(*chosen);
    if (MENU_OF_BUTTON == key) return editor.add_menu();
    if (NEW_SUBMENU == key) {
        const CtString name = CtDialogs::img_n_entry_dialog(parent, _("Submenu Name"), "", "ct_add");
        // these have a meaning in the list
        const std::string clean = str::trim(str::replace(str::replace(str::replace(name, ",", " "), "{", ""), "}", "")).raw();
        if (not clean.empty()) editor.add("{" + clean);
        return;
    }
    if (MOVE_TO_PARENT == key) {
        const CtTreeIter chosenNode = CtDialogs::choose_node_dialog(pCtMainWin, _("Select the Target Parent Node"), pCtMainWin->curr_tree_iter());
        if (not chosenNode) return;
        const std::string name = chosenNode.get_node_name();
        if (name.find_first_of(",{}") != std::string::npos) {
            CtDialogs::error_dialog(_("The name of the node cannot have a comma or braces."), parent);
            return;
        }
        return editor.add(MOVE_TO_PARENT + name);
    }
    editor.add(key);
}

void CtPrefDlg::_page_toolbar(QVBoxLayout* pPage)
{
    auto pRow = new QHBoxLayout;
    auto pTabs = new QComboBox;
    pTabs->setObjectName("toolbar_tabs");
    pTabs->addItem(_("File"), "file");
    for (const CtToolStrip::Tab& tab : CtToolStrip::get_tabs()) pTabs->addItem(tab.name, QString::fromStdString(tab.id));
    pRow->addWidget(new QLabel{_("Tab:")});
    pRow->addWidget(pTabs, 1);
    auto pSizes = new QComboBox;
    pSizes->setObjectName("toolbar_icon_size");
    for (const int size : CtToolStrip::ICON_SIZES) pSizes->addItem(QString::number(size), size);
    pSizes->setCurrentIndex(pSizes->findData(_pConfig->toolStripIconSize));
    connect(pSizes, &QComboBox::currentIndexChanged, this, [this, pSizes]() {
        _pConfig->toolStripIconSize = pSizes->currentData().toInt();
        _for_each_window([](CtMainWin* pWin) { pWin->menu_rebuild_tool_strip(); });
    });
    pRow->addWidget(new QLabel{_("Toolbar Icons Size")});
    pRow->addWidget(pSizes);
    pPage->addLayout(pRow);
    const auto f_id = [pTabs]() { return pTabs->currentData().toString().toStdString(); };

    auto pEditor = new UiListEditor{_pCtMenu};
    pEditor->setObjectName("toolbar_editor");
    const auto f_load = [this, pEditor, f_id]() { pEditor->set_list(CtToolStrip::get_ui_list(_pConfig, f_id()), "file" != f_id()/*forToolbar*/); };
    f_load();
    connect(pTabs, &QComboBox::currentIndexChanged, this, f_load);
    pEditor->onChanged = [this]() { _for_each_window([](CtMainWin* pWin) { pWin->menu_rebuild_tool_strip(); }); };
    QToolButton* pAdd = _button("ct_add", _("Add"));
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    add_editor(pPage, pEditor, pAdd, _button("ct_remove", _("Remove Selected")), pReset);
    connect(pAdd, &QToolButton::clicked, this, [this, pEditor]() { add_entry(*this, _pCtMainWin, *pEditor); });
    connect(pReset, &QToolButton::clicked, this, [this, pEditor, f_id, f_load]() {
        if (not CtDialogs::question_dialog(question_reset(), *this)) return;
        *CtToolStrip::get_ui_list(_pConfig, f_id()) = CtToolStrip::get_default_ui_list(f_id());
        f_load();
        pEditor->onChanged();
    });
}

void CtPrefDlg::_page_context_menus(QVBoxLayout* pPage)
{
    struct Popup { CtString name; std::string CtConfig::* pUiList; };
    static const std::vector<Popup> popups {
        {_("Node"),          &CtConfig::popupNodeUiList},
        {_("Text"),          &CtConfig::popupTextUiList},
        {_("Link"),          &CtConfig::popupLinkUiList},
        {_("Table Cell"),    &CtConfig::popupTableCellUiList},
        {_("Image"),         &CtConfig::popupImageUiList},
        {_("LaTeX"),         &CtConfig::popupLatexUiList},
        {_("Anchor"),        &CtConfig::popupAnchorUiList},
        {_("Attached File"), &CtConfig::popupEmbfileUiList},
    };
    auto pRow = new QHBoxLayout;
    auto pMenus = new QComboBox;
    pMenus->setObjectName("context_menus");
    for (const Popup& popup : popups) pMenus->addItem(popup.name);
    pRow->addWidget(new QLabel{_("Context Menu:")});
    pRow->addWidget(pMenus, 1);
    pPage->addLayout(pRow);

    // The menus are made when they are opened, so nothing has to be done after a change
    auto pEditor = new UiListEditor{_pCtMenu};
    pEditor->setObjectName("context_editor");
    const auto f_load = [this, pEditor, pMenus]() {
        const auto pUiList = popups.at(static_cast<size_t>(pMenus->currentIndex())).pUiList;
        pEditor->set_list(&(_pConfig->*pUiList), false/*forToolbar*/);
    };
    f_load();
    connect(pMenus, &QComboBox::currentIndexChanged, this, f_load);
    QToolButton* pAdd = _button("ct_add", _("Add"));
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    add_editor(pPage, pEditor, pAdd, _button("ct_remove", _("Remove Selected")), pReset);
    connect(pAdd, &QToolButton::clicked, this, [this, pEditor]() { add_entry(*this, _pCtMainWin, *pEditor); });
    connect(pReset, &QToolButton::clicked, this, [this, pMenus, f_load]() {
        if (not CtDialogs::question_dialog(question_reset(), *this)) return;
        const auto pUiList = popups.at(static_cast<size_t>(pMenus->currentIndex())).pUiList;
        _pConfig->*pUiList = CtConfig::defaults().*pUiList;
        f_load();
    });
}
