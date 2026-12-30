/*
 * ct_dialogs_link.cc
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

#include "ct_buffer_converter.h"
#include "ct_config.h"
#include "ct_dialog_widgets.h"
#include "ct_dialogs.h"
#include "ct_headings.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_storage_control.h"
#include "ct_tree_view.h"
#include <QComboBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace {

// The headings of a page and the names of its anchors, also the ones inside the cells of the tables
std::vector<CtString> anchor_names(const CtTreeIter& treeIter)
{
    std::vector<CtString> names;
    const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
    if (not pBuffer) return names;
    for (const CtHeading& heading : CtHeadings::of_page(pBuffer)) names.push_back(heading.anchor_name());
    const auto f_object = [&names](const CtWidgetDesc& desc) {
        if (CtAnchWidgType::ImageAnchor == desc.type and 0 == CtStrUtil::is_header_anchor_name(desc.getAnchorName())) names.push_back(desc.getAnchorName());
    };
    const CtNodeContent content = buildContentFromBuffer(pBuffer);
    for (const CtContentElement& element : content.getElements()) {
        if (not element.isWidget()) continue;
        f_object(element.widget);
        for (const auto& row : element.widget.richTableData) {
            for (const CtCellContent& cell : row) {
                for (const CtWidgetDesc& desc : cell.embeddedWidgets) f_object(desc);
            }
        }
    }
    return names;
}

// Enter in the field goes to the node that was found, and does not close the window
class FindNodeField : public QLineEdit
{
public:
    std::function<void()> fDone;
protected:
    void keyPressEvent(QKeyEvent* pEvent) override {
        if (Qt::Key_Return == pEvent->key() or Qt::Key_Enter == pEvent->key()) fDone();
        else QLineEdit::keyPressEvent(pEvent);
    }
};

// The places of a node where a link can go. They are looked for when the list is going to be used
class PlaceCombo : public QComboBox
{
public:
    std::function<void()> fFill;
    void showPopup() override {
        if (fFill) fFill();
        QComboBox::showPopup();
    }
protected:
    void focusInEvent(QFocusEvent* pEvent) override {
        if (fFill and Qt::PopupFocusReason != pEvent->reason()) fFill(); // for the arrow keys
        QComboBox::focusInEvent(pEvent);
    }
};

} // namespace

bool CtDialogs::link_handle_dialog(CtMainWin& ctMainWin, const bool isNew, CtLinkEntry& link_entry)
{
    CtConfig* pCtConfig = ctMainWin.get_ct_config();
    CtTreeStore& treeStore = ctMainWin.get_tree_store();
    if (CtLinkType::None == link_entry.type) link_entry.type = CtLinkType::Webs;

    QDialog dialog{&ctMainWin};
    dialog.setObjectName("link");
    dialog.setWindowTitle(_("Link"));
    auto pLayout = new QVBoxLayout{&dialog};
    pLayout->setContentsMargins(16, 14, 16, 14);
    pLayout->setSpacing(12);
    const std::vector<CtLinkType> types{CtLinkType::Webs, CtLinkType::File, CtLinkType::Fold, CtLinkType::Node};
    auto pType = new CtChoiceBar{{_("Website"), _("File"), _("Folder"), _("Node")},
                                 static_cast<int>(std::find(types.begin(), types.end(), link_entry.type) - types.begin())};
    pType->setObjectName("link_type");
    pLayout->addWidget(pType);

    // ---- a website, a file, a folder
    struct Target { QWidget* pRow; QLineEdit* pEntry; QPushButton* pBrowse; };
    const auto f_target = [&](const char* id, const CtString& text, const CtString& hint, const bool canBrowse) {
        Target target{new QWidget, new QLineEdit{text}, nullptr};
        target.pEntry->setObjectName(id);
        target.pEntry->setPlaceholderText(hint);
        auto pRow = new QHBoxLayout{target.pRow};
        pRow->setContentsMargins(0, 0, 0, 0);
        pRow->addWidget(target.pEntry, 1);
        if (canBrowse) {
            target.pBrowse = new QPushButton{CtIcons::command_icon("ct_open"), QString{}};
            target.pBrowse->setAutoDefault(false);
            pRow->addWidget(target.pBrowse);
        }
        pLayout->addWidget(target.pRow);
        return target;
    };
    const Target webs = f_target("link_website", link_entry.webs, "https://", false);
    const Target file = f_target("link_file", link_entry.file, "", true);
    const Target fold = f_target("link_folder", link_entry.fold, "", true);

    // ---- a node
    auto pNodePart = new QWidget;
    auto pNodeLayout = new QVBoxLayout{pNodePart};
    pNodeLayout->setContentsMargins(0, 0, 0, 0);
    pNodeLayout->setSpacing(8);
    auto pFind = new FindNodeField;
    pFind->setObjectName("link_find_node");
    pFind->setPlaceholderText(_("Find a node"));
    pFind->setClearButtonEnabled(true);
    pNodeLayout->addWidget(pFind);
    auto pTree = new CtTreeView{pCtConfig};
    pTree->set_theme_colours();
    pTree->set_tree_store(&treeStore);
    pTree->setDragEnabled(false);
    pTree->setAcceptDrops(false);
    treeStore.treeview_set_tree_expanded_collapsed_string(treeStore.treeview_get_tree_expanded_collapsed_string(ctMainWin.get_tree_view()), *pTree);
    CtTreeIter selectedIter = treeStore.get_node_from_node_id(link_entry.node_id);
    if (not selectedIter) selectedIter = ctMainWin.curr_tree_iter();
    if (not selectedIter) selectedIter = treeStore.get_iter_first();
    if (selectedIter) pTree->set_cursor_safe(selectedIter);
    pNodeLayout->addWidget(pTree, 1);
    auto pPlace = new PlaceCombo;
    pPlace->setObjectName("link_place");
    pPlace->setMaxVisibleItems(20);
    pPlace->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto pPlaceLabel = new QLabel{_("Place in the Page")};
    pPlaceLabel->setBuddy(pPlace);
    pNodeLayout->addWidget(pPlaceLabel);
    pNodeLayout->addWidget(pPlace);
    pLayout->addWidget(pNodePart, 1);
    pLayout->addStretch();

    const auto f_add_place = [pPlace](const CtString& name) {
        const size_t space = name.find(" ");
        // of h2-1 Fruit, only the level and the text
        if (CtString::npos != space and 0 != CtStrUtil::is_header_anchor_name(name.substr(0, space))) {
            pPlace->addItem(CtIcons::command_icon("ct_fmt-txt-" + name.raw().substr(0, 2)), name.substr(space + 1), QString{name});
        }
        else pPlace->addItem(CtIcons::command_icon("ct_anchor"), name, QString{name});
    };
    const auto f_only_start = [pPlace]() {
        pPlace->clear();
        pPlace->addItem(_("Start of the Page"), QString{});
    };
    f_only_start();
    if (not link_entry.anch.empty()) {
        f_add_place(link_entry.anch);
        pPlace->setCurrentIndex(1);
    }
    pPlace->fFill = [&]() {
        const CtString chosen = pPlace->currentData().toString();
        f_only_start();
        const CtTreeIter treeIter = pTree->get_selected();
        if (treeIter) for (const CtString& name : anchor_names(treeIter)) f_add_place(name);
        if (chosen.empty()) return;
        // one that is not in the node any more stays until another one is chosen
        if (pPlace->findData(QString{chosen}) < 0) f_add_place(chosen);
        pPlace->setCurrentIndex(pPlace->findData(QString{chosen}));
    };
    pTree->signal_cursor_changed().connect(f_only_start);
    pFind->fDone = [pTree]() { pTree->setFocus(); };
    QObject::connect(pFind, &QLineEdit::textChanged, &dialog, [&](const QString& text) {
        pTree->set_filter(text);
        if (const CtTreeIter found = pTree->get_marked_match()) pTree->set_cursor_safe(found);
    });

    const auto f_show_type = [&]() {
        link_entry.type = types[static_cast<size_t>(pType->get_chosen())];
        const bool isNode = CtLinkType::Node == link_entry.type;
        for (const auto& [type, target] : {std::pair{CtLinkType::Webs, webs}, std::pair{CtLinkType::File, file}, std::pair{CtLinkType::Fold, fold}}) {
            target.pRow->setVisible(type == link_entry.type);
            if (type != link_entry.type) continue;
            target.pEntry->setFocus();
            target.pEntry->selectAll();
        }
        pNodePart->setVisible(isNode);
        if (isNode) pTree->setFocus();
        pLayout->activate();
        dialog.resize(std::max(520, dialog.width()), isNode ? 520 : dialog.minimumSizeHint().height());
    };
    pType->signal_chosen().connect([&](const int) { f_show_type(); });

    const auto f_path_to_link = [&](std::string path) {
        if (pCtConfig->linksRelative) path = fs::relative(path, ctMainWin.get_ct_storage()->get_file_dir()).string();
        return QString::fromStdString(path);
    };
    QObject::connect(file.pBrowse, &QPushButton::clicked, &dialog, [&]() {
        CtFileSelectArgs args{};
        args.curr_folder = pCtConfig->pickDirFile;
        const std::string path = file_select_dialog(&dialog, args);
        if (path.empty()) return;
        pCtConfig->pickDirFile = fs::path_get_dirname(path);
        file.pEntry->setText(f_path_to_link(path));
    });
    QObject::connect(fold.pBrowse, &QPushButton::clicked, &dialog, [&]() {
        const std::string path = folder_select_dialog(&dialog, pCtConfig->pickDirFile);
        if (path.empty()) return;
        pCtConfig->pickDirFile = path;
        fold.pEntry->setText(f_path_to_link(path));
    });
    QTimer::singleShot(0, &dialog, f_show_type); // the row of buttons is there

    if (not run_ok_cancel(dialog, pLayout, isNew ? CtString{_("Insert Link")} : CtString{})) return false;
    link_entry.webs = webs.pEntry->text().trimmed();
    link_entry.file = file.pEntry->text().trimmed();
    link_entry.fold = fold.pEntry->text().trimmed();
    link_entry.anch = CtString{pPlace->currentData().toString()};
    if (const CtTreeIter treeIter = pTree->get_selected()) link_entry.node_id = treeIter.get_node_id();
    return true;
}
