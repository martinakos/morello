/*
 * ct_main.cc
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


#include "ct_agent_server.h"
#include "ct_app.h"
#include "ct_config.h"
#include "ct_const.h"
#include "ct_filesystem.h"
#include "ct_icons.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_style.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include <algorithm>
#include <cstdio>
#include <cstring>
#ifndef _WIN32
#include <QSocketNotifier>
#include <csignal>
#include <unistd.h>
#endif

namespace {

bool has_arg(const int argc, char** argv, const char* longName, const char* shortName = nullptr)
{
    for (int i = 1; i < argc; ++i) {
        if (0 == std::strcmp(longName, argv[i]) or (shortName and 0 == std::strcmp(shortName, argv[i]))) return true;
    }
    return false;
}

void qt_message(const QtMsgType type, const QMessageLogContext&, const QString& message)
{
    switch (type) {
        case QtDebugMsg:    ctlog::debug("[qt] {}", message); break;
        case QtInfoMsg:     ctlog::info("[qt] {}", message); break;
        case QtWarningMsg:  ctlog::warn("[qt] {}", message); break;
        case QtCriticalMsg: ctlog::error("[qt] {}", message); break;
        case QtFatalMsg:    ctlog::critical("[qt] {}", message); break;
    }
}

void start_log()
{
#ifdef CT_DEBUG_BUILD
    ctlog::set_level(ctlog::Level::debug);
#else
    ctlog::set_level(ctlog::Level::warn);
#endif
    // The user has asked for the file, to report a problem: it has the details, and the log of the system does not
    if (const std::optional<fs::path> logDir = fs::get_cherrytree_logdir()) {
        ctlog::set_file((*logDir / (std::string{CtConst::APP_BIN_NAME} + ".log")).string(), ctlog::Level::debug);
    }
    qInstallMessageHandler(qt_message);
}

// The language of the preferences, or the one of the system. The translators belong to the program
void load_translations(QCoreApplication& app)
{
    const std::string chosen = CtMiscUtil::get_ct_language();
    if (chosen != CtConst::LANG_DEFAULT) QLocale::setDefault(QLocale{QString::fromStdString(chosen)});
    const QLocale locale;
    const auto f_load = [&](const QString& name, const QString& prefix, const QString& folder) {
        auto pTranslator = new QTranslator{&app};
        if (pTranslator->load(locale, name, prefix, folder)) QCoreApplication::installTranslator(pTranslator);
        else delete pTranslator;
    };
    const QString folder = QString::fromStdString(fs::get_cherrytree_localedir().string());
    // the texts of Qt, e.g. of the buttons of the dialogs
    f_load("qtbase", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath));
    f_load("qtbase", "_", folder);
    auto pTranslator = new QTranslator{&app};
    // the name as it is: Qt does not know all of them, e.g. kk_LA
    if (chosen != CtConst::LANG_DEFAULT and pTranslator->load(QString::fromStdString(CtConst::APP_BIN_NAME + ("_" + chosen)), folder)) {
        QCoreApplication::installTranslator(pTranslator);
        return;
    }
    delete pTranslator;
    f_load(CtConst::APP_BIN_NAME, "_", folder);
}

#ifndef _WIN32
int g_signalPipe[2];

void on_signal(int)
{
    // hardly anything is allowed here: the rest is done in the event loop
    const char byte{1};
    (void)!write(g_signalPipe[1], &byte, 1);
}

// kill, Ctrl+C and Ctrl+\ in the terminal, and the terminal closed
void handle_signals(CtApp& ctApp)
{
    if (0 != pipe(g_signalPipe)) return;
    auto pNotifier = new QSocketNotifier{g_signalPipe[0], QSocketNotifier::Read, &ctApp};
    QObject::connect(pNotifier, &QSocketNotifier::activated, &ctApp, [pNotifier, &ctApp]() {
        pNotifier->setEnabled(false);
        ctApp.kill();
    });
    for (const int signum : {SIGTERM, SIGINT, SIGQUIT, SIGHUP}) std::signal(signum, on_signal);
}
#endif

int write_reply(const CtCliReply& reply)
{
    std::fputs(reply.out.c_str(), stdout);
    std::fputs(reply.err.c_str(), stderr);
    return reply.status;
}

#if !defined(_WIN32) && !defined(__APPLE__)
// GNOME on Wayland leaves the frame of a window to the program. The one of Qt has no border and no shadow, so
// a dialog over a white page has no visible end. Through X11 GNOME draws the frame, as for other programs
bool is_frame_missing()
{
    return not qEnvironmentVariableIsSet("QT_QPA_PLATFORM") and not qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") and
           not qEnvironmentVariableIsEmpty("DISPLAY") and qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':').contains("GNOME");
}

// Qt has an option --name for X11 and takes it away together with its value, but leaves --name=VALUE
void keep_name_option(int& argc, char* argv[])
{
    static std::string nameArg;
    for (int i = 1; i + 1 < argc and 0 != strcmp(argv[i], "--"); ++i) {
        if (0 != strcmp(argv[i], "--name")) continue;
        nameArg = std::string{"--name="} + argv[i + 1];
        argv[i] = nameArg.data();
        std::copy(argv + i + 2, argv + argc + 1, argv + i + 1); // with the null at the end
        --argc;
        return;
    }
}
#endif

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication::setApplicationName(CtConst::APP_BIN_NAME);
    QCoreApplication::setApplicationVersion(CtConst::CT_VERSION);
    const std::string session = has_arg(argc, argv, "--secondary_session", "-S") ? "_2" : "";

    // between an AI agent and the running program: the standard output carries the MCP protocol
    if (has_arg(argc, argv, "--mcp-stdio")) {
        const QCoreApplication app{argc, argv};
        return CtAgentServer::run_stdio_relay(session);
    }

#if !defined(_WIN32) && !defined(__APPLE__)
    keep_name_option(argc, argv);
    // exports and the like also work without a screen, e.g. on a server
    if (qEnvironmentVariableIsEmpty("DISPLAY") and qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") and not qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        QStringList args;
        for (int i = 1; i < argc; ++i) args.append(QString::fromLocal8Bit(argv[i]));
        if (CtApp::is_without_window(args)) qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    const bool frameFromDesktop = is_frame_missing();
    if (frameFromDesktop) qputenv("QT_QPA_PLATFORM", "xcb;wayland");
#endif

    QApplication app{argc, argv};
#if !defined(_WIN32) && !defined(__APPLE__)
    // not for the programs that Morello starts
    if (frameFromDesktop) qunsetenv("QT_QPA_PLATFORM");
#endif
    QGuiApplication::setDesktopFileName(CtConst::APP_ID);
    fs::register_exe_path_detect_if_portable(QCoreApplication::applicationFilePath().toStdString().c_str());
    start_log();
    load_translations(app);

    if (has_arg(argc, argv, "--version", "-V")) return write_reply({0, "Morello " + std::string{CtConst::CT_VERSION} + "\n", ""});
    if (has_arg(argc, argv, "--help", "-h")) return write_reply({0, CtApp::command_line_help(), ""});

    const CtCliRequest request{QApplication::arguments().mid(1), QDir::currentPath()};
    CtSingleInstance singleInstance{session};
    if (const std::optional<CtCliReply> reply = singleInstance.send_to_first(request)) return write_reply(*reply);

#ifdef _WIN32
    (void)fs::alter_TEXMFROOT_env_var();
    (void)fs::alter_PATH_env_var();
#endif
    (void)fs::mkdir_with_parents(fs::get_cherrytree_configdir().string());
    QApplication::setWindowIcon(CtIcons::icon(CtConst::APP_BIN_NAME));

    const bool withoutWindow = CtApp::is_without_window(request.args);
    // an export can take long, and the user may start Morello meanwhile
    if (withoutWindow) singleInstance.release();
    else {
        CtConfig* const pConfig = CtConfig::GetCtConfig();
        if (pConfig->theme.empty()) pConfig->set_dark(CtStyle::is_desktop_dark());
        CtStyle::apply(app);
        CtStyle::set_theme(*pConfig);
    }

    CtApp ctApp{CtConfig::GetCtConfig(), session};
    if (withoutWindow) return write_reply(ctApp.run_command_line(request));

#ifndef _WIN32
    handle_signals(ctApp);
#endif
    ctApp.start();
    singleInstance.listen([&ctApp](const CtCliRequest& other) { return ctApp.run_command_line(other); });
#ifdef __APPLE__
    // The document that the user double-clicked arrives as an event just after the start: wait
    // shortly for it, so that it is shown in the first window
    QElapsedTimer timer;
    timer.start();
    while (request.args.isEmpty() and ctApp.get_windows().empty() and timer.elapsed() < 200) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    if (ctApp.get_windows().empty())
#endif
    {
        const CtCliReply reply = ctApp.run_command_line(request);
        (void)write_reply(reply);
        // killed while a dialog was open: that ended only the loop of the dialog
        if (ctApp.get_windows().empty() or ctApp.is_killed()) return reply.status;
    }
    return QApplication::exec();
}
