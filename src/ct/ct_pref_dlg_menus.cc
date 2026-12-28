/*
 * ct_pref_dlg_menus.cc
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

namespace {

const std::string SEPARATOR{"separator"};
const std::string MOVE_TO_PARENT{"move_to_parent:"};

// This button of the strip has a menu
CtString sort_button_name(CtMenu* pCtMenu) { return CtMenu::mnemonic_remove(pCtMenu->find_action("TreeSortSubMenu")->name); }

// The entries of a menu, or of the toolbar, in the order they have. The user drags them, also into
// the submenus
class UiListEditor : public QTreeWidget
{
public:
    UiListEditor(CtMenu* pCtMenu, const bool forToolbar)
     : _pCtMenu{pCtMenu}
     , _forToolbar{forToolbar}
    {
        setHeaderHidden(true);
        setIconSize(QSize{20, 20});
        setDragDropMode(QAbstractItemView::InternalMove);
        setMinimumHeight(300);
        setRootIsDecorated(not forToolbar);
        invisibleRootItem()->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
    }

    // Shows this list, which it changes from now on
    void set_list(std::string* pUiList) {
        _pUiList = pUiList;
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
            else if ('{' == token.front()) pParent = _new_item(pParent, nullptr, token);
            else if (_is_known(token)) _new_item(pParent, nullptr, token);
            else pParent->setData(0, HAD_UNKNOWN_ROLE, true);
        }
        expandAll();
        if (topLevelItemCount() > 0) setCurrentItem(topLevelItem(0));
    }
    // After the selected one
    void add(const std::string& key) {
        QTreeWidgetItem* pCurrent = currentItem();
        QTreeWidgetItem* pParent = pCurrent and pCurrent->parent() ? pCurrent->parent() : invisibleRootItem();
        setCurrentItem(_new_item(pParent, pCurrent, key));
        changed();
    }
    void remove_selected() {
        delete currentItem();
        changed();
    }
    std::vector<std::string> keys() const {
        std::vector<std::string> ret;
        for (QTreeWidgetItemIterator it{const_cast<UiListEditor*>(this)}; *it; ++it) ret.push_back(_key(*it));
        return ret;
    }
    void changed() {
        *_pUiList = _to_list(invisibleRootItem());
        if (onChanged) onChanged();
    }

    std::function<void()> onChanged;

protected:
    void dropEvent(QDropEvent* pEvent) override {
        QTreeWidget::dropEvent(pEvent);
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
            text = str::format(_("Move to '%s'"), key.substr(MOVE_TO_PARENT.size()));
        }
        else if (const CtMenuAction* pAction = _pCtMenu->find_action(isSubmenu ? key.substr(1) : key)) {
            icon = pAction->image;
            if (_forToolbar and CtConst::TOOL_STRIP_SORT == key) text = sort_button_name(_pCtMenu);
            else text = pAction->desc.empty() ? CtMenu::mnemonic_remove(pAction->name) : CtString{pAction->desc};
        }
        else if (isSubmenu) text = key.substr(1);
        pItem->setText(0, text);
        pItem->setData(0, Qt::UserRole, QString::fromStdString(key));
        if (not icon.empty()) pItem->setIcon(0, CtIcons::icon(icon));
        Qt::ItemFlags flags{Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled};
        if (isSubmenu) flags |= Qt::ItemIsDropEnabled;
        pItem->setFlags(flags);
        return pItem;
    }
    std::string _to_list(const QTreeWidgetItem* pParent) const {
        std::string ret;
        for (int i = 0; i < pParent->childCount(); ++i) {
            const std::string key = _key(pParent->child(i));
            if (not ret.empty()) ret += ',';
            ret += key;
            if ('{' == key.front()) {
                const std::string inside = _to_list(pParent->child(i));
                ret += ',' + inside + (inside.empty() ? "}" : ",}");
            }
        }
        return ret;
    }

    CtMenu* const _pCtMenu;
    const bool    _forToolbar;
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

// The key of the entry that the user wants to add, empty when cancelled
static std::string choose_entry(QWidget& parent, CtMainWin* pCtMainWin, const UiListEditor& editor, const bool forToolbar)
{
    static const std::string NEW_SUBMENU{"{"};
    std::vector<CtDialogs::CtChooseItem> items;
    std::vector<std::string> keys;
    const auto f_add = [&](const std::string& icon, const std::string& key, const CtString& text) {
        items.push_back({icon, text});
        keys.push_back(key);
    };
    const std::vector<std::string> present = editor.keys();
    if (not forToolbar) {
        f_add("ct_add", NEW_SUBMENU, _("New Submenu..."));
        f_add("ct_go-jump", MOVE_TO_PARENT, _("Move to Parent..."));
    }
    f_add("", SEPARATOR, CtConst::TAG_SEPARATOR_ANSI_REPR);
    if (forToolbar and not vec::exists(present, std::string{CtConst::TOOL_STRIP_STYLE})) f_add("ct_fonts", CtConst::TOOL_STRIP_STYLE, _("Style of the Text"));
    for (const CtMenuAction& action : pCtMainWin->get_ct_menu().get_actions()) {
        if (not action.run_action or action.desc.empty()) continue;
        if (forToolbar and action.category.empty()) continue;
        if (forToolbar and vec::exists(present, action.id)) continue; // a button is there once
        f_add(action.image, action.id, forToolbar and CtConst::TOOL_STRIP_SORT == action.id ? sort_button_name(&pCtMainWin->get_ct_menu()) : CtString{action.desc});
    }
    const auto chosen = CtDialogs::choose_item_dialog(parent, _("Select Element to Add"), items, 0u, false/*as_grid*/, true/*with_filter*/);
    if (not chosen) return "";
    const std::string key = keys.at(*chosen);
    if (NEW_SUBMENU == key) {
        const CtString name = CtDialogs::img_n_entry_dialog(parent, _("Submenu Name"), "", "ct_add");
        // these have a meaning in the list
        const std::string clean = str::trim(str::replace(str::replace(str::replace(name, ",", " "), "{", ""), "}", "")).raw();
        return clean.empty() ? "" : "{" + clean;
    }
    if (MOVE_TO_PARENT == key) {
        const CtTreeIter chosenNode = CtDialogs::choose_node_dialog(pCtMainWin, _("Select the Target Parent Node"), pCtMainWin->curr_tree_iter());
        if (not chosenNode) return "";
        const std::string name = chosenNode.get_node_name();
        if (name.find_first_of(",{}") != std::string::npos) {
            CtDialogs::error_dialog(_("The name of the node cannot have a comma or braces."), parent);
            return "";
        }
        return MOVE_TO_PARENT + name;
    }
    return key;
}

void CtPrefDlg::_page_toolbar(QVBoxLayout* pPage)
{
    auto pRow = new QHBoxLayout;
    auto pTabs = new QComboBox;
    pTabs->setObjectName("toolbar_tabs");
    for (const CtToolStrip::Tab& tab : CtToolStrip::get_tabs()) pTabs->addItem(tab.name, QString::fromStdString(tab.id));
    pRow->addWidget(new QLabel{_("Tab:")});
    pRow->addWidget(pTabs, 1);
    pPage->addLayout(pRow);
    const auto f_id = [pTabs]() { return pTabs->currentData().toString().toStdString(); };

    auto pEditor = new UiListEditor{_pCtMenu, true/*forToolbar*/};
    pEditor->setObjectName("toolbar_editor");
    const auto f_load = [this, pEditor, f_id]() { pEditor->set_list(CtToolStrip::get_ui_list(_pConfig, f_id())); };
    f_load();
    connect(pTabs, &QComboBox::currentIndexChanged, this, f_load);
    pEditor->onChanged = [this]() { _for_each_window([](CtMainWin* pWin) { pWin->menu_rebuild_tool_strip(); }); };
    QToolButton* pAdd = _button("ct_add", _("Add"));
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    add_editor(pPage, pEditor, pAdd, _button("ct_remove", _("Remove Selected")), pReset);
    connect(pAdd, &QToolButton::clicked, this, [this, pEditor]() {
        const std::string key = choose_entry(*this, _pCtMainWin, *pEditor, true/*forToolbar*/);
        if (not key.empty()) pEditor->add(key);
    });
    connect(pReset, &QToolButton::clicked, this, [this, pEditor, f_id, f_load]() {
        if (not CtDialogs::question_dialog(question_reset(), *this)) return;
        *CtToolStrip::get_ui_list(_pConfig, f_id()) = CtToolStrip::get_default_ui_list(f_id());
        f_load();
        pEditor->onChanged();
    });
}

void CtPrefDlg::_page_menubar(QVBoxLayout* pPage)
{
    auto pRow = new QHBoxLayout;
    auto pMenus = new QComboBox;
    pMenus->setObjectName("menubar_menus");
    QToolButton* pUp = _button("ct_go-up", _("Move Menu Up"));
    QToolButton* pDown = _button("ct_go-down", _("Move Menu Down"));
    pRow->addWidget(new QLabel{_("Menu:")});
    pRow->addWidget(pMenus, 1);
    pRow->addWidget(pUp);
    pRow->addWidget(pDown);
    pPage->addLayout(pRow);
    const auto f_fill = [this, pMenus](const QString& selected) {
        const QSignalBlocker blocker{pMenus};
        pMenus->clear();
        for (const std::string& id : str::split(_pConfig->menubarTopLevelOrder, ",")) {
            if (const CtMenuAction* pAction = _pCtMenu->find_action(id)) pMenus->addItem(CtMenu::mnemonic_remove(pAction->name), QString::fromStdString(id));
        }
        pMenus->setCurrentIndex(std::max(0, pMenus->findData(selected)));
    };
    f_fill("FileMenu");

    auto pEditor = new UiListEditor{_pCtMenu, false/*forToolbar*/};
    pEditor->setObjectName("menubar_editor");
    const auto f_id = [pMenus]() { return pMenus->currentData().toString().toStdString(); };
    const auto f_load = [this, pEditor, f_id]() {
        if (std::string* pUiList = CtMenu::get_menubar_ui_list(_pConfig, f_id())) pEditor->set_list(pUiList);
    };
    f_load();
    connect(pMenus, &QComboBox::currentIndexChanged, this, f_load);
    pEditor->onChanged = [this]() { _for_each_window([](CtMainWin* pWin) { pWin->menu_rebuild_menubar(); }); };
    const auto f_move = [this, pEditor, f_id, f_fill](const int step) {
        std::vector<std::string> order = str::split(_pConfig->menubarTopLevelOrder, ",");
        const std::string id = f_id();
        const auto it = std::find(order.begin(), order.end(), id);
        const auto from = it - order.begin();
        const auto to = from + step;
        if (it == order.end() or to < 0 or to >= static_cast<std::ptrdiff_t>(order.size())) return;
        std::swap(order[static_cast<size_t>(from)], order[static_cast<size_t>(to)]);
        _pConfig->menubarTopLevelOrder = str::join(order, ",");
        f_fill(QString::fromStdString(id));
        pEditor->onChanged();
    };
    connect(pUp, &QToolButton::clicked, this, [f_move]() { f_move(-1); });
    connect(pDown, &QToolButton::clicked, this, [f_move]() { f_move(1); });

    QToolButton* pAdd = _button("ct_add", _("Add"));
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    add_editor(pPage, pEditor, pAdd, _button("ct_remove", _("Remove Selected")), pReset);
    connect(pAdd, &QToolButton::clicked, this, [this, pEditor]() {
        const std::string key = choose_entry(*this, _pCtMainWin, *pEditor, false/*forToolbar*/);
        if (not key.empty()) pEditor->add(key);
    });
    connect(pReset, &QToolButton::clicked, this, [this, pEditor, f_id, f_load]() {
        const std::string id = f_id();
        std::string* pUiList = CtMenu::get_menubar_ui_list(_pConfig, id);
        if (not pUiList or not CtDialogs::question_dialog(question_reset(), *this)) return;
        *pUiList = *CtMenu::get_menubar_ui_list(const_cast<CtConfig*>(&CtConfig::defaults()), id);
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
        {_("Embedded File"), &CtConfig::popupEmbfileUiList},
    };
    auto pRow = new QHBoxLayout;
    auto pMenus = new QComboBox;
    pMenus->setObjectName("context_menus");
    for (const Popup& popup : popups) pMenus->addItem(popup.name);
    pRow->addWidget(new QLabel{_("Context Menu:")});
    pRow->addWidget(pMenus, 1);
    pPage->addLayout(pRow);

    // The menus are made when they are opened, so nothing has to be done after a change
    auto pEditor = new UiListEditor{_pCtMenu, false/*forToolbar*/};
    pEditor->setObjectName("context_editor");
    const auto f_load = [this, pEditor, pMenus]() {
        const auto pUiList = popups.at(static_cast<size_t>(pMenus->currentIndex())).pUiList;
        pEditor->set_list(&(_pConfig->*pUiList));
    };
    f_load();
    connect(pMenus, &QComboBox::currentIndexChanged, this, f_load);
    QToolButton* pAdd = _button("ct_add", _("Add"));
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    add_editor(pPage, pEditor, pAdd, _button("ct_remove", _("Remove Selected")), pReset);
    connect(pAdd, &QToolButton::clicked, this, [this, pEditor]() {
        const std::string key = choose_entry(*this, _pCtMainWin, *pEditor, false/*forToolbar*/);
        if (not key.empty()) pEditor->add(key);
    });
    connect(pReset, &QToolButton::clicked, this, [this, pMenus, f_load]() {
        if (not CtDialogs::question_dialog(question_reset(), *this)) return;
        const auto pUiList = popups.at(static_cast<size_t>(pMenus->currentIndex())).pUiList;
        _pConfig->*pUiList = CtConfig::defaults().*pUiList;
        f_load();
    });
}
