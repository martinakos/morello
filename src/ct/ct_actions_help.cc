/*
 * ct_actions_help.cc
 *
 * Copyright 2009-2025 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2025 Evgenii Gurianov <https://github.com/txe>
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

#include "ct_actions.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_open.h"
#include "ct_status_bar.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>

static const char* const MORELLO_REPOSITORY{"https://github.com/martinakos/morello"};
static const char* const MORELLO_HELP{"https://martinakos.github.io/morello/"};
static const char* const MORELLO_LATEST_RELEASE{"https://api.github.com/repos/martinakos/morello/releases/latest"};

void CtActions::online_help()   { (void)CtOpen::web(MORELLO_HELP); }
void CtActions::online_home()   { (void)CtOpen::web(MORELLO_REPOSITORY); }
void CtActions::online_code()   { (void)CtOpen::web(MORELLO_REPOSITORY); }
void CtActions::online_issues() { (void)CtOpen::web(QString{MORELLO_REPOSITORY} + "/issues"); }

void CtActions::dialog_about()
{
    CtDialogs::dialog_about(*_pCtMainWin);
}

void CtActions::folder_cfg_open()
{
    (void)CtOpen::path(fs::get_cherrytree_configdir());
}

void CtActions::check_for_newer_version()
{
    _pCtMainWin->get_status_bar().update_status(_("Checking for Newer Version..."));
    auto pManager = new QNetworkAccessManager{_pCtMainWin};
    QNetworkRequest request{QUrl{MORELLO_LATEST_RELEASE}};
    request.setTransferTimeout(15 * 1000);
    QNetworkReply* pReply = pManager->get(request);
    QObject::connect(pReply, &QNetworkReply::finished, _pCtMainWin, [this, pManager, pReply]() {
        pManager->deleteLater();
        CtStatusBar& statusbar = _pCtMainWin->get_status_bar();
        // the tag of the latest release is like v1.0.0
        const QString tag = QJsonDocument::fromJson(pReply->readAll()).object().value("tag_name").toString();
        const std::vector<int64_t> latest = CtStrUtil::version_split(tag.toStdString());
        const std::vector<int64_t> local = CtStrUtil::version_split(CtConst::CT_VERSION);
        if (latest.empty()) {
            ctlog::warn("latest version: {}", pReply->errorString().toStdString());
            statusbar.update_status(_("Failed to Retrieve Latest Version Information - Try Again Later."));
            return;
        }
        const CtString trail{" (" + tag + ")"};
        if (latest > local) {
            CtDialogs::info_dialog(_("A Newer Version Is Available!") + trail, *_pCtMainWin);
            _pCtMainWin->update_selected_node_statusbar_info();
        }
        else if (latest == local) statusbar.update_status(_("You Are Using the Latest Version Available.") + trail);
        else statusbar.update_status(_("You Are Using a Development Version."));
    });
}
