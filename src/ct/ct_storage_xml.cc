/*
 * ct_storage_xml.cc
 *
 * Copyright 2009-2026
 * Giuseppe Penone <giuspen@gmail.com>
 * Evgenii Gurianov <https://github.com/txe>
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

#include "ct_storage_xml.h"
#include "ct_buffer_converter.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_table_style.h"
#include "ct_xml_helper.h"

CtXmlElement* CtStorageXmlHelper::node_to_xml(CtMainWin* pCtMainWin,
                                              const CtTreeIter& tree_iter,
                                              CtXmlElement* p_node_parent,
                                              const int start_offset/*= 0*/,
                                              const int end_offset/*= -1*/)
{
    CtXmlElement* p_node = p_node_parent->add_child("node");
    p_node->set_attribute("unique_id", std::to_string(tree_iter.get_node_id()));
    p_node->set_attribute("master_id", "0");
    p_node->set_attribute("name", tree_iter.get_node_name());
    p_node->set_attribute("prog_lang", CtConst::RICH_TEXT_ID);
    p_node->set_attribute("tags", tree_iter.get_node_tags());
    p_node->set_attribute("readonly", std::to_string(tree_iter.get_node_read_only()));
    p_node->set_attribute("nosearch_me", std::to_string(tree_iter.get_node_is_excluded_from_search()));
    p_node->set_attribute("nosearch_ch", std::to_string(tree_iter.get_node_children_are_excluded_from_search()));
    p_node->set_attribute("line_wrap", std::to_string(tree_iter.get_node_line_wrap()));
    if (tree_iter.get_node_is_hidden_from_agent()) p_node->set_attribute("hide_agent_me", "1");
    if (tree_iter.get_node_children_are_hidden_from_agent()) p_node->set_attribute("hide_agent_ch", "1");
    p_node->set_attribute("custom_icon_id", std::to_string(tree_iter.get_node_custom_icon_id()));
    p_node->set_attribute("is_bold", std::to_string(tree_iter.get_node_is_bold()));
    p_node->set_attribute("is_italic", std::to_string(tree_iter.get_node_is_italic()));
    p_node->set_attribute("is_underline", std::to_string(tree_iter.get_node_is_underline()));
    p_node->set_attribute("is_strikethrough", std::to_string(tree_iter.get_node_is_strikethrough()));
    p_node->set_attribute("foreground", tree_iter.get_node_foreground());
    p_node->set_attribute("ts_creation", std::to_string(tree_iter.get_node_creating_time()));
    p_node->set_attribute("ts_lastsave", std::to_string(tree_iter.get_node_modification_time()));

    const CtTextBufferPtr pTextBuffer = tree_iter.get_node_text_buffer();
    if (not pTextBuffer) throw std::runtime_error(str::format(_("Failed to retrieve the content of the node '%s'"), tree_iter.get_node_name()));
    CtXmlHelper::content_to_xml(p_node, buildContentFromBuffer(pTextBuffer, start_offset, end_offset));
    CtXmlHelper::drawing_canvases_to_xml(p_node, pCtMainWin->get_node_drawing_canvases(tree_iter));
    return p_node;
}

CtNodeContent CtStorageXmlHelper::content_from_xml(CtXmlElement* p_node)
{
    CtNodeContent content = CtNodeContent::fromXmlElement(p_node);
    const std::string syntax = p_node->get_attribute_value("prog_lang");
    if (not syntax.empty() and CtConst::RICH_TEXT_ID != syntax and CtConst::PLAIN_TEXT_ID != syntax) {
        // the page was code
        (void)content.applyFormat(0, static_cast<int>(content.length()), CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE);
    }
    convertOldObjects(content);
    return content;
}

CtString CtStorageXmlHelper::clip_to_xml(const CtNodeContent& content)
{
    CtXmlDocument doc;
    CtXmlElement* pRoot = doc.create_root_node("root");
    CtNodeContent text;
    const auto f_flush = [&]() {
        if (0u == text.length()) return;
        CtXmlHelper::content_to_xml(pRoot->add_child("slot"), text);
        text = CtNodeContent{};
    };
    for (const CtContentElement& element : content.getElements()) {
        if (element.isTextSpan()) {
            text.insertText(static_cast<int>(text.length()), element.textSpan.text, element.textSpan.attributes);
            continue;
        }
        f_flush();
        CtXmlHelper::object_to_xml(pRoot->add_child("slot"), element.widget, CtFileOffset{0});
    }
    f_flush();
    return doc.write_to_string();
}

CtNodeContent CtStorageXmlHelper::clip_from_xml(const CtString& xml)
{
    CtXmlParser parser;
    if (not CtXmlHelper::safe_parse_memory(parser, xml) or parser.get_document()->get_root_node()->get_name() != "root") {
        throw std::invalid_argument("the clipboard has no rich text");
    }
    CtNodeContent content;
    for (CtXmlNode* pSlot : parser.get_document()->get_root_node()->get_children()) {
        auto pSlotElement = dynamic_cast<CtXmlElement*>(pSlot);
        if (not pSlotElement or pSlotElement->get_name() != "slot") continue;
        for (CtXmlNode* pChild : pSlotElement->get_children()) {
            // Everything goes one after the other, whatever offset it had
            auto pElement = dynamic_cast<CtXmlElement*>(pChild);
            if (not pElement) continue;
            CtXmlDocument doc;
            auto pCopy = static_cast<CtXmlElement*>(doc.create_root_node("node")->import_node(pElement));
            if (not pCopy->get_attribute_value("char_offset").empty()) pCopy->set_attribute("char_offset", "0");
            const CtNodeContent part = content_from_xml(doc.get_root_node());
            for (const CtContentElement& element : part.getElements()) {
                const int offset = static_cast<int>(content.length());
                if (element.isTextSpan()) content.insertText(offset, element.textSpan.text, element.textSpan.attributes);
                else content.insertWidget(offset, element.widget);
            }
        }
    }
    return content;
}

CtNodeProps CtStorageXmlHelper::props_from_xml(const CtXmlElement* p_node)
{
    auto f_bool = [p_node](const char* name) { return CtStrUtil::is_str_true(p_node->get_attribute_value(name)); };
    auto f_int = [p_node](const char* name) { return CtStrUtil::gint64_from_gstring(p_node->get_attribute_value(name).c_str()); };
    CtNodeProps props;
    props.name = p_node->get_attribute_value("name");
    props.tags = p_node->get_attribute_value("tags");
    props.isReadOnly = f_bool("readonly");
    props.excludeMeFromSearch = f_bool("nosearch_me");
    props.excludeChildrenFromSearch = f_bool("nosearch_ch");
    props.lineWrap = f_bool("line_wrap");
    props.hideMeFromAgent = f_bool("hide_agent_me");
    props.hideChildrenFromAgent = f_bool("hide_agent_ch");
    props.customIconId = static_cast<uint32_t>(f_int("custom_icon_id"));
    props.isBold = f_bool("is_bold");
    props.isItalic = f_bool("is_italic");
    props.isUnderline = f_bool("is_underline");
    props.isStrikethrough = f_bool("is_strikethrough");
    props.foregroundRgb24 = p_node->get_attribute_value("foreground");
    props.tsCreation = f_int("ts_creation");
    props.tsLastSave = f_int("ts_lastsave");
    return props;
}

CtTreeIter CtStorageXmlHelper::node_from_xml(CtMainWin* pCtMainWin,
                                             CtXmlElement* p_node,
                                             const int64_t sequence,
                                             const CtTreeIter& parent_iter,
                                             const int64_t new_id,
                                             const CtXmlElement* p_page/*= nullptr*/)
{
    // reading a page changes the offsets in its element, so it is done on a copy
    CtXmlDocument page_doc;
    CtXmlElement* p_copy = page_doc.create_root_node_by_import(p_page ? p_page : p_node);

    CtNodeData node_data;
    static_cast<CtNodeProps&>(node_data) = props_from_xml(p_copy);
    node_data.nodeId = new_id;
    node_data.sequence = sequence;
    node_data.drawingCanvases = CtXmlHelper::drawing_canvases_from_xml(p_node);
    if (node_data.drawingCanvases.empty()) node_data.drawingCanvases = CtXmlHelper::drawing_canvases_from_xml(p_copy);
    node_data.pTextBuffer = pCtMainWin->get_new_text_buffer();
    buildBufferFromContent(content_from_xml(p_copy), node_data.pTextBuffer);
    node_data.pTextBuffer->set_modified(false);
    return pCtMainWin->get_tree_store().append_node(node_data, parent_iter);
}
