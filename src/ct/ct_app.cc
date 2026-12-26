/*
 * ct_app.cc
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

#include "ct_app.h"
#include "ct_config.h"
#include "ct_filesystem.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_storage_control.h"
#include "ct_widgets.h"
#include <algorithm>

CtApp::CtApp(CtConfig* pCtConfig, QObject* pParent)
 : QObject{pParent}
 , _pCtConfig{pCtConfig}
 , _uCtTmp{std::make_unique<CtTmp>()}
 , _pTagTable{CtTextTagTable::create(pCtConfig)}
{
}

CtApp::~CtApp()
{
    while (not _windows.empty()) remove_window(_windows.back());
}

CtMainWin* CtApp::create_window(const bool no_gui)
{
    auto pWin = new CtMainWin{no_gui, _pCtConfig, _uCtTmp.get(), _pTagTable};
    _windows.push_back(pWin);
    pWin->signal_app_new_instance().connect([this]() { create_window()->show(); });
    pWin->set_apply_for_each_window([this](const std::function<void(CtMainWin*)>& func) {
        for (CtMainWin* pEach : std::vector<CtMainWin*>{_windows}) func(pEach);
    });
    pWin->signal_app_tree_node_copy().connect([this, pWin]() {
        _pWinToCopyFrom = pWin;
        _nodeIdToCopyFrom = pWin->curr_tree_iter().get_node_id();
    });
    pWin->signal_app_tree_node_paste().connect([this, pWin]() {
        if (_pWinToCopyFrom) pWin->tree_node_paste_from_other_window(_pWinToCopyFrom, _nodeIdToCopyFrom);
    });
    pWin->signal_closed().connect([this, pWin]() {
        _write_config();
        // the window is in the middle of its own function now
        QMetaObject::invokeMethod(this, [this, pWin]() { remove_window(pWin); }, Qt::QueuedConnection);
    });
    return pWin;
}

void CtApp::remove_window(CtMainWin* pWin)
{
    const auto it = std::find(_windows.begin(), _windows.end(), pWin);
    if (it == _windows.end()) return;
    _windows.erase(it);
    if (_pWinToCopyFrom == pWin) _pWinToCopyFrom = nullptr;
    delete pWin;
}

CtMainWin* CtApp::get_window_by_path(const std::string& filepath) const
{
    for (CtMainWin* pWin : _windows) {
        if (fs::path{filepath} == pWin->get_ct_storage()->get_file_path()) return pWin;
    }
    return nullptr;
}

void CtApp::open(const std::vector<std::string>& filepaths, const std::string& node, const std::string& anchor)
{
    for (const std::string& filepath : filepaths) {
        const std::string fullPath = fs::exists(filepath) ? fs::canonical(filepath).string() : filepath;
        CtMainWin* pWin = get_window_by_path(fullPath);
        if (not pWin) {
            pWin = create_window();
            pWin->show();
            if (not pWin->file_open(fullPath, node, anchor)) ctlog::warn("Couldn't open file: {}", fullPath);
        }
        pWin->raise();
        pWin->activateWindow();
    }
    if (not filepaths.empty()) return;
    if (not _windows.empty()) {
        _windows.back()->raise();
        _windows.back()->activateWindow();
        return;
    }
    CtMainWin* pWin = create_window();
    pWin->show();
    if (not _pCtConfig->reloadDocLast or _pCtConfig->recentDocsFilepaths.empty()) return;
    const fs::path lastDoc = _pCtConfig->recentDocsFilepaths.front();
    if (fs::exists(lastDoc)) {
        if (not pWin->file_open(lastDoc, node, anchor)) ctlog::warn("Couldn't open file: {}", lastDoc.string());
    }
    else {
        ctlog::info("Last doc not found: {}", lastDoc.string());
        _pCtConfig->recentDocsFilepaths.move_or_push_back(lastDoc);
    }
}

bool CtApp::close_all_windows()
{
    for (CtMainWin* pWin : std::vector<CtMainWin*>{_windows}) {
        if (not pWin->close()) return false;
    }
    return true;
}

void CtApp::_write_config()
{
    (void)_pCtConfig->write_to_file();
    _pCtConfig->move_from_tmp();
}
