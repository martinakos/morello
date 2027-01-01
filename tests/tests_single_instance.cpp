/*
 * tests_single_instance.cpp
 *
 * Tests for the messages between two programs that are started.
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

#include "ct_filesystem.h"
#include "ct_logging.h"
#include "ct_single_instance.h"
#include "tests_common.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QTest>
#include <QTimer>

// A program that sends too much without the end of a line is disconnected, and the others still get their answers
TEST(SingleInstanceGroup, RequestThatIsTooLong)
{
    // the tests can run at the same time in several programs
    const std::string session = ct_format("_test_{}", QCoreApplication::applicationPid());
    CtSingleInstance instance{session};
    ASSERT_FALSE(instance.send_to_first({}));
    int numRequests{0};
    instance.listen([&numRequests](const CtCliRequest& request) {
        ++numRequests;
        return CtCliReply{0, request.args.join(' ').toStdString(), ""};
    });
    const QString path = QString::fromStdString(fs::get_local_socket_path("instance" + session));

    QLocalSocket tooLong;
    tooLong.connectToServer(path);
    ASSERT_TRUE(tooLong.waitForConnected(1000));
    tooLong.write(QByteArray(17 * 1024 * 1024, 'a'));
    // Without the pauses of qWaitFor(): macOS sends 8 KB at a time
    QEventLoop loop;
    QObject::connect(&tooLong, &QLocalSocket::disconnected, &loop, &QEventLoop::quit);
    QTimer::singleShot(60000, &loop, &QEventLoop::quit);
    (void)loop.exec();
    EXPECT_EQ(QLocalSocket::UnconnectedState, tooLong.state());
    EXPECT_EQ(0, numRequests);

    QLocalSocket normal;
    normal.connectToServer(path);
    ASSERT_TRUE(normal.waitForConnected(1000));
    normal.write(R"({"args":["--node","a page"],"folder":"/"})" "\n");
    ASSERT_TRUE(QTest::qWaitFor([&]() { return normal.canReadLine(); }, 5000));
    EXPECT_EQ("--node a page", QJsonDocument::fromJson(normal.readLine()).object()["out"].toString().toStdString());
    EXPECT_EQ(1, numRequests);
}
