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
#include <algorithm>

CtChildAnchorPtr insertObject(const CtTextBufferPtr& buffer, const CtTextIter& pos, const CtWidgetDesc& desc, const CtObjectMaker& f_make_object/*= {}*/)
{
    const CtChildAnchorPtr pAnchor = buffer->create_child_anchor(pos);
    pAnchor->desc = desc;
    if (f_make_object) {
        try {
            f_make_object(pAnchor);
        }
        catch (const std::exception& e) {
            ctlog::error("{}: {}", __FUNCTION__, e.what());
        }
    }
    return pAnchor;
}

static CtWidgetDesc object_desc(const CtChildAnchorPtr& pAnchor, const int offset)
{
    CtWidgetDesc desc = pAnchor->pObject ? pAnchor->pObject->to_widget_desc(offset) : pAnchor->desc;
    desc.setProperty("char_offset", std::to_string(offset));
    return desc;
}

void buildBufferFromContent(const CtNodeContent& content, const CtTextBufferPtr& buffer, const CtObjectMaker& f_make_object/*= {}*/)
{
    if (not buffer) return;
    QTextCursor batch{buffer->document()};
    batch.beginEditBlock();
    buffer->erase(buffer->begin(), buffer->end());
    for (const CtContentElement& elem : content.getElements()) {
        if (elem.isTextSpan()) buffer->insert_with_attributes(buffer->end(), elem.textSpan.text, elem.textSpan.attributes);
        else if (elem.isWidget()) insertObject(buffer, buffer->end(), elem.widget, f_make_object);
    }
    batch.endEditBlock();
}

CtNodeContent buildContentFromBuffer(const CtTextBufferPtr& buffer, const int start/*= 0*/, const int end/*= -1*/)
{
    CtNodeContent content;
    if (not buffer) return content;
    buffer->for_each_run(start, end, [&content](const int/*offset*/, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
        const int offset = static_cast<int>(content.length());
        if (pAnchor) content.insertWidget(offset, object_desc(pAnchor, offset));
        else content.insertText(offset, text, attributes);
    });
    return content;
}

CtCellContent buildCellFromBuffer(const CtTextBufferPtr& buffer)
{
    CtCellContent cell;
    if (not buffer) return cell;
    buffer->for_each_run(0, -1, [&cell](const int offset, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
        if (pAnchor) cell.embeddedWidgets.push_back(object_desc(pAnchor, offset));
        else if (not cell.textSpans.empty() and cell.textSpans.back().attributes == attributes) cell.textSpans.back().text += text; // an object was between them
        else cell.textSpans.emplace_back(text, attributes);
    });
    return cell;
}

void buildBufferFromCell(const CtCellContent& cell, const CtTextBufferPtr& buffer, const CtObjectMaker& f_make_object/*= {}*/)
{
    if (not buffer) return;
    QTextCursor batch{buffer->document()};
    batch.beginEditBlock();
    buffer->erase(buffer->begin(), buffer->end());
    for (const CtTextSpan& span : cell.textSpans) buffer->insert_with_attributes(buffer->end(), span.text, span.attributes);
    std::vector<CtWidgetDesc> objects = cell.embeddedWidgets;
    std::stable_sort(objects.begin(), objects.end(), [](const CtWidgetDesc& a, const CtWidgetDesc& b) { return a.getCharOffset() < b.getCharOffset(); });
    for (const CtWidgetDesc& desc : objects) {
        insertObject(buffer, buffer->get_iter_at_offset(std::max(0, desc.getCharOffset())), desc, f_make_object);
    }
    batch.endEditBlock();
}
