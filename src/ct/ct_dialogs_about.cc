/*
 * ct_dialogs_about.cc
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

#include "ct_dialogs.h"
#include "ct_const.h"
#include "ct_icons.h"
#include "ct_misc_utils.h"
#include "ct_style.h"
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

static const char* const LICENCE_TEXT{
"This program is free software; you can redistribute it and/or modify "
"it under the terms of the GNU General Public License as published by "
"the Free Software Foundation; either version 3 of the License, or "
"(at your option) any later version.\n\n"
"This program is distributed in the hope that it will be useful, "
"but WITHOUT ANY WARRANTY; without even the implied warranty of "
"MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the "
"GNU General Public License for more details.\n\n"
"You should have received a copy of the GNU General Public License "
"along with this program; if not, write to the Free Software "
"Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, "
"MA 02110-1301, USA."
};

// The line icons of icons/Strip
static const char* const LUCIDE_LICENCE_TEXT{
"Copyright (c) 2026 Lucide Icons and Contributors\n\n"
"Permission to use, copy, modify, and/or distribute this software for any "
"purpose with or without fee is hereby granted, provided that the above "
"copyright notice and this permission notice appear in all copies.\n\n"
"THE SOFTWARE IS PROVIDED \"AS IS\" AND THE AUTHOR DISCLAIMS ALL WARRANTIES "
"WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF "
"MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR "
"ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES "
"WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN "
"ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF "
"OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE."
};

// The ones of them that Lucide took from Feather
static const char* const FEATHER_LICENCE_TEXT{
"Copyright (c) 2013-present Cole Bemis\n\n"
"Permission is hereby granted, free of charge, to any person obtaining a "
"copy of this software and associated documentation files (the "
"\"Software\"), to deal in the Software without restriction, including "
"without limitation the rights to use, copy, modify, merge, publish, "
"distribute, sublicense, and/or sell copies of the Software, and to "
"permit persons to whom the Software is furnished to do so, subject to "
"the following conditions:\n\n"
"The above copyright notice and this permission notice shall be included "
"in all copies or substantial portions of the Software.\n\n"
"THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS "
"OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF "
"MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. "
"IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY "
"CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, "
"TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE "
"SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE."
};

void CtDialogs::dialog_about(QWidget& parent)
{
    if (get_no_gui()) return;
    QDialog dialog{&parent};
    dialog.setWindowTitle(_("About Morello"));
    dialog.resize(480, 460);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pTabs = new QTabWidget;
    pTabs->setDocumentMode(true);
    pTabs->tabBar()->setExpanding(true);
    pTabs->tabBar()->setDrawBase(false);

    auto pAbout = new QWidget;
    auto pAboutLayout = new QVBoxLayout{pAbout};
    pAboutLayout->setSpacing(10);
    const auto f_label = [&](const QString& html) {
        auto pLabel = new QLabel{html};
        pLabel->setTextFormat(Qt::RichText);
        pLabel->setAlignment(Qt::AlignCenter);
        pLabel->setWordWrap(true);
        pLabel->setOpenExternalLinks(true);
        pAboutLayout->addWidget(pLabel);
        return pLabel;
    };
    pAboutLayout->addStretch();
    f_label(QString{})->setPixmap(QApplication::windowIcon().pixmap(128, 128));
    f_label("<b>Morello</b>");
    f_label(CtConst::CT_VERSION);
    f_label(_("A Hierarchical Note Taking Application"));
    f_label(QString{_("Based on %1, a fork of %2")}
            .arg(QString{"<a href='https://github.com/martinakos/cherrytree-docmodel'>CherryTree DocModel</a>"},
                 QString{"<a href='https://www.giuspen.net/cherrytree/'>CherryTree</a>"}));
    f_label("<small>Morello and CherryTree DocModel: Copyright © 2026<br>Martin Tosas &lt;https://github.com/martinakos&gt;<br><br>"
            "CherryTree: Copyright © 2009-2026<br>Giuseppe Penone &lt;giuspen@gmail.com&gt;<br>Evgenii Gurianov &lt;https://github.com/txe&gt;</small>");
    pAboutLayout->addStretch();
    pTabs->addTab(pAbout, _("About"));

    const auto f_tab = [pTabs](const CtString& title, const QString& html) {
        auto pBrowser = new QTextBrowser;
        pBrowser->setFrameShape(QFrame::NoFrame);
        pBrowser->setOpenExternalLinks(true);
        pBrowser->setHtml(html);
        pTabs->addTab(pBrowser, title);
    };
    const QString github{"<a href='https://github.com/%1'>%1</a>"};
    f_tab(_("Authors"),
        "<p><b>Morello and CherryTree DocModel</b><br>Martin Tosas, " + github.arg("martinakos") + "</p>"
        "<p><b>CherryTree</b><br>Giuseppe Penone, giuspen@gmail.com<br>Evgenii Gurianov, " + github.arg("txe") + "</p>"
        "<p><b>" + QString{_("Artwork by")} + "</b><br>Lucide, <a href='https://lucide.dev'>https://lucide.dev</a> (" + QString{_("toolbar and menus")} + ")</p>"
        "<p><b>" + QString{_("Artwork from CherryTree")} + "</b> (" + QString{_("icons of the nodes")} + ")<br>Ugo Yak, https://www.instagram.com/ugoyak.art/<br>SVG Repo, https://www.svgrepo.com/<br>"
        "OCAL, http://www.openclipart.org/<br>Zeltak, zeltak@gmail.com<br>Angelo Penone, angelo.penone@gmail.com</p>");
    const auto f_paragraphs = [](const char* text) { return "<p>" + QString{text}.replace("\n\n", "</p><p>") + "</p>"; };
    f_tab(_("License"), f_paragraphs(LICENCE_TEXT) +
        "<hr><p><b>Lucide</b> (" + QString{_("toolbar and menus")} + ")</p>" + f_paragraphs(LUCIDE_LICENCE_TEXT) +
        "<p><b>Feather</b> (Lucide)</p>" + f_paragraphs(FEATHER_LICENCE_TEXT));
    pLayout->addWidget(pTabs, 1);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Close};
    pButtons->button(QDialogButtonBox::Close)->setAutoDefault(false);
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    pLayout->addWidget(pButtons);
    dialog.exec();
}

void CtDialogs::info_dialog_with_copy(const CtString& message,
                                      const std::vector<std::pair<CtString, CtString>>& entries,
                                      const CtString& messageAfter,
                                      QWidget& parent)
{
    if (get_no_gui()) return;
    QDialog dialog{&parent};
    dialog.setObjectName(INFO_WITH_COPY);
    dialog.setWindowTitle(_("Info"));
    dialog.setMinimumWidth(620);
    auto pMainLayout = new QVBoxLayout{&dialog};
    pMainLayout->setContentsMargins(16, 12, 16, 6);
    auto pTop = new QHBoxLayout;
    pTop->setSpacing(16);
    pMainLayout->addLayout(pTop);
    auto pPicture = new QLabel;
    pPicture->setPixmap(dialog.style()->standardIcon(QStyle::SP_MessageBoxInformation).pixmap(48, 48));
    pTop->addWidget(pPicture, 0, Qt::AlignTop);
    auto pLayout = new QVBoxLayout;
    pLayout->setSpacing(6);
    pTop->addLayout(pLayout, 1);
    const auto f_label = [pLayout](const CtString& text) {
        if (text.empty()) return;
        auto pLabel = new QLabel{text};
        pLabel->setTextFormat(Qt::PlainText);
        pLabel->setWordWrap(true);
        pLayout->addWidget(pLabel);
    };
    f_label(message);
    for (const auto& [title, content] : entries) {
        f_label(title);
        auto pRow = new QHBoxLayout;
        auto pEntry = new QLineEdit{content};
        pEntry->setReadOnly(true);
        pEntry->setCursorPosition(0);
        auto pCopy = new QPushButton{_("Copy")};
        pCopy->setAutoDefault(false);
        QObject::connect(pCopy, &QPushButton::clicked, &dialog, [pEntry]() { QApplication::clipboard()->setText(pEntry->text()); });
        pRow->addWidget(pEntry, 1);
        pRow->addWidget(pCopy);
        pLayout->addLayout(pRow);
    }
    f_label(messageAfter);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok};
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    pMainLayout->addWidget(pButtons);
    dialog.exec();
}

CtDialogs::CtAgentConfirm CtDialogs::agent_confirm_dialog(QWidget& parent,
                                                          const CtString& summary,
                                                          const std::vector<CtString>& details,
                                                          const CtPixbufPtr& preview,
                                                          const bool offerTimed)
{
    if (get_no_gui()) return CtAgentConfirm::Deny;
    QDialog dialog{&parent};
    dialog.setWindowTitle(_("AI Agent"));
    dialog.setMinimumWidth(500);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pSummary = new QLabel{summary};
    pSummary->setTextFormat(Qt::PlainText);
    pSummary->setWordWrap(true);
    QFont font = pSummary->font();
    font.setBold(true);
    pSummary->setFont(font);
    pLayout->addWidget(pSummary);
    if (not details.empty()) {
        QStringList lines;
        for (const CtString& line : details) lines.append(line);
        auto pDetails = new QLabel{lines.join('\n')};
        pDetails->setTextFormat(Qt::PlainText);
        pDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
        pDetails->setWordWrap(true);
        if (details.size() <= 12u) pLayout->addWidget(pDetails);
        else {
            auto pScroll = new QScrollArea;
            pScroll->setWidgetResizable(true);
            pScroll->setWidget(pDetails);
            pScroll->setFixedHeight(pDetails->fontMetrics().lineSpacing() * 12);
            pLayout->addWidget(pScroll);
        }
    }
    if (preview) {
        auto pPicture = new QLabel;
        pPicture->setPixmap(QPixmap::fromImage(preview->image()));
        pLayout->addWidget(pPicture, 0, Qt::AlignCenter);
    }
    CtAgentConfirm ret{CtAgentConfirm::Deny};
    auto pButtons = new QHBoxLayout;
    const auto f_button = [&](const CtString& label, const CtAgentConfirm answer) {
        auto pButton = new QPushButton{label};
        pButton->setAutoDefault(false);
        pButtons->addWidget(pButton, 1);
        QObject::connect(pButton, &QPushButton::clicked, &dialog, [&ret, &dialog, answer]() {
            ret = answer;
            dialog.done(CtAgentConfirm::Deny == answer ? QDialog::Rejected : QDialog::Accepted);
        });
        return pButton;
    };
    QPushButton* const pDeny = f_button(_("Deny"), CtAgentConfirm::Deny);
    pDeny->setIcon(CtIcons::command_icon("ct_cancel"));
    if (offerTimed) (void)f_button(_("Allow Deletions for 10 Minutes"), CtAgentConfirm::AllowTimed);
    (void)f_button(_("Allow"), CtAgentConfirm::Allow);
    // Enter and Escape deny
    pDeny->setDefault(true);
    pDeny->setProperty(MAIN_BUTTON_PROPERTY, false); // the main colour is for what does something
    pDeny->setFocus();
    pLayout->addLayout(pButtons);
    dialog.exec();
    return ret;
}
