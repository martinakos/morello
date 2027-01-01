/*
 * ct_app.h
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


#pragma once

#include "ct_single_instance.h"
#include "ct_text_buffer.h"
#include <QObject>
#include <memory>
#include <string>
#include <vector>

class CtAgentServer;
class CtConfig;
class CtMainWin;
class CtTmp;
class QCommandLineParser;
class QDir;

// The program: its configuration and its windows
class CtApp : public QObject
{
    Q_OBJECT
public:
    // The session is "" for the main one, "_2" for the one of -S
    explicit CtApp(CtConfig* pCtConfig, const std::string& session = "", QObject* pParent = nullptr);
    ~CtApp() override;

    CtConfig*                      get_ct_config() const { return _pCtConfig; }
    const std::vector<CtMainWin*>& get_windows() const { return _windows; }
    CtAgentServer*                 get_agent_server() const { return _uAgentServer.get(); }

    // The window is deleted once it is closed
    CtMainWin* create_window(const bool no_gui = false);
    CtMainWin* get_window_by_path(const std::string& filepath) const;
    // The one the user worked in last, or nullptr
    CtMainWin* active_window() const;
    // Opens the documents, each one in a window. Without documents, the last one that was open
    void       open(const std::vector<std::string>& filepaths, const std::string& node = "", const std::string& anchor = "");
    void       remove_window(CtMainWin* pWin);

    // Does what a command line asks for: opens windows, exports, or duplicates a node
    CtCliReply run_command_line(const CtCliRequest& request);
    // Does what is left to do at the start of the program with windows
    void       start();
    // The system is about to end the program: saves without questions
    void       save_unsaved();
    // The system ends the program: without questions
    void       kill();
    bool       is_killed() const { return _isKilled; }
    // True for the command lines that need no window
    static bool is_without_window(const QStringList& args);
    // For --help
    static std::string command_line_help();

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    CtCliReply _cli_duplicate(const std::string& filepath, const int64_t sourceId, const CtString* pNewName);
    CtCliReply _cli_export(const std::vector<std::string>& filepaths, const QDir& folder, const QCommandLineParser& parser);
    void       _show_window(CtMainWin* pWin);
    void       _remove_closed_window(CtMainWin* pWin);
    void       _write_config();
    void       _tell_of_rescued(CtMainWin* pWin, const std::string& opened = "");

    CtConfig* const                _pCtConfig;
    std::unique_ptr<CtTmp>         _uCtTmp;
    CtTextTagTablePtr              _pTagTable;
    std::vector<CtMainWin*>        _windows;
    CtMainWin*                     _pActiveWindow{nullptr};
    CtMainWin*                     _pWinToCopyFrom{nullptr};
    int64_t                        _nodeIdToCopyFrom{0};
    std::unique_ptr<CtAgentServer> _uAgentServer;
    bool                           _isKilled{false};
};
