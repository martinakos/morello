/*
 * ct_status_bar.cc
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

#include "ct_status_bar.h"
#include "ct_dialog_widgets.h"
#include "ct_icons.h"
#include "ct_misc_utils.h"
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QProgressBar>
#include <QToolButton>
#include <algorithm>

namespace {
constexpr int CURSOR_POS_WIDTH{84};
}

static constexpr int PROGRESS_WIDTH{420}; // at most

CtStatusBar::CtStatusBar(QWidget* pParent/*= nullptr*/)
 : QFrame{pParent}
{
    auto pLayout = new QHBoxLayout{this};
    pLayout->setContentsMargins(0, 1, 0, 0); // the line on top
    pLayout->setSpacing(0);
    _pCursorPos = _add_label(8, 0);
    _pCursorPos->setMinimumWidth(CURSOR_POS_WIDTH);
    pLayout->addWidget(_pCursorPos);
    for (size_t i = 0; i < NumFields; ++i) {
        _lines[i] = new QFrame;
        _lines[i]->setFrameShape(QFrame::VLine);
        _lines[i]->setFixedWidth(1);
        _lines[i]->hide();
        pLayout->addWidget(_lines[i]);
        _fields[i] = _add_label(8, 16);
        _fields[i]->hide();
        pLayout->addWidget(_fields[i]);
    }
    _pMessage = _add_label(4, 4);
    _pMessage->setTextFormat(Qt::PlainText);
    _pMessage->hide();
    pLayout->addWidget(_pMessage, 1);
    pLayout->addStretch(1);
    _pCanvasEdit = _add_label(4, 4);
    _pCanvasEdit->setText(CtString{"<b style=\"color:red\">"} + _("Canvas Editing Mode") + "</b>");
    _pCanvasEdit->hide();
    pLayout->addWidget(_pCanvasEdit);
    pLayout->addStretch(1);
    _pOcr = _add_label(4, 4);
    _pOcr->hide();
    pLayout->addWidget(_pOcr);
    _pZoom = new QWidget;
    _pZoom->setAccessibleName(_("Zoom"));
    auto pZoomLayout = new QHBoxLayout{_pZoom};
    pZoomLayout->setContentsMargins(4, 0, 4, 0);
    pZoomLayout->setSpacing(0);
    QToolButton* const pZoomOut = _add_zoom_button("status_zoom_out", _("Zoom Out"), _("Make the Page Smaller (Ctrl + Mouse Wheel Down)"));
    pZoomOut->setText(QChar{0x2212}); // as wide as the plus
    _pZoomLevel = _add_zoom_button("status_zoom_level", {}, _("Zoom"));
    auto pZoomMenu = new CtValuesMenu{_pZoomLevel, true/*isAbove*/};
    connect(pZoomMenu, &QMenu::aboutToShow, this, [this, pZoomMenu]() { if (_fZoomMenu) _fZoomMenu(pZoomMenu); });
    _pZoomLevel->setMenu(pZoomMenu);
    _pZoomLevel->setPopupMode(QToolButton::InstantPopup);
    // the buttons stay in their places while the number changes
    _pZoomLevel->setMinimumWidth(fontMetrics().horizontalAdvance("1000%") + 12);
    QToolButton* const pZoomIn = _add_zoom_button("status_zoom_in", _("Zoom In"), _("Make the Page Larger (Ctrl + Mouse Wheel Up)"));
    pZoomIn->setText("+");
    QFont signFont = font();
    signFont.setBold(true);
    signFont.setPointSizeF(signFont.pointSizeF() * 1.5);
    for (const auto& [pButton, commandId] : {std::pair{pZoomOut, "zoom_out"}, std::pair{pZoomIn, "zoom_in"}}) {
        connect(pButton, &QToolButton::clicked, this, [this, command = std::string{commandId}]() { if (_zoomCb) _zoomCb(command); });
        pButton->setAutoRepeat(true); // while it is held down
        pButton->setFont(signFont);
        pButton->setMinimumWidth(30);
    }
    pLayout->addWidget(_pZoom);
    _pProgressBar = new QProgressBar;
    _pProgressBar->setRange(0, 1000);
    _pProgressBar->setMaximumWidth(PROGRESS_WIDTH);
    _pProgressBar->setAlignment(Qt::AlignCenter);
    pLayout->addWidget(_pProgressBar);
    _pStopButton = new QToolButton;
    _pStopButton->setObjectName("progress_stop");
    _pStopButton->setAutoRaise(true);
    _pStopButton->setIcon(CtIcons::command_icon("ct_stop"));
    _pStopButton->setToolTip(_("Stop"));
    connect(_pStopButton, &QToolButton::clicked, this, [this]() { _progressStop = true; });
    pLayout->addWidget(_pStopButton);
    set_progress_visible(false);
    update_zoom_level(100);
}

QLabel* CtStatusBar::_add_label(const int marginLeft, const int marginRight)
{
    auto pLabel = new QLabel;
    // a long text does not make the window wider
    pLabel->setMinimumWidth(1);
    pLabel->setTextFormat(Qt::RichText);
    pLabel->setContentsMargins(marginLeft, 4, marginRight, 4);
    return pLabel;
}

QToolButton* CtStatusBar::_add_zoom_button(const char* objectName, const CtString& name, const CtString& toolTip)
{
    auto pButton = new QToolButton;
    pButton->setObjectName(objectName);
    pButton->setAutoRaise(true);
    pButton->setFocusPolicy(Qt::NoFocus); // the text keeps it
    pButton->setAccessibleName(name);
    pButton->setToolTip(toolTip);
    // the bar is as high as its texts
    pButton->setFixedHeight(fontMetrics().height() + 6);
    _pZoom->layout()->addWidget(pButton);
    return pButton;
}

void CtStatusBar::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    painter.fillRect(QRect{0, 0, width(), 1}, palette().color(QPalette::Midlight));
}

void CtStatusBar::changeEvent(QEvent* pEvent)
{
    QWidget::changeEvent(pEvent);
    // the colour of the values is in their text
    if (QEvent::PaletteChange == pEvent->type() and _pStopButton) _pStopButton->setIcon(CtIcons::command_icon("ct_stop"));
    if (QEvent::PaletteChange == pEvent->type() and not _values[Node].empty()) update_node_fields(Values{_values});
}

void CtStatusBar::update_node_fields(const Values& values)
{
    const std::array<CtString, NumFields> names{
        _("Node"), _("Tags"), _("Spell Check"), _("Word Count"), _("Size"), _("Subnodes")};
    _pMessage->hide();
    _values = values;
    for (size_t i = 0; i < NumFields; ++i) {
        _fields[i]->setText(QString{"<b>%1:</b> <span style=\"font-weight:100; color:%3\">%2</span>"}
                                .arg(names[i].toHtmlEscaped(), QString{values[i]}.toHtmlEscaped(), palette().color(QPalette::Text).name()));
    }
    _fit_fields();
}

// Without room for all the fields the last ones are not shown, instead of cutting each one
void CtStatusBar::_fit_fields()
{
    int left = contentsRect().width();
    for (const QWidget* pWidget : std::initializer_list<const QWidget*>{_pCursorPos, _pCanvasEdit, _pOcr, _pProgressBar, _pStopButton, _pZoom}) {
        if (not pWidget->isHidden()) left -= std::max(pWidget->sizeHint().width(), pWidget->minimumWidth());
    }
    bool fits{true};
    for (size_t i = 0; i < NumFields; ++i) {
        if (not _values[i].empty()) {
            left -= _fields[i]->sizeHint().width() + _lines[i]->width();
            if (left < 0 and i > Node) fits = false;
        }
        const bool isShown = fits and not _values[i].empty();
        _fields[i]->setVisible(isShown);
        _lines[i]->setVisible(isShown);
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
    for (QFrame* pLine : _lines) pLine->hide();
    _values = {};
}

void CtStatusBar::update_status(const CtString& text)
{
    clear_node_fields();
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
    _pZoomLevel->setText(QString{"%1%"}.arg(zoomPercent > 0 ? zoomPercent : 100));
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

bool CtStatusBar::is_stop_button(const QObject* pObject) const { return pObject == _pStopButton; }

void CtStatusBar::set_progress_visible(const bool visible)
{
    _pProgressBar->setVisible(visible);
    _pStopButton->setVisible(visible);
    if (not visible) _pProgressBar->setMinimumWidth(0);
    _fit_fields();
}

void CtStatusBar::set_progress(const double fraction, const CtString& text)
{
    _pProgressBar->setValue(static_cast<int>(1000 * fraction));
    _pProgressBar->setFormat(QString{text}.replace("%", "%%"));
    // as wide as its text. It does not get smaller again, so that it does not move all the time
    const int width = std::min(PROGRESS_WIDTH, _pProgressBar->fontMetrics().horizontalAdvance(text) + 24);
    if (width > _pProgressBar->minimumWidth()) {
        _pProgressBar->setMinimumWidth(width);
        _fit_fields();
    }
}
