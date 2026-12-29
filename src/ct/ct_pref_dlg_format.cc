/*
 * ct_pref_dlg_format.cc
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
#include "ct_misc_utils.h"
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

// Four colours that go together, for the tree or for the page
struct ColourSet
{
    std::string fg, bg, selFg, selBg;
    bool operator==(const ColourSet& other) const {
        return fg == other.fg and bg == other.bg and selFg == other.selFg and selBg == other.selBg;
    }
};

} // namespace

void CtPrefDlg::_page_format(QVBoxLayout* pPage)
{
    const auto f_changed = [this]() { _update_theme(); };
    // A colour that may be left out: then the text keeps the one it has
    const auto f_icon = [this](QBoxLayout* pLayout, const char* icon) {
        auto pLabel = new QLabel;
        pLabel->setPixmap(CtIcons::pixmap(icon, 16, devicePixelRatioF()));
        pLayout->addWidget(pLabel);
    };
    const auto f_optional_colour = [this, f_changed, f_icon](QHBoxLayout* pRow, const char* icon, const CtString& text, std::string& value, const char* first) {
        f_icon(pRow, icon);
        auto pCheck = new QCheckBox{text};
        pCheck->setChecked(not value.empty());
        QPushButton* pButton = _colour_button(value, text, f_changed);
        pButton->setEnabled(not value.empty());
        connect(pCheck, &QCheckBox::toggled, this, [this, &value, pButton, first, f_changed](const bool on) {
            value = on ? first : "";
            pButton->setEnabled(on);
            for (const auto& f_refresh : _colourButtonsRefresh) f_refresh();
            f_changed();
        });
        pRow->addWidget(pCheck);
        pRow->addWidget(pButton);
    };

    QVBoxLayout* pScalable = _group(pPage, _("Scalable Tags"));
    auto pTabs = new QTabWidget;
    pTabs->setObjectName("scalable_tags");
    for (size_t i = 0u; i < _pConfig->scalablesTags.size(); ++i) {
        CtScalableTag& tag = *_pConfig->scalablesTags[i];
        // they are only in the files of CherryTree
        if (&tag == &_pConfig->scalableH5 or &tag == &_pConfig->scalableH6) continue;
        auto pTab = new QWidget;
        auto pLayout = new QVBoxLayout{pTab};
        pLayout->setContentsMargins(6, 3, 6, 1);
        pLayout->setSpacing(1);
        auto pScaleRow = new QHBoxLayout;
        auto pScale = new QDoubleSpinBox;
        pScale->setRange(0.1, 10.0);
        pScale->setSingleStep(0.1);
        pScale->setDecimals(3);
        pScale->setValue(tag.scale);
        connect(pScale, &QDoubleSpinBox::valueChanged, this, [&tag, f_changed](const double scale) {
            tag.scale = scale;
            f_changed();
        });
        pScaleRow->addWidget(new QLabel{_("Scale")});
        pScaleRow->addWidget(pScale);
        f_icon(pScaleRow, "ct_fmt-txt-bold");
        _check(pScaleRow, _("Bold"), tag.bold, f_changed);
        f_icon(pScaleRow, "ct_fmt-txt-italic");
        _check(pScaleRow, _("Italic"), tag.italic, f_changed);
        f_icon(pScaleRow, "ct_fmt-txt-underline");
        _check(pScaleRow, _("Underline"), tag.underline, f_changed);
        pScaleRow->addStretch();
        pLayout->addLayout(pScaleRow);
        auto pColourRow = new QHBoxLayout;
        f_optional_colour(pColourRow, "ct_color_fg", _("Text Color Foreground"), tag.foreground, "#0000ff");
        f_optional_colour(pColourRow, "ct_color_bg", _("Text Color Background"), tag.background, "#ffff00");
        pColourRow->addStretch();
        pLayout->addLayout(pColourRow);
        pTabs->addTab(pTab, i + 1u < _pConfig->scalablesTags.size() ? "h" + QString::number(i + 1u) : QString{_("Small")});
    }
    pScalable->addWidget(pTabs);

    QVBoxLayout* pMonospace = _group(pPage, _("Monospace"));
    auto pFgRow = new QHBoxLayout;
    auto pBgRow = new QHBoxLayout;
    f_optional_colour(pFgRow, "ct_color_fg", _("Text Color Foreground"), _pConfig->monospaceFg, CtConst::DEFAULT_MONOSPACE_FG);
    f_optional_colour(pBgRow, "ct_color_bg", _("Text Color Background"), _pConfig->monospaceBg, "#e0e0e0");
    for (QHBoxLayout* pRow : {pFgRow, pBgRow}) {
        pRow->addStretch();
        pMonospace->addLayout(pRow);
    }
    pPage->addStretch();
}

void CtPrefDlg::_page_theme(QVBoxLayout* pPage)
{
    const auto f_colours = [this, pPage](const char* name, const CtString& title, const ColourSet& light, const ColourSet& dark,
                                         std::string& fg, std::string& bg, std::string& selFg, std::string& selBg) {
        QVBoxLayout* pGroup = _group(pPage, title);
        auto pLight = new QRadioButton{_("Light Background, Dark Text")};
        auto pDark = new QRadioButton{_("Dark Background, Light Text")};
        auto pCustom = new QRadioButton{_("Custom Background")};
        pLight->setObjectName(QString{name} + "_light");
        pDark->setObjectName(QString{name} + "_dark");
        pCustom->setObjectName(QString{name} + "_custom");
        const ColourSet now{fg, bg, selFg, selBg};
        (now == light ? pLight : now == dark ? pDark : pCustom)->setChecked(true);
        auto pBox = new QWidget;
        auto pColours = new QHBoxLayout{pBox};
        pColours->setContentsMargins(0, 0, 0, 0);
        const auto f_changed = [this]() { _update_theme(); };
        const auto f_add = [&](const CtString& label, const CtString& toolTip, std::string& value) {
            if (not label.empty()) pColours->addWidget(new QLabel{label});
            pColours->addWidget(_colour_button(value, toolTip, f_changed));
        };
        f_add("", _("Background"), bg);
        f_add(_("Text"), _("Text"), fg);
        f_add(_("Selection Background"), _("Selection Background"), selBg);
        f_add(_("Text"), _("Selection Foreground"), selFg);
        pBox->setEnabled(pCustom->isChecked());
        connect(pCustom, &QRadioButton::toggled, pBox, &QWidget::setEnabled);
        const auto f_connect = [this, f_changed, &fg, &bg, &selFg, &selBg](QRadioButton* pRadio, const ColourSet& set) {
            connect(pRadio, &QRadioButton::toggled, this, [this, set, f_changed, &fg, &bg, &selFg, &selBg](const bool on) {
                if (not on) return;
                fg = set.fg;
                bg = set.bg;
                selFg = set.selFg;
                selBg = set.selBg;
                for (const auto& f_refresh : _colourButtonsRefresh) f_refresh();
                f_changed();
            });
        };
        f_connect(pLight, light);
        f_connect(pDark, dark);
        pGroup->addWidget(pLight);
        pGroup->addWidget(pDark);
        auto pCustomRow = new QHBoxLayout;
        pCustomRow->addWidget(pCustom);
        pCustomRow->addWidget(pBox);
        pCustomRow->addStretch();
        pGroup->addLayout(pCustomRow);
    };
    f_colours("tree", _("Tree Explorer"),
              {CtConst::TREE_TEXT_LIGHT_FG, CtConst::TREE_TEXT_LIGHT_BG, CtConst::TREE_TEXT_LIGHT_SEL_FG, CtConst::TREE_TEXT_LIGHT_SEL_BG},
              {CtConst::TREE_TEXT_DARK_FG, CtConst::TREE_TEXT_DARK_BG, CtConst::TREE_TEXT_DARK_SEL_FG, CtConst::TREE_TEXT_DARK_SEL_BG},
              _pConfig->ttDefFg, _pConfig->ttDefBg, _pConfig->ttSelFg, _pConfig->ttSelBg);
    f_colours("page", _("Page"),
              {CtConst::PAGE_LIGHT_FG, CtConst::PAGE_LIGHT_BG, CtConst::PAGE_LIGHT_SEL_FG, CtConst::PAGE_LIGHT_SEL_BG},
              {CtConst::PAGE_DARK_FG, CtConst::PAGE_DARK_BG, CtConst::PAGE_DARK_SEL_FG, CtConst::PAGE_DARK_SEL_BG},
              _pConfig->rtDefFg, _pConfig->rtDefBg, _pConfig->rtSelFg, _pConfig->rtSelBg);

    QVBoxLayout* pIcons = _group(pPage, _("Icon Theme"));
    const auto f_icons = [this, pIcons](const char* iconSet, const CtString& text) {
        auto pButton = new QPushButton{text};
        pButton->setObjectName(QString{"icons_"} + iconSet);
        pButton->setAutoDefault(false);
        pIcons->addWidget(pButton);
        connect(pButton, &QPushButton::clicked, this, [this, iconSet]() {
            _pConfig->iconSet = iconSet;
            CtIcons::set_icon_set(_pConfig->iconSet);
            _for_each_window([](CtMainWin* pWin) { pWin->icon_set_changed(); });
        });
    };
    f_icons("dark", _("Set Dark Theme Icons"));
    f_icons("light", _("Set Light Theme Icons"));
    f_icons("cherrytree", _("Set Default Icons"));
    pPage->addStretch();
}
