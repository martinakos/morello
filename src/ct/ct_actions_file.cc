/*
 * ct_actions_file.cc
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

#include "ct_actions.h"
#include "ct_agent_server.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_json.h"
#include "ct_misc_utils.h"
#include "ct_pref_dlg.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"
#include "ct_menu.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QPointer>

namespace {

// What a file chooser shows
CtDialogs::CtFileSelectArgs document_select_args(const fs::path& folder)
{
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = folder;
    args.filter_name = _("Morello File");
    args.filter_pattern = {"*.ctbx", "*.ctb"};
    return args;
}

} // namespace

// The one that is open. The windows have the same preferences
static QPointer<CtPrefDlg> pPreferences;

void CtActions::dialog_preferences()
{
    if (CtDialogs::get_no_gui()) return;
    if (not pPreferences) {
        pPreferences = new CtPrefDlg{_pCtMainWin};
        pPreferences->setAttribute(Qt::WA_DeleteOnClose);
        QObject::connect(pPreferences, &QDialog::finished, _pCtMainWin, [this]() {
            _pCtMainWin->config_update_data_from_curr_status();
            (void)_pCtConfig->write_to_file();
        });
    }
    pPreferences->show();
    pPreferences->raise();
    pPreferences->activateWindow();
}

static CtDialogs::CtFileSelectArgs preferences_select_args()
{
    CtDialogs::CtFileSelectArgs args{};
    args.filter_name = _("Preferences File");
    args.filter_pattern = {"*.cfg"};
    return args;
}

void CtActions::preferences_import()
{
    const std::string filepath = CtDialogs::file_select_dialog(_pCtMainWin, preferences_select_args());
    if (filepath.empty()) return;
    CtConfig imported{filepath};
    if (not imported.getInitLoadFromFileOk()) {
        CtDialogs::error_dialog(str::format(_("Error Parsing the File '%s'"), filepath), *_pCtMainWin);
        return;
    }
    if (pPreferences) pPreferences->close(); // it shows the ones of before
    _pCtConfig->import_preferences(imported);
    _pCtMainWin->apply_for_each_window([](CtMainWin* pWin) { pWin->preferences_changed(); });
}

void CtActions::preferences_export()
{
    CtDialogs::CtFileSelectArgs args = preferences_select_args();
    args.curr_file_name = "config_" + str::time_format("%Y.%m.%d_%H.%M.%S", std::time(nullptr)).raw() + ".cfg";
    const std::string filepath = CtDialogs::file_save_as_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtMainWin->config_update_data_from_curr_status();
    if (not _pCtConfig->write_to_file(filepath)) {
        CtDialogs::error_dialog(str::format(_("Cannot write the file '%s'"), filepath), *_pCtMainWin);
    }
}

void CtActions::_file_save(const bool need_vacuum)
{
    if (not _is_there_document_or_error()) return;
    if (_pCtMainWin->get_ct_storage()->get_file_path().empty()) file_save_as();
    else {
        (void)_pCtMainWin->file_save(need_vacuum);
        // also when an autosave has written it before
        if (not _pCtMainWin->get_file_save_needed()) _pCtMainWin->offer_to_delete_backups();
    }
}

void CtActions::file_new()
{
    _pCtMainWin->signal_app_new_instance().emit();
}

std::string CtActions::_ask_new_document_path(const fs::path& proposed_name)
{
    const fs::path currDocFilepath = _pCtMainWin->get_ct_storage()->get_file_path();
    CtDialogs::CtFileSelectArgs args = document_select_args(currDocFilepath.empty() ? fs::path{} : currDocFilepath.parent_path());
    args.filter_pattern = {"*.ctbx"};
    args.overwrite_confirmation = false; // asked here, once the extension is there
    args.curr_file_name = proposed_name;
    while (true) {
        std::string filepath = CtDialogs::file_save_as_dialog(_pCtMainWin, args);
        if (filepath.empty()) return {};
        CtMiscUtil::filepath_extension_fix(CtDocType::SQLite, CtDocEncrypt::False, filepath);
        bool is_in_use{currDocFilepath == filepath};
        // also the document of another window, and through another path
        _pCtMainWin->apply_for_each_window([&](CtMainWin* pWin) {
            if (fs::is_same_file(filepath, pWin->get_ct_storage()->get_file_path())) is_in_use = true;
        });
        if (is_in_use) {
            CtDialogs::warning_dialog(_("The file/folder in use cannot be overwritten!\nPlease use a different name or location."), *_pCtMainWin);
            continue;
        }
        if (fs::is_directory(filepath)) {
            CtDialogs::warning_dialog(str::format(_("'%s' is a Folder"), filepath), *_pCtMainWin);
            continue;
        }
        if (not fs::exists(filepath) or
            CtDialogs::replace_file_dialog(filepath, *_pCtMainWin))
        {
            return filepath;
        }
    }
}

void CtActions::file_save_as()
{
    if (not _is_there_document_or_error()) return;
    const fs::path currDocFilepath = _pCtMainWin->get_ct_storage()->get_file_path();
    const std::string filepath = _ask_new_document_path(currDocFilepath.empty() ? fs::path{} : fs::path{currDocFilepath.filename().stem() + ".ctbx"});
    if (not filepath.empty()) (void)_pCtMainWin->file_save_as(filepath);
}

void CtActions::file_open()
{
    const std::string filepath = CtDialogs::file_select_dialog(_pCtMainWin, document_select_args(_pCtMainWin->get_ct_storage()->get_file_dir()));
    if (not filepath.empty()) (void)_pCtMainWin->file_open(filepath, ""/*node*/, ""/*anchor*/);
}

void CtActions::quit_or_hide_window()
{
    (void)_pCtMainWin->close();
}

void CtActions::find_node_in_tree(const CtString& text)
{
    if (not _is_tree_not_empty_or_error()) return;
    if (not _pCtConfig->treeVisible) toggle_show_hide_tree();
    _pCtMainWin->get_tree_panel().start_find(text);
}

void CtActions::command_palette()
{
    std::string commandId;
    {
        CT_ONE_ACTION_AT_A_TIME();
        commandId = CtDialogs::dialog_palette(_pCtMainWin);
    }
    if (const CtMenuAction* pAction = _pCtMainWin->get_ct_menu().find_action(commandId)) pAction->run_action();
}

void CtActions::toggle_agent_access()
{
    CtAgentServer* const pAgentServer = _pCtMainWin->get_agent_server();
    if (not pAgentServer) return;
    if (pAgentServer->is_running()) {
        pAgentServer->stop();
        _pCtConfig->agentAccessEnabled = false;
        _pCtMainWin->get_status_bar().update_status(_("AI Agent Access Denied"));
        return;
    }
    std::string error;
    if (not pAgentServer->start(error)) {
        CtDialogs::error_dialog(error, *_pCtMainWin);
        return;
    }
    _pCtConfig->agentAccessEnabled = true;
    _pCtMainWin->get_status_bar().update_status(_("AI Agent Access Allowed"));
    // the JSON entry of the server, for the agents configured by a file
    const std::string entry = "\"morello\": " + CtJson{{"command", CtAgentServer::relay_exe_path()},
                                                       {"args", CtJson::array({"--mcp-stdio"})}}.dump();
    CtDialogs::info_dialog_with_copy(CtString{_("AI agents can now read and change the open document.")} + "\n\n" +
                                         _("To connect an agent, do this once:"),
                                     {{_("Claude Code, in a terminal:"), CtAgentServer::add_command("claude")},
                                      {_("Codex CLI, in a terminal:"), CtAgentServer::add_command("codex")},
                                      {_("Gemini CLI, in ~/.gemini/settings.json under \"mcpServers\":"), entry},
                                      {_("GitHub Copilot, in ~/.copilot/mcp-config.json under \"mcpServers\":"), entry}},
                                     _("Deletions by an agent ask you first, and every change an agent makes can be undone with Undo."),
                                     *_pCtMainWin);
}
