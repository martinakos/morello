/*
 * ct_pref_dlg_format.cc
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
#include "ct_misc_utils.h"
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

void CtPrefDlg::_page_format(QVBoxLayout* pPage)
{
    const auto f_changed = [this]() { _update_theme(); };
    // A colour that may be left out: then the text keeps the one it has
    const auto f_icon = [this](QBoxLayout* pLayout, const char* icon) {
        auto pLabel = new QLabel;
        pLabel->setPixmap(CtIcons::command_pixmap(icon, 16, devicePixelRatioF()));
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

    QVBoxLayout* pScalable = _group(pPage, _("Headings and Small Text"));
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
        f_optional_colour(pColourRow, "ct_color_fg", _("Text Color"), tag.foreground, "#0000ff");
        f_optional_colour(pColourRow, "ct_color_bg", _("Highlight"), tag.background, "#ffff00");
        pColourRow->addStretch();
        pLayout->addLayout(pColourRow);
        pTabs->addTab(pTab, i + 1u < _pConfig->scalablesTags.size() ? "h" + QString::number(i + 1u) : QString{_("Small")});
    }
    pScalable->addWidget(pTabs);

    QVBoxLayout* pMonospace = _group(pPage, _("Monospace"));
    auto pFgRow = new QHBoxLayout;
    auto pBgRow = new QHBoxLayout;
    f_optional_colour(pFgRow, "ct_color_fg", _("Text Color"), _pConfig->monospaceFg, CtConst::DEFAULT_MONOSPACE_FG);
    f_optional_colour(pBgRow, "ct_color_bg", _("Highlight"), _pConfig->monospaceBg, "#e0e0e0");
    for (QHBoxLayout* pRow : {pFgRow, pBgRow}) {
        pRow->addStretch();
        pMonospace->addLayout(pRow);
    }
    _fonts(pPage);
    pPage->addStretch();
}
