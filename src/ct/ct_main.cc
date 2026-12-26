/*
 * ct_main.cc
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
#include "ct_const.h"
#include "ct_filesystem.h"
#include "ct_icons.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app{argc, argv};
    QApplication::setApplicationName(CtConst::APP_BIN_NAME);
    QApplication::setApplicationDisplayName("Morello");
    QApplication::setApplicationVersion(CtConst::CT_VERSION);
    QGuiApplication::setDesktopFileName("io.github.martinakos.morello");
    QApplication::setWindowIcon(CtIcons::icon(CtConst::APP_BIN_NAME));
    fs::register_exe_path_detect_if_portable(QCoreApplication::applicationFilePath().toStdString().c_str());

    CtApp ctApp{CtConfig::GetCtConfig()};
    std::vector<std::string> filepaths;
    const QStringList arguments = QApplication::arguments();
    for (int i = 1; i < arguments.size(); ++i) {
        if (not arguments.at(i).startsWith('-')) filepaths.push_back(arguments.at(i).toStdString());
    }
    ctApp.open(filepaths);
    return QApplication::exec();
}
