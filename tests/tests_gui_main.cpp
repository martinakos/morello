/*
 * tests_gui_main.cpp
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
#include "ct_filesystem.h"
#include "ct_style.h"
#include "tests_common.h"
#include <QApplication>
#include <QPointer>
#include <QTemporaryDir>
#include <QWidget>

#ifdef __APPLE__
// On macOS, Qt makes a popup the active window. Without a screen ("offscreen") nothing makes the window
// below active again when the popup closes, as happens with a screen
class PopupsGiveBackTheWindow : public QObject
{
    bool eventFilter(QObject* pObject, QEvent* pEvent) override {
        auto pWidget = qobject_cast<QWidget*>(pObject);
        if (not pWidget or not pWidget->isWindow()) return false;
        if (Qt::Popup != pWidget->windowType()) {
            if (QEvent::WindowActivate == pEvent->type()) _pWindow = pWidget;
        }
        else if (QEvent::Hide == pEvent->type() and _pWindow and _pWindow->isVisible()) _pWindow->activateWindow();
        return false;
    }
    QPointer<QWidget> _pWindow;
};
#endif // __APPLE__

int main(int argc, char** argv)
{
    // not the configuration of the user
    QTemporaryDir configDir;
    qputenv("XDG_CONFIG_HOME", configDir.path().toUtf8());
    qputenv("XDG_DATA_HOME", configDir.path().toUtf8());
    // small dictionaries for the tests, before the ones of the system
    qputenv("DICPATH", QByteArray::fromStdString(UT::unitTestsDataDir + "/hunspell"));
    QApplication app{argc, argv};
    QApplication::setStyle(new CtStyle); // the one of the program, without the font and the colours of the desktop
    QApplication::setQuitOnLastWindowClosed(false);
    fs::register_exe_path_detect_if_portable(QCoreApplication::applicationFilePath().toUtf8().constData());
#ifdef __APPLE__
    PopupsGiveBackTheWindow popups;
    if ("offscreen" == QGuiApplication::platformName()) app.installEventFilter(&popups);
#endif // __APPLE__
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
