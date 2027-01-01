/*
 * ct_actions_export.cc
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
#include "ct_dialogs.h"
#include "ct_export2html.h"
#include "ct_export2pdf.h"
#include "ct_export2txt.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_open.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include <QPageSetupDialog>
#include <QPrinter>
#include <set>

void CtActions::export_print_page_setup()
{
    if (_pCtMainWin->no_gui()) return;
    QPrinter printer{QPrinter::HighResolution};
    printer.setPageLayout(CtPageSetup::load());
    QPageSetupDialog dialog{&printer, _pCtMainWin};
    CtDialogs::fit_dialog_of_qt(dialog);
    if (QDialog::Accepted != dialog.exec()) return;
    if (not CtPageSetup::save(printer.pageLayout())) {
        CtDialogs::error_dialog(str::format(_("Write to %s Failed"), fs::get_cherrytree_print_page_setup_cfg_filepath().string()), *_pCtMainWin);
    }
}

void CtActions::export_print()   { (void)_export_print(false/*save_to_pdf*/, "", false); }
void CtActions::export_to_pdf()  { (void)_export_print(true/*save_to_pdf*/, "", false); }
void CtActions::export_to_html() { (void)_export_to_html("", false); }
void CtActions::export_to_txt()  { (void)_export_to_txt("", false); }

bool CtActions::export_to_pdf_auto(const std::string& dir, const bool overwrite)
{
    (void)fs::mkdir_with_parents(dir);
    return _export_print(true/*save_to_pdf*/, dir, overwrite);
}

bool CtActions::export_to_html_auto(const std::string& dir, const bool overwrite, const bool single_file)
{
    _export_options.single_file = single_file;
    return _export_to_html(dir, overwrite);
}

bool CtActions::export_to_txt_auto(const std::string& dir, const bool overwrite, const bool single_file)
{
    _export_options.single_file = single_file;
    (void)fs::mkdir_with_parents(dir);
    return _export_to_txt(dir, overwrite);
}

bool CtActions::_protected_areas_warn_before_export(const std::optional<int64_t> onlyNodeId/*= std::nullopt*/)
{
    const CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    QStringList lockedNames;
    for (const int64_t nodeId : areas.area_ids()) {
        if (areas.is_unlocked(nodeId) or (onlyNodeId and *onlyNodeId != nodeId)) continue;
        const CtTreeIter iter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
        lockedNames << QString{"\t• "} + QString{iter ? iter.get_node_name() : CtString{std::to_string(nodeId)}};
    }
    if (lockedNames.isEmpty()) return true;
    if (_pCtMainWin->no_gui()) {
        // Nobody can answer a question here
        ctlog::warn("export: {} locked password protected area(s) left out", lockedNames.size());
        return true;
    }
    const QString message = QStringList{_("Some Password Protected Areas are Locked."), _("Their content will be left out of the export:"),
                                        lockedNames.join('\n'), _("Continue anyway?")}.join("\n\n");
    return CtDialogs::question_dialog(message, *_pCtMainWin);
}

bool CtActions::_protected_areas_ask_before_export(const CtExporting export_type, const bool is_morello_file/*= false*/)
{
    const CtProtectedAreas& areas = _pCtMainWin->get_protected_areas();
    const CtTreeIter current = _pCtMainWin->curr_tree_iter();
    std::set<int64_t> areaIds;
    if (CtExporting::ALL_TREE == export_type) {
        if (is_morello_file) return true;
        for (const int64_t areaId : areas.area_ids()) areaIds.insert(areaId);
    }
    else if (current) {
        const bool with_subnodes = CtExporting::CURRENT_NODE_AND_SUBNODES == export_type;
        const int64_t enclosingId = areas.enclosing_area_id(current);
        if (not is_morello_file or not with_subnodes or enclosingId != current.get_node_id()) areaIds.insert(enclosingId);
        if (with_subnodes and not is_morello_file) {
            for (const int64_t nodeId : current.get_children_node_ids()) areaIds.insert(nodeId);
        }
    }
    QStringList names;
    for (const int64_t nodeId : areaIds) {
        if (not areas.is_unlocked(nodeId)) continue; // also a node that is no area
        const CtTreeIter iter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
        if (iter) names << QString{"\t• "} + QString{iter.get_node_name()};
    }
    if (names.isEmpty()) return true;
    const QString message = QStringList{_("These Password Protected Areas are Unlocked. Their content will be in the export:"), names.join('\n'),
                                        _("The exported files will not be encrypted."), _("Continue anyway?")}.join("\n\n");
    return CtDialogs::question_dialog(message, *_pCtMainWin);
}

CtExporting CtActions::_ask_what_to_export(int& start, int& end, bool* pNewNodePage, bool* pIndexInPage, bool* pSingleFile)
{
    start = 0;
    end = -1;
    if (not _is_there_selected_node_or_error()) return CtExporting::NONESAVE;
    const CtExporting ret = CtDialogs::selnode_selnodeandsub_alltree_dialog(*_pCtMainWin, true/*also_selection*/,
        pNewNodePage or pIndexInPage or pSingleFile ? &_export_options.include_node_name : nullptr, pNewNodePage, pIndexInPage, pSingleFile);
    if (CtExporting::SELECTED_TEXT == ret) {
        if (not _is_there_text_selection_or_error()) return CtExporting::NONESAVE;
        CtTextIter iterStart, iterEnd;
        (void)_pCtMainWin->get_text_view().get_buffer()->get_selection_bounds(iterStart, iterEnd);
        start = iterStart.get_offset();
        end = iterEnd.get_offset();
    }
    return ret;
}

fs::path CtActions::_ask_export_filepath(const fs::path& proposed_name, const char* extension, const CtString& filter_name)
{
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirExport;
    args.curr_file_name = proposed_name.string() + extension;
    args.filter_name = filter_name;
    args.filter_pattern = {CtString{"*"} + extension};
    args.extension = extension;
    const fs::path filepath = CtDialogs::file_save_as_dialog(_pCtMainWin, args);
    if (filepath.empty()) return {};
    _pCtConfig->pickDirExport = filepath.parent_path().string();
    return filepath;
}

void CtActions::export_to_ct()
{
    int start{0}, end{-1};
    const CtExporting export_type = _ask_what_to_export(start, end, nullptr, nullptr, nullptr);
    if (CtExporting::NONESAVE == export_type) return;
    // An area is exported with its encryption, also when it is locked, but not the page of its root alone
    const bool one_node = CtExporting::CURRENT_NODE == export_type or CtExporting::SELECTED_TEXT == export_type;
    if (one_node and not _protected_areas_warn_before_export(_pCtMainWin->curr_tree_iter().get_node_id())) return;
    if (not _protected_areas_ask_before_export(export_type, true/*is_morello_file*/)) return;
    const fs::path currDocFilepath = _pCtMainWin->get_ct_storage()->get_file_path();
    const std::string name = CtExporting::ALL_TREE == export_type ? currDocFilepath.filename().stem() :
        CtMiscUtil::get_node_hierarchical_name(_pCtMainWin->curr_tree_iter());
    const std::string filepath = _ask_new_document_path(name + ".ctbx");
    if (filepath.empty()) return;
    CtString error;
    const std::unique_ptr<CtStorageControl> uStorage{CtStorageControl::save_as(_pCtMainWin, filepath, error, export_type, start, end)};
    if (not uStorage) CtDialogs::error_dialog(error, *_pCtMainWin);
}

bool CtActions::_export_print(const bool save_to_pdf, const fs::path& auto_path, const bool auto_overwrite)
{
    if (not _protected_areas_warn_before_export()) return false;
    int start{0}, end{-1};
    const CtExporting export_type = auto_path.empty() ? _ask_what_to_export(start, end, &_export_options.new_node_page, nullptr, nullptr) : CtExporting::ALL_TREE;
    if (CtExporting::NONESAVE == export_type) return false;
    if (not _protected_areas_ask_before_export(export_type)) return false;
    const bool one_node = CtExporting::CURRENT_NODE == export_type or CtExporting::SELECTED_TEXT == export_type;
    const fs::path doc_name = _pCtMainWin->get_ct_storage()->get_file_name();
    fs::path pdf_filepath;
    if (not auto_path.empty()) {
        pdf_filepath = auto_path / (doc_name.string() + ".pdf");
        if (not auto_overwrite and fs::is_regular_file(pdf_filepath)) {
            ctlog::info("{} exists and overwrite is off, export is stopped", pdf_filepath.string());
            return true;
        }
    }
    else if (save_to_pdf) {
        pdf_filepath = _ask_export_filepath(one_node ? fs::path{CtMiscUtil::get_node_hierarchical_name(_pCtMainWin->curr_tree_iter())} : doc_name, ".pdf", _("PDF File"));
        if (pdf_filepath.empty()) return false;
    }
    try {
        CtExport2Pdf export2pdf{_pCtMainWin};
        if (one_node) export2pdf.node_export_print(pdf_filepath, _pCtMainWin->curr_tree_iter(), _export_options, start, end);
        else if (CtExporting::CURRENT_NODE_AND_SUBNODES == export_type) export2pdf.node_and_subnodes_export_print(pdf_filepath, _pCtMainWin->curr_tree_iter(), _export_options);
        else export2pdf.tree_export_print(pdf_filepath, _export_options);
    }
    catch (const CtExportStopped&) {
        return false;
    }
    catch (const std::exception& e) {
        CtDialogs::error_dialog(e.what(), *_pCtMainWin);
        return false;
    }
    return true;
}

bool CtActions::_export_to_html(const fs::path& auto_path, const bool auto_overwrite)
{
    if (not _protected_areas_warn_before_export()) return false;
    int start{0}, end{-1};
    const CtExporting export_type = auto_path.empty() ? _ask_what_to_export(start, end, nullptr, &_export_options.index_in_page, &_export_options.single_file) : CtExporting::ALL_TREE;
    if (CtExporting::NONESAVE == export_type) return false;
    if (not _protected_areas_ask_before_export(export_type)) return false;
    const bool all_tree = CtExporting::ALL_TREE == export_type;
    const std::string name = all_tree ? _pCtMainWin->get_ct_storage()->get_file_name().string() : CtMiscUtil::get_node_hierarchical_name(_pCtMainWin->curr_tree_iter());
    fs::path html_path = auto_path / (CtMiscUtil::clean_from_chars_not_for_filename(name) + "_HTML");
    if (auto_path.empty()) {
        // An export is always several files, in a folder of their own
        CtDialogs::CtFileSelectArgs args{};
        args.curr_folder = fs::is_directory(_pCtConfig->pickDirExport) ? _pCtConfig->pickDirExport : fs::get_home_dir();
        args.curr_file_name = fs::prepare_export_folder(args.curr_folder, html_path, false/*overwrite_existing*/);
        args.overwrite_confirmation = false; // a folder that is there stays as it is
        args.title = _("Export To HTML");
        html_path = CtDialogs::file_save_as_dialog(_pCtMainWin, args);
        if (html_path.empty()) return false;
        _pCtConfig->pickDirExport = html_path.parent_path().string();
    }
    try {
        CtExport2Html export2html{_pCtMainWin};
        html_path = export2html.prepare_html_folder(html_path.parent_path(), html_path.filename(), auto_overwrite);
        export2html.show_progress(all_tree ? _pCtMainWin->get_tree_store().nodes_count() :
            CtExporting::CURRENT_NODE_AND_SUBNODES == export_type ? 1u + _pCtMainWin->curr_tree_iter().get_children_node_ids().size() : 1u);
        if (not all_tree and CtExporting::CURRENT_NODE_AND_SUBNODES != export_type) {
            export2html.node_export_to_html(_pCtMainWin->curr_tree_iter(), _export_options, "", start, end);
        }
        else if (_export_options.single_file) export2html.nodes_all_export_to_single_html(all_tree, _export_options);
        else export2html.nodes_all_export_to_multiple_html(all_tree, _export_options);
    }
    catch (const CtExportStopped&) {
        (void)fs::remove_all(html_path); // it was made for this export, and has only a part of the pages
        return false;
    }
    catch (const std::exception& e) {
        CtDialogs::error_dialog(e.what(), *_pCtMainWin);
        return false;
    }
    if (auto_path.empty() and not _pCtMainWin->no_gui()) (void)CtOpen::path(html_path);
    return true;
}

bool CtActions::_export_to_txt(const fs::path& auto_path, const bool auto_overwrite)
{
    if (not _protected_areas_warn_before_export()) return false;
    int start{0}, end{-1};
    if (not auto_path.empty()) _export_options.include_node_name = true;
    const CtExporting export_type = auto_path.empty() ? _ask_what_to_export(start, end, nullptr, nullptr, &_export_options.single_file) : CtExporting::ALL_TREE;
    if (CtExporting::NONESAVE == export_type) return false;
    if (not _protected_areas_ask_before_export(export_type)) return false;
    const bool all_tree = CtExporting::ALL_TREE == export_type;
    const bool one_node = not all_tree and CtExporting::CURRENT_NODE_AND_SUBNODES != export_type;
    const fs::path doc_name = _pCtMainWin->get_ct_storage()->get_file_name();
    try {
        CtExport2Txt export2txt{_pCtMainWin};
        if (one_node or _export_options.single_file) {
            const fs::path name = one_node ? fs::path{CtMiscUtil::get_node_hierarchical_name(_pCtMainWin->curr_tree_iter())} : doc_name;
            const fs::path filepath = auto_path.empty() ? _ask_export_filepath(name, ".txt", _("Plain Text Document")) : auto_path / (name.string() + ".txt");
            if (filepath.empty()) return false;
            if (not auto_path.empty() and not auto_overwrite and fs::is_regular_file(filepath)) {
                ctlog::info("{} exists and overwrite is off, export is stopped", filepath.string());
                return true;
            }
            if (one_node) (void)export2txt.node_export_to_txt(_pCtMainWin->curr_tree_iter(), filepath, _export_options, start, end);
            else export2txt.nodes_all_export_to_txt(all_tree, "", filepath, _export_options);
            return true;
        }
        const fs::path dir = auto_path.empty() ? fs::path{CtDialogs::folder_select_dialog(_pCtMainWin, _pCtConfig->pickDirExport)} : auto_path;
        if (dir.empty()) return false;
        const std::string name = all_tree ? doc_name.string() : CtMiscUtil::get_node_hierarchical_name(_pCtMainWin->curr_tree_iter());
        const fs::path export_dir = dir / fs::prepare_export_folder(dir, CtMiscUtil::clean_from_chars_not_for_filename(name) + "_TXT", auto_overwrite);
        if (not fs::mkdir_with_parents(export_dir.string())) throw std::runtime_error(str::format(_("Write to %s Failed"), export_dir.string()));
        export2txt.nodes_all_export_to_txt(all_tree, export_dir, "", _export_options);
    }
    catch (const std::exception& e) {
        CtDialogs::error_dialog(e.what(), *_pCtMainWin);
        return false;
    }
    return true;
}
