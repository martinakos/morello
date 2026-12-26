/*
 * ct_dialogs_link.cc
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

#include "ct_buffer_converter.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_storage_control.h"
#include "ct_tree_view.h"
#include <QButtonGroup>
#include <QDialog>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace {

// The names of the anchors of a page, also inside the cells of the tables
std::vector<CtString> anchor_names(const CtTreeIter& treeIter)
{
    std::vector<CtString> names;
    const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
    if (not pBuffer) return names;
    const auto f_object = [&names](const CtWidgetDesc& desc) {
        if (CtAnchWidgType::ImageAnchor == desc.type) names.push_back(desc.getAnchorName());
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

} // namespace

bool CtDialogs::link_handle_dialog(CtMainWin& ctMainWin, const CtString& title, CtLinkEntry& link_entry)
{
    CtConfig* pCtConfig = ctMainWin.get_ct_config();
    CtTreeStore& treeStore = ctMainWin.get_tree_store();
    if (CtLinkType::None == link_entry.type) link_entry.type = CtLinkType::Webs;

    QDialog dialog{&ctMainWin};
    dialog.setWindowTitle(title);
    dialog.resize(700, 500);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pGroup = new QButtonGroup{&dialog};
    const auto f_add_type = [&](const CtLinkType type, const char* icon, const CtString& label, const std::initializer_list<QWidget*> fields) {
        auto pImage = new QLabel;
        pImage->setPixmap(CtIcons::pixmap(icon, 16, dialog.devicePixelRatioF()));
        auto pRadio = new QRadioButton{label};
        pRadio->setChecked(type == link_entry.type);
        pGroup->addButton(pRadio, static_cast<int>(type));
        auto pRow = new QHBoxLayout;
        pRow->addWidget(pImage);
        pRow->addWidget(pRadio);
        for (QWidget* pField : fields) pRow->addWidget(pField, qobject_cast<QLineEdit*>(pField) ? 1 : 0);
        if (0u == fields.size()) pRow->addStretch();
        pLayout->addLayout(pRow);
    };
    const auto f_browse_button = [&](const char* icon) {
        auto pButton = new QPushButton{CtIcons::icon(icon), QString{}};
        pButton->setAutoDefault(false);
        return pButton;
    };
    auto pEntryWebs = new QLineEdit{link_entry.webs};
    auto pEntryFile = new QLineEdit{link_entry.file};
    auto pBrowseFile = f_browse_button("ct_find");
    auto pEntryFold = new QLineEdit{link_entry.fold};
    auto pBrowseFold = f_browse_button("ct_find");
    f_add_type(CtLinkType::Webs, "ct_link_website", _("To WebSite"), {pEntryWebs});
    f_add_type(CtLinkType::File, "ct_file", _("To File"), {pEntryFile, pBrowseFile});
    f_add_type(CtLinkType::Fold, "ct_directory", _("To Folder"), {pEntryFold, pBrowseFold});
    f_add_type(CtLinkType::Node, CtConst::APP_BIN_NAME, _("To Node"), {});

    auto pNodePart = new QWidget;
    auto pNodeLayout = new QHBoxLayout{pNodePart};
    pNodeLayout->setContentsMargins(0, 0, 0, 0);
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
    auto pAnchorBox = group_box(_("Anchor Name (optional)"));
    auto pAnchorLayout = new QHBoxLayout{pAnchorBox};
    auto pEntryAnchor = new QLineEdit{link_entry.anch};
    auto pBrowseAnchor = f_browse_button("ct_anchor");
    auto pSearchAnchor = f_browse_button("ct_find");
    pSearchAnchor->setToolTip(_("Find"));
    pSearchAnchor->setEnabled(not link_entry.anch.empty());
    pAnchorLayout->setContentsMargins(0, 0, 0, 0);
    pAnchorLayout->addWidget(pEntryAnchor);
    pAnchorLayout->addWidget(pBrowseAnchor);
    pAnchorLayout->addWidget(pSearchAnchor);
    pNodeLayout->addWidget(pTree, 1);
    pAnchorBox->setFixedWidth(240);
    pNodeLayout->addWidget(pAnchorBox, 0, Qt::AlignVCenter);
    pLayout->addWidget(pNodePart, 1);

    const auto f_type_changed = [&](const CtLinkType type) {
        link_entry.type = type;
        pEntryWebs->setEnabled(CtLinkType::Webs == type);
        pEntryFile->setEnabled(CtLinkType::File == type);
        pBrowseFile->setEnabled(CtLinkType::File == type);
        pEntryFold->setEnabled(CtLinkType::Fold == type);
        pBrowseFold->setEnabled(CtLinkType::Fold == type);
        pNodePart->setEnabled(CtLinkType::Node == type);
        if (CtLinkType::Node == type) pTree->setFocus();
        else {
            QLineEdit* const pEntry = CtLinkType::Webs == type ? pEntryWebs : CtLinkType::File == type ? pEntryFile : pEntryFold;
            pEntry->setFocus();
            pEntry->selectAll();
        }
    };
    QObject::connect(pGroup, &QButtonGroup::idToggled, &dialog, [&](const int id, const bool on) { if (on) f_type_changed(static_cast<CtLinkType>(id)); });
    f_type_changed(link_entry.type);

    const auto f_path_to_link = [&](std::string path) {
        if (pCtConfig->linksRelative) path = fs::relative(path, ctMainWin.get_ct_storage()->get_file_dir()).string();
        return QString::fromStdString(path);
    };
    QObject::connect(pBrowseFile, &QPushButton::clicked, &dialog, [&]() {
        CtFileSelectArgs args{};
        args.curr_folder = pCtConfig->pickDirFile;
        const std::string path = file_select_dialog(&dialog, args);
        if (path.empty()) return;
        pCtConfig->pickDirFile = fs::path_get_dirname(path);
        pEntryFile->setText(f_path_to_link(path));
    });
    QObject::connect(pBrowseFold, &QPushButton::clicked, &dialog, [&]() {
        const std::string path = folder_select_dialog(&dialog, pCtConfig->pickDirFile);
        if (path.empty()) return;
        pCtConfig->pickDirFile = path;
        pEntryFold->setText(f_path_to_link(path));
    });
    QObject::connect(pBrowseAnchor, &QPushButton::clicked, &dialog, [&]() {
        const CtTreeIter treeIter = pTree->get_selected();
        if (not treeIter) {
            warning_dialog(_("No Node is Selected"), dialog);
            return;
        }
        const std::vector<CtString> names = anchor_names(treeIter);
        if (names.empty()) {
            info_dialog(_("There are No Anchors in the Selected Node."), dialog);
            return;
        }
        std::vector<CtChooseItem> items;
        for (const CtString& name : names) items.push_back(CtChooseItem{"ct_anchor", name});
        if (const auto chosen = choose_item_dialog(dialog, _("Choose Existing Anchor"), items)) pEntryAnchor->setText(names.at(*chosen));
    });
    QObject::connect(pEntryAnchor, &QLineEdit::textChanged, &dialog, [&](const QString& text) { pSearchAnchor->setEnabled(not text.isEmpty()); });
    int64_t lastFoundId{0};
    QObject::connect(pSearchAnchor, &QPushButton::clicked, &dialog, [&]() {
        // The next page that has the anchor, starting again from the first one
        const CtString name = pEntryAnchor->text();
        for (const bool fromStart : {false, true}) {
            if (fromStart and 0 == lastFoundId) break;
            bool started = fromStart or 0 == lastFoundId;
            const bool found = treeStore.foreach([&](CtTreeIter& treeIter) {
                if (not started) {
                    started = treeIter.get_node_id() == lastFoundId;
                    return false;
                }
                if (not vec::exists(anchor_names(treeIter), name)) return false;
                pTree->set_cursor_safe(treeIter);
                lastFoundId = treeIter.get_node_id();
                return true;
            });
            if (found) return;
        }
        info_dialog(str::format(_("The pattern '%s' was not found"), name), dialog);
    });

    if (not run_ok_cancel(dialog, pLayout)) return false;
    link_entry.webs = pEntryWebs->text().trimmed();
    link_entry.file = pEntryFile->text().trimmed();
    link_entry.fold = pEntryFold->text().trimmed();
    link_entry.anch = pEntryAnchor->text().trimmed();
    if (const CtTreeIter treeIter = pTree->get_selected()) link_entry.node_id = treeIter.get_node_id();
    return true;
}
