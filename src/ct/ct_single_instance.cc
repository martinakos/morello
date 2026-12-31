/*
 * ct_single_instance.cc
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


#include "ct_single_instance.h"
#include "ct_filesystem.h"
#include "ct_logging.h"
#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QPointer>
#include <QThread>
#if defined(_WIN32)
#include <windows.h>
#endif

namespace {

const int CONNECT_TIMEOUT_MS{10000};
const qint64 MAX_REQUEST_SIZE{16 * 1024 * 1024}; // no command line is that long

QByteArray to_line(const QJsonObject& object)
{
    return QJsonDocument{object}.toJson(QJsonDocument::Compact) + '\n';
}

} // namespace

CtSingleInstance::CtSingleInstance(const std::string& session)
 : _path{QString::fromStdString(fs::get_local_socket_path("instance" + session))}
{
}

CtSingleInstance::~CtSingleInstance() = default;

std::optional<CtCliReply> CtSingleInstance::send_to_first(const CtCliRequest& request)
{
#ifdef _WIN32
    const QString lockPath = QString::fromStdString((fs::get_cherrytree_configdir() / fs::path{_path.toStdString() + ".lock"}).string());
#else
    const QString lockPath = _path + ".lock";
#endif
    (void)fs::mkdir_with_parents(fs::path_get_dirname(lockPath.toStdString()));
    _uLock = std::make_unique<QLockFile>(lockPath);
    // the lock of a program that crashed is recognised by its process, never by its age
    _uLock->setStaleLockTime(0);

    QLocalSocket socket;
    const QDeadlineTimer deadline{CONNECT_TIMEOUT_MS};
    while (true) {
        if (_uLock->tryLock(0)) return std::nullopt;
        if (QLockFile::LockFailedError != _uLock->error()) {
            ctlog::warn("Cannot create {}: another Morello would not be found", lockPath);
            _uLock.reset();
            return std::nullopt;
        }
        // the first one may be just starting
        socket.connectToServer(_path);
        if (socket.waitForConnected(1000)) break;
        if (deadline.hasExpired()) return CtCliReply{1, "", "Morello is running and does not answer\n"};
        QThread::msleep(50);
    }
#ifdef _WIN32
    // only the program that the user started may bring a window to the front, unless it gives that away
    (void)AllowSetForegroundWindow(ASFW_ANY);
#endif
    socket.write(to_line(QJsonObject{
        {"args", QJsonArray::fromStringList(request.args)},
        {"folder", request.folder},
        // the same on Wayland and X11
        {"activation_token", qEnvironmentVariable("XDG_ACTIVATION_TOKEN")},
        {"startup_id", qEnvironmentVariable("DESKTOP_STARTUP_ID")}}));
    // as long as it takes: an export can be long, and the user may have to answer a question
    while (not socket.canReadLine()) {
        if (not socket.waitForReadyRead(-1)) return CtCliReply{1, "", "Morello ended before it answered\n"};
    }
    const QJsonObject reply = QJsonDocument::fromJson(socket.readLine()).object();
    return CtCliReply{reply["status"].toInt(1), reply["out"].toString().toStdString(), reply["err"].toString().toStdString()};
}

void CtSingleInstance::release()
{
    _uLock.reset();
}

void CtSingleInstance::listen(std::function<CtCliReply(const CtCliRequest&)> f_run)
{
    if (not _uLock) return;
    _f_run = std::move(f_run);
    QLocalServer::removeServer(_path); // left behind by a crash: the lock is ours
    _pServer = new QLocalServer{this};
    _pServer->setSocketOptions(QLocalServer::UserAccessOption);
    if (not _pServer->listen(_path)) {
        ctlog::warn("Cannot listen on {}: {}", _path, _pServer->errorString());
        return;
    }
    connect(_pServer, &QLocalServer::newConnection, this, [this]() {
        while (QLocalSocket* const pSocket = _pServer->nextPendingConnection()) {
            connect(pSocket, &QLocalSocket::readyRead, this, [this, pSocket]() { _read_client(pSocket); });
            connect(pSocket, &QLocalSocket::disconnected, pSocket, &QObject::deleteLater);
            _read_client(pSocket);
        }
    });
}

void CtSingleInstance::_read_client(QLocalSocket* pSocket)
{
    if (not pSocket->canReadLine()) {
        if (pSocket->bytesAvailable() > MAX_REQUEST_SIZE) pSocket->abort();
        return;
    }
    const QPointer<QLocalSocket> client{pSocket};
    const QJsonObject json = QJsonDocument::fromJson(pSocket->readLine()).object();
    CtCliRequest request;
    for (const QJsonValue& value : json["args"].toArray()) request.args.append(value.toString());
    request.folder = json["folder"].toString();
    // with these the desktop lets a window of this program come to the front
    if (const QByteArray token = json["activation_token"].toString().toUtf8(); not token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token);
    if (const QByteArray id = json["startup_id"].toString().toUtf8(); not id.isEmpty()) qputenv("DESKTOP_STARTUP_ID", id);
    const CtCliReply reply = _f_run(request);
    qunsetenv("XDG_ACTIVATION_TOKEN");
    qunsetenv("DESKTOP_STARTUP_ID");
    if (not client) return;
    client->write(to_line(QJsonObject{
        {"status", reply.status},
        {"out", QString::fromStdString(reply.out)},
        {"err", QString::fromStdString(reply.err)}}));
    client->flush();
}
