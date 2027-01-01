/*
 * ct_imports.h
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

#pragma once

#include "ct_filesystem.h"
#include "ct_string.h"
#include "ct_xml.h"
#include <list>
#include <map>
#include <memory>
#include <vector>

class CtConfig;

// A node made from a file, or from a folder and then it may be without content
struct CtImportedNode
{
    CtImportedNode(fs::path _path, const CtString& _name) : path{std::move(_path)}, node_name{_name} {}

    bool has_content() const { return xml_content->get_root_node(); }
    void copy_content(const CtImportedNode& other) {
        xml_content = other.xml_content;
        content_broken_links = other.content_broken_links;
    }

    fs::path                       path;
    CtString                       node_name;
    int64_t                        node_id{-1};  // generated at the end
    std::shared_ptr<CtXmlDocument> xml_content{std::make_shared<CtXmlDocument>()};
    // Links to a node by its name, which has a number only at the end
    std::map<CtString, std::vector<CtXmlElement*>> content_broken_links;
    std::list<std::unique_ptr<CtImportedNode>>     children;
};

class CtImporterInterface
{
public:
    virtual ~CtImporterInterface() = default;
    // Null when the file is of another kind. Throws CtError when it cannot be read
    virtual std::unique_ptr<CtImportedNode> import_file(const fs::path& file) = 0;
    virtual CtString                        file_pattern_name() const = 0;
    virtual std::vector<CtString>           file_patterns() const = 0;

    // What could not be read: files and folders of traverse_dir, and the pictures of the files
    std::vector<CtString> left_out_files, left_out_pictures;
protected:
    void _add_left_out_pictures(const fs::path& file, const std::vector<std::string>& pictures);
};

namespace CtImports {

// The files of a folder and of the ones inside it. Null when there is nothing to import
std::unique_ptr<CtImportedNode> traverse_dir(const fs::path& dir, CtImporterInterface* importer);

} // namespace CtImports

class CtHtmlImport : public CtImporterInterface
{
public:
    explicit CtHtmlImport(CtConfig* config) : _config{config} {}
    std::unique_ptr<CtImportedNode> import_file(const fs::path& file) override;
    CtString                        file_pattern_name() const override;
    std::vector<CtString>           file_patterns() const override { return {"*.html", "*.htm"}; }
private:
    CtConfig* const _config;
};

class CtPlainTextImport : public CtImporterInterface
{
public:
    std::unique_ptr<CtImportedNode> import_file(const fs::path& file) override;
    CtString                        file_pattern_name() const override;
    std::vector<CtString>           file_patterns() const override { return {"*"}; }
};

class CtMDImport : public CtImporterInterface
{
public:
    explicit CtMDImport(CtConfig* config) : _config{config} {}
    std::unique_ptr<CtImportedNode> import_file(const fs::path& file) override;
    CtString                        file_pattern_name() const override;
    std::vector<CtString>           file_patterns() const override { return {"*.md", "*.markdown"}; }
private:
    CtConfig* const _config;
};
