/*
 * ct_parser.cc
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

#include "ct_parser.h"
#include "ct_const.h"
#include "ct_config.h"
#include "ct_misc_utils.h"
#include "ct_logging.h"
#include "ct_xml_helper.h"
#include "ct_image_xml.h"
#include "ct_table_ops.h"

CtDocumentBuilder::CtDocumentBuilder(const CtConfig* pCtConfig)
 : _pCtConfig{pCtConfig}
 , _current_element{_document->create_root_node("root")->add_child("slot")->add_child("rich_text")}
{}

std::optional<CtWidgetDesc> CtDocumentBuilder::get_image(const std::string& path, const std::string& link)
{
    std::string found{path};
    const bool is_web = CtMiscUtil::URI_TYPE::WEB_URL == CtMiscUtil::get_uri_type(path);
    if (not is_web and not _local_dir.empty()) {
        for (const std::string& name : {path, QByteArray::fromPercentEncoding(QByteArray::fromStdString(path)).toStdString()}) {
            const fs::path in_folder = fs::canonical(name, _local_dir);
            if (not fs::is_regular_file(in_folder)) continue;
            found = in_folder.string();
            break;
        }
    }
    try {
        CtXmlDocument doc;
        (void)CtImageXml::image_to_xml(doc.create_root_node("slot"), found, 0, CtConst::TAG_PROP_VAL_LEFT);
        CtNodeContent content = CtNodeContent::fromXmlElement(doc.get_root_node());
        if (not content.getElements().empty() and content.getElements().front().isWidget()) {
            CtWidgetDesc desc = content.getElements().front().widget;
            if (not link.empty() or not is_web) desc.setProperty(CtConst::TAG_LINK, link);
            return desc;
        }
    }
    catch (const std::exception&) {
        ctlog::error("Failed to load an image");
    }
    _missing_images.push_back(path);
    return std::nullopt;
}

void CtDocumentBuilder::add_image(const std::string& path, const std::string& link/*= ""*/)
{
    const std::optional<CtWidgetDesc> desc = get_image(path, link);
    if (not desc) return;
    CtXmlHelper::object_to_xml(_current_element->get_parent(), *desc, CtFileOffset{_currOffset});
    _object_added();
}

void CtDocumentBuilder::_object_added()
{
    _current_element = _current_element->get_parent()->add_child("rich_text");
    _open_tags.clear();
    ++_currOffset;
}

void CtDocumentBuilder::add_code(const std::string& text)
{
    close_current_tag();
    CtXmlHelper::code_to_xml(_current_element->get_parent(), text, _currOffset, CtConst::TAG_PROP_VAL_LEFT, CtConst::CODE_TABLE_WIDTH);
    _object_added();
}

void CtDocumentBuilder::add_todo_list(checkbox_state state, const std::string& text)
{
    auto todo_index = static_cast<int>(state);
    add_text(_pCtConfig->charsTodo[static_cast<size_t>(todo_index)].raw() + CtConst::CHAR_SPACE + text);
}

void CtDocumentBuilder::add_list(uint8_t level, const std::string& data)
{
    if (level >= _pCtConfig->charsListbul.size()) {
        level = _pCtConfig->charsListbul.size() - 1;
    }
    std::string indent;
    auto i_lvl = 0;
    while(i_lvl < level) {
        ++i_lvl;
        indent += CtConst::CHAR_TAB;
    }
    add_text(indent + _pCtConfig->charsListbul[level].raw() + CtConst::CHAR_SPACE + data);
}

void CtDocumentBuilder::add_weight_tag(const CtString& level, std::optional<std::string> data)
{
    _current_element->set_attribute("weight", level);
    if (data) {
        add_text(*data, false);
    }
}

void CtDocumentBuilder::add_monospace_tag(std::optional<std::string> text)
{
    _current_element->set_attribute("family", "monospace");
    if (text) add_text(*text, false);
}

void CtDocumentBuilder::add_link(const std::string& text)
{
    auto val = CtStrUtil::get_internal_link_from_http_url(text);
    _current_element->set_attribute(CtConst::TAG_LINK, val);
}

void CtDocumentBuilder::add_strikethrough_tag(std::optional<std::string> data)
{
    _current_element->set_attribute(CtConst::TAG_STRIKETHROUGH, CtConst::TAG_PROP_VAL_TRUE);
    if (data) add_tag_data(CtConst::TAG_STRIKETHROUGH, *data);
}

void CtDocumentBuilder::add_text(std::string text, bool close_tag /* = true */)
{
    if (!text.empty()) {
        _currOffset += static_cast<int>(CtString{text}.toUcs4().size()) /* characters, as in the files */;
        //ctlog::debug("_currOffset {} '{}'", _currOffset, text);
        if (close_tag) close_current_tag();

        auto curr_text = _current_element->get_child_text();
        if (!curr_text) _current_element->set_child_text(std::move(text));
        else curr_text->set_content(curr_text->get_content() + std::move(text));
        if (close_tag) {
            _last_element = _current_element;
            close_current_tag();
        }
    }
}

void CtDocumentBuilder::add_horizontal_line()
{
    close_current_tag();
    CtXmlHelper::horizontal_line_to_xml(_current_element->get_parent(), _currOffset);
    _object_added();
}

void CtDocumentBuilder::close_current_tag()
{
    if (!tag_empty()) {
        _current_element = _current_element->get_parent()->add_child("rich_text");
        // Reset the tags
        _open_tags.clear();
    }
}

void CtDocumentBuilder::add_italic_tag(std::optional<std::string> data)
{
    _current_element->set_attribute(CtConst::TAG_STYLE, CtConst::TAG_PROP_VAL_ITALIC);

    if (data) add_tag_data(CtConst::TAG_STYLE, *data);
}

void CtDocumentBuilder::add_scale_tag(int level, std::optional<std::string> data)
{
    _current_element->set_attribute(CtConst::TAG_SCALE, ct_format("h{}", level));

    if (data) add_tag_data(CtConst::TAG_SCALE, *data);
}


void CtDocumentBuilder::add_tag_data(std::string_view tag, std::string data)
{
    bool do_close = _open_tags[tag];

    add_text(std::move(data), do_close);
    _open_tags[tag] = true;
}

void CtDocumentBuilder::add_table(const std::vector<std::vector<CtCellContent>>& cells)
{
    close_current_tag();
    CtXmlHelper::object_to_xml(_current_element->get_parent(), CtTableOps::make_table(cells, _pCtConfig->tableColWidthDefault), CtFileOffset{_currOffset});
    _object_added();
}
