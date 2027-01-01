/*
 * ct_app.cc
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


#include "ct_app.h"
#include "ct_actions.h"
#include "ct_agent_server.h"
#include "ct_config.h"
#include "ct_const.h"
#include "ct_dialogs.h"
#include "ct_filesystem.h"
#include "ct_i18n.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_status_bar.h"
#include "ct_misc_utils.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include "ct_text_view.h"
#include "ct_timeline_panel.h"
#include "ct_tree_view.h"
#include "ct_widgets.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QSessionManager>
#include <QTabletEvent>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <set>

namespace {

const int CLI_OK{0};
const int CLI_FAILED{1};
const int CLI_WRONG_USE{2};

void add_options(QCommandLineParser& parser)
{
    parser.addOptions({
        {{"h", "help"},               _("Show this help")},
        {{"V", "version"},            _("Print Morello version")},
        {{"i", "node-id"},            _("Numeric node ID to select"), "id"},
        {"duplicate",                 _("Duplicate the selected node")},
        {"name",                      _("Name of duplicated node (optional)"), "name"},
        {{"n", "node"},               _("Node name to select"), "name"},
        {{"a", "anchor"},             _("Anchor name to scroll to in node"), "name"},
        {{"x", "export_to_html_dir"}, _("Export to HTML at specified directory path"), "folder"},
        {{"t", "export_to_txt_dir"},  _("Export to Text at specified directory path"), "folder"},
        {{"p", "export_to_pdf_dir"},  _("Export to PDF at specified directory path"), "folder"},
        {{"w", "export_overwrite"},   _("Overwrite if export path already exists")},
        {{"s", "export_single_file"}, _("Export to a single file (for HTML or TXT)")},
        {{"N", "new_window"},         _("Create a new window")},
        {{"S", "secondary_session"},  _("Run in secondary session, independent from main session")},
        {"mcp-stdio",                 _("Connect an AI agent with the running Morello")},
    });
    parser.addPositionalArgument("documents", _("The documents to open"), "[documents...]");
}

bool is_export(const QCommandLineParser& parser)
{
    return parser.isSet("export_to_html_dir") or parser.isSet("export_to_txt_dir") or parser.isSet("export_to_pdf_dir");
}

// Selects the node, by number or by name, once the window has been shown
void queue_focus_node(CtMainWin* pWin, const std::string& nodeName, const std::string& anchor, const int64_t nodeId = 0)
{
    if (nodeName.empty() and nodeId <= 0) return;
    QTimer::singleShot(0, pWin, [pWin, nodeName, anchor, nodeId]() {
        const CtTreeIter node = nodeId > 0 ? pWin->get_tree_store().get_node_from_node_id(nodeId)
                                           : pWin->get_tree_store().get_node_from_node_name(nodeName);
        if (not node) {
            ctlog::warn("No node {} found", nodeId > 0 ? std::to_string(nodeId) : nodeName);
            return;
        }
        pWin->get_tree_view().set_cursor_safe(node);
        pWin->get_text_view().setFocus();
        if (not anchor.empty()) pWin->get_ct_actions()->current_node_scroll_to_anchor(anchor);
    });
}

} // namespace

CtApp::CtApp(CtConfig* pCtConfig, const std::string& session/*= ""*/, QObject* pParent/*= nullptr*/)
 : QObject{pParent}
 , _pCtConfig{pCtConfig}
 , _uCtTmp{std::make_unique<CtTmp>()}
 , _pTagTable{CtTextTagTable::create(pCtConfig)}
 , _uAgentServer{std::make_unique<CtAgentServer>([this]() { return active_window(); }, session)}
{
    qApp->installEventFilter(this);
    // The end of the session. A question could stay without an answer until the system kills the program
    connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager&) { save_unsaved(); }, Qt::DirectConnection);
}

CtApp::~CtApp()
{
    // before the windows go
    _uAgentServer->stop();
    while (not _windows.empty()) remove_window(_windows.back());
}

void CtApp::start()
{
    if (not _pCtConfig->agentAccessEnabled) return;
    std::string error;
    if (not _uAgentServer->start(error)) ctlog::warn("AI agent access not available: {}", error);
}

CtMainWin* CtApp::create_window(const bool no_gui)
{
    auto pWin = new CtMainWin{no_gui, _pCtConfig, _uCtTmp.get(), _pTagTable};
    _windows.push_back(pWin);
    if (not no_gui) pWin->set_agent_server(_uAgentServer.get());
    pWin->signal_app_new_instance().connect([this]() { _show_window(create_window()); });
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
        QMetaObject::invokeMethod(this, [this, pWin]() { _remove_closed_window(pWin); }, Qt::QueuedConnection);
    });
    return pWin;
}

void CtApp::_remove_closed_window(CtMainWin* pWin)
{
    if (std::find(_windows.begin(), _windows.end(), pWin) == _windows.end()) return;
    // A long search handles the events, and this one may be one of them: the search uses the window until it returns
    if (pWin->get_ct_actions()->find_state().isRunning) QTimer::singleShot(20, this, [this, pWin]() { _remove_closed_window(pWin); });
    else remove_window(pWin);
}

void CtApp::remove_window(CtMainWin* pWin)
{
    const auto it = std::find(_windows.begin(), _windows.end(), pWin);
    if (it == _windows.end()) return;
    _windows.erase(it);
    if (_pWinToCopyFrom == pWin) _pWinToCopyFrom = nullptr;
    if (_pActiveWindow == pWin) _pActiveWindow = nullptr;
    delete pWin;
}

CtMainWin* CtApp::get_window_by_path(const std::string& filepath) const
{
    for (CtMainWin* pWin : _windows) {
        const fs::path document = pWin->get_ct_storage()->get_file_path();
        if (fs::path{filepath} == document or fs::is_same_file(filepath, document)) return pWin;
    }
    return nullptr;
}

CtMainWin* CtApp::active_window() const
{
    if (_pActiveWindow) return _pActiveWindow;
    for (auto it = _windows.rbegin(); it != _windows.rend(); ++it) {
        if (not (*it)->no_gui()) return *it;
    }
    return nullptr;
}

void CtApp::_show_window(CtMainWin* pWin)
{
    if (pWin->isMinimized()) pWin->setWindowState(pWin->windowState() & ~Qt::WindowMinimized);
    pWin->show();
    pWin->raise();
    pWin->activateWindow();
}

void CtApp::open(const std::vector<std::string>& filepaths, const std::string& node, const std::string& anchor)
{
    const bool isStart = _windows.empty();
    for (const std::string& filepath : filepaths) {
        const std::string fullPath = fs::exists(filepath) ? fs::canonical(filepath).string() : filepath;
        CtMainWin* pWin = get_window_by_path(fullPath);
        if (pWin) {
            queue_focus_node(pWin, node, anchor);
        }
        else {
            pWin = create_window();
            pWin->show();
            if (not pWin->file_open(fullPath, node, anchor)) ctlog::warn("Couldn't open file: {}", fullPath);
        }
        _show_window(pWin);
    }
    if (not filepaths.empty()) {
        if (isStart) _tell_of_rescued(active_window());
        return;
    }
    if (CtMainWin* pWin = active_window()) {
        _show_window(pWin);
        queue_focus_node(pWin, node, anchor);
        return;
    }
    CtMainWin* pWin = create_window();
    pWin->show();
    if (not _pCtConfig->reloadDocLast or _pCtConfig->recentDocsFilepaths.empty()) {
        _tell_of_rescued(pWin);
        return;
    }
    std::string opened;
    const fs::path lastDoc = _pCtConfig->recentDocsFilepaths.front();
    if (fs::exists(lastDoc)) {
        if (not pWin->file_open(lastDoc, node, anchor)) ctlog::warn("Couldn't open file: {}", lastDoc.string());
        else opened = lastDoc.string();
    }
    else {
        ctlog::info("Last doc not found: {}", lastDoc.string());
        _pCtConfig->recentDocsFilepaths.move_or_push_back(lastDoc);
    }
    _tell_of_rescued(pWin, opened);
}

// At the start, after which the user gets one message: about the copy that is open as the last document, each time, and about
// the other copies of the last session, one time
void CtApp::_tell_of_rescued(CtMainWin* pWin, const std::string& opened/*= ""*/)
{
    // the start does not wait for the answer
    QTimer::singleShot(0, pWin, [this, pWin, opened]() {
        CtString text;
        if (const auto original = opened.empty() ? std::nullopt : _pCtConfig->get_original_of_rescued(opened)) {
            if (original->empty()) {
                text = str::format(_("When you logged out or shut down the computer, this document had never been saved. Morello saved it in a file, which is open now:\n\n%s\n\nUse \"Save As\" to give it a name and a place."), fs::to_show(opened));
            }
            else {
                text = str::format(_("When you logged out or shut down the computer, your last changes were not saved in the document. Morello saved them in a copy, which is open now:\n\n%s\n\nThe original file does not have these changes:\n\n%s\n\nUse \"Save As\" to give the copy a name and a place."),
                                   fs::to_show(opened), fs::to_show(*original));
            }
        }
        const std::set<std::string> untold = _pCtConfig->rescuedUntold;
        std::string others;
        for (const std::string& filepath : untold) {
            if (fs::exists(filepath) and not get_window_by_path(filepath)) others += (others.empty() ? "" : "\n") + fs::to_show(filepath);
        }
        if (not others.empty()) {
            if (not text.empty()) text += "\n\n";
            text += str::format(_("Morello saved changes in these files when you logged out or shut down the computer. They are not open now:\n\n%s\n\nOpen them to see the changes. This message names them only once."), others);
        }
        if (not text.empty()) CtDialogs::info_dialog(text, *pWin);
        for (const std::string& filepath : untold) _pCtConfig->rescuedUntold.erase(filepath);
    });
}

void CtApp::save_unsaved()
{
    for (CtMainWin* pWin : _windows) pWin->file_save_without_questions();
    if (CtMainWin* pWin = active_window()) pWin->config_update_data_from_curr_status();
    _write_config();
}

void CtApp::kill()
{
    _isKilled = true;
    _uAgentServer->stop();
    save_unsaved();
    for (CtMainWin* pWin : _windows) {
        pWin->force_exit() = true;
        pWin->get_status_bar().set_progress_stop(true); // of a print that goes on
    }
    QCoreApplication::exit(0);
}

void CtApp::_write_config()
{
    // The next start opens the first one
    const auto f_first = [this](const CtMainWin* pWin) {
        if (not pWin->rescued_as().empty()) _pCtConfig->recentDocsFilepaths.move_or_push_front(pWin->rescued_as());
    };
    for (const CtMainWin* pWin : _windows) f_first(pWin);
    if (const CtMainWin* pWin = active_window()) f_first(pWin);
    (void)_pCtConfig->write_to_file();
    _pCtConfig->move_from_tmp();
}

// What the user does with the keyboard, an input method, the mouse, a pen or a finger. To move the mouse alone is nothing
static bool is_activity(const QEvent* pEvent)
{
    switch (pEvent->type()) {
        case QEvent::KeyPress: case QEvent::ShortcutOverride: case QEvent::InputMethod: case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick: case QEvent::Wheel: case QEvent::TabletPress: case QEvent::TabletRelease: case QEvent::TouchBegin:
        case QEvent::TouchUpdate: case QEvent::TouchEnd: case QEvent::Drop: return true;
        case QEvent::MouseMove: return Qt::NoButton != static_cast<const QMouseEvent*>(pEvent)->buttons();
        case QEvent::TabletMove: return Qt::NoButton != static_cast<const QTabletEvent*>(pEvent)->buttons();
        default: return false;
    }
}

bool CtApp::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (QEvent::WindowActivate == pEvent->type()) {
        const auto it = std::find(_windows.begin(), _windows.end(), pObject);
        if (it != _windows.end()) _pActiveWindow = *it;
    }
    else if (is_activity(pEvent)) {
        // The windows that a document has opened belong to it
        for (auto pWidget = qobject_cast<QWidget*>(pObject); pWidget; pWidget = pWidget->window()->parentWidget()) {
            const auto it = std::find(_windows.begin(), _windows.end(), pWidget->window());
            if (it == _windows.end()) continue;
            (*it)->user_activity();
            break;
        }
    }
    else if (QEvent::FileOpen == pEvent->type()) {
        // macOS: a document was double-clicked in the Finder
        const QString filepath = static_cast<QFileOpenEvent*>(pEvent)->file();
        if (not filepath.isEmpty()) {
            open({filepath.toStdString()});
            return true;
        }
    }
    return QObject::eventFilter(pObject, pEvent);
}

// ---- The command line

/*static*/bool CtApp::is_without_window(const QStringList& args)
{
    QCommandLineParser parser;
    add_options(parser);
    // the parser wants the name of the program first
    if (not parser.parse(QStringList{CtConst::APP_BIN_NAME} + args)) return true;
    return parser.isSet("help") or parser.isSet("version") or parser.isSet("duplicate") or is_export(parser);
}

/*static*/std::string CtApp::command_line_help()
{
    QCommandLineParser parser;
    add_options(parser);
    return parser.helpText().toStdString();
}

CtCliReply CtApp::run_command_line(const CtCliRequest& request)
{
    const auto f_wrong = [](const std::string& error) { return CtCliReply{CLI_WRONG_USE, "", error + "\n"}; };
    // A window without a user interface switches the dialogs off: the windows that are open need them again
    const auto on_scope_exit = scope_guard([no_gui = CtDialogs::get_no_gui()](void*) { CtDialogs::set_no_gui(no_gui); });

    QCommandLineParser parser;
    add_options(parser);
    if (not parser.parse(QStringList{CtConst::APP_BIN_NAME} + request.args)) return f_wrong(parser.errorText().toStdString());

    const bool duplicate = parser.isSet("duplicate");
    const bool hasNodeId = parser.isSet("node-id");
    if (duplicate and not hasNodeId) return f_wrong("--duplicate requires --node-id");
    if (parser.isSet("name") and not duplicate) return f_wrong("--name requires --duplicate");
    if (hasNodeId and parser.isSet("node")) return f_wrong("Use either --node or --node-id, not both");
    if (hasNodeId and is_export(parser)) return f_wrong("--node-id cannot be combined with export options");
    int64_t nodeId{0};
    if (hasNodeId) {
        bool ok{false};
        nodeId = parser.value("node-id").toLongLong(&ok);
        if (not ok or nodeId <= 0) return f_wrong("--node-id requires a positive numeric node ID");
    }

    // the paths are those of the folder where the command was written
    const QDir folder{request.folder};
    std::vector<std::string> filepaths;
    for (const QString& arg : parser.positionalArguments()) {
        filepaths.push_back(folder.absoluteFilePath(arg.startsWith("file:") ? QUrl{arg}.toLocalFile() : arg).toStdString());
    }

    if (duplicate) {
        const CtString newName = parser.value("name");
        if (parser.isSet("name")) {
            if (newName.empty()) return f_wrong("The new node name must not be empty");
            if (parser.value("name").contains('\n') or parser.value("name").contains('\r')) return f_wrong("The new node name must not contain newlines");
        }
        if (1u != filepaths.size()) return f_wrong("Specify exactly one document");
        return _cli_duplicate(filepaths.front(), nodeId, parser.isSet("name") ? &newName : nullptr);
    }
    if (is_export(parser)) {
        if (filepaths.empty()) return f_wrong("Specify the document to export");
        return _cli_export(filepaths, folder, parser);
    }
    if (hasNodeId and filepaths.size() > 1u) return f_wrong("--node-id accepts at most one document");

    if (parser.isSet("new_window") and filepaths.empty() and active_window()) {
        _show_window(create_window());
        return {};
    }
    open(filepaths, parser.value("node").toStdString(), parser.value("anchor").toStdString());
    if (hasNodeId) {
        CtMainWin* const pWin = filepaths.empty() ? active_window()
                                                  : fs::exists(filepaths.front()) ? get_window_by_path(fs::canonical(filepaths.front()).string()) : nullptr;
        if (not pWin) return {CLI_FAILED, "", "No document is open for --node-id\n"};
        if (not pWin->get_tree_store().get_node_from_node_id(nodeId)) return {CLI_FAILED, "", "Morello: Source node ID not found\n"};
        queue_focus_node(pWin, "", parser.value("anchor").toStdString(), nodeId);
    }
    return {};
}

CtCliReply CtApp::_cli_duplicate(const std::string& filepath, const int64_t sourceId, const CtString* pNewName)
{
    if (not fs::is_regular_file(filepath)) return {CLI_WRONG_USE, "", "Document not found or path is invalid\n"};
    const std::string path = fs::canonical(filepath).string();
    if (const CtString reason = CtStorageControl::why_not_supported(path); not reason.empty()) {
        return {CLI_WRONG_USE, "", reason.raw() + "\n"};
    }
    CtMainWin* pWin = get_window_by_path(path);
    const bool temporaryWindow = not pWin;
    const auto on_scope_exit = scope_guard([&](void*) { if (temporaryWindow and pWin) remove_window(pWin); });
    if (temporaryWindow) {
        pWin = create_window(true/*no_gui*/);
        if (not pWin->file_open(path, "", "")) return {CLI_FAILED, "", "Could not open the document\n"};
    }
    const auto f_failed = [](const std::string& error) { return CtCliReply{CLI_FAILED, "", "Morello: " + error + "\n"}; };
    pWin->get_timeline_panel()->stop_replay();
    if (pWin->get_file_save_needed()) return f_failed("Document contains unsaved changes; save it before using this command");
    if (not pWin->get_tree_store().get_node_from_node_id(sourceId)) return f_failed("Source node ID not found");
    if (pWin->get_protected_areas().is_locked(sourceId)) return f_failed("The node is a locked protected area");

    const int64_t newId = pWin->get_ct_actions()->node_duplicate_cli(sourceId, pNewName);
    if (newId <= 0) return f_failed("The node could not be duplicated");
    CtString error;
    if (not pWin->get_ct_storage()->save(false/*need_vacuum*/, error)) {
        return f_failed(error.raw() + (temporaryWindow ? "" : " (the open window has the duplicate, not saved)"));
    }
    pWin->update_window_save_not_needed();
    return {CLI_OK, std::to_string(newId) + "\n", ""};
}

CtCliReply CtApp::_cli_export(const std::vector<std::string>& filepaths, const QDir& folder, const QCommandLineParser& parser)
{
    const auto f_dir = [&](const char* option) { return parser.isSet(option) ? folder.absoluteFilePath(parser.value(option)).toStdString() : std::string{}; };
    const std::string txtDir = f_dir("export_to_txt_dir");
    const std::string htmlDir = f_dir("export_to_html_dir");
    const std::string pdfDir = f_dir("export_to_pdf_dir");
    const bool overwrite = parser.isSet("export_overwrite");
    const bool singleFile = parser.isSet("export_single_file");
    CtCliReply reply;
    const auto f_failed = [&](const std::string& error) {
        reply.status = CLI_FAILED;
        reply.err += error + "\n";
    };
    for (const std::string& filepath : filepaths) {
        if (not fs::is_regular_file(filepath)) {
            f_failed("Document not found: " + filepath);
            continue;
        }
        const std::string path = fs::canonical(filepath).string();
        if (const CtString reason = CtStorageControl::why_not_supported(path); not reason.empty()) {
            f_failed(reason.raw());
            continue;
        }
        CtMainWin* const pWin = create_window(true/*no_gui*/);
        const auto on_scope_exit = scope_guard([&](void*) { remove_window(pWin); });
        if (not pWin->file_open(path, "", "")) {
            f_failed("Could not open the document " + path);
            continue;
        }
        CtActions& actions = *pWin->get_ct_actions();
        try {
            if (not txtDir.empty() and not actions.export_to_txt_auto(txtDir, overwrite, singleFile)) f_failed("The export to text failed: " + path);
            if (not htmlDir.empty() and not actions.export_to_html_auto(htmlDir, overwrite, singleFile)) f_failed("The export to HTML failed: " + path);
            if (not pdfDir.empty() and not actions.export_to_pdf_auto(pdfDir, overwrite)) f_failed("The export to PDF failed: " + path);
        }
        catch (const std::exception& e) {
            f_failed(std::string{"The export failed: "} + e.what());
        }
    }
    return reply;
}
