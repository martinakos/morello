/*
 * ct_actions_import.cc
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
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_imports.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_node_commands.h"
#include "ct_storage_control.h"
#include "ct_storage_xml.h"
#include "ct_tree_view.h"
#include <QDialog>
#include <QRadioButton>
#include <QVBoxLayout>

// Nothing when it is cancelled, an empty node for the root of the tree
static std::optional<CtTreeIter> select_parent_dialog(CtMainWin* pCtMainWin)
{
    const CtTreeIter current = pCtMainWin->curr_tree_iter();
    if (not current) return CtTreeIter{};
    QDialog dialog{pCtMainWin};
    dialog.setWindowTitle(_("Who is the Parent?"));
    dialog.setMinimumWidth(350);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pRoot = new QRadioButton{_("The Tree Root")};
    auto pSelected = new QRadioButton{_("The Selected Node")};
    pRoot->setChecked(true);
    pLayout->addWidget(pRoot);
    pLayout->addWidget(pSelected);
    if (not CtDialogs::run_ok_cancel(dialog, pLayout)) return std::nullopt;
    if (not pSelected->isChecked()) return CtTreeIter{};
    if (not pCtMainWin->unlock_for_action(current)) return std::nullopt;
    return current;
}

void CtActions::import_nodes_from_ct_file()
{
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirImport;
    args.filter_name = _("Morello File");
    args.filter_pattern = {"*.ctbx", "*.ctb"};
    const std::string filepath = CtDialogs::file_select_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtConfig->pickDirImport = fs::path{filepath}.parent_path().string();
    import_nodes_from_ct_file(fs::path{filepath});
}

void CtActions::import_nodes_from_ct_file(const fs::path& filepath)
{
    try {
        if (not _protected_areas_warn_before_import(filepath)) return;
        const std::optional<CtTreeIter> parentIter = select_parent_dialog(_pCtMainWin);
        if (not parentIter) return;
        _pCtMainWin->get_ct_storage()->add_nodes_from_storage(filepath, *parentIter);
    }
    catch (const std::exception& e) {
        ctlog::error("{}: {}", __FUNCTION__, CtMiscUtil::error_for_log(e.what()));
        CtDialogs::error_dialog(CtString{str::format(_("The file '%s' could not be imported."), filepath.string())} + "\n\n" + CtString{e.what()}, *_pCtMainWin);
    }
}

bool CtActions::_protected_areas_warn_before_import(const fs::path& filepath)
{
    if (not CtStorageControl::why_not_supported(filepath).empty()) return true; // the import says it
    QStringList names;
    for (const CtString& name : _pCtMainWin->get_ct_storage()->get_protected_node_names(filepath)) names << QString{"\t• "} + QString{name};
    if (names.isEmpty()) return true;
    const QString message = QStringList{_("The content of these password protected areas will be left out of the import:"),
                                        names.join('\n'), _("Continue anyway?")}.join("\n\n");
    return CtDialogs::question_dialog(message, *_pCtMainWin);
}

void CtActions::import_node_from_html_file()
{
    CtHtmlImport importer{_pCtConfig};
    _import_from_file(importer);
}

void CtActions::import_node_from_html_directory()
{
    CtHtmlImport importer{_pCtConfig};
    _import_from_dir(importer);
}

void CtActions::import_node_from_plaintext_file()
{
    CtPlainTextImport importer;
    _import_from_file(importer);
}

void CtActions::import_nodes_from_plaintext_directory()
{
    CtPlainTextImport importer;
    _import_from_dir(importer);
}

void CtActions::import_node_from_md_file()
{
    CtMDImport importer{_pCtConfig};
    _import_from_file(importer);
}

void CtActions::import_nodes_from_md_directory()
{
    CtMDImport importer{_pCtConfig};
    _import_from_dir(importer);
}

void CtActions::_import_from_file(CtImporterInterface& importer)
{
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirImport;
    args.filter_name = importer.file_pattern_name();
    args.filter_pattern = importer.file_patterns();
    const std::string filepath = CtDialogs::file_select_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtConfig->pickDirImport = fs::path{filepath}.parent_path().string();
    _import_path(importer, filepath);
}

void CtActions::_import_from_dir(CtImporterInterface& importer)
{
    const std::string folder = CtDialogs::folder_select_dialog(_pCtMainWin, _pCtConfig->pickDirImport);
    if (folder.empty()) return;
    _pCtConfig->pickDirImport = folder;
    _import_path(importer, folder);
}

// One message about everything, empty when nothing is missing
static CtString what_was_left_out(const CtImporterInterface& importer)
{
    CtString message;
    const auto f_add = [&message](const CtString& title, const std::vector<CtString>& names) {
        if (names.empty()) return;
        constexpr size_t MAX_NAMES{10};
        if (not message.empty()) message += "\n\n";
        message += title + " " + std::to_string(names.size());
        for (size_t i = 0; i < std::min(names.size(), MAX_NAMES); ++i) message += "\n\t• " + names[i];
        if (names.size() > MAX_NAMES) message += "\n\t…";
    };
    f_add(_("Files and folders that could not be read:"), importer.left_out_files);
    f_add(_("Pictures that could not be read:"), importer.left_out_pictures);
    return message;
}

void CtActions::_import_path(CtImporterInterface& importer, const fs::path& path)
{
    CtString reason;
    try {
        const std::unique_ptr<CtImportedNode> pNode = fs::is_directory(path) ? CtImports::traverse_dir(path, &importer) : importer.import_file(path);
        if (pNode) {
            const std::optional<CtTreeIter> parentIter = select_parent_dialog(_pCtMainWin);
            if (not parentIter) return;
            import_nodes(*pNode, *parentIter);
            const CtString leftOut = what_was_left_out(importer);
            if (not leftOut.empty()) CtDialogs::warning_dialog(CtString{_("Not everything could be imported.")} + "\n\n" + leftOut, *_pCtMainWin);
            return;
        }
        reason = what_was_left_out(importer);
        if (reason.empty()) reason = _("There is nothing of this kind in it.");
    }
    catch (const std::exception& e) {
        ctlog::error("import exception: {}", e.what());
        reason = e.what();
    }
    CtDialogs::error_dialog(CtString{str::format(_("The file '%s' could not be imported."), path.string())} + "\n\n" + reason, *_pCtMainWin);
}

void CtActions::import_nodes(CtImportedNode& imported, const CtTreeIter& parentIter)
{
    if (not _pCtMainWin->unlock_for_action(parentIter)) return;
    const auto f_for_each = [](CtImportedNode& node, const std::function<void(CtImportedNode&)>& f_apply) {
        std::function<void(CtImportedNode&)> f_node;
        f_node = [&](CtImportedNode& each) {
            f_apply(each);
            for (const auto& pChild : each.children) f_node(*pChild);
        };
        f_node(node);
    };
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    CtDocumentModel* pModel = bridge.getDocumentModel().get();

    // The numbers of the nodes, and the links to them by name
    std::map<CtString, int64_t> nodeIds;
    int64_t nextNodeId = treeStore.node_id_get();
    f_for_each(imported, [&](CtImportedNode& node) {
        node.node_id = nextNodeId++;
        nodeIds[node.node_name] = node.node_id;
    });
    f_for_each(imported, [&](CtImportedNode& node) {
        for (const auto& [name, elements] : node.content_broken_links) {
            const auto it = nodeIds.find(name);
            if (it == nodeIds.end()) continue;
            for (CtXmlElement* pElement : elements) pElement->set_attribute(CtConst::TAG_LINK, "node " + std::to_string(it->second));
        }
    });

    // One step for the undo
    auto compound = std::make_unique<CompoundCommand>("Import " + imported.node_name.raw());
    compound->setDescriptionOfAPart("Import");
    const std::function<void(const CtImportedNode&, int64_t, int)> f_add = [&](const CtImportedNode& node, const int64_t parentId, const int position) {
        CtNodeProps props;
        props.name = node.node_name;
        props.lineWrap = _pCtConfig->newNodeLineWrap;
        props.tsCreation = std::time(nullptr);
        props.tsLastSave = props.tsCreation;
        const CtNodeContent content = node.has_content() ? CtStorageXmlHelper::clip_from_xml(node.xml_content->write_to_string()) : CtNodeContent{};
        compound->addCommand(std::make_unique<AddNodeCommand>(pModel, node.node_id, parentId, position, props, content));
        int childPosition{0};
        for (const auto& pChild : node.children) f_add(*pChild, node.node_id, childPosition++);
    };
    const int64_t parentId = parentIter ? parentIter.get_node_id() : 0;
    int position{0};
    for (CtTreeIter child = parentIter ? parentIter.first_child() : treeStore.get_iter_first(); child; ++child) ++position;
    if (imported.has_content()) f_add(imported, parentId, position);
    else for (const auto& pChild : imported.children) f_add(*pChild, parentId, position++); // the folder itself is no node
    if (compound->isEmpty()) return;
    bridge.pushNodeCommand(std::move(compound));

    treeStore.nodes_sequences_fix(parentIter, true/*process_children*/);
    _pCtMainWin->update_window_save_needed();
}
