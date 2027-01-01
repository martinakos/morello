/*
 * ct_dialogs_tree.cc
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
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_protected_area.h"
#include "ct_style.h"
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
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidgetAction>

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

// Not valid is no colour: an empty box
QIcon colour_icon(const QColor& colour, const QPalette& palette)
{
    constexpr int size{18}, scale{3};
    QPixmap pixmap{size * scale, size * scale};
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(CtStyleColours::get(palette).fieldLine);
    painter.setBrush(colour.isValid() ? QBrush{colour} : QBrush{Qt::NoBrush});
    painter.drawRoundedRect(QRectF{1.5, 1.5, size - 3., size - 3.}, 4., 4.);
    if (not colour.isValid()) painter.drawLine(QPointF{4., size - 4.}, QPointF{size - 4., 4.});
    painter.end();
    return pixmap;
}

// Only icons, with a round box behind the chosen one
class IconDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* pPainter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const CtStyleColours& colours = CtStyleColours::get(option.palette);
        const bool isChosen = option.state & QStyle::State_Selected;
        if (isChosen or option.state & QStyle::State_MouseOver) {
            pPainter->save();
            pPainter->setRenderHint(QPainter::Antialiasing);
            pPainter->setPen(isChosen ? QPen{colours.accent} : QPen{Qt::NoPen});
            pPainter->setBrush(isChosen ? colours.selection : colours.hover);
            pPainter->drawRoundedRect(QRectF{option.rect}.adjusted(1.5, 1.5, -1.5, -1.5), 6., 6.);
            pPainter->restore();
        }
        const QRect icon{option.rect.center() - QPoint{option.decorationSize.width() / 2 - 1, option.decorationSize.height() / 2 - 1}, option.decorationSize};
        index.data(Qt::DecorationRole).value<QIcon>().paint(pPainter, icon);
    }
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override { return option.decorationSize + QSize{12, 12}; }
};

// What belongs together, in a round box
class Panel : public QWidget
{
protected:
    void paintEvent(QPaintEvent*) override {
        const CtStyleColours& colours = CtStyleColours::get(palette());
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(colours.line);
        painter.setBrush(colours.side);
        painter.drawRoundedRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5), 8., 8.);
    }
};

} // namespace

bool CtDialogs::node_prop_dialog(const CtString& title, const CtString& okName, CtMainWin* pCtMainWin, CtNodeData& nodeData, const int depth, const std::set<CtString>& tags_set)
{
    CtConfig* pCtConfig = pCtMainWin->get_ct_config();
    CtTreeStore& treeStore = pCtMainWin->get_tree_store();
    QDialog dialog{pCtMainWin};
    dialog.setObjectName("node_properties");
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(480);
    auto pLayout = new QVBoxLayout{&dialog};

    // ---- icon and name
    int iconId = nodeData.customIconId < static_cast<uint32_t>(CtStockIcon::size()) ? static_cast<int>(nodeData.customIconId) : 0;
    auto pIcon = new QPushButton;
    pIcon->setObjectName("node_icon");
    pIcon->setToolTip(_("Select Node Icon"));
    pIcon->setAccessibleName(_("Select Node Icon"));
    pIcon->setIconSize(QSize{20, 20});
    pIcon->setAutoDefault(false);
    const auto f_show_icon = [&]() { pIcon->setIcon(CtIcons::icon(treeStore.get_node_icon(depth, static_cast<uint32_t>(iconId)))); };
    f_show_icon();
    auto pIconMenu = new QMenu{pIcon};
    auto pIconList = new QListWidget;
    pIconList->setObjectName("node_icons");
    pIconList->setViewMode(QListView::IconMode);
    pIconList->setMovement(QListView::Static);
    pIconList->setIconSize(QSize{24, 24});
    pIconList->setGridSize(QSize{36, 36});
    pIconList->setFixedSize(10 * 36 + 20, 7 * 36 + 4);
    pIconList->setFrameShape(QFrame::NoFrame);
    pIconList->setItemDelegate(new IconDelegate{pIconList});
    pIconList->setMouseTracking(true);
    for (const int id : CtConst::NODE_CUSTOM_ICONS_ORDERED) {
        auto pItem = new QListWidgetItem{CtIcons::icon(CtStockIcon::at(id)), QString{}, pIconList};
        pItem->setData(Qt::UserRole, id);
        if (id == (iconId > 0 ? iconId : pCtConfig->lastIconSel)) pIconList->setCurrentItem(pItem);
    }
    auto pIconAction = new QWidgetAction{pIconMenu};
    pIconAction->setDefaultWidget(pIconList);
    pIconMenu->addAction(pIconAction);
    pIconMenu->addSeparator();
    const auto f_choose_icon = [&](const int id) {
        iconId = id;
        f_show_icon();
        pIconMenu->close();
    };
    pIconMenu->addAction(_("Default Icon"), &dialog, [&]() { f_choose_icon(0); })->setObjectName("node_icon_default");
    QObject::connect(pIconMenu, &QMenu::aboutToShow, pIconList, [pIconList]() {
        QTimer::singleShot(0, pIconList, [pIconList]() {
            pIconList->setFocus();
            if (pIconList->currentItem()) pIconList->scrollToItem(pIconList->currentItem(), QAbstractItemView::PositionAtCenter);
        });
    });
    QObject::connect(pIconList, &QListWidget::itemClicked, &dialog, [&](const QListWidgetItem* pItem) { f_choose_icon(pItem->data(Qt::UserRole).toInt()); });
    QObject::connect(pIconList, &QListWidget::itemActivated, &dialog, [&](const QListWidgetItem* pItem) { f_choose_icon(pItem->data(Qt::UserRole).toInt()); });
    pIcon->setMenu(pIconMenu);
    auto pEntryName = new QLineEdit{nodeData.name};
    pEntryName->setObjectName("node_name");
    pEntryName->setPlaceholderText(_("Node Name"));
    pEntryName->setAccessibleName(_("Node Name"));
    auto pNameRow = new QHBoxLayout;
    pNameRow->setSpacing(8);
    pNameRow->addWidget(pIcon);
    pNameRow->addWidget(pEntryName, 1);
    pLayout->addLayout(pNameRow);

    // ---- how the name looks in the tree
    auto pLookRow = new QHBoxLayout;
    pLookRow->setSpacing(2);
    pLayout->addLayout(pLookRow);
    const auto f_toggle = [&](const char* icon, const CtString& name, const bool on) {
        auto pButton = new CtToggleButton{"", icon};
        pButton->setObjectName(icon);
        pButton->setToolTip(name);
        pButton->setAccessibleName(name);
        pButton->setChecked(on);
        pLookRow->addWidget(pButton);
        return pButton;
    };
    auto pBold = f_toggle("ct_fmt-txt-bold", _("Bold"), nodeData.isBold);
    auto pItalic = f_toggle("ct_fmt-txt-italic", _("Italic"), nodeData.isItalic);
    auto pUnderline = f_toggle("ct_fmt-txt-underline", _("Underline"), nodeData.isUnderline);
    auto pStrikethrough = f_toggle("ct_fmt-txt-strikethrough", _("Strikethrough"), nodeData.isStrikethrough);
    pLookRow->addSpacing(8);
    CtString colour{nodeData.foregroundRgb24}; // empty: the one of the tree
    auto pColour = new QPushButton{_("Color")};
    pColour->setObjectName("node_colour");
    pColour->setIconSize(QSize{18, 18});
    pColour->setAutoDefault(false);
    const auto f_set_colour = [&](const CtString& chosen) {
        colour = chosen;
        pColour->setIcon(colour_icon(colour.empty() ? QColor{} : to_qcolor(colour), dialog.palette()));
    };
    f_set_colour(colour);
    auto pColourMenu = new QMenu{pColour};
    const CtString lastColour{pCtConfig->currColour_nn};
    if (not lastColour.empty()) {
        pColourMenu->addAction(colour_icon(to_qcolor(lastColour), dialog.palette()), lastColour, &dialog, [&]() { f_set_colour(lastColour); })->setObjectName("node_colour_last");
    }
    pColourMenu->addAction(CtIcons::command_icon("ct_painting"), CtString{_("Pick a Color")} + "...", &dialog, [&]() {
        CtString chosen = not colour.empty() ? colour : not lastColour.empty() ? lastColour : CtString{"red"};
        if (CtPickDlgState::SELECTED == colour_pick_dialog(pCtMainWin, _("Pick a Color"), chosen, false/*allow_remove_colour*/, &dialog)) f_set_colour(chosen);
    });
    pColourMenu->addAction(CtIcons::command_icon("ct_clear"), _("Default Color"), &dialog, [&]() { f_set_colour(""); })->setObjectName("node_colour_default");
    pColour->setMenu(pColourMenu);
    pLookRow->addWidget(pColour);
    pLookRow->addStretch();

    // ---- tags
    auto pTags = new CtTagsField{nodeData.tags, tags_set};
    pTags->setObjectName("node_tags");
    auto pTagsLabel = new QLabel{_("Tags")};
    pTagsLabel->setBuddy(pTags);
    auto pTagsPart = new QVBoxLayout;
    pTagsPart->setSpacing(5);
    pTagsPart->addWidget(pTagsLabel);
    pTagsPart->addWidget(pTags);
    pLayout->addLayout(pTagsPart);

    // ---- who does not see it
    auto pHiding = new Panel;
    auto pGrid = new QGridLayout{pHiding};
    pGrid->setContentsMargins(14, 10, 14, 12);
    pGrid->setHorizontalSpacing(22);
    pGrid->setVerticalSpacing(6);
    pGrid->setColumnStretch(0, 1);
    pGrid->addWidget(quiet_label(_("This Node")), 0, 1, Qt::AlignCenter);
    pGrid->addWidget(quiet_label(_("The Subnodes")), 0, 2, Qt::AlignCenter);
    const auto f_two_checks = [&](const CtString& label, const bool me, const bool subnodes) {
        const int row = pGrid->rowCount();
        pGrid->addWidget(new QLabel{label}, row, 0);
        const auto f_check = [&](const CtString& who, const bool on, const int column) {
            auto pCheck = new QCheckBox;
            pCheck->setAccessibleName(label + ": " + who);
            pCheck->setToolTip(label + ": " + who);
            pCheck->setChecked(on);
            pGrid->addWidget(pCheck, row, column, Qt::AlignCenter);
            return pCheck;
        };
        QCheckBox* const pMe = f_check(_("This Node"), me, 1);
        return std::make_pair(pMe, f_check(_("The Subnodes"), subnodes, 2));
    };
    const auto [pExcludeMe, pExcludeChildren] = f_two_checks(_("Exclude from Searches"), nodeData.excludeMeFromSearch, nodeData.excludeChildrenFromSearch);
    const auto [pHideMe, pHideChildren] = f_two_checks(_("Hide from AI Agents"), nodeData.hideMeFromAgent, nodeData.hideChildrenFromAgent);
    pLayout->addWidget(pHiding);

    auto pLastRow = new QHBoxLayout;
    pLastRow->setSpacing(20);
    auto pReadOnly = new QCheckBox{_("Read Only")};
    pReadOnly->setChecked(nodeData.isReadOnly);
    pLastRow->addWidget(pReadOnly);
    auto pLineWrap = new QCheckBox{_("Wrap Lines")};
    pLineWrap->setChecked(nodeData.lineWrap);
    pLastRow->addWidget(pLineWrap);
    pLastRow->addStretch();
    pLayout->addLayout(pLastRow);

    // The protection is shown here, and changed in the menu Tree, that asks for the password
    const CtTreeIter currIter = treeStore.get_node_from_node_id(nodeData.nodeId);
    const CtProtectedAreas& areas = pCtMainWin->get_protected_areas();
    if (areas.is_protected_root(nodeData.nodeId)) {
        const bool isUnlocked = areas.is_unlocked(nodeData.nodeId);
        auto pRow = new QHBoxLayout;
        auto pImage = new QLabel;
        pImage->setPixmap(CtIcons::command_pixmap(isUnlocked ? "ct_keys" : "ct_shield", 20, dialog.devicePixelRatioF()));
        pRow->addWidget(pImage);
        pRow->addWidget(new QLabel{isUnlocked ? _("Password Protected (unlocked)") : _("Password Protected (locked)")}, 1);
        pLayout->addLayout(pRow);
    }
    else if (currIter) {
        const int64_t areaId = areas.enclosing_area_id(currIter);
        if (0 != areaId) pLayout->addWidget(new QLabel{CtString{str::format(_("Inside the protected area '%s'"), treeStore.get_node_name_from_node_id(areaId))}});
    }
    QLabel* pInfo{nullptr};
    if (currIter) {
        const CtString idText = CtString{_("Unique Id")} + ": " + std::to_string(nodeData.nodeId);
        const auto f_text = [idText](const CtString& size, const CtString& images) {
            return idText + "  —  " + _("Total Size") + _(": ") + size + "\n" + _("Images") + _(": ") + images;
        };
        const auto f_images = [](const CtString& images, const CtString& scanned) {
            return images + "  —  " + _("OCR Scanned") + _(": ") + scanned + "/" + images;
        };
        pInfo = quiet_label(f_text("1000.0 MB", f_images("1000", "1000")));
        pInfo->setObjectName("node_information");
        // The room for long values is there from the start: the window keeps its width when the text arrives
        pInfo->setMinimumWidth(pInfo->sizeHint().width());
        pInfo->setText(f_text(_("…"), _("…")));
        // All the pages below are read for this, and the dialog does not wait for it
        QTimer::singleShot(50, pInfo, [pInfo, currIter, f_text, f_images]() {
            SubtreeStats stats;
            add_subtree_stats(currIter, stats);
            pInfo->setText(f_text(format_size(stats.bytes),
                                  stats.images > 0 ? f_images(std::to_string(stats.images), std::to_string(stats.imagesScanned)) : CtString{_("None")}));
        });
    }
    pEntryName->setFocus();
    pEntryName->selectAll();

    if (not run_ok_cancel(dialog, pLayout, okName, pInfo, {}, true/*isMovable*/)) return false;

    // what was pasted may have more than one line
    QString name = pEntryName->text().trimmed();
    name.remove('\r').remove('\n').replace('\t', ' ');
    nodeData.name = name.isEmpty() ? CtString{CtConst::CHAR_QUESTION} : CtString{name};
    nodeData.tags = pTags->get_tags();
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
    nodeData.customIconId = static_cast<uint32_t>(iconId);
    if (iconId > 0) pCtConfig->lastIconSel = iconId;
    if (not colour.empty()) {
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
    const auto f_option = [&](const CtString& label, bool* pValue) -> QCheckBox* {
        if (not pValue) return nullptr;
        if (options.size() < 2u) { // the name is for all, the others are for the pages of an export
            auto pLine = new QFrame;
            pLine->setFrameShape(QFrame::HLine);
            pLayout->addWidget(pLine);
        }
        auto pCheck = new QCheckBox{label};
        pCheck->setChecked(*pValue);
        pLayout->addWidget(pCheck);
        options.emplace_back(pCheck, pValue);
        return pCheck;
    };
    QCheckBox* const pName = f_option(_("Include Node Name"), last_include_node_name);
    QCheckBox* const pLinksTree = f_option(_("Links Tree in Every Page"), last_index_in_page);
    f_option(_("New Node in New Page"), last_new_node_page);
    QCheckBox* const pSingleFile = f_option(_("Single File"), last_single_file);
    if (pName and pLinksTree and pSingleFile) {
        // A single page of HTML has no tree, and it has the names of its nodes always. One node alone may have no name
        const auto f_update = [=]() {
            const bool isSingle = pSingleFile->isChecked();
            pLinksTree->setEnabled(not isSingle);
            pName->setEnabled(not isSingle or not (pNodeAndSub->isChecked() or pAllTree->isChecked()));
        };
        QObject::connect(pSingleFile, &QCheckBox::toggled, &dialog, f_update);
        for (const QRadioButton* pRadio : {pNodeAndSub, pAllTree}) QObject::connect(pRadio, &QRadioButton::toggled, &dialog, f_update);
        f_update();
    }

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
    f_add(_("Number of Attached Files"), summaryInfo.embfile_num);
    f_add(_("Number of Tables"), summaryInfo.tables_num);
    f_add(_("Number of Anchors"), summaryInfo.anchors_num);
    pLayout->addLayout(pGrid);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok};
    pLayout->addWidget(pButtons);
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    (void)dialog.exec();
}
