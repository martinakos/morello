/*
 * ct_dialogs_about.cc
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

#include "ct_dialogs.h"
#include "ct_const.h"
#include "ct_icons.h"
#include "ct_misc_utils.h"
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <algorithm>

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

void CtDialogs::dialog_about(QWidget& parent)
{
    if (get_no_gui()) return;
    QDialog dialog{&parent};
    dialog.setWindowTitle(_("About Morello"));
    dialog.resize(560, 460);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pLogo = new QLabel;
    pLogo->setPixmap(QApplication::windowIcon().pixmap(96, 96));
    pLogo->setAlignment(Qt::AlignCenter);
    auto pName = new QLabel{QString{"<h2>Morello %1</h2>"}.arg(CtConst::CT_VERSION)};
    pName->setAlignment(Qt::AlignCenter);
    auto pText = new QLabel{QString{_("A Hierarchical Note Taking Application")} + "<br>" +
        QString{_("Based on %1, a fork of %2")}
            .arg(QString{"<a href='https://github.com/martinakos/cherrytree-docmodel'>CherryTree DocModel</a>"},
                 QString{"<a href='https://www.giuspen.net/cherrytree/'>CherryTree</a>"})};
    pText->setAlignment(Qt::AlignCenter);
    pText->setOpenExternalLinks(true);
    for (QWidget* pWidget : std::initializer_list<QWidget*>{pLogo, pName, pText}) pLayout->addWidget(pWidget);
    auto pTabs = new QTabWidget;
    const auto f_tab = [pTabs](const CtString& title, const QString& html) {
        auto pBrowser = new QTextBrowser;
        pBrowser->setOpenExternalLinks(true);
        pBrowser->setHtml(html);
        pTabs->addTab(pBrowser, title);
    };
    const QString github{"<a href='https://github.com/%1'>%1</a>"};
    f_tab(_("Authors"),
        "<p><b>Morello, CherryTree DocModel</b><br>Copyright © 2026 Martin Tosas, " + github.arg("martinakos") + "</p>"
        "<p><b>CherryTree</b><br>Copyright © 2009-2026<br>Giuseppe Penone, giuspen@gmail.com<br>Evgenii Gurianov, " + github.arg("txe") + "</p>"
        "<p><b>" + QString{_("Artwork by")} + "</b><br>Ugo Yak, https://www.instagram.com/ugoyak.art/<br>SVG Repo, https://www.svgrepo.com/<br>"
        "OCAL, http://www.openclipart.org/<br>Zeltak, zeltak@gmail.com<br>Angelo Penone, angelo.penone@gmail.com</p>");
    f_tab(_("License"), "<p>" + QString{LICENCE_TEXT}.replace("\n\n", "</p><p>") + "</p>");
    pLayout->addWidget(pTabs, 1);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Close};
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
    dialog.setWindowTitle("Morello");
    dialog.setMinimumWidth(620);
    auto pLayout = new QVBoxLayout{&dialog};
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
        auto pCopy = new QPushButton{CtIcons::icon("ct_edit_copy"), _("Copy")};
        pCopy->setAutoDefault(false);
        QObject::connect(pCopy, &QPushButton::clicked, &dialog, [pEntry]() { QApplication::clipboard()->setText(pEntry->text()); });
        pRow->addWidget(pEntry, 1);
        pRow->addWidget(pCopy);
        pLayout->addLayout(pRow);
    }
    f_label(messageAfter);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Close};
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    pLayout->addWidget(pButtons);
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
        auto pDetails = new QPlainTextEdit{lines.join('\n')};
        pDetails->setReadOnly(true);
        // a few lines, and a scrollbar for more
        pDetails->setFixedHeight(pDetails->fontMetrics().lineSpacing() * static_cast<int>(std::clamp<size_t>(details.size() + 1u, 3u, 12u)) + 12);
        pLayout->addWidget(pDetails);
    }
    if (preview) {
        auto pPicture = new QLabel;
        pPicture->setPixmap(QPixmap::fromImage(preview->image()));
        pLayout->addWidget(pPicture, 0, Qt::AlignCenter);
    }
    auto pButtons = new QDialogButtonBox;
    QPushButton* const pDeny = pButtons->addButton(_("Deny"), QDialogButtonBox::RejectRole);
    QPushButton* const pTimed = offerTimed ? pButtons->addButton(_("Allow Deletions for 10 Minutes"), QDialogButtonBox::AcceptRole) : nullptr;
    QPushButton* const pAllow = pButtons->addButton(_("Allow"), QDialogButtonBox::AcceptRole);
    for (QPushButton* pButton : {pAllow, pTimed}) {
        if (pButton) pButton->setAutoDefault(false);
    }
    // Enter and Escape deny
    pDeny->setDefault(true);
    pDeny->setFocus();
    pLayout->addWidget(pButtons);
    CtAgentConfirm ret{CtAgentConfirm::Deny};
    QObject::connect(pButtons, &QDialogButtonBox::clicked, &dialog, [&](const QAbstractButton* pButton) {
        if (pButton == pAllow) ret = CtAgentConfirm::Allow;
        else if (pTimed and pButton == pTimed) ret = CtAgentConfirm::AllowTimed;
        dialog.done(CtAgentConfirm::Deny == ret ? QDialog::Rejected : QDialog::Accepted);
    });
    dialog.exec();
    return ret;
}
