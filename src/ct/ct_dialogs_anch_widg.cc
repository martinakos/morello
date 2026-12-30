/*
 * ct_dialogs_anch_widg.cc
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


#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_image.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_open.h"
#include <QCheckBox>
#include <QDialog>
#include <QFontDatabase>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// Shows a colour, and lets the user choose another one
class ColorButton : public QToolButton
{
public:
    ColorButton(CtMainWin& ctMainWin, const std::string& color) : _ctMainWin{ctMainWin}
    {
        setIconSize(QSize{44, 20});
        set_color(color);
        connect(this, &QToolButton::clicked, this, [this]() {
            CtString color{_color.empty() ? "#ffffff" : _color};
            if (CtDialogs::CtPickDlgState::SELECTED == CtDialogs::colour_pick_dialog(&_ctMainWin, _("Pick a Color"), color, false/*allow_remove_colour*/)) {
                set_color(color);
            }
        });
    }
    // Empty is no colour
    void set_color(const std::string& color)
    {
        _color = color;
        QPixmap pixmap{iconSize()};
        pixmap.fill(color.empty() ? palette().color(QPalette::Base) : to_qcolor(color));
        QPainter painter{&pixmap};
        painter.setPen(Qt::gray);
        painter.drawRect(pixmap.rect().adjusted(0, 0, -1, -1));
        if (color.empty()) painter.drawLine(pixmap.rect().bottomLeft(), pixmap.rect().topRight());
        painter.end();
        setIcon(pixmap);
    }
    const std::string& get_color() const { return _color; }

private:
    CtMainWin& _ctMainWin;
    std::string _color;
};

QSpinBox* spin_box(const int min, const int max, const int value, const int step = 1)
{
    auto pSpin = new QSpinBox;
    pSpin->setRange(min, max);
    pSpin->setSingleStep(step);
    pSpin->setValue(value);
    return pSpin;
}

} // namespace

CtString CtDialogs::latex_handle_dialog(CtMainWin& ctMainWin, const CtString& latex_text, const int64_t tsCreation, const int64_t tsLastSave)
{
    CtConfig* const pCtConfig = ctMainWin.get_ct_config();
    QDialog dialog{&ctMainWin};
    dialog.setObjectName("latex");
    dialog.setWindowTitle(_("LaTeX"));
    dialog.resize(480, 300);
    auto pLayout = new QVBoxLayout{&dialog};
    const CtString error_msg = CtImageLatex::getRenderingErrorMessage(&latex_text);
    if (not error_msg.empty()) {
        auto pLabel = new QLabel{error_msg};
        pLabel->setWordWrap(true);
        pLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        pLayout->addWidget(pLabel);
    }
    auto pEdit = new QPlainTextEdit;
    pEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    pEdit->setPlainText(latex_text);
    pEdit->setTabStopDistance(4 * pEdit->fontMetrics().horizontalAdvance(' '));
    pLayout->addWidget(pEdit, 1);
    auto pRow = new QHBoxLayout;
    pRow->setSpacing(14);
    pLayout->addLayout(pRow);
    const auto f_link = [&](const CtString& label, const CtString& tooltip, const char* url) {
        auto pLink = new QLabel{QString{"<a href=\"%1\" style=\"text-decoration:none\">%2</a>"}.arg(url, label.toHtmlEscaped())};
        pLink->setToolTip(tooltip);
        pLink->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
        QObject::connect(pLink, &QLabel::linkActivated, &dialog, [](const QString& link) { (void)CtOpen::web(link); });
        pRow->addWidget(pLink);
    };
    f_link(_("Tutorial"), _("LaTeX Math and Equations Tutorial"), "https://latex-tutorial.com/tutorials/amsmath/");
    f_link(_("Reference"), _("LaTeX Math Symbols Reference"), "https://latex-tutorial.com/symbols/math-symbols/");
    pRow->addStretch();
    auto pSize = spin_box(1, 10000, pCtConfig->latexSizeDpi, 10);
    auto pSizeLabel = new QLabel{_("Image Size dpi")};
    pSizeLabel->setBuddy(pSize);
    QObject::connect(pSize, qOverload<int>(&QSpinBox::valueChanged), &dialog, [pCtConfig](const int value) { pCtConfig->latexSizeDpi = value; });
    pRow->addWidget(pSizeLabel);
    pRow->addWidget(pSize);
    pEdit->setFocus();
    QLabel* const pDates = dates_label(tsCreation, tsLastSave, pCtConfig->timestampFormat);
    return run_ok_cancel(dialog, pLayout, pDates ? _("Save") : _("Insert"), pDates) ? CtString{pEdit->toPlainText()} : CtString{};
}

bool CtDialogs::drawing_text_dialog(CtMainWin& ctMainWin, CtDrawingText& data)
{
    QDialog dialog{&ctMainWin};
    dialog.setWindowTitle(data.text.empty() ? _("Insert Text") : _("Edit Text"));
    auto pLayout = new QVBoxLayout{&dialog};
    auto pForm = new QFormLayout;
    pLayout->addLayout(pForm);
    auto pText = new QLineEdit{data.text};
    pForm->addRow(_("Text"), pText);
    auto pFont = new QFontComboBox;
    pFont->setCurrentText(CtString{data.fontFamily});
    pForm->addRow(_("Font"), pFont);
    auto pSize = spin_box(4, 200, qRound(data.fontSize));
    pForm->addRow(_("Size"), pSize);
    if (not run_ok_cancel(dialog, pLayout)) return false;
    data.text = CtString{pText->text()};
    data.fontFamily = CtString{pFont->currentText()}.raw();
    data.fontSize = pSize->value();
    return true;
}

bool CtDialogs::canvas_properties_dialog(CtMainWin& ctMainWin, CtCanvasPropsDialogData& data)
{
    QDialog dialog{&ctMainWin};
    dialog.setObjectName("canvas_properties");
    dialog.setWindowTitle(_("Canvas Properties"));
    auto pLayout = new QVBoxLayout{&dialog};
    auto pName = new QLineEdit{CtString{data.name}};
    pName->selectAll();
    auto pNameLabel = new QLabel{_("Name")};
    pNameLabel->setBuddy(pName);
    auto pNamePart = new QVBoxLayout;
    pNamePart->setSpacing(5);
    pNamePart->addWidget(pNameLabel);
    pNamePart->addWidget(pName);
    pLayout->addLayout(pNamePart);
    auto pGrid = new QGridLayout;
    pGrid->setHorizontalSpacing(16);
    pGrid->setVerticalSpacing(8);
    pGrid->setColumnStretch(2, 1);
    pLayout->addLayout(pGrid);
    const auto f_row = [pGrid](const CtString& name, QWidget* pWidget) {
        auto pLabel = new QLabel{name};
        pLabel->setBuddy(pWidget);
        const int row = pGrid->rowCount();
        pGrid->addWidget(pLabel, row, 0);
        pGrid->addWidget(pWidget, row, 1);
    };
    auto pColor = new ColorButton{ctMainWin, data.bgColor};
    f_row(_("Background"), pColor);
    auto pOpacity = spin_box(0, 100, qRound(data.bgOpacity * 100), 5);
    pOpacity->setSuffix("%");
    f_row(_("Opacity"), pOpacity);
    auto pCorner = spin_box(0, 50, qRound(data.cornerRadius));
    f_row(_("Corner Radius"), pCorner);
    auto pBorder = new QCheckBox{_("Show Canvas Border When Inactive")};
    pBorder->setChecked(data.showBorderWhenInactive);
    pLayout->addWidget(pBorder);
    pName->setFocus();
    if (not run_ok_cancel(dialog, pLayout, _("Save"), dates_label(data.tsCreation, data.tsLastSave, ctMainWin.get_ct_config()->timestampFormat))) return false;

    data.name = CtString{pName->text()};
    data.bgColor = pColor->get_color();
    data.bgOpacity = pOpacity->value() / 100.;
    data.cornerRadius = pCorner->value();
    data.showBorderWhenInactive = pBorder->isChecked();
    return true;
}

CtDialogs::CtTableInsert CtDialogs::table_insert_dialog(CtMainWin& ctMainWin)
{
    CtConfig* const pCtConfig = ctMainWin.get_ct_config();
    QDialog dialog{&ctMainWin};
    dialog.setObjectName("insert_table");
    dialog.setWindowTitle(_("Insert Table"));
    auto pLayout = new QVBoxLayout{&dialog};
    pLayout->setContentsMargins(16, 14, 16, 14);
    pLayout->setSpacing(16);
    auto pGrid = new QGridLayout;
    pGrid->setHorizontalSpacing(14);
    pGrid->setVerticalSpacing(5);
    pGrid->setColumnStretch(0, 1);
    pGrid->setColumnStretch(1, 1);
    pLayout->addLayout(pGrid);
    const auto f_number = [pGrid](const int row, const int column, const CtString& name, const int min, const int max, const int value) {
        auto pSpin = spin_box(min, max, value);
        pSpin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        auto pLabel = new QLabel{name};
        pLabel->setBuddy(pSpin);
        pGrid->addWidget(pLabel, 2 * row, column);
        pGrid->addWidget(pSpin, 2 * row + 1, column);
        return pSpin;
    };
    auto pRows = f_number(0, 0, _("Rows"), 1, 10000, pCtConfig->tableRows);
    auto pColumns = f_number(0, 1, _("Columns"), 1, 10000, pCtConfig->tableColumns);
    auto pWidth = f_number(1, 0, _("Column Width"), 1, 10000, pCtConfig->tableColWidthDefault);
    auto pHeight = f_number(1, 1, _("Row Height"), 0, 2000, pCtConfig->tableRowHeightDefault);
    pRows->selectAll();
    bool isFromFile{false};
    auto pFromFile = new QPushButton{_("From CSV File...")};
    pFromFile->setObjectName("from_file");
    pFromFile->setAutoDefault(false);
    QObject::connect(pFromFile, &QPushButton::clicked, &dialog, [&]() {
        isFromFile = true;
        dialog.accept();
    });
    if (not run_ok_cancel(dialog, pLayout, _("Insert"), pFromFile)) return CtTableInsert::Cancel;

    pCtConfig->tableRows = pRows->value();
    pCtConfig->tableColumns = pColumns->value();
    pCtConfig->tableColWidthDefault = pWidth->value();
    pCtConfig->tableRowHeightDefault = pHeight->value();
    return isFromFile ? CtTableInsert::OkFromFile : CtTableInsert::Ok;
}
