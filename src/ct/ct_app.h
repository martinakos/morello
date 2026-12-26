/*
 * ct_app.h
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

#pragma once

#include "ct_text_buffer.h"
#include <QObject>
#include <memory>
#include <string>
#include <vector>

class CtConfig;
class CtMainWin;
class CtTmp;

// The program: its configuration and its windows
class CtApp : public QObject
{
    Q_OBJECT
public:
    explicit CtApp(CtConfig* pCtConfig, QObject* pParent = nullptr);
    ~CtApp() override;

    CtConfig*                      get_ct_config() const { return _pCtConfig; }
    const std::vector<CtMainWin*>& get_windows() const { return _windows; }

    // The window is deleted once it is closed
    CtMainWin* create_window(const bool no_gui = false);
    CtMainWin* get_window_by_path(const std::string& filepath) const;
    // Opens the documents, each one in a window. Without documents, the last one that was open
    void       open(const std::vector<std::string>& filepaths, const std::string& node = "", const std::string& anchor = "");
    void       remove_window(CtMainWin* pWin);
    // False when the user cancels it
    bool       close_all_windows();

private:
    void _write_config();

    CtConfig* const        _pCtConfig;
    std::unique_ptr<CtTmp> _uCtTmp;
    CtTextTagTablePtr      _pTagTable;
    std::vector<CtMainWin*> _windows;
    CtMainWin*             _pWinToCopyFrom{nullptr};
    int64_t                _nodeIdToCopyFrom{0};
};
