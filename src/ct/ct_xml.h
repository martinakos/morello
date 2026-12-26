/*
 * ct_xml.h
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

#pragma once

#include "ct_string.h"
#include <list>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

class CtXmlElement;
class CtXmlDocument;

class CtXmlError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

class CtXmlAttribute
{
public:
    CtXmlAttribute(const CtString& name, const CtString& value) : _name{name}, _value{value} {}
    const CtString& get_name() const { return _name; }
    const CtString& get_value() const { return _value; }
    void set_value(const CtString& value) { _value = value; }
private:
    CtString _name;
    CtString _value;
};

class CtXmlNode
{
public:
    virtual ~CtXmlNode() = default;
    CtXmlNode(const CtXmlNode&) = delete;
    CtXmlNode& operator=(const CtXmlNode&) = delete;

    virtual CtString get_name() const = 0;
    CtXmlElement* get_parent() const { return _pParent; }
    CtXmlNode* get_next_sibling() const;
    CtXmlNode* get_previous_sibling() const;
    // Take a node out of its parent and delete it
    static void remove_node(CtXmlNode* pNode);

protected:
    CtXmlNode() = default;
    friend class CtXmlElement;
    friend class CtXmlDocument;
    virtual std::unique_ptr<CtXmlNode> _clone() const = 0;
    virtual void _write(std::string& out, const int indent) const = 0;
    CtXmlElement* _pParent{nullptr};
};

class CtXmlTextNode : public CtXmlNode
{
public:
    explicit CtXmlTextNode(const CtString& content) : _content{content} {}
    CtString get_name() const override { return "text"; }
    const CtString& get_content() const { return _content; }
    void set_content(const CtString& content) { _content = content; }
    bool is_white_space() const { return static_cast<const QString&>(_content).trimmed().isEmpty(); }
protected:
    std::unique_ptr<CtXmlNode> _clone() const override { return std::make_unique<CtXmlTextNode>(_content); }
    void _write(std::string& out, const int indent) const override;
private:
    CtString _content;
};

class CtXmlElement : public CtXmlNode
{
public:
    using NodeList = std::vector<CtXmlNode*>;

    explicit CtXmlElement(const CtString& name) : _name{name} {}
    CtString get_name() const override { return _name; }
    void set_name(const CtString& name) { _name = name; }

    CtString get_attribute_value(const CtString& name) const;
    const CtXmlAttribute* get_attribute(const CtString& name) const;
    std::vector<const CtXmlAttribute*> get_attributes() const;
    void set_attribute(const CtString& name, const CtString& value);
    void remove_attribute(const CtString& name);

    // All the children, or only those with a name
    NodeList get_children(const CtString& name = "") const;
    CtXmlNode* get_first_child(const CtString& name = "") const;
    CtXmlElement* add_child(const CtString& name);
    CtXmlTextNode* add_child_text(const CtString& text);
    CtXmlTextNode* get_child_text() const;
    void set_child_text(const CtString& text);
    bool has_child_text() const { return nullptr != get_child_text(); }
    // Add a copy of a node, of this or of another document
    CtXmlNode* import_node(const CtXmlNode* pNode);

protected:
    std::unique_ptr<CtXmlNode> _clone() const override;
    void _write(std::string& out, const int indent) const override;
private:
    friend class CtXmlNode;
    friend class CtXmlDocument;
    CtXmlNode* _append(std::unique_ptr<CtXmlNode> uNode);
    CtString                                _name;
    std::vector<CtXmlAttribute>             _attributes;
    std::vector<std::unique_ptr<CtXmlNode>> _children;
};

class CtXmlDocument
{
public:
    CtXmlElement* get_root_node() const { return _uRoot.get(); }
    CtXmlElement* create_root_node(const CtString& name);
    CtXmlElement* create_root_node_by_import(const CtXmlNode* pNode);
    // UTF-8 text with the XML declaration, written as libxml2 does
    std::string write_to_string() const { return _write(-1); }
    std::string write_to_string_formatted() const { return _write(0); }
    bool write_to_file(const std::string& filepath) const;
    bool write_to_file_formatted(const std::string& filepath) const;

    // Throws CtXmlError. Text made only of spaces is kept
    void parse(const std::string& xml);
private:
    std::string _write(const int indent) const;
    std::unique_ptr<CtXmlElement> _uRoot;
};

class CtXmlParser
{
public:
    void parse_memory(const CtString& xml) { _document.parse(xml.raw()); _parsed = true; }
    void parse_file(const std::string& filepath);
    CtXmlDocument* get_document() { return &_document; }
    explicit operator bool() const { return _parsed; }
private:
    CtXmlDocument _document;
    bool          _parsed{false};
};

// The char_offset of the objects in the XML of a page is a number of characters in files,
// and a QString position in memory. The root has <rich_text> and object children, and each
// object counts as one. The cells of the tables inside are converted too.
namespace CtXmlOffsets {
void from_file(CtXmlElement* pRoot);
void to_file(CtXmlElement* pRoot);

// The same for a text and the offsets of the objects in it, in growing order
void from_file(const CtString& text, std::vector<int*> offsets);
void to_file(const CtString& text, std::vector<int*> offsets);
} // namespace CtXmlOffsets
