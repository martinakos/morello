/*
 * ct_agent_server.h
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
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

#include <QByteArray>
#include <QObject>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class CtJson;
class CtMainWin;
class QLocalServer;
class QLocalSocket;

// Lets an AI agent (Claude Code or any other MCP client) work on the open document.
//
// While access is allowed, the program listens on a local socket that only the current user
// can open. The agent starts "morello --mcp-stdio", which passes MCP JSON-RPC messages, one
// per line, between its standard input and output and that socket. The requests run in the
// thread of the user interface. Every change is a command, so it can be undone and shows in
// the timeline like an edit by the user.
//
// An agent stays with the document that it used first, whatever window the user goes to: it knows
// the nodes only by their numbers, and another document has the same numbers.
class CtAgentServer : public QObject
{
public:
    // f_window gives the window the agent works on, or nullptr. The session is "" for the main one,
    // "_2" for the one of -S
    CtAgentServer(std::function<CtMainWin*()> f_window, const std::string& session);
    ~CtAgentServer() override;

    // Starts to listen. Returns false and says why in rError when it cannot
    bool start(std::string& rError);
    void stop();
    bool is_running() const { return nullptr != _pServer; }

    // The path of the socket, or the name of the pipe on Windows
    static std::string socket_path(const std::string& session);
    // The program that an MCP client runs to reach Morello
    static std::string relay_exe_path();
    // The command that registers the server in an agent, e.g. "claude"
    static std::string add_command(const std::string& agentProgram);

    struct Client;
    // Handles one JSON-RPC message, returns the reply (empty for a notification). Without a client it is
    // the one of this object
    std::string handle_message(const std::string& message, const std::shared_ptr<Client>& client = nullptr);

    // Runs one tool on a window. argsJson is a JSON object, the result a JSON document;
    // rIsError is set when the tool refused, the result is then {"error": "..."}
    static std::string call_tool(CtMainWin* pCtMainWin,
                                 const std::string& toolName,
                                 const std::string& argsJson,
                                 bool& rIsError);

    // What "morello --mcp-stdio [-S]" does. Returns the exit code. Needs a QCoreApplication
    static int run_stdio_relay(const std::string& session);

    // Tests: answers the confirmation dialog instead of the user (0 deny, 1 allow,
    // 2 allow deletions for 10 minutes), and replaces the monotonic clock (microseconds)
    using ConfirmHook = std::function<int(const std::string& summary, const std::vector<std::string>& details)>;
    static void set_confirm_hook(ConfirmHook hook);
    static void set_clock_hook(std::function<int64_t()> hook);
    // Forgets the deletions allowance, the count of removed text and the backups made:
    // done when access is denied, and by tests
    static void reset_session();

private:
    void _read_client(QLocalSocket* pSocket, const std::shared_ptr<Client>& agent);
    CtMainWin* _window_for(Client& rClient, const std::string& toolName, const CtJson& args);
    std::string _call_tool_for(Client& rClient, const std::string& toolName, const CtJson& args, bool& rIsError);

    const std::function<CtMainWin*()> _f_window;
    const std::string _session;
    const std::unique_ptr<Client> _uOwnClient;
    QLocalServer* _pServer{nullptr};
};
