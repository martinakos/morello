/*
 * ct_buffer_converter.cc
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

// An object is hidden, or part of a link, with the text around it: before is the format of the text before it
static std::map<std::string, std::string> attributes_between(const std::map<std::string, std::string>& before, std::vector<CtContentElement>::const_iterator it, const std::vector<CtContentElement>::const_iterator end)
{
    const auto next = std::find_if(it, end, [](const CtContentElement& elem) { return elem.isTextSpan(); });
    return next == end ? std::map<std::string, std::string>{} : common_attributes(before, next->textSpan.attributes);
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

bool isSameObject(const CtWidgetDesc& a, const CtWidgetDesc& b)
{
    if (a.type != b.type or a.contentData != b.contentData or a.tableData != b.tableData or a.richTableData != b.richTableData) return false;
    const auto f_next = [](auto it, const auto end) {
        while (it != end and it->first == "char_offset") ++it;
        return it;
    };
    auto itA = f_next(a.properties.begin(), a.properties.end()), itB = f_next(b.properties.begin(), b.properties.end());
    while (itA != a.properties.end() and itB != b.properties.end()) {
        if (*itA != *itB) return false;
        itA = f_next(std::next(itA), a.properties.end());
        itB = f_next(std::next(itB), b.properties.end());
    }
    return itA == a.properties.end() and itB == b.properties.end();
}

// How many positions two contents have in common from the start, or from the end
template<class IT> static int common_positions(IT itA, const IT endA, IT itB, const IT endB, const bool from_end)
{
    int common{0};
    int usedA{0}, usedB{0}; // of the current texts
    while (itA != endA and itB != endB) {
        if (itA->isTextSpan() != itB->isTextSpan()) break;
        if (itA->isWidget()) {
            if (not isSameObject(itA->widget, itB->widget)) break;
            ++itA; ++itB; ++common;
            continue;
        }
        const CtTextSpan& a = itA->textSpan;
        const CtTextSpan& b = itB->textSpan;
        const int sizeA = static_cast<int>(a.text.size()), sizeB = static_cast<int>(b.text.size());
        const int length = std::min(sizeA - usedA, sizeB - usedB);
        if (length > 0 and a.attributes != b.attributes) break;
        const QChar* const pA = a.text.constData();
        const QChar* const pB = b.text.constData();
        int equal{0};
        if (from_end) while (equal < length and pA[sizeA - usedA - 1 - equal] == pB[sizeB - usedB - 1 - equal]) ++equal;
        else while (equal < length and pA[usedA + equal] == pB[usedB + equal]) ++equal;
        common += equal;
        if (equal < length) break;
        usedA += length;
        usedB += length;
        if (usedA == sizeA) { ++itA; usedA = 0; }
        if (usedB == sizeB) { ++itB; usedB = 0; }
    }
    return common;
}

void updateBufferFromContent(const CtNodeContent& current, const CtNodeContent& content, const CtTextBufferPtr& buffer)
{
    if (not buffer) return;
    const auto& oldElements = current.getElements();
    const auto& elements = content.getElements();
    const int oldLength = static_cast<int>(current.length()), newLength = static_cast<int>(content.length());
    int start = common_positions(oldElements.begin(), oldElements.end(), elements.begin(), elements.end(), false/*from_end*/);
    if (start == oldLength and start == newLength) return;
    // an emoji is two positions, and is replaced whole
    if (start > 0 and buffer->document()->characterAt(start - 1).isHighSurrogate()) --start;
    int same = std::min(common_positions(oldElements.rbegin(), oldElements.rend(), elements.rbegin(), elements.rend(), true/*from_end*/),
                        std::min(oldLength, newLength) - start);
    if (same > 0 and buffer->document()->characterAt(oldLength - same).isLowSurrogate()) --same;
    {
        QTextCursor batch{buffer->document()};
        batch.beginEditBlock();
        (void)buffer->erase(buffer->get_iter_at_offset(start), buffer->get_iter_at_offset(oldLength - same));
        int position{0};
        std::map<std::string, std::string> before;
        for (auto it = elements.begin(); it != elements.end() and position < newLength - same; ++it) {
            const int length = static_cast<int>(it->length());
            if (it->isTextSpan()) {
                const int from = std::max(start, position), to = std::min(newLength - same, position + length);
                if (from < to) {
                    (void)buffer->insert_with_only_attributes(buffer->get_iter_at_offset(from), it->textSpan.text.substr(static_cast<size_t>(from - position), static_cast<size_t>(to - from)), it->textSpan.attributes);
                }
                before = it->textSpan.attributes;
            }
            else if (position >= start) {
                const std::map<std::string, std::string> attributes = object_attributes(it->widget, attributes_between(before, it, elements.end()));
                (void)buffer->create_child_anchor(buffer->get_iter_at_offset(position), it->widget, &attributes);
            }
            position += length;
        }
        batch.endEditBlock();
    }
    const CtNodeContent result = buildContentFromBuffer(buffer);
    const auto& now = result.getElements();
    if (static_cast<int>(result.length()) != newLength or
        common_positions(now.begin(), now.end(), elements.begin(), elements.end(), false/*from_end*/) != newLength)
    {
        ctlog::debug("{}: the whole page is built again", __FUNCTION__);
        buildBufferFromContent(content, buffer);
    }
}

int insertContent(const CtTextBufferPtr& buffer, int offset, const CtNodeContent& content)
{
    if (not buffer) return offset;
    QTextCursor batch{buffer->document()};
    batch.beginEditBlock();
    const auto& elements = content.getElements();
    const std::map<std::string, std::string> around = attributes_around(buffer, offset);
    // What is put at the start of a line takes the format of the line: all that is behind the last line end
    const std::map<std::string, std::string> ofLine = buffer->line_attributes_at(offset);
    const CtTextIter place = buffer->get_iter_at_offset(offset);
    const bool isStartOfText = place.starts_line() and not place.ends_line();
    int numBefore{0};
    if (isStartOfText or not ofLine.empty()) {
        int position{0};
        for (const CtContentElement& element : elements) {
            const size_t lineEnd = element.isTextSpan() ? element.textSpan.text.rfind("\n") : CtString::npos;
            if (CtString::npos != lineEnd) numBefore = position + static_cast<int>(lineEnd) + 1;
            position += static_cast<int>(element.length());
        }
    }
    const int startOffset = offset;
    const auto f_insert = [&](const CtString& text, std::map<std::string, std::string> attributes) {
        if (text.empty()) return;
        if (offset - startOffset >= numBefore) {
            if (isStartOfText) for (const char* const property : {CtConst::TAG_JUSTIFICATION, CtConst::TAG_INDENT}) attributes.erase(property);
            attributes.insert(ofLine.begin(), ofLine.end());
        }
        attributes.insert(around.begin(), around.end()); // its own format comes first
        offset = buffer->insert_with_attributes(buffer->get_iter_at_offset(offset), text, attributes).get_offset();
    };
    std::map<std::string, std::string> before;
    for (auto it = elements.begin(); it != elements.end(); ++it) {
        if (it->isTextSpan()) {
            const CtString& text = it->textSpan.text;
            const size_t numFirst = std::min(text.size(), static_cast<size_t>(std::max(0, numBefore - (offset - startOffset))));
            f_insert(text.substr(0, numFirst), it->textSpan.attributes);
            f_insert(text.substr(numFirst), it->textSpan.attributes);
            before = it->textSpan.attributes;
        }
        else if (it->isWidget()) {
            std::map<std::string, std::string> attributes = attributes_between(before, it, elements.end());
            attributes.insert(around.begin(), around.end());
            attributes = object_attributes(it->widget, attributes);
            if (const auto itLine = ofLine.find(CtConst::TAG_JUSTIFICATION); itLine != ofLine.end() and offset - startOffset >= numBefore) attributes[itLine->first] = itLine->second;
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
    int offset{0};
    buffer->for_each_run(start, end, [&content, &offset](const int/*offset*/, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
        if (pAnchor) content.append(object_desc(pAnchor, offset, attributes));
        else content.append(text, attributes);
        offset += pAnchor ? 1 : static_cast<int>(text.size());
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
