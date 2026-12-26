/*
 * ct_buffer_converter.cc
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

#include "ct_buffer_converter.h"
#include "ct_logging.h"
#include "ct_const.h"
#include <algorithm>

// The alignment of the object is the one of its line
static std::map<std::string, std::string> object_attributes(const CtWidgetDesc& desc, std::map<std::string, std::string> attributes)
{
    const std::string justification = desc.getProperty(CtConst::TAG_JUSTIFICATION);
    if (not justification.empty()) attributes[CtConst::TAG_JUSTIFICATION] = justification;
    return attributes;
}

static std::map<std::string, std::string> common_attributes(const std::map<std::string, std::string>& a, const std::map<std::string, std::string>& b)
{
    std::map<std::string, std::string> common;
    for (const auto& [key, value] : a) {
        const auto it = b.find(key);
        if (it != b.end() and it->second == value) common[key] = value;
    }
    return common;
}

// The format that the characters on both sides of a place have, which what is inserted there takes too
static std::map<std::string, std::string> attributes_around(const CtTextBufferPtr& buffer, const int offset)
{
    CtTextIter iter = buffer->get_iter_at_offset(offset);
    const std::map<std::string, std::string> after = iter.get_attributes();
    if (not iter.backward_char()) return {};
    return common_attributes(iter.get_attributes(), after);
}

CtChildAnchorPtr insertObject(const CtTextBufferPtr& buffer, const CtTextIter& pos, const CtWidgetDesc& desc)
{
    const std::map<std::string, std::string> attributes = object_attributes(desc, attributes_around(buffer, pos.get_offset()));
    return buffer->create_child_anchor(pos, desc, &attributes);
}

static CtWidgetDesc object_desc(const CtChildAnchorPtr& pAnchor, const int offset, const std::map<std::string, std::string>& attributes)
{
    CtWidgetDesc desc = pAnchor->widget_desc(offset);
    const auto it = attributes.find(CtConst::TAG_JUSTIFICATION);
    if (it != attributes.end()) desc.setProperty(CtConst::TAG_JUSTIFICATION, it->second);
    else if (not desc.getProperty(CtConst::TAG_JUSTIFICATION).empty()) desc.setProperty(CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_LEFT);
    return desc;
}

void buildBufferFromContent(const CtNodeContent& content, const CtTextBufferPtr& buffer)
{
    if (not buffer) return;
    QTextCursor batch{buffer->document()};
    batch.beginEditBlock();
    buffer->erase(buffer->begin(), buffer->end());
    (void)insertContent(buffer, 0, content);
    batch.endEditBlock();
}

int insertContent(const CtTextBufferPtr& buffer, int offset, const CtNodeContent& content)
{
    if (not buffer) return offset;
    QTextCursor batch{buffer->document()};
    batch.beginEditBlock();
    const auto& elements = content.getElements();
    const std::map<std::string, std::string> around = attributes_around(buffer, offset);
    std::map<std::string, std::string> before;
    for (auto it = elements.begin(); it != elements.end(); ++it) {
        if (it->isTextSpan()) {
            std::map<std::string, std::string> attributes = it->textSpan.attributes;
            attributes.insert(around.begin(), around.end()); // its own format comes first
            offset = buffer->insert_with_attributes(buffer->get_iter_at_offset(offset), it->textSpan.text, attributes).get_offset();
            before = it->textSpan.attributes;
        }
        else if (it->isWidget()) {
            // An object is hidden, or part of a link, with the text around it
            const auto next = std::find_if(it, elements.end(), [](const CtContentElement& elem) { return elem.isTextSpan(); });
            std::map<std::string, std::string> attributes = next == elements.end() ? std::map<std::string, std::string>{} : common_attributes(before, next->textSpan.attributes);
            attributes.insert(around.begin(), around.end());
            attributes = object_attributes(it->widget, attributes);
            (void)buffer->create_child_anchor(buffer->get_iter_at_offset(offset), it->widget, &attributes);
            ++offset;
        }
    }
    batch.endEditBlock();
    return offset;
}

std::vector<CtWidgetDesc> get_objects(const CtTextBufferPtr& buffer, const int start/*= 0*/, const int end/*= -1*/)
{
    std::vector<CtWidgetDesc> objects;
    if (not buffer) return objects;
    buffer->for_each_run(start, end, [&objects](const int offset, const CtString& /*text*/, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
        if (pAnchor) objects.push_back(object_desc(pAnchor, offset, attributes));
    });
    return objects;
}

CtNodeContent buildContentFromBuffer(const CtTextBufferPtr& buffer, const int start/*= 0*/, const int end/*= -1*/)
{
    CtNodeContent content;
    if (not buffer) return content;
    buffer->for_each_run(start, end, [&content](const int/*offset*/, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
        const int offset = static_cast<int>(content.length());
        if (pAnchor) content.insertWidget(offset, object_desc(pAnchor, offset, attributes));
        else content.insertText(offset, text, attributes);
    });
    return content;
}

CtCellContent buildCellFromBuffer(const CtTextBufferPtr& buffer)
{
    CtCellContent cell;
    if (not buffer) return cell;
    buffer->for_each_run(0, -1, [&cell](const int offset, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
        if (pAnchor) cell.embeddedWidgets.push_back(object_desc(pAnchor, offset, attributes));
        else if (not cell.textSpans.empty() and cell.textSpans.back().attributes == attributes) cell.textSpans.back().text += text; // an object was between them
        else cell.textSpans.emplace_back(text, attributes);
    });
    return cell;
}

void buildBufferFromCell(const CtCellContent& cell, const CtTextBufferPtr& buffer)
{
    if (not buffer) return;
    QTextCursor batch{buffer->document()};
    batch.beginEditBlock();
    buffer->erase(buffer->begin(), buffer->end());
    for (const CtTextSpan& span : cell.textSpans) buffer->insert_with_attributes(buffer->end(), span.text, span.attributes);
    std::vector<CtWidgetDesc> objects = cell.embeddedWidgets;
    std::stable_sort(objects.begin(), objects.end(), [](const CtWidgetDesc& a, const CtWidgetDesc& b) { return a.getCharOffset() < b.getCharOffset(); });
    for (const CtWidgetDesc& desc : objects) {
        insertObject(buffer, buffer->get_iter_at_offset(std::max(0, desc.getCharOffset())), desc);
    }
    batch.endEditBlock();
}
