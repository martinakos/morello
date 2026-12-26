/*
 * ct_status_bar.cc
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

#include "ct_status_bar.h"
#include "ct_misc_utils.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>

CtStatusBar::CtStatusBar(QWidget* pParent/*= nullptr*/)
 : QFrame{pParent}
{
    auto pLayout = new QHBoxLayout{this};
    pLayout->setContentsMargins(4, 2, 4, 2);
    pLayout->setSpacing(10);
    _pCursorPos = _add_label();
    pLayout->addWidget(_pCursorPos);
    for (QLabel*& pField : _fields) {
        pField = _add_label();
        pField->hide();
        pLayout->addWidget(pField);
    }
    _pMessage = _add_label();
    _pMessage->hide();
    pLayout->addWidget(_pMessage, 1);
    pLayout->addStretch(1);
    _pCanvasEdit = _add_label();
    _pCanvasEdit->setText(CtString{"<b>"} + _("Canvas Editing Mode") + "</b>");
    _pCanvasEdit->hide();
    pLayout->addWidget(_pCanvasEdit);
    _pOcr = _add_label();
    _pOcr->hide();
    pLayout->addWidget(_pOcr);
    _pProgressBar = new QProgressBar;
    _pProgressBar->setRange(0, 1000);
    _pProgressBar->setMaximumWidth(300);
    pLayout->addWidget(_pProgressBar);
    _pStopButton = new QPushButton{_("Stop")};
    connect(_pStopButton, &QPushButton::clicked, this, [this]() { _progressStop = true; });
    pLayout->addWidget(_pStopButton);
    _pZoom = _add_label();
    pLayout->addWidget(_pZoom);
    set_progress_visible(false);
    update_zoom_level(100);
}

QLabel* CtStatusBar::_add_label()
{
    auto pLabel = new QLabel;
    // a long text does not make the window wider
    pLabel->setMinimumWidth(1);
    pLabel->setTextFormat(Qt::RichText);
    return pLabel;
}

void CtStatusBar::update_node_fields(const Values& values)
{
    const std::array<CtString, NumFields> names{
        _("Node"), _("Tags"), _("Spell Check"), _("Word Count"), _("Size"), _("Date Created"), _("Date Modified"), _("Subnodes")};
    _pMessage->hide();
    _values = values;
    for (size_t i = 0; i < NumFields; ++i) {
        _fields[i]->setText(QString{"<b>"} + names[i].toHtmlEscaped() + ":</b> " + QString{values[i]}.toHtmlEscaped());
    }
    _fit_fields();
}

// Without room for all the fields the last ones are not shown, instead of cutting each one
void CtStatusBar::_fit_fields()
{
    const int spacing = layout()->spacing();
    int left = contentsRect().width() - 2 * spacing;
    for (const QWidget* pWidget : std::initializer_list<const QWidget*>{_pCursorPos, _pCanvasEdit, _pOcr, _pProgressBar, _pStopButton, _pZoom}) {
        if (not pWidget->isHidden()) left -= pWidget->sizeHint().width() + spacing;
    }
    bool fits{true};
    for (size_t i = 0; i < NumFields; ++i) {
        if (not _values[i].empty()) {
            left -= _fields[i]->sizeHint().width() + spacing;
            if (left < 0 and i > Node) fits = false;
        }
        _fields[i]->setVisible(fits and not _values[i].empty());
    }
}

void CtStatusBar::resizeEvent(QResizeEvent* pEvent)
{
    QFrame::resizeEvent(pEvent);
    _fit_fields();
}

void CtStatusBar::clear_node_fields()
{
    for (QLabel* pField : _fields) pField->hide();
    _values = {};
}

CtString CtStatusBar::get_field(const Field field) const
{
    return _values[field];
}

CtString CtStatusBar::get_message() const
{
    return _pMessage->isHidden() ? CtString{} : CtString{_pMessage->text()};
}

void CtStatusBar::update_status(const CtString& text)
{
    clear_node_fields();
    _pMessage->setTextFormat(Qt::PlainText);
    _pMessage->setText(text);
    _pMessage->show();
}

void CtStatusBar::push(const CtString& text)
{
    _msgStack.push_back(text);
    update_status(text);
}

void CtStatusBar::pop()
{
    if (not _msgStack.empty()) _msgStack.pop_back();
    if (not _msgStack.empty()) {
        update_status(_msgStack.back());
        return;
    }
    _pMessage->clear();
    _pMessage->hide();
    if (_restoreFieldsCb) _restoreFieldsCb();
}

void CtStatusBar::new_cursor_pos(const int r, const int c)
{
    if (_r == r and _c == c) return;
    _r = r;
    _c = c;
    _pCursorPos->setText(QString{"<b>(%1,%2)</b>"}.arg(r).arg(c));
}

void CtStatusBar::update_zoom_level(const int zoomPercent)
{
    _pZoom->setText(CtString{"<b>"} + _("Zoom") + CtString{QString{": %1%</b>"}.arg(zoomPercent > 0 ? zoomPercent : 100)});
}

void CtStatusBar::set_canvas_editing(const bool on)
{
    _pCanvasEdit->setVisible(on);
}

void CtStatusBar::set_ocr_text(const CtString& text)
{
    _pOcr->setText(QString{text}.toHtmlEscaped());
    _pOcr->setVisible(not text.empty());
}

void CtStatusBar::set_progress_visible(const bool visible)
{
    _pProgressBar->setVisible(visible);
    _pStopButton->setVisible(visible);
}

void CtStatusBar::set_progress(const double fraction, const CtString& text)
{
    _pProgressBar->setValue(static_cast<int>(1000 * fraction));
    _pProgressBar->setFormat(QString{text}.replace("%", "%%"));
}
