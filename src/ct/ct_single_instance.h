/*
 * ct_single_instance.h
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

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <functional>
#include <memory>
#include <optional>
#include <string>

class QLocalServer;
class QLocalSocket;
class QLockFile;

// What a command line asks for, and in which folder it was written
struct CtCliRequest
{
    QStringList args;   // without the name of the program
    QString     folder;
};

// What the program that was started writes, and its exit code
struct CtCliReply
{
    int         status{0};
    std::string out;
    std::string err;
};

// Only one Morello runs in a session: another one that is started sends its command line to the
// first one, and ends with its answer
class CtSingleInstance : public QObject
{
public:
    // "" for the main session, "_2" for the one of -S
    explicit CtSingleInstance(const std::string& session);
    ~CtSingleInstance() override;

    // Nothing when this is the first one, which has to call listen()
    std::optional<CtCliReply> send_to_first(const CtCliRequest& request);
    // Lets another Morello be the first one, for a command line that needs no window
    void release();
    void listen(std::function<CtCliReply(const CtCliRequest&)> f_run);

private:
    void _read_client(QLocalSocket* pSocket);

    const QString                                  _path;
    std::unique_ptr<QLockFile>                     _uLock;
    QLocalServer*                                  _pServer{nullptr};
    std::function<CtCliReply(const CtCliRequest&)> _f_run;
};
