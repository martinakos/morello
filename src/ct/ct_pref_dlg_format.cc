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
#include <QGridLayout>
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
    const auto f_optional_colour = [this, f_changed](QBoxLayout* pLayout, const CtString& text, std::string& value, const char* first) {
        auto pRow = new QHBoxLayout;
        auto pCheck = new QCheckBox{text};
        pCheck->setChecked(not value.empty());
        pCheck->setMinimumWidth(190);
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
        pRow->addStretch();
        pLayout->addLayout(pRow);
    };

    QVBoxLayout* pScalable = _group(pPage, _("Scalable Tags"));
    auto pTabs = new QTabWidget;
    pTabs->setObjectName("scalable_tags");
    for (size_t i = 0u; i < _pConfig->scalablesTags.size(); ++i) {
        CtScalableTag& tag = *_pConfig->scalablesTags[i];
        auto pTab = new QWidget;
        auto pLayout = new QVBoxLayout{pTab};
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
        pScaleRow->addStretch();
        pLayout->addLayout(pScaleRow);
        auto pStyleRow = new QHBoxLayout;
        _check(pStyleRow, _("Bold"), tag.bold, f_changed);
        _check(pStyleRow, _("Italic"), tag.italic, f_changed);
        _check(pStyleRow, _("Underline"), tag.underline, f_changed);
        pStyleRow->addStretch();
        pLayout->addLayout(pStyleRow);
        f_optional_colour(pLayout, _("Text Color Foreground"), tag.foreground, "#0000ff");
        f_optional_colour(pLayout, _("Text Color Background"), tag.background, "#ffff00");
        pTabs->addTab(pTab, i + 1u < _pConfig->scalablesTags.size() ? "h" + QString::number(i + 1u) : QString{_("Small")});
    }
    pScalable->addWidget(pTabs);

    QVBoxLayout* pMonospace = _group(pPage, _("Monospace"));
    f_optional_colour(pMonospace, _("Text Color Foreground"), _pConfig->monospaceFg, CtConst::DEFAULT_MONOSPACE_FG);
    f_optional_colour(pMonospace, _("Text Color Background"), _pConfig->monospaceBg, "#e0e0e0");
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
        auto pGrid = new QGridLayout{pBox};
        pGrid->setContentsMargins(22, 0, 0, 0);
        const auto f_changed = [this]() { _update_theme(); };
        int row{0};
        const auto f_add = [&](const CtString& label, std::string& value) {
            pGrid->addWidget(new QLabel{label}, row / 2, 2 * (row % 2));
            pGrid->addWidget(_colour_button(value, label, f_changed), row / 2, 2 * (row % 2) + 1, Qt::AlignLeft);
            ++row;
        };
        f_add(_("Background"), bg);
        f_add(_("Text"), fg);
        f_add(_("Selection Background"), selBg);
        f_add(_("Selection Foreground"), selFg);
        pGrid->setColumnStretch(4, 1);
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
        for (QWidget* pWidget : std::initializer_list<QWidget*>{pLight, pDark, pCustom, pBox}) pGroup->addWidget(pWidget);
    };
    f_colours("tree", _("Tree Explorer"),
              {CtConst::TREE_TEXT_LIGHT_FG, CtConst::TREE_TEXT_LIGHT_BG, CtConst::TREE_TEXT_LIGHT_BG, CtConst::TREE_TEXT_SEL_BG},
              {CtConst::TREE_TEXT_DARK_FG, CtConst::TREE_TEXT_DARK_BG, CtConst::TREE_TEXT_DARK_BG, CtConst::TREE_TEXT_SEL_BG},
              _pConfig->ttDefFg, _pConfig->ttDefBg, _pConfig->ttSelFg, _pConfig->ttSelBg);
    f_colours("page", _("Page"),
              {CtConst::PAGE_LIGHT_FG, CtConst::PAGE_LIGHT_BG, CtConst::PAGE_LIGHT_SEL_FG, CtConst::PAGE_LIGHT_SEL_BG},
              {CtConst::PAGE_DARK_FG, CtConst::PAGE_DARK_BG, CtConst::PAGE_DARK_SEL_FG, CtConst::PAGE_DARK_SEL_BG},
              _pConfig->rtDefFg, _pConfig->rtDefBg, _pConfig->rtSelFg, _pConfig->rtSelBg);

    QVBoxLayout* pIcons = _group(pPage, _("Icon Theme"));
    const auto f_icons = [this, pIcons](const char* iconSet, const CtString& text) {
        auto pRadio = new QRadioButton{text};
        pRadio->setObjectName(QString{"icons_"} + iconSet);
        pRadio->setChecked(_pConfig->iconSet == iconSet);
        pIcons->addWidget(pRadio);
        connect(pRadio, &QRadioButton::toggled, this, [this, iconSet](const bool on) {
            if (not on) return;
            _pConfig->iconSet = iconSet;
            CtIcons::set_icon_set(_pConfig->iconSet);
            _for_each_window([](CtMainWin* pWin) { pWin->icon_set_changed(); });
        });
    };
    f_icons("light", _("Set Light Theme Icons"));
    f_icons("dark", _("Set Dark Theme Icons"));
    f_icons("cherrytree", _("Set Default Icons"));
    pPage->addStretch();
}
