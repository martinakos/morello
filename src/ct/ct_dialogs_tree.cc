/*
 * ct_dialogs_tree.cc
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
#include "ct_protected_area.h"
#include "ct_tree_view.h"
#include "ct_treestore.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <QVBoxLayout>

namespace {

struct SubtreeStats
{
    size_t bytes{0u};
    int    images{0};
    int    imagesScanned{0};
};

void add_object_stats(const CtWidgetDesc& desc, SubtreeStats& stats)
{
    stats.bytes += desc.contentData.size();
    if (CtAnchWidgType::ImagePng == desc.type) {
        ++stats.images;
        if (not desc.getProperty("ocr_boxes").empty()) ++stats.imagesScanned;
    }
    for (const auto& row : desc.richTableData) {
        for (const CtCellContent& cell : row) {
            stats.bytes += cell.getPlainText().bytes();
            for (const CtWidgetDesc& cellObject : cell.embeddedWidgets) add_object_stats(cellObject, stats);
        }
    }
}

void add_subtree_stats(const CtTreeIter& treeIter, SubtreeStats& stats)
{
    stats.bytes += treeIter.get_node_name().bytes() + treeIter.get_node_tags().bytes();
    if (const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer()) {
        const CtNodeContent content = buildContentFromBuffer(pBuffer);
        for (const CtContentElement& element : content.getElements()) {
            if (element.isWidget()) add_object_stats(element.widget, stats);
            else stats.bytes += element.textSpan.text.bytes();
        }
    }
    for (CtTreeIter childIter = treeIter.first_child(); childIter; ++childIter) add_subtree_stats(childIter, stats);
}

CtString format_size(const size_t bytes)
{
    if (bytes < 1024u) return std::to_string(bytes) + " B";
    if (bytes < 1024u * 1024u) return QString::number(static_cast<double>(bytes) / 1024.0, 'f', 1) + " KB";
    return QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0), 'f', 1) + " MB";
}

QIcon colour_icon(const QColor& colour)
{
    QPixmap pixmap{30, 18};
    pixmap.fill(colour);
    return pixmap;
}

} // namespace

bool CtDialogs::node_prop_dialog(const CtString& title, CtMainWin* pCtMainWin, CtNodeData& nodeData, const std::set<CtString>& tags_set)
{
    CtConfig* pCtConfig = pCtMainWin->get_ct_config();
    CtTreeStore& treeStore = pCtMainWin->get_tree_store();
    QDialog dialog{pCtMainWin};
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(420);
    auto pLayout = new QVBoxLayout{&dialog};

    // ---- name
    auto pNameBox = group_box(_("Node Name"));
    auto pNameLayout = new QVBoxLayout{pNameBox};
    auto pEntryName = new QLineEdit{nodeData.name};
    pNameLayout->addWidget(pEntryName);
    auto pStyleLayout = new QHBoxLayout;
    const auto f_check = [](const CtString& label, const bool on, QBoxLayout* pTo) {
        auto pCheck = new QCheckBox{label};
        pCheck->setChecked(on);
        pTo->addWidget(pCheck);
        return pCheck;
    };
    auto pBold = f_check(_("Bold"), nodeData.isBold, pStyleLayout);
    auto pItalic = f_check(_("Italic"), nodeData.isItalic, pStyleLayout);
    auto pUnderline = f_check(_("Underline"), nodeData.isUnderline, pStyleLayout);
    auto pStrikethrough = f_check(_("Strikethrough"), nodeData.isStrikethrough, pStyleLayout);
    pStyleLayout->addStretch();
    pNameLayout->addLayout(pStyleLayout);

    auto pLookGrid = new QGridLayout;
    pLookGrid->setHorizontalSpacing(8);
    pNameLayout->addLayout(pLookGrid);
    CtString colour = not nodeData.foregroundRgb24.empty() ? CtString{nodeData.foregroundRgb24} :
                      not pCtConfig->currColour_nn.empty() ? pCtConfig->currColour_nn : CtString{"red"};
    auto pUseColour = new QCheckBox{_("Use Selected Color")};
    pUseColour->setChecked(not nodeData.foregroundRgb24.empty());
    auto pColour = new QPushButton{colour_icon(to_qcolor(colour)), QString{}};
    pColour->setIconSize(QSize{30, 18});
    pColour->setAutoDefault(false);
    pColour->setEnabled(pUseColour->isChecked());
    pLookGrid->addWidget(pUseColour, 0, 0);
    pLookGrid->addWidget(pColour, 0, 1);
    auto pUseIcon = new QCheckBox{_("Use Selected Icon")};
    pUseIcon->setChecked(nodeData.customIconId > 0 and nodeData.customIconId < static_cast<uint32_t>(CtStockIcon::size()));
    int iconId = pUseIcon->isChecked() ? static_cast<int>(nodeData.customIconId) : pCtConfig->lastIconSel;
    if (iconId <= 0 or iconId >= static_cast<int>(CtStockIcon::size())) iconId = CtConst::NODE_CUSTOM_ICONS_ORDERED.front();
    auto pIcon = new QPushButton{CtIcons::icon(CtStockIcon::at(iconId)), QString{}};
    pIcon->setFixedWidth(pColour->sizeHint().width());
    pIcon->setAutoDefault(false);
    pIcon->setEnabled(pUseIcon->isChecked());
    pLookGrid->addWidget(pUseIcon, 1, 0);
    pLookGrid->addWidget(pIcon, 1, 1);
    pLookGrid->setColumnStretch(2, 1);
    pLayout->addWidget(pNameBox);
    QObject::connect(pUseColour, &QCheckBox::toggled, pColour, &QWidget::setEnabled);
    QObject::connect(pUseIcon, &QCheckBox::toggled, pIcon, &QWidget::setEnabled);
    QObject::connect(pColour, &QPushButton::clicked, &dialog, [&]() {
        if (CtPickDlgState::SELECTED == colour_pick_dialog(pCtMainWin, _("Pick a Color"), colour, false/*allow_remove_colour*/)) {
            pColour->setIcon(colour_icon(to_qcolor(colour)));
        }
    });
    QObject::connect(pIcon, &QPushButton::clicked, &dialog, [&]() {
        std::vector<CtChooseItem> items;
        size_t selected{0u};
        for (const int id : CtConst::NODE_CUSTOM_ICONS_ORDERED) {
            if (id == iconId) selected = items.size();
            items.push_back(CtChooseItem{CtStockIcon::at(id), {}});
        }
        if (const auto chosen = choose_item_dialog(dialog, _("Select Node Icon"), items, selected, true/*as_grid*/)) {
            iconId = CtConst::NODE_CUSTOM_ICONS_ORDERED.at(*chosen);
            pIcon->setIcon(CtIcons::icon(CtStockIcon::at(iconId)));
        }
    });

    // ---- tags
    auto pTagsBox = group_box(_("Tags for Searching"));
    auto pTagsLayout = new QHBoxLayout{pTagsBox};
    auto pEntryTags = new QLineEdit{nodeData.tags};
    auto pBrowseTags = new QPushButton{CtIcons::icon("ct_find"), QString{}};
    pBrowseTags->setToolTip(_("Choose Existing Tag"));
    pBrowseTags->setAutoDefault(false);
    pBrowseTags->setEnabled(not tags_set.empty());
    pTagsLayout->addWidget(pEntryTags);
    pTagsLayout->addWidget(pBrowseTags);
    pLayout->addWidget(pTagsBox);
    QObject::connect(pBrowseTags, &QPushButton::clicked, &dialog, [&]() {
        std::vector<CtChooseItem> items;
        for (const CtString& tag : tags_set) items.push_back(CtChooseItem{"", tag});
        if (const auto chosen = choose_item_dialog(dialog, _("Choose Existing Tag"), items)) {
            pEntryTags->setText((pEntryTags->text().trimmed() + QString{" "} + QString{items.at(*chosen).text}).trimmed());
        }
    });

    // ---- the rest
    const auto f_two_checks = [&](const CtString& label, const bool me, const bool subnodes) {
        auto pRow = new QHBoxLayout;
        pRow->addStretch();
        pRow->addWidget(new QLabel{label});
        QCheckBox* pMe = f_check(_("This Node"), me, pRow);
        QCheckBox* pSubnodes = f_check(_("The Subnodes"), subnodes, pRow);
        pRow->addStretch();
        pLayout->addLayout(pRow);
        return std::make_pair(pMe, pSubnodes);
    };
    const auto [pExcludeMe, pExcludeChildren] = f_two_checks(_("Exclude from Searches"), nodeData.excludeMeFromSearch, nodeData.excludeChildrenFromSearch);
    const auto [pHideMe, pHideChildren] = f_two_checks(_("Hide from AI Agents"), nodeData.hideMeFromAgent, nodeData.hideChildrenFromAgent);
    auto pLastRow = new QHBoxLayout;
    auto pReadOnly = f_check(_("Read Only"), nodeData.isReadOnly, pLastRow);
    auto pLineWrap = f_check(_("Wrap Lines"), nodeData.lineWrap, pLastRow);
    pLastRow->addStretch();
    pLayout->addLayout(pLastRow);

    // The protection is shown here, and changed in the menu Tree, that asks for the password
    const CtTreeIter currIter = treeStore.get_node_from_node_id(nodeData.nodeId);
    const CtProtectedAreas& areas = pCtMainWin->get_protected_areas();
    if (areas.is_protected_root(nodeData.nodeId)) {
        const bool isUnlocked = areas.is_unlocked(nodeData.nodeId);
        auto pImage = new QLabel;
        pImage->setPixmap(CtIcons::pixmap(isUnlocked ? "ct_keys" : "ct_shield", 20, dialog.devicePixelRatioF()));
        pLastRow->addWidget(pImage);
        pLastRow->addWidget(new QLabel{isUnlocked ? _("Password Protected (unlocked)") : _("Password Protected (locked)")});
    }
    else if (currIter) {
        const int64_t areaId = areas.enclosing_area_id(currIter);
        if (0 != areaId) pLastRow->addWidget(new QLabel{CtString{str::format(_("Inside the protected area '%s'"), treeStore.get_node_name_from_node_id(areaId))}});
    }
    if (currIter) {
        const CtString idText = CtString{_("Unique Id")} + ": " + std::to_string(nodeData.nodeId);
        auto pInfo = new QLabel{idText + "  —  " + _("Total Size") + _(": ") + _("…") + "\n" + _("Images") + _(": ") + _("…")};
        pInfo->setTextFormat(Qt::PlainText);
        pInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
        pLayout->addWidget(pInfo);
        // All the pages below are read for this, and the dialog does not wait for it
        QTimer::singleShot(50, pInfo, [pInfo, currIter, idText]() {
            SubtreeStats stats;
            add_subtree_stats(currIter, stats);
            CtString text = idText + "  —  " + _("Total Size") + _(": ") + format_size(stats.bytes) + "\n" + _("Images") + _(": ");
            if (stats.images > 0) {
                text += std::to_string(stats.images) + "  —  " + _("OCR Scanned") + _(": ") +
                        std::to_string(stats.imagesScanned) + "/" + std::to_string(stats.images);
            }
            else {
                text += _("None");
            }
            pInfo->setText(text);
        });
    }
    pEntryName->setFocus();
    pEntryName->selectAll();

    if (not run_ok_cancel(dialog, pLayout)) return false;

    // what was pasted may have more than one line
    QString name = pEntryName->text().trimmed();
    name.remove('\r').remove('\n').replace('\t', ' ');
    nodeData.name = name.isEmpty() ? CtString{CtConst::CHAR_QUESTION} : CtString{name};
    nodeData.tags = pEntryTags->text();
    nodeData.isReadOnly = pReadOnly->isChecked();
    nodeData.lineWrap = pLineWrap->isChecked();
    nodeData.excludeMeFromSearch = pExcludeMe->isChecked();
    nodeData.excludeChildrenFromSearch = pExcludeChildren->isChecked();
    nodeData.hideMeFromAgent = pHideMe->isChecked();
    nodeData.hideChildrenFromAgent = pHideChildren->isChecked();
    nodeData.isBold = pBold->isChecked();
    nodeData.isItalic = pItalic->isChecked();
    nodeData.isUnderline = pUnderline->isChecked();
    nodeData.isStrikethrough = pStrikethrough->isChecked();
    nodeData.customIconId = pUseIcon->isChecked() ? static_cast<uint32_t>(iconId) : 0u;
    if (pUseIcon->isChecked()) pCtConfig->lastIconSel = iconId;
    if (pUseColour->isChecked()) {
        nodeData.foregroundRgb24 = CtRgbUtil::get_rgb24str_from_str_any(colour);
        pCtConfig->currColour_nn = nodeData.foregroundRgb24;
    }
    else {
        nodeData.foregroundRgb24.clear();
    }
    return true;
}

CtTreeIter CtDialogs::choose_node_dialog(CtMainWin* pCtMainWin, const CtString& title, const CtTreeIter& selected)
{
    CtTreeStore& treeStore = pCtMainWin->get_tree_store();
    QDialog dialog{pCtMainWin};
    dialog.setWindowTitle(title);
    dialog.resize(600, 500);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pTree = new CtTreeView{pCtMainWin->get_ct_config()};
    pTree->set_theme_colours();
    pTree->set_tree_store(&treeStore);
    pTree->setDragEnabled(false);
    pTree->setAcceptDrops(false);
    treeStore.treeview_set_tree_expanded_collapsed_string(treeStore.treeview_get_tree_expanded_collapsed_string(pCtMainWin->get_tree_view()), *pTree);
    if (selected) pTree->set_cursor_safe(selected);
    pLayout->addWidget(pTree);
    pTree->setFocus();
    return run_ok_cancel(dialog, pLayout) ? pTree->get_selected() : CtTreeIter{};
}

CtExporting CtDialogs::selnode_selnodeandsub_alltree_dialog(QWidget& parent,
                                                            const bool also_selection,
                                                            bool* last_include_node_name,
                                                            bool* last_new_node_page,
                                                            bool* last_index_in_page,
                                                            bool* last_single_file)
{
    QDialog dialog{&parent};
    dialog.setWindowTitle(_("Involved Nodes"));
    auto pLayout = new QVBoxLayout{&dialog};
    const auto f_radio = [&](const CtString& label) {
        auto pRadio = new QRadioButton{label};
        pLayout->addWidget(pRadio);
        return pRadio;
    };
    QRadioButton* pSelection = also_selection ? f_radio(_("Selected Text Only")) : nullptr;
    QRadioButton* pNode = f_radio(_("Selected Node Only"));
    QRadioButton* pNodeAndSub = f_radio(_("Selected Node and Subnodes"));
    QRadioButton* pAllTree = f_radio(_("All the Tree"));
    pNode->setChecked(true);
    std::vector<std::pair<QCheckBox*, bool*>> options;
    const auto f_option = [&](const CtString& label, bool* pValue) {
        if (not pValue) return;
        if (options.size() < 2u) { // the name is for all, the others are for the pages of an export
            auto pLine = new QFrame;
            pLine->setFrameShape(QFrame::HLine);
            pLayout->addWidget(pLine);
        }
        auto pCheck = new QCheckBox{label};
        pCheck->setChecked(*pValue);
        pLayout->addWidget(pCheck);
        options.emplace_back(pCheck, pValue);
    };
    f_option(_("Include Node Name"), last_include_node_name);
    f_option(_("Links Tree in Every Page"), last_index_in_page);
    f_option(_("New Node in New Page"), last_new_node_page);
    f_option(_("Single File"), last_single_file);

    const bool accepted = run_ok_cancel(dialog, pLayout);
    for (const auto& [pCheck, pValue] : options) *pValue = pCheck->isChecked();
    if (not accepted) return CtExporting::NONESAVE;
    if (pSelection and pSelection->isChecked()) return CtExporting::SELECTED_TEXT;
    if (pNodeAndSub->isChecked()) return CtExporting::CURRENT_NODE_AND_SUBNODES;
    return pAllTree->isChecked() ? CtExporting::ALL_TREE : CtExporting::CURRENT_NODE;
}

void CtDialogs::summary_info_dialog(CtMainWin* pCtMainWin, const CtSummaryInfo& summaryInfo)
{
    if (get_no_gui()) return;
    QDialog dialog{pCtMainWin};
    dialog.setWindowTitle(_("Tree Summary Information"));
    auto pLayout = new QVBoxLayout{&dialog};
    auto pGrid = new QGridLayout;
    pGrid->setContentsMargins(6, 6, 6, 6);
    pGrid->setHorizontalSpacing(8);
    pGrid->setVerticalSpacing(8);
    pGrid->setColumnStretch(2, 1);
    const auto f_add = [&](const CtString& label, const size_t num) {
        const int row = pGrid->rowCount();
        pGrid->addWidget(new QLabel{"<b>" + QString{label}.toHtmlEscaped() + "</b>"}, row, 0, Qt::AlignCenter);
        pGrid->addWidget(new QLabel{QString::number(num)}, row, 1, Qt::AlignCenter);
    };
    f_add(_("Number of Nodes"), summaryInfo.nodes_num);
    f_add(_("Number of Images"), summaryInfo.images_num);
    f_add(_("Number of LatexBoxes"), summaryInfo.latexes_num);
    f_add(_("Number of Embedded Files"), summaryInfo.embfile_num);
    f_add(_("Number of Tables"), summaryInfo.tables_num);
    f_add(_("Number of Anchors"), summaryInfo.anchors_num);
    pLayout->addLayout(pGrid);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok};
    pLayout->addWidget(pButtons);
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    (void)dialog.exec();
}
