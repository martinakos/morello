/*
 * ct_pref_dlg_kb_shortcuts.cc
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
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QRadioButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

// False when it is cancelled
static bool edit_shortcut_dialog(QWidget& parent, const CtString& title, std::string& shortcut, const std::string& builtIn, QToolButton* pReset)
{
    QDialog dialog{&parent};
    dialog.setWindowTitle(_("Edit Keyboard Shortcut"));
    dialog.setMinimumWidth(400);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pNone = new QRadioButton{_("No Keyboard Shortcut")};
    auto pSome = new QRadioButton{_("Press the Keys")};
    auto pKeys = new QKeySequenceEdit;
    auto pRow = new QHBoxLayout;
    pRow->addWidget(pSome);
    pRow->addWidget(pKeys, 1);
    pRow->addWidget(pReset);
    pLayout->addWidget(new QLabel{title});
    pLayout->addWidget(pNone);
    pLayout->addLayout(pRow);
    const auto f_show = [=](const std::string& value) {
        pKeys->setKeySequence(CtMenu::shortcut_to_qt(value));
        (value.empty() ? pNone : pSome)->setChecked(true);
    };
    f_show(shortcut);
    QObject::connect(pReset, &QToolButton::clicked, &dialog, [f_show, builtIn]() { f_show(builtIn); });
    QObject::connect(pKeys, &QKeySequenceEdit::keySequenceChanged, &dialog, [pKeys, pSome](const QKeySequence& keys) {
        if (keys.isEmpty()) return;
        pSome->setChecked(true);
        if (keys.count() > 1) pKeys->setKeySequence(QKeySequence{keys[static_cast<uint>(keys.count() - 1)]}); // the last one wins
    });
    pKeys->setFocus();
    if (not CtDialogs::run_ok_cancel(dialog, pLayout)) return false;
    shortcut = pSome->isChecked() ? CtMenu::shortcut_from_qt(pKeys->keySequence()) : "";
    return true;
}

void CtPrefDlg::_page_kb_shortcuts(QVBoxLayout* pPage)
{
    auto pFilter = new QLineEdit;
    pFilter->setObjectName("shortcut_filter");
    pFilter->setPlaceholderText(_("Search"));
    pFilter->setClearButtonEnabled(true);
    auto pTree = new QTreeWidget;
    pTree->setObjectName("shortcuts");
    pTree->setColumnCount(2);
    pTree->setHeaderHidden(true);
    pTree->setFrameShape(QFrame::NoFrame);
    pTree->setIconSize(QSize{20, 20});
    // the keys are before the description
    pTree->header()->moveSection(1, 0);
    pTree->setTreePosition(1);
    pTree->setMinimumHeight(300);
    pTree->header()->setStretchLastSection(false);
    pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    pTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    QTreeWidgetItem* pCategory{nullptr};
    std::string category;
    for (const CtMenuAction& action : _pCtMenu->get_actions()) {
        if (action.category.empty() or not action.run_action) continue;
        if (not pCategory or action.category != category) {
            category = action.category;
            pCategory = new QTreeWidgetItem{pTree, QStringList{QString::fromStdString(category)}};
            pCategory->setFlags(Qt::ItemIsEnabled);
            pCategory->setForeground(0, palette().color(QPalette::Disabled, QPalette::Text));
        }
        auto pItem = new QTreeWidgetItem{pCategory, QStringList{QString::fromStdString(action.desc)}};
        pItem->setIcon(1, CtIcons::command_icon(action.image, action.id));
        pItem->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        pItem->setData(0, Qt::UserRole, QString::fromStdString(action.id));
    }
    pTree->expandAll();
    const auto f_show = [this, pTree]() {
        for (QTreeWidgetItemIterator it{pTree}; *it; ++it) {
            const std::string id = (*it)->data(0, Qt::UserRole).toString().toStdString();
            const CtMenuAction* pAction = id.empty() ? nullptr : _pCtMenu->find_action(id);
            if (not pAction) continue;
            (*it)->setText(1, _pCtMenu->get_shortcut_text(id));
            QFont font = pTree->font();
            font.setBold(pAction->is_shortcut_overridden(_pConfig));
            (*it)->setFont(0, font);
            (*it)->setFont(1, font);
        }
    };
    f_show();
    const auto f_changed = [this, f_show]() {
        _for_each_window([](CtMainWin* pWin) { pWin->get_ct_menu().update_shortcuts(); });
        f_show();
    };
    connect(pFilter, &QLineEdit::textChanged, pTree, [pTree](const QString& text) {
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* pTop = pTree->topLevelItem(i);
            bool some{false};
            for (int j = 0; j < pTop->childCount(); ++j) {
                QTreeWidgetItem* pItem = pTop->child(j);
                const bool found = pItem->text(0).contains(text, Qt::CaseInsensitive) or pItem->text(1).contains(text, Qt::CaseInsensitive);
                pItem->setHidden(not found);
                some = some or found;
            }
            pTop->setHidden(not some);
        }
    });

    QToolButton* pEdit = _button("ct_edit", _("Change Selected"));
    pEdit->setEnabled(false);
    const auto f_edit = [this, pTree, f_changed]() {
        const QTreeWidgetItem* pItem = pTree->currentItem();
        const CtMenuAction* pAction = pItem ? _pCtMenu->find_action(pItem->data(0, Qt::UserRole).toString().toStdString()) : nullptr;
        if (not pAction) return;
        std::string shortcut = pAction->get_shortcut(_pConfig);
        if (not edit_shortcut_dialog(*this, pAction->desc, shortcut, pAction->built_in_shortcut, _button("ct_undo", _("Reset to Default")))) return;
        const QKeySequence keys = CtMenu::shortcut_to_qt(shortcut);
        if (keys == CtMenu::shortcut_to_qt(pAction->get_shortcut(_pConfig))) return;
        for (const CtMenuAction& other : _pCtMenu->get_actions()) {
            if (keys.isEmpty()) break;
            if (other.id == pAction->id or not other.run_action or keys != CtMenu::shortcut_to_qt(other.get_shortcut(_pConfig))) continue;
            const CtString message = str::format(_("The Keyboard Shortcut '%s' is already in use."), CtString{keys.toString(QKeySequence::NativeText)}) + "\n\n" +
                                     str::format(_("The current associated action is '%s'"), CtMenu::mnemonic_remove(other.name)) + "\n\n" +
                                     _("Do you want to steal the shortcut?").raw();
            if (not CtDialogs::question_dialog(message, *this)) return;
            _pConfig->customKbShortcuts[other.id] = "";
        }
        if (keys == CtMenu::shortcut_to_qt(pAction->built_in_shortcut)) _pConfig->customKbShortcuts.erase(pAction->id);
        else _pConfig->customKbShortcuts[pAction->id] = shortcut;
        f_changed();
    };
    connect(pEdit, &QToolButton::clicked, this, f_edit);
    connect(pTree, &QTreeWidget::itemActivated, this, f_edit);
    connect(pTree, &QTreeWidget::currentItemChanged, pEdit, [pEdit](const QTreeWidgetItem* pItem) {
        pEdit->setEnabled(pItem and pItem->data(0, Qt::UserRole).isValid());
    });
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    pReset->setObjectName("shortcuts_reset");
    connect(pReset, &QToolButton::clicked, this, [this, f_changed]() {
        if (not CtDialogs::question_dialog(question_reset(), *this)) return;
        _pConfig->customKbShortcuts.clear();
        f_changed();
    });

    pPage->setContentsMargins(0, 0, 0, 0);
    pPage->setSpacing(1);
    auto pLine = new QFrame;
    pLine->setFrameShape(QFrame::VLine);
    pLine->setFixedWidth(1);
    auto pButtons = new QVBoxLayout;
    pButtons->setContentsMargins(1, 0, 1, 1);
    pButtons->addWidget(pEdit);
    pButtons->addStretch();
    pButtons->addWidget(pReset);
    auto pRow = new QHBoxLayout;
    pRow->setSpacing(0);
    pRow->addWidget(pTree, 1);
    pRow->addWidget(pLine);
    pRow->addLayout(pButtons);
    pPage->addWidget(pFilter);
    pPage->addLayout(pRow, 1);
}
