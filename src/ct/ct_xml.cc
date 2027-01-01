/*
 * ct_xml.cc
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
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

#include "ct_xml.h"
#include <QFile>
#include <QSaveFile>
#include <QXmlStreamReader>
#include <algorithm>
#include <cstdlib>

namespace {

bool is_forbidden(const unsigned long c)
{
    return (c < 0x20 and '\t' != c and '\n' != c and '\r' != c) or 0xFFFE == c or 0xFFFF == c;
}

// Older versions could write the forbidden characters, and CherryTree writes them as references: "&#xC;"
std::string without_forbidden(const std::string& xml)
{
    std::string ret = ct_xml_valid_text(xml);
    for (size_t pos = ret.find("&#"); std::string::npos != pos; pos = ret.find("&#", pos + 1)) {
        const bool isHex = pos + 2 < ret.size() and 'x' == ret[pos + 2];
        const char* const pDigits = ret.c_str() + pos + (isHex ? 3 : 2);
        char* pEnd{nullptr};
        const unsigned long c = std::strtoul(pDigits, &pEnd, isHex ? 16 : 10);
        if (pEnd > pDigits and ';' == *pEnd and is_forbidden(c)) ret.replace(pos, static_cast<size_t>(pEnd + 1 - ret.c_str()) - pos, " ");
    }
    return ret;
}

// The same characters as libxml2 escapes
std::string escape(const CtString& text, const bool is_attribute)
{
    const std::string in = ct_xml_valid_text(text.raw());
    std::string out;
    out.reserve(in.size() + in.size() / 8);
    for (const char c : in) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '\r': out += "&#13;"; break;
            case '"': out += is_attribute ? "&quot;" : "\""; break;
            case '\n': out += is_attribute ? "&#10;" : "\n"; break;
            case '\t': out += is_attribute ? "&#9;" : "\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

} // namespace

std::string ct_xml_valid_text(std::string text)
{
    for (size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x20) {
            if (is_forbidden(c)) text[i] = ' ';
        }
        else if (0xEF == c and i + 2 < text.size() and '\xBF' == text[i + 1] and ('\xBE' == text[i + 2] or '\xBF' == text[i + 2])) {
            text.replace(i, 3, " "); // U+FFFE and U+FFFF
        }
    }
    return text;
}

/*static*/void CtXmlNode::remove_node(CtXmlNode* pNode)
{
    if (not pNode or not pNode->_pParent) return;
    auto& v = pNode->_pParent->_children;
    v.erase(std::remove_if(v.begin(), v.end(), [pNode](const std::unique_ptr<CtXmlNode>& u) { return u.get() == pNode; }), v.end());
}

void CtXmlTextNode::_write(std::string& out, const int) const
{
    out += escape(_content, false/*is_attribute*/);
}

CtString CtXmlElement::get_attribute_value(const CtString& name) const
{
    const CtXmlAttribute* pAttribute = get_attribute(name);
    return pAttribute ? pAttribute->get_value() : CtString{};
}

const CtXmlAttribute* CtXmlElement::get_attribute(const CtString& name) const
{
    for (const auto& a : _attributes) if (a.get_name() == name) return &a;
    return nullptr;
}

std::vector<const CtXmlAttribute*> CtXmlElement::get_attributes() const
{
    std::vector<const CtXmlAttribute*> ret;
    for (const auto& a : _attributes) ret.push_back(&a);
    return ret;
}

void CtXmlElement::set_attribute(const CtString& name, const CtString& value)
{
    for (auto& a : _attributes) if (a.get_name() == name) { a.set_value(value); return; }
    _attributes.emplace_back(name, value);
}

CtXmlElement::NodeList CtXmlElement::get_children(const CtString& name) const
{
    NodeList ret;
    for (const auto& u : _children) if (name.empty() or u->get_name() == name) ret.push_back(u.get());
    return ret;
}

CtXmlNode* CtXmlElement::get_first_child(const CtString& name) const
{
    for (const auto& u : _children) if (name.empty() or u->get_name() == name) return u.get();
    return nullptr;
}

CtXmlNode* CtXmlElement::_append(std::unique_ptr<CtXmlNode> uNode)
{
    uNode->_pParent = this;
    _children.push_back(std::move(uNode));
    return _children.back().get();
}

CtXmlElement* CtXmlElement::add_child(const CtString& name)
{
    return static_cast<CtXmlElement*>(_append(std::make_unique<CtXmlElement>(name)));
}

CtXmlTextNode* CtXmlElement::add_child_text(const CtString& text)
{
    if (not _children.empty()) {
        if (auto pText = dynamic_cast<CtXmlTextNode*>(_children.back().get())) {
            pText->set_content(pText->get_content() + text);
            return pText;
        }
    }
    return static_cast<CtXmlTextNode*>(_append(std::make_unique<CtXmlTextNode>(text)));
}

CtXmlTextNode* CtXmlElement::get_child_text() const
{
    for (const auto& u : _children) if (auto pText = dynamic_cast<CtXmlTextNode*>(u.get())) return pText;
    return nullptr;
}

void CtXmlElement::set_child_text(const CtString& text)
{
    if (auto pText = get_child_text()) pText->set_content(text);
    else add_child_text(text);
}

CtXmlNode* CtXmlElement::import_node(const CtXmlNode* pNode)
{
    return pNode ? _append(pNode->_clone()) : nullptr;
}

std::unique_ptr<CtXmlNode> CtXmlElement::_clone() const
{
    auto uCopy = std::make_unique<CtXmlElement>(_name);
    uCopy->_attributes = _attributes;
    for (const auto& u : _children) uCopy->_append(u->_clone());
    return uCopy;
}

void CtXmlElement::_write(std::string& out, const int indent) const
{
    const std::string name = _name.raw();
    out += '<' + name;
    for (const auto& a : _attributes) out += ' ' + a.get_name().raw() + "=\"" + escape(a.get_value(), true/*is_attribute*/) + '"';
    if (_children.empty()) { out += "/>"; return; }
    out += '>';
    // as in libxml2, an element with text inside is not indented
    const bool do_indent = indent >= 0 and std::none_of(_children.begin(), _children.end(), [](const std::unique_ptr<CtXmlNode>& u) { return nullptr != dynamic_cast<CtXmlTextNode*>(u.get()); });
    for (const auto& u : _children) {
        if (do_indent) out += '\n' + std::string(static_cast<size_t>(indent + 1) * 2u, ' ');
        u->_write(out, do_indent ? indent + 1 : -1);
    }
    if (do_indent) out += '\n' + std::string(static_cast<size_t>(indent) * 2u, ' ');
    out += "</" + name + '>';
}

CtXmlElement* CtXmlDocument::create_root_node(const CtString& name)
{
    _uRoot = std::make_unique<CtXmlElement>(name);
    return _uRoot.get();
}

CtXmlElement* CtXmlDocument::create_root_node_by_import(const CtXmlNode* pNode)
{
    if (not dynamic_cast<const CtXmlElement*>(pNode)) throw CtXmlError{"the root of a document has to be an element"};
    _uRoot.reset(static_cast<CtXmlElement*>(pNode->_clone().release()));
    return _uRoot.get();
}

std::string CtXmlDocument::_write(const int indent) const
{
    std::string out{"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"};
    if (_uRoot) {
        _uRoot->_write(out, indent);
        out += '\n';
    }
    return out;
}

void CtXmlDocument::parse(const std::string& xml)
{
    try {
        _parse(xml);
    }
    catch (const CtXmlError&) {
        const std::string repaired = without_forbidden(xml);
        if (repaired == xml) throw;
        _parse(repaired);
    }
}

void CtXmlDocument::_parse(const std::string& xml)
{
    _uRoot.reset();
    QXmlStreamReader reader{QByteArray::fromRawData(xml.data(), static_cast<qsizetype>(xml.size()))};
    reader.setNamespaceProcessing(false);
    reader.setEntityExpansionLimit(4096);
    CtXmlElement* pCurr{nullptr};
    while (not reader.atEnd()) {
        switch (reader.readNext()) {
            case QXmlStreamReader::StartElement: {
                const CtString name{reader.qualifiedName().toString()};
                if (pCurr) pCurr = pCurr->add_child(name);
                else pCurr = create_root_node(name);
                for (const auto& a : reader.attributes()) pCurr->_attributes.emplace_back(a.qualifiedName().toString(), a.value().toString());
            } break;
            case QXmlStreamReader::EndElement:
                pCurr = pCurr->get_parent();
                break;
            case QXmlStreamReader::Characters:
                if (pCurr) pCurr->add_child_text(reader.text().toString());
                break;
            default: break;
        }
    }
    if (reader.hasError()) {
        _uRoot.reset();
        throw CtXmlError{"line " + std::to_string(reader.lineNumber()) + ": " + reader.errorString().toStdString()};
    }
}

static void convert_offsets(const CtString& text, std::vector<int*>& offsets, const bool to_file)
{
    // with no character above U+FFFF both are the same
    if (std::none_of(text.constBegin(), text.constEnd(), [](const QChar c) { return c.isSurrogate(); })) return;
    std::stable_sort(offsets.begin(), offsets.end(), [](const int* a, const int* b) { return *a < *b; });
    int pos{0};   // in the text without the objects
    int chars{0};
    int num_objects{0};
    const int text_len = static_cast<int>(text.size());
    for (int* pOffset : offsets) {
        const int target = *pOffset - num_objects;
        while (pos < text_len and (to_file ? pos : chars) < target) {
            pos += text.QString::at(pos).isHighSurrogate() and pos + 1 < text_len ? 2 : 1;
            ++chars;
        }
        // an offset after the end keeps its distance
        const int beyond = std::max(0, target - (to_file ? pos : chars));
        *pOffset = (to_file ? chars : pos) + beyond + num_objects;
        ++num_objects;
    }
}

void CtXmlOffsets::to_file(const CtString& text, std::vector<int*> offsets) { convert_offsets(text, offsets, true/*to_file*/); }

static void convert_tree_from_file(CtXmlElement* pRoot)
{
    CtString text;
    std::vector<std::pair<CtXmlElement*, int>> objects;
    for (CtXmlNode* pNode : pRoot->get_children()) {
        auto pElement = dynamic_cast<CtXmlElement*>(pNode);
        if (not pElement) continue;
        if ("rich_text" == pElement->get_name()) {
            if (const CtXmlTextNode* pText = pElement->get_child_text()) text += pText->get_content();
            continue;
        }
        if (const CtXmlAttribute* pOffset = pElement->get_attribute("char_offset")) {
            bool ok{false};
            const int offset = pOffset->get_value().toInt(&ok);
            objects.emplace_back(pElement, ok ? std::max(0, offset) : static_cast<int>(text.size()));
        }
        for (CtXmlNode* pRow : pElement->get_children("row")) {
            for (CtXmlNode* pCell : static_cast<CtXmlElement*>(pRow)->get_children("cell")) convert_tree_from_file(static_cast<CtXmlElement*>(pCell));
        }
    }
    std::vector<int*> offsets;
    for (auto& object : objects) offsets.push_back(&object.second);
    convert_offsets(text, offsets, false/*to_file*/);
    std::stable_sort(offsets.begin(), offsets.end(), [](const int* a, const int* b) { return *a < *b; });
    for (size_t i = 0; i < offsets.size(); ++i) *offsets[i] = std::min(*offsets[i], static_cast<int>(text.size() + i));
    for (const auto& object : objects) object.first->set_attribute("char_offset", std::to_string(object.second));
}

void CtXmlOffsets::from_file(CtXmlElement* pRoot) { if (pRoot) convert_tree_from_file(pRoot); }
