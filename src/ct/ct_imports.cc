/*
 * ct_imports.cc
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

#include "ct_imports.h"
#include "ct_i18n.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_parser.h"
#include <QFileInfo>
#include <functional>
#include <vector>

// parent_dirs: the real paths of the folders that this one is inside of
static std::unique_ptr<CtImportedNode> traverse_dir_in(const fs::path& dir, CtImporterInterface* importer, std::vector<QString>& parent_dirs)
{
    // A link to one of them would never end
    const QString real_path = QFileInfo{QString::fromStdString(dir.string())}.canonicalFilePath();
    if (vec::exists(parent_dirs, real_path)) return nullptr;
    parent_dirs.push_back(real_path);

    auto dir_node = std::make_unique<CtImportedNode>(dir, dir.filename().string());
    for (const auto& dir_item: fs::get_dir_entries(dir))
    {
        if (fs::is_directory(dir_item))
        {
            if (auto node = traverse_dir_in(dir_item, importer, parent_dirs))
                dir_node->children.emplace_back(std::move(node));
        }
        else if (auto node = importer->import_file(dir_item))
            dir_node->children.emplace_back(std::move(node));
    }

    parent_dirs.pop_back();

    // skip empty dirs
    if (dir_node->children.empty())
        return nullptr;

    // not the best place but
    // two cases:
    // 1. children with the same names, one with content and other as dir, join them
    // 2. dir contains  note with the same name, join them (from keepnote)

    std::function<void(std::unique_ptr<CtImportedNode>&)> join_subdir_subnote;
    join_subdir_subnote = [&](std::unique_ptr<CtImportedNode>& node) {
        for (auto iter1 = node->children.begin(); iter1 != node->children.end(); ++iter1)
        {
            if ((*iter1)->has_content() && (*iter1)->children.empty()) // node with content
            {
                for (auto iter2 = node->children.begin(); iter2 != node->children.end(); ++iter2)
                {
                    if (!(*iter2)->has_content()) // dir node
                    {
                        if (iter1->get() == iter2->get()) continue; // same node?
                        if ((*iter1)->node_name == (*iter2)->node_name)
                        {
                            std::swap((*iter1)->children, (*iter2)->children);
                            node->children.erase(iter2);
                            break;
                        }
                    }
                }
            }
        }
        for (auto& child: node->children)
            join_subdir_subnote(child);
    };

    std::function<void(std::unique_ptr<CtImportedNode>&)> join_parent_dir_subnote;
    join_parent_dir_subnote = [&](std::unique_ptr<CtImportedNode>& node) {
        if (!node->has_content())
        {
            for (auto iter = node->children.begin(); iter != node->children.end(); ++iter)
            {
                if ((*iter)->has_content() && (*iter)->children.empty() && node->node_name == (*iter)->node_name)
                {
                    node->copy_content(**iter);
                    node->children.erase(iter);
                    break;
                }
            }
        }
        for (auto& child: node->children)
            join_parent_dir_subnote(child);
    };

    join_subdir_subnote(dir_node);
    join_parent_dir_subnote(dir_node);

    return dir_node;
}

std::unique_ptr<CtImportedNode> CtImports::traverse_dir(const fs::path& dir, CtImporterInterface* importer)
{
    std::vector<QString> parent_dirs;
    return traverse_dir_in(dir, importer, parent_dirs);
}

CtString CtHtmlImport::file_pattern_name() const { return _("HTML Document"); }
CtString CtPlainTextImport::file_pattern_name() const { return _("Plain Text Document"); }
CtString CtMDImport::file_pattern_name() const { return _("Markdown Document"); }

std::unique_ptr<CtImportedNode> CtHtmlImport::import_file(const fs::path& file)
{
    const std::string extension = CtString{file.extension()}.lowercase();
    if (extension != ".html" and extension != ".htm") return nullptr;
    auto node = std::make_unique<CtImportedNode>(file, file.stem());
    CtHtml2Xml html2xml{_config};
    html2xml.set_local_dir(file.parent_path().string());
    html2xml.set_outter_xml_doc(node->xml_content.get());
    html2xml.feed(fs::file_get_contents(file.string()));
    return node;
}

std::unique_ptr<CtImportedNode> CtPlainTextImport::import_file(const fs::path& file)
{
    if (not CtMiscUtil::mime_type_contains(file.string(), "text/")) return nullptr;
    CtString text;
    if (not CtStrUtil::file_any_encoding_to_utf8(file.string(), text)) return nullptr;
    auto node = std::make_unique<CtImportedNode>(file, file.stem());
    node->xml_content->create_root_node("root")->add_child("slot")->add_child("rich_text")->add_child_text(str::sanitize_bad_symbols(text));
    return node;
}

std::unique_ptr<CtImportedNode> CtMDImport::import_file(const fs::path& file)
{
    const std::string extension = CtString{file.extension()}.lowercase();
    if (extension != ".md" and extension != ".markdown") return nullptr;
    CtMDParser parser{_config};
    parser.feed(fs::file_get_contents(file.string()));
    if (not parser.last_error().empty()) ctlog::error("{}: {}", file.string(), parser.last_error());
    auto node = std::make_unique<CtImportedNode>(file, file.stem());
    node->xml_content = parser.doc().document();
    node->content_broken_links = parser.doc().broken_links();
    return node;
}
