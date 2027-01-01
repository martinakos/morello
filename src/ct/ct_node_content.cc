/*
 * ct_node_content.cc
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

#include "ct_node_content.h"
#include "ct_const.h"
#include <set>
#include <algorithm>
#include <stdexcept>
#include "ct_xml.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"

// Forward declarations to avoid including heavy headers
class CtMainWin;
class CtAnchoredWidget;

namespace str {
    // Forward declare str::xml_escape to avoid including ct_misc_utils.h which pulls in ct_types.h
    // This avoids fs::path template instantiation issues
    std::string xml_escape(const CtString& text);
    CtString sanitize_for_editor(const CtString& text);
    bool startswith(const std::string& str, const std::string& prefix);
}

namespace {

bool is_entity_at(const std::string& xml, size_t pos)
{
    size_t i = pos + 1;
    if (i < xml.size() and xml[i] == '#') {
        ++i;
        const bool isHex = i < xml.size() and xml[i] == 'x';
        if (isHex) ++i;
        const size_t digitsStart = i;
        while (i < xml.size() and (isHex ? std::isxdigit(static_cast<unsigned char>(xml[i]))
                                         : std::isdigit(static_cast<unsigned char>(xml[i])))) ++i;
        return i > digitsStart and i < xml.size() and xml[i] == ';';
    }
    const size_t nameStart = i;
    while (i < xml.size() and std::isalnum(static_cast<unsigned char>(xml[i]))) ++i;
    return i > nameStart and std::isalpha(static_cast<unsigned char>(xml[nameStart])) and i < xml.size() and xml[i] == ';';
}

// Escape the bare '&' anywhere and '<' inside attribute values, which older
// timeline entries stored unescaped
std::string repair_unescaped_xml(const std::string& xml)
{
    std::string out;
    out.reserve(xml.size() + 64);
    bool inTag{false};
    char quote{0};
    for (size_t i = 0; i < xml.size(); ++i) {
        const char ch = xml[i];
        if (quote) {
            if (ch == quote) quote = 0;
            else if (ch == '<') { out += "&lt;"; continue; }
        }
        else if (inTag) {
            if (ch == '"' or ch == '\'') quote = ch;
            else if (ch == '>') inTag = false;
        }
        else if (ch == '<') {
            inTag = true;
        }
        if (ch == '&' and not is_entity_at(xml, i)) { out += "&amp;"; continue; }
        out += ch;
    }
    return out;
}

// Parse, retrying once on a repaired copy if the XML is not well formed
void parse_memory_lenient(CtXmlParser& parser, const CtString& xml)
{
    try {
        parser.parse_memory(xml);
    }
    catch (const CtXmlError&) {
        ctlog::debug("parse_memory_lenient: retrying on repaired XML");
        parser.parse_memory(CtString{repair_unescaped_xml(xml.raw())});
    }
}

} // namespace

// ============================================================================
// CtCellContent
// ============================================================================

CtString CtCellContent::getPlainText() const
{
    CtString result;
    for (const auto& span : textSpans) {
        result += span.text;
    }
    return result;
}

bool CtCellContent::operator==(const CtCellContent& other) const
{
    return textSpans == other.textSpans && embeddedWidgets == other.embeddedWidgets;
}

void CtCellContent::keepOcrOf(const CtCellContent& other)
{
    for (CtWidgetDesc& object : embeddedWidgets) {
        if (CtAnchWidgType::ImagePng != object.type || !object.getProperty("ocr_boxes").empty()) continue;
        for (const CtWidgetDesc& read : other.embeddedWidgets) {
            if (read.type != object.type || read.getProperty("ocr_boxes").empty() || read.getContent() != object.getContent()) continue;
            object.setProperty("ocr_boxes", read.getProperty("ocr_boxes"));
            if (const std::string text = read.getProperty("ocr_text"); !text.empty()) object.setProperty("ocr_text", text);
            break;
        }
    }
}

// Get total character count
size_t CtNodeContent::length() const
{
    size_t total = 0;
    for (const auto& elem : _elements) {
        total += elem.length();
    }
    return total;
}

CtFileOffset CtNodeContent::toFileOffset(const int position) const
{
    int pos{0};
    int chars{0};
    for (const auto& elem : _elements) {
        const int len = static_cast<int>(elem.length());
        if (elem.isTextSpan()) {
            if (pos + len >= position) return CtFileOffset{chars + CtOffset::to_file(elem.textSpan.text, position - pos).value};
            chars += CtOffset::num_chars(elem.textSpan.text);
        }
        else {
            if (pos >= position) break;
            ++chars;
        }
        pos += len;
    }
    return CtFileOffset{chars + (position - pos)};
}

int CtNodeContent::fromFileOffset(const CtFileOffset offset) const
{
    int pos{0};
    int chars{0};
    for (const auto& elem : _elements) {
        if (elem.isTextSpan()) {
            const int numChars = CtOffset::num_chars(elem.textSpan.text);
            if (chars + numChars >= offset.value) return pos + CtOffset::from_file(elem.textSpan.text, CtFileOffset{offset.value - chars});
            chars += numChars;
        }
        else {
            if (chars >= offset.value) break;
            ++chars;
        }
        pos += static_cast<int>(elem.length());
    }
    return pos + (offset.value - chars);
}

// Get plain text without formatting
CtString CtNodeContent::getText() const
{
    CtString result;
    for (const auto& elem : _elements) {
        if (elem.isTextSpan()) {
            result += elem.textSpan.text;
        } else {
            // Widgets are represented as special character (object replacement character)
            result += CtString(1, static_cast<char32_t>(0xFFFC));
        }
    }
    return result;
}

CtString CtNodeContent::getText(const int start, const int end) const
{
    CtString result;
    int elemStart = 0;
    for (const auto& elem : _elements) {
        if (elemStart >= end) break;
        const int elemEnd = elemStart + static_cast<int>(elem.length());
        const int from = std::max(start, elemStart);
        const int to = std::min(end, elemEnd);
        if (from < to) {
            if (elem.isTextSpan()) result += elem.textSpan.text.substr(static_cast<size_t>(from - elemStart), static_cast<size_t>(to - from));
            else result += CtString(1, static_cast<char32_t>(0xFFFC));
        }
        elemStart = elemEnd;
    }
    return result;
}

// Find element at given offset
CtNodeContent::ElementAtOffset CtNodeContent::getElementAtOffset(int offset) const
{
    if (offset < 0 || _elements.empty()) {
        return ElementAtOffset();
    }

    int currentOffset = 0;
    for (size_t i = 0; i < _elements.size(); ++i) {
        const auto& elem = _elements[i];
        int elemLen = static_cast<int>(elem.length());

        if (offset < currentOffset + elemLen) {
            return ElementAtOffset(i, offset - currentOffset);
        }
        currentOffset += elemLen;
    }

    // Offset is at or past the end
    if (offset == currentOffset) {
        // Valid position at end - can insert here
        return ElementAtOffset(_elements.size(), 0);
    }

    return ElementAtOffset();
}

void CtNodeContent::append(const CtString& text, const std::map<std::string, std::string>& attributes)
{
    if (text.empty()) return;
    if (not _elements.empty() and _elements.back().isTextSpan() and _spansHaveSameAttributes(_elements.back().textSpan, CtTextSpan("", attributes))) {
        _elements.back().textSpan.text += text;
    }
    else {
        _elements.push_back(CtContentElement(CtTextSpan(text, attributes)));
    }
}

void CtNodeContent::append(const CtNodeContent& other)
{
    for (const CtContentElement& element : other._elements) {
        if (element.isTextSpan()) append(element.textSpan.text, element.textSpan.attributes);
        else append(element.widget);
    }
}

// Insert text at offset
int CtNodeContent::insertText(int offset, const CtString& text, const std::map<std::string, std::string>& attributes)
{
    if (text.empty()) {
        return offset;
    }

    auto location = getElementAtOffset(offset);

    if (!location.valid) {
        // Offset out of bounds
        if (_elements.empty() && offset == 0) {
            // Empty content, insert at start
            _elements.push_back(CtContentElement(CtTextSpan(text, attributes)));
            return static_cast<int>(text.length());
        }
        ctlog::error("insertText: offset {} out of bounds (elements={}, length={})",
                      offset, _elements.size(), length());
        throw std::out_of_range("Insert offset out of bounds");
    }

    if (location.elementIndex >= _elements.size()) {
        append(text, attributes);
        return offset + static_cast<int>(text.length());
    }

    auto& elem = _elements[location.elementIndex];

    if (elem.isWidget()) {
        // Inserting adjacent to widget - insert new span
        if (location.offsetInElement == 0) {
            // Insert before widget
            _elements.insert(_elements.begin() + location.elementIndex, CtContentElement(CtTextSpan(text, attributes)));
        } else {
            // Insert after widget
            _elements.insert(_elements.begin() + location.elementIndex + 1, CtContentElement(CtTextSpan(text, attributes)));
        }
        _mergeAdjacentSpans(location.elementIndex);
        return offset + static_cast<int>(text.length());
    }

    // Inserting into text span
    auto& span = elem.textSpan;

    if (_spansHaveSameAttributes(span, CtTextSpan("", attributes))) {
        // Same attributes - insert directly
        span.text.insert(location.offsetInElement, text);
        return offset + static_cast<int>(text.length());
    }

    // Different attributes - split the span
    if (location.offsetInElement == 0) {
        // Insert at start of span
        _elements.insert(_elements.begin() + location.elementIndex, CtContentElement(CtTextSpan(text, attributes)));
        _mergeAdjacentSpans(location.elementIndex);
    } else if (location.offsetInElement == span.text.length()) {
        // Insert at end of span
        _elements.insert(_elements.begin() + location.elementIndex + 1, CtContentElement(CtTextSpan(text, attributes)));
        _mergeAdjacentSpans(location.elementIndex);
    } else {
        // Split in middle.  Copy attributes by value before any insert() — the
        // first insert can reallocate _elements and invalidate `span`/`elem`.
        CtString afterText = span.text.substr(location.offsetInElement);
        auto afterAttributes = span.attributes;
        span.text = span.text.substr(0, location.offsetInElement);

        _elements.insert(_elements.begin() + location.elementIndex + 1, CtContentElement(CtTextSpan(text, attributes)));
        _elements.insert(_elements.begin() + location.elementIndex + 2, CtContentElement(CtTextSpan(afterText, afterAttributes)));

        _mergeAdjacentSpans(location.elementIndex);
    }

    return offset + static_cast<int>(text.length());
}

// Delete range
CtDeletedContent CtNodeContent::deleteRange(int start, int length)
{
    CtDeletedContent deleted(start);

    if (length <= 0 || _elements.empty()) {
        return deleted;
    }

    auto startLoc = getElementAtOffset(start);
    if (!startLoc.valid) {
        return deleted;
    }

    int remaining = length;
    size_t currentIndex = startLoc.elementIndex;

    // Handle partial deletion at start if we're in the middle of a text span
    if (startLoc.elementIndex < _elements.size() && startLoc.offsetInElement > 0) {
        auto& elem = _elements[currentIndex];

        if (elem.isTextSpan()) {
            // Partial deletion within a text span
            auto& span = elem.textSpan;
            int elemLen = static_cast<int>(span.length());
            int availableInElem = elemLen - static_cast<int>(startLoc.offsetInElement);
            int toDelete = std::min(remaining, availableInElem);

            CtString deletedText = span.text.substr(startLoc.offsetInElement, toDelete);
            deleted.elements.push_back(CtContentElement(CtTextSpan(deletedText, span.attributes)));

            span.text.erase(startLoc.offsetInElement, toDelete);
            remaining -= toDelete;

            if (span.text.empty()) {
                _elements.erase(_elements.begin() + currentIndex);
                // currentIndex stays the same - next element is now at this index
            } else {
                ++currentIndex;  // Move to next element
            }
        } else {
            // Widget at offset 0 - will be handled in main loop
        }
    }

    // Delete whole elements or parts from their start
    while (remaining > 0 && currentIndex < _elements.size()) {
        auto& elem = _elements[currentIndex];
        int elemLen = static_cast<int>(elem.length());

        if (remaining >= elemLen) {
            // Delete entire element
            deleted.elements.push_back(elem);
            _elements.erase(_elements.begin() + currentIndex);
            remaining -= elemLen;
            // currentIndex stays the same - next element is now at this index
        } else {
            // Partial deletion at end (only possible for text spans)
            if (elem.isTextSpan()) {
                auto& span = elem.textSpan;
                CtString deletedText = span.text.substr(0, remaining);
                deleted.elements.push_back(CtContentElement(CtTextSpan(deletedText, span.attributes)));
                span.text.erase(0, remaining);
                remaining = 0;
            } else {
                // Widget - can't partially delete, shouldn't reach here
                break;
            }
        }
    }

    // Merge adjacent spans with same attributes at deletion point
    if (startLoc.elementIndex > 0) {
        size_t mergeIndex = std::min(startLoc.elementIndex - 1, _elements.size() - 1);
        if (mergeIndex < _elements.size()) {
            _mergeAdjacentSpans(mergeIndex);
        }
    } else if (!_elements.empty()) {
        _mergeAdjacentSpans(0);
    }

    return deleted;
}

// Extract range without modifying content (for capturing deleted content before buffer deletion)
CtDeletedContent CtNodeContent::extractRange(int start, int length) const
{
    CtDeletedContent extracted(start);

    if (length <= 0 || _elements.empty()) {
        return extracted;
    }

    auto startLoc = getElementAtOffset(start);
    if (!startLoc.valid) {
        return extracted;
    }

    int remaining = length;
    size_t currentIndex = startLoc.elementIndex;

    // Handle partial extraction at start if we're in the middle of a text span
    if (startLoc.elementIndex < _elements.size() && startLoc.offsetInElement > 0) {
        const auto& elem = _elements[currentIndex];

        if (elem.isTextSpan()) {
            const auto& span = elem.textSpan;
            int elemLen = static_cast<int>(span.length());
            int availableInElem = elemLen - static_cast<int>(startLoc.offsetInElement);
            int toExtract = std::min(remaining, availableInElem);

            CtString extractedText = span.text.substr(startLoc.offsetInElement, toExtract);
            extracted.elements.push_back(CtContentElement(CtTextSpan(extractedText, span.attributes)));

            remaining -= toExtract;
            ++currentIndex;
        }
    }

    // Extract whole elements or parts from their start
    while (remaining > 0 && currentIndex < _elements.size()) {
        const auto& elem = _elements[currentIndex];
        int elemLen = static_cast<int>(elem.length());

        if (remaining >= elemLen) {
            // Extract entire element
            extracted.elements.push_back(elem);
            remaining -= elemLen;
            ++currentIndex;
        } else {
            // Partial extraction at end (only possible for text spans)
            if (elem.isTextSpan()) {
                const auto& span = elem.textSpan;
                CtString extractedText = span.text.substr(0, remaining);
                extracted.elements.push_back(CtContentElement(CtTextSpan(extractedText, span.attributes)));
                remaining = 0;
            } else {
                // Widget - can't partially extract
                break;
            }
        }
    }

    return extracted;
}

// Apply formatting to range
CtFormatChange CtNodeContent::applyFormat(int start, int length, const std::string& attribute, const std::string& value)
{
    CtFormatChange change;

    if (length <= 0 || _elements.empty()) {
        return change;
    }

    auto startLoc = getElementAtOffset(start);
    if (!startLoc.valid) {
        return change;
    }

    int remaining = length;
    size_t currentIndex = startLoc.elementIndex;

    // Split at start if needed
    if (startLoc.elementIndex < _elements.size() && startLoc.offsetInElement > 0) {
        auto& elem = _elements[currentIndex];
        if (elem.isTextSpan()) {
            _splitSpanAtOffset(currentIndex, startLoc.offsetInElement);
            ++currentIndex;
        }
    }

    // Split at end if needed
    auto endLoc = getElementAtOffset(start + length);
    if (endLoc.valid && endLoc.elementIndex < _elements.size() && endLoc.offsetInElement > 0) {
        auto& elem = _elements[endLoc.elementIndex];
        if (elem.isTextSpan()) {
            _splitSpanAtOffset(endLoc.elementIndex, endLoc.offsetInElement);
        }
    }

    // Apply format to spans in range, tracking text offsets for undo
    currentIndex = getElementAtOffset(start).elementIndex;
    int textOffset = start;

    while (remaining > 0 && currentIndex < _elements.size()) {
        auto& elem = _elements[currentIndex];
        int elemLen = static_cast<int>(elem.length());

        if (elem.isTextSpan()) {
            auto& span = elem.textSpan;
            bool hadAttribute = span.hasAttribute(attribute);
            std::string oldValue = span.getAttribute(attribute);

            change.changes.emplace_back(textOffset, elemLen, oldValue, hadAttribute);
            span.setAttribute(attribute, value);
        }

        textOffset += elemLen;
        remaining -= elemLen;
        ++currentIndex;
    }

    // Merge adjacent spans with same attributes across the whole touched range
    {
        const size_t firstIndex = startLoc.elementIndex > 0 ? startLoc.elementIndex - 1 : 0;
        _mergeAdjacentSpans(firstIndex, currentIndex - firstIndex + 1);
    }

    return change;
}

// Remove formatting from range
CtFormatChange CtNodeContent::removeFormat(int start, int length, const std::string& attribute)
{
    CtFormatChange change;

    if (length <= 0 || _elements.empty()) {
        return change;
    }

    auto startLoc = getElementAtOffset(start);
    if (!startLoc.valid) {
        return change;
    }

    int remaining = length;
    size_t currentIndex = startLoc.elementIndex;

    // Split at start if needed
    if (startLoc.elementIndex < _elements.size() && startLoc.offsetInElement > 0) {
        auto& elem = _elements[currentIndex];
        if (elem.isTextSpan()) {
            _splitSpanAtOffset(currentIndex, startLoc.offsetInElement);
            ++currentIndex;
        }
    }

    // Split at end if needed
    auto endLoc = getElementAtOffset(start + length);
    if (endLoc.valid && endLoc.elementIndex < _elements.size() && endLoc.offsetInElement > 0) {
        auto& elem = _elements[endLoc.elementIndex];
        if (elem.isTextSpan()) {
            _splitSpanAtOffset(endLoc.elementIndex, endLoc.offsetInElement);
        }
    }

    // Remove format from spans in range, tracking text offsets for undo
    currentIndex = getElementAtOffset(start).elementIndex;
    int textOffset = start;

    while (remaining > 0 && currentIndex < _elements.size()) {
        auto& elem = _elements[currentIndex];
        int elemLen = static_cast<int>(elem.length());

        if (elem.isTextSpan()) {
            auto& span = elem.textSpan;
            bool hadAttribute = span.hasAttribute(attribute);
            std::string oldValue = span.getAttribute(attribute);

            change.changes.emplace_back(textOffset, elemLen, oldValue, hadAttribute);
            span.removeAttribute(attribute);
        }

        textOffset += elemLen;
        remaining -= elemLen;
        ++currentIndex;
    }

    // Merge adjacent spans with same attributes across the whole touched range
    {
        const size_t firstIndex = startLoc.elementIndex > 0 ? startLoc.elementIndex - 1 : 0;
        _mergeAdjacentSpans(firstIndex, currentIndex - firstIndex + 1);
    }

    return change;
}

CtFormatChange CtNodeContent::captureFormatState(int start, int length, const std::string& attribute) const
{
    CtFormatChange change;
    if (length <= 0 || _elements.empty()) return change;

    int pos = 0;
    for (const auto& elem : _elements) {
        int elemLen = static_cast<int>(elem.length());
        if (pos + elemLen > start && pos < start + length) {
            if (elem.isTextSpan()) {
                int overlapStart = std::max(pos, start);
                int overlapEnd = std::min(pos + elemLen, start + length);
                int overlapLen = overlapEnd - overlapStart;
                bool had = elem.textSpan.hasAttribute(attribute);
                std::string oldVal = elem.textSpan.getAttribute(attribute);
                change.changes.emplace_back(overlapStart, overlapLen, oldVal, had);
            }
        }
        pos += elemLen;
        if (pos >= start + length) break;
    }
    return change;
}

// Returns true if any text span in [start, start+length) has the given attribute set
bool CtNodeContent::hasAttributeInRange(int start, int length, const std::string& attribute) const
{
    if (length <= 0 || _elements.empty()) return false;

    int pos = 0;
    for (const auto& elem : _elements) {
        int elemLen = static_cast<int>(elem.length());
        if (pos + elemLen > start && pos < start + length) {
            if (elem.isTextSpan() && elem.textSpan.hasAttribute(attribute)) {
                return true;
            }
        }
        pos += elemLen;
        if (pos >= start + length) break;
    }
    return false;
}

// Returns true if any text span in [start, start+length) has the attribute set to value
bool CtNodeContent::hasAttributeValueInRange(int start, int length, const std::string& attribute, const std::string& value) const
{
    if (length <= 0 || _elements.empty()) return false;

    int pos = 0;
    for (const auto& elem : _elements) {
        int elemLen = static_cast<int>(elem.length());
        if (pos + elemLen > start && pos < start + length) {
            if (elem.isTextSpan() && elem.textSpan.getAttribute(attribute) == value) {
                return true;
            }
        }
        pos += elemLen;
        if (pos >= start + length) break;
    }
    return false;
}

// Helper: widget element whose anchor sits exactly at charOffset.
// Resolved by position, not by the desc's "char_offset" property — that
// property is only refreshed by buildContentFromBuffer and goes stale as soon
// as delta commands insert or delete text before the widget.
CtWidgetDesc* CtNodeContent::_widgetAt(int charOffset)
{
    auto loc = getElementAtOffset(charOffset);
    if (!loc.valid || loc.elementIndex >= _elements.size() || loc.offsetInElement != 0) {
        return nullptr;
    }
    auto& elem = _elements[loc.elementIndex];
    return elem.isWidget() ? &elem.widget : nullptr;
}

const CtWidgetDesc* CtNodeContent::_widgetAt(int charOffset) const
{
    return const_cast<CtNodeContent*>(this)->_widgetAt(charOffset);
}

bool CtNodeContent::setWidgetContentData(int charOffset, const std::string& newContent)
{
    CtWidgetDesc* w = _widgetAt(charOffset);
    if (!w) return false;
    w->contentData = newContent;
    return true;
}

bool CtNodeContent::setWidgetTableCell(int charOffset, size_t row, size_t col, const CtString& newText)
{
    CtWidgetDesc* w = _widgetAt(charOffset);
    if (!w || !w->hasTableData() ||
        row >= w->tableData.size() || col >= w->tableData[row].size()) {
        return false;
    }
    w->tableData[row][col] = newText;
    return true;
}

bool CtNodeContent::setWidgetRichTableCell(int charOffset, size_t row, size_t col, const CtCellContent& newContent)
{
    CtWidgetDesc* w = _widgetAt(charOffset);
    if (!w || !w->hasRichTableData() ||
        row >= w->richTableData.size() || col >= w->richTableData[row].size()) {
        return false;
    }
    w->richTableData[row][col] = newContent;
    return true;
}

CtWidgetDesc CtNodeContent::replaceWidget(int charOffset, const CtWidgetDesc& newWidget)
{
    CtWidgetDesc* w = _widgetAt(charOffset);
    if (!w) return CtWidgetDesc(); // not found — type==None
    CtWidgetDesc old = *w;
    *w = newWidget;
    return old;
}

int64_t CtNodeContent::setWidgetTsLastSave(int charOffset, int64_t ts)
{
    CtWidgetDesc* w = _widgetAt(charOffset);
    if (!w) return 0;
    int64_t old = w->getTsLastSave();
    w->setProperty("ts_lastsave", std::to_string(ts));
    return old;
}

CtWidgetDesc CtNodeContent::getWidgetDescAt(int charOffset) const
{
    const CtWidgetDesc* w = _widgetAt(charOffset);
    return w ? *w : CtWidgetDesc(); // not found — type==None
}

// Insert widget
int CtNodeContent::insertWidget(int offset, const CtWidgetDesc& widget)
{
    auto location = getElementAtOffset(offset);

    if (!location.valid) {
        if (_elements.empty() && offset == 0) {
            _elements.push_back(CtContentElement(widget));
            return 0;
        }
        throw std::out_of_range("Insert widget offset out of bounds");
    }

    if (location.elementIndex >= _elements.size()) {
        _elements.push_back(CtContentElement(widget));
        return offset;
    }

    auto& elem = _elements[location.elementIndex];

    if (elem.isWidget() || location.offsetInElement == 0) {
        _elements.insert(_elements.begin() + location.elementIndex, CtContentElement(widget));
    } else if (elem.isTextSpan() && location.offsetInElement == elem.textSpan.text.length()) {
        _elements.insert(_elements.begin() + location.elementIndex + 1, CtContentElement(widget));
    } else {
        // Split text span
        _splitSpanAtOffset(location.elementIndex, location.offsetInElement);
        _elements.insert(_elements.begin() + location.elementIndex + 1, CtContentElement(widget));
    }

    return offset;
}

// Remove widget
CtWidgetDesc CtNodeContent::removeWidget(int offset)
{
    auto location = getElementAtOffset(offset);

    if (!location.valid || location.elementIndex >= _elements.size()) {
        return CtWidgetDesc();
    }

    auto& elem = _elements[location.elementIndex];
    if (!elem.isWidget()) {
        return CtWidgetDesc();
    }

    CtWidgetDesc widget = elem.widget;
    _elements.erase(_elements.begin() + location.elementIndex);

    // Merge adjacent text spans
    if (location.elementIndex > 0 && location.elementIndex < _elements.size()) {
        _mergeAdjacentSpans(location.elementIndex - 1);
    }

    return widget;
}

// Re-insert deleted content
void CtNodeContent::reinsertContent(const CtDeletedContent& deleted)
{
    if (deleted.isEmpty()) {
        return;
    }

    // Split any existing span at the insertion point so element-level
    // insertion lands at the correct character offset
    auto splitLoc = getElementAtOffset(deleted.startOffset);
    if (splitLoc.valid && splitLoc.offsetInElement > 0 &&
        splitLoc.elementIndex < _elements.size() &&
        _elements[splitLoc.elementIndex].isTextSpan()) {
        _splitSpanAtOffset(splitLoc.elementIndex, splitLoc.offsetInElement);
    }

    int offset = deleted.startOffset;
    for (const auto& elem : deleted.elements) {
        auto location = getElementAtOffset(offset);
        if (!location.valid) {
            _elements.push_back(elem);
        } else if (location.elementIndex >= _elements.size()) {
            _elements.push_back(elem);
        } else {
            _elements.insert(_elements.begin() + location.elementIndex, elem);
        }
        offset += static_cast<int>(elem.length());
    }

    // Merge adjacent spans across the whole reinserted range
    const size_t maxPairs = deleted.elements.size() + 1;
    if (deleted.startOffset > 0) {
        auto loc = getElementAtOffset(deleted.startOffset - 1);
        if (loc.valid) {
            _mergeAdjacentSpans(loc.elementIndex, maxPairs);
        }
    } else {
        _mergeAdjacentSpans(0, maxPairs);
    }
}

// Restore previous format state using offset-based span lookup
void CtNodeContent::restoreFormat(int start, int /*length*/, const std::string& attribute, const CtFormatChange& change)
{
    for (const auto& spanChange : change.changes) {
        // Split at span boundaries so we can restore the exact sub-range
        auto loc = getElementAtOffset(spanChange.spanOffset);
        if (!loc.valid) continue;

        // Split at start if mid-span
        if (loc.offsetInElement > 0 && _elements[loc.elementIndex].isTextSpan()) {
            _splitSpanAtOffset(loc.elementIndex, loc.offsetInElement);
            loc = getElementAtOffset(spanChange.spanOffset);
            if (!loc.valid) continue;
        }

        // Split at end if mid-span
        auto endLoc = getElementAtOffset(spanChange.spanOffset + spanChange.spanLength);
        if (endLoc.valid && endLoc.offsetInElement > 0 &&
            endLoc.elementIndex < _elements.size() &&
            _elements[endLoc.elementIndex].isTextSpan()) {
            _splitSpanAtOffset(endLoc.elementIndex, endLoc.offsetInElement);
        }

        // Now restore the attribute on all text spans in [spanOffset, spanOffset+spanLength)
        size_t idx = loc.elementIndex;
        int remaining = spanChange.spanLength;
        while (remaining > 0 && idx < _elements.size()) {
            auto& elem = _elements[idx];
            int elemLen = static_cast<int>(elem.length());
            if (elem.isTextSpan()) {
                if (spanChange.hadAttribute) {
                    elem.textSpan.setAttribute(attribute, spanChange.oldValue);
                } else {
                    elem.textSpan.removeAttribute(attribute);
                }
            }
            remaining -= elemLen;
            ++idx;
        }
    }

    // Merge adjacent spans across the whole restored range
    auto loc = getElementAtOffset(start);
    if (loc.valid) {
        const size_t firstIndex = loc.elementIndex > 0 ? loc.elementIndex - 1 : 0;
        _mergeAdjacentSpans(firstIndex, change.changes.size() * 2 + 2);
    }
}

// Helper: Merge adjacent text spans with same attributes around an edit.
// Only maxPairs non-merging boundaries are inspected from startIndex on;
// walking to the end of the document would make every keystroke O(spans).
void CtNodeContent::_mergeAdjacentSpans(size_t startIndex, size_t maxPairs)
{
    for (size_t pairsLeft = maxPairs; pairsLeft > 0 && startIndex + 1 < _elements.size(); ) {
        auto& current = _elements[startIndex];
        auto& next = _elements[startIndex + 1];

        if (current.isTextSpan() && next.isTextSpan() &&
            _spansHaveSameAttributes(current.textSpan, next.textSpan)) {
            current.textSpan.text += next.textSpan.text;
            _elements.erase(_elements.begin() + startIndex + 1);
        } else {
            ++startIndex;
            --pairsLeft;
        }
    }
}

// Helper: Split text span at offset
void CtNodeContent::_splitSpanAtOffset(size_t elementIndex, size_t offsetInElement)
{
    if (elementIndex >= _elements.size()) {
        return;
    }

    auto& elem = _elements[elementIndex];
    if (!elem.isTextSpan()) {
        return;
    }

    auto& span = elem.textSpan;
    if (offsetInElement == 0 || offsetInElement >= span.text.length()) {
        return;
    }

    CtString afterText = span.text.substr(offsetInElement);
    span.text = span.text.substr(0, offsetInElement);

    _elements.insert(_elements.begin() + elementIndex + 1,
                     CtContentElement(CtTextSpan(afterText, span.attributes)));
}

// Helper: Check if two spans have same attributes
bool CtNodeContent::_spansHaveSameAttributes(const CtTextSpan& a, const CtTextSpan& b) const
{
    return a.attributes == b.attributes;
}

// Parse XML to create content model
CtNodeContent CtNodeContent::fromXml(const CtString& xml)
{
    CtNodeContent content;

    if (xml.empty()) {
        return content;
    }

    try {
        // Remove XML declaration if present (causes issues when wrapping)
        CtString cleanXml = xml;
        size_t declPos = cleanXml.find("<?xml");
        if (declPos != CtString::npos) {
            size_t declEnd = cleanXml.find("?>", declPos);
            if (declEnd != CtString::npos) {
                cleanXml.erase(declPos, declEnd - declPos + 2);
            }
        }

        // Trim whitespace
        size_t startPos{0};
        while (startPos < cleanXml.size() && CtChar::is_space(cleanXml[startPos])) ++startPos;
        cleanXml = cleanXml.substr(startPos);

        // Check if XML already has <node> root - if so, use it directly
        // Otherwise wrap in <node> for parsing
        CtString wrappedXml;
        if (cleanXml.find("<node>") == 0 || cleanXml.find("<node ") == 0) {
            // Already has <node> root, use as-is
            wrappedXml = cleanXml;
        } else {
            // Wrap in <node> root
            wrappedXml = "<node>" + cleanXml + "</node>";
        }

        // Parse XML
        CtXmlParser parser;
        parse_memory_lenient(parser, wrappedXml);

        if (!parser) {
            ctlog::error("CtNodeContent::fromXml: XML parsing failed");
            return content;
        }

        CtXmlElement* root = parser.get_document()->get_root_node();
        if (!root) {
            ctlog::error("CtNodeContent::fromXml: no root element");
            return content;
        }
        return fromXmlElement(root);
    }
    catch (const std::exception& e) {
        ctlog::error("CtNodeContent::fromXml: exception: {}", e.what());
        return content;
    }
}

CtNodeContent CtNodeContent::fromXmlElement(CtXmlElement* root)
{
    CtNodeContent content;
    try {
        CtXmlOffsets::from_file(root);

        // Iterate through child nodes
        for (const CtXmlNode* node : root->get_children()) {
            const CtXmlElement* element = dynamic_cast<const CtXmlElement*>(node);
            if (!element) {
                continue;
            }

            CtString nodeName = element->get_name();

            if (nodeName == "rich_text") {
                // Parse text span
                std::map<std::string, std::string> attributes;

                // Extract attributes
                for (const auto& attr : element->get_attributes()) {
                    attributes[attr->get_name()] = attr->get_value();
                }

                // Extract text content (unescaping is handled by libxml++)
                CtString text;
                const CtXmlTextNode* textNode = element->get_child_text();
                if (textNode) {
                    text = str::sanitize_for_editor(textNode->get_content());
                }

                // Insert text span into content
                content.append(text, attributes);
            }
            else if (nodeName == "encoded_png" || nodeName == "codebox" ||
                     nodeName == "table") {
                // Parse widget
                CtWidgetDesc widget;

                // Determine widget type
                if (nodeName == "encoded_png") {
                    widget.type = CtAnchWidgType::ImagePng;
                } else if (nodeName == "codebox") {
                    widget.type = CtAnchWidgType::CodeBox;
                } else if (nodeName == "table") {
                    const CtString isRichStr  = element->get_attribute_value("is_rich");
                    const CtString isLightStr = element->get_attribute_value("is_light");
                    if (!isRichStr.empty() && isRichStr == "1") {
                        widget.type = CtAnchWidgType::TableRich;
                    } else if (!isLightStr.empty() && isLightStr == "1") {
                        widget.type = CtAnchWidgType::TableLight;
                    } else {
                        widget.type = CtAnchWidgType::TableHeavy;
                    }
                }

                // Extract properties from XML attributes
                for (const auto& attr : element->get_attributes()) {
                    widget.setProperty(attr->get_name(), attr->get_value());
                }
                // anchors, LaTeX and embedded files are written as encoded_png too
                if (widget.type == CtAnchWidgType::ImagePng) {
                    if (!widget.getProperty("anchor").empty()) {
                        widget.type = CtAnchWidgType::ImageAnchor;
                    } else if (widget.getProperty("filename") == "__ct_special.tex") { // CtImageLatex::LatexSpecialFilename
                        widget.type = CtAnchWidgType::ImageLatex;
                    } else if (widget.getProperty("filename") == "__ct_horiz_line") { // CtHorizLine::SpecialFilename
                        widget.type = CtAnchWidgType::HorizLine;
                    } else if (!widget.getProperty("filename").empty()) {
                        widget.type = CtAnchWidgType::ImageEmbFile;
                    }
                }

                // Extract content based on widget type
                if (nodeName == "table") {
                    if (widget.type == CtAnchWidgType::TableRich) {
                        // Rich table: each <cell> contains <rich_text> and widget children
                        for (const CtXmlNode* pNodeRow : element->get_children("row")) {
                            std::vector<CtCellContent> row;
                            for (const CtXmlNode* pNodeCell : static_cast<const CtXmlElement*>(pNodeRow)->get_children("cell")) {
                                const CtXmlElement* cellElem = dynamic_cast<const CtXmlElement*>(pNodeCell);
                                if (cellElem) {
                                    CtCellContent cellContent;
                                    for (const CtXmlNode* pChildNode : cellElem->get_children()) {
                                        const CtXmlElement* childElem = dynamic_cast<const CtXmlElement*>(pChildNode);
                                        if (!childElem) continue;
                                        const std::string childName = childElem->get_name();
                                        if (childName == "rich_text") {
                                            std::map<std::string, std::string> attrs;
                                            for (const auto& attr : childElem->get_attributes()) {
                                                attrs[attr->get_name()] = attr->get_value();
                                            }
                                            CtString text;
                                            const CtXmlTextNode* textNode = childElem->get_child_text();
                                            if (textNode) text = str::sanitize_for_editor(textNode->get_content());
                                            cellContent.textSpans.emplace_back(text, attrs);
                                        }
                                        else if (childName == "encoded_png" || childName == "codebox") {
                                            CtWidgetDesc wd;
                                            if (childName == "encoded_png") {
                                                if (!childElem->get_attribute_value("anchor").empty()) {
                                                    wd.type = CtAnchWidgType::ImageAnchor;
                                                } else if (childElem->get_attribute_value("filename") == "__ct_special.tex") { // CtImageLatex::LatexSpecialFilename
                                                    wd.type = CtAnchWidgType::ImageLatex;
                                                } else if (!childElem->get_attribute_value("filename").empty()) {
                                                    wd.type = CtAnchWidgType::ImageEmbFile;
                                                } else {
                                                    wd.type = CtAnchWidgType::ImagePng;
                                                }
                                            } else {
                                                wd.type = CtAnchWidgType::CodeBox;
                                            }
                                            for (const auto& attr : childElem->get_attributes()) {
                                                wd.setProperty(attr->get_name(), attr->get_value());
                                            }
                                            const CtXmlTextNode* textNode = childElem->get_child_text();
                                            if (textNode) {
                                                wd.contentData = textNode->get_content().raw();
                                                wd.setProperty("_content", wd.contentData);
                                            }
                                            cellContent.embeddedWidgets.push_back(std::move(wd));
                                        }
                                    }
                                    // Fallback: if no children at all, treat as empty
                                    if (cellContent.textSpans.empty() && cellContent.embeddedWidgets.empty()) {
                                        const CtXmlTextNode* pTextNode = cellElem->get_child_text();
                                        const CtString cellText = pTextNode ? pTextNode->get_content() : "";
                                        cellContent.textSpans.emplace_back(cellText);
                                    }
                                    row.push_back(std::move(cellContent));
                                }
                            }
                            if (!row.empty()) {
                                widget.richTableData.push_back(std::move(row));
                            }
                        }
                        // Move header row from last to first
                        if (!widget.richTableData.empty()) {
                            widget.richTableData.insert(widget.richTableData.begin(), widget.richTableData.back());
                            widget.richTableData.pop_back();
                        }
                    } else {
                        // Plain table: each <cell> has a text node
                        for (const CtXmlNode* pNodeRow : element->get_children("row")) {
                            std::vector<CtString> row;
                            for (const CtXmlNode* pNodeCell : static_cast<const CtXmlElement*>(pNodeRow)->get_children("cell")) {
                                const CtXmlElement* cellElem = dynamic_cast<const CtXmlElement*>(pNodeCell);
                                if (cellElem) {
                                    const CtXmlTextNode* pTextNode = cellElem->get_child_text();
                                    const CtString cellContent = pTextNode ? pTextNode->get_content() : "";
                                    row.push_back(cellContent);
                                }
                            }
                            if (!row.empty()) {
                                widget.tableData.push_back(row);
                            }
                        }
                        // Move header row from last to first
                        if (!widget.tableData.empty()) {
                            widget.tableData.insert(widget.tableData.begin(), widget.tableData.back());
                            widget.tableData.pop_back();
                        }
                    }
                } else {
                    // Extract text content for other widgets (images, codeboxes)
                    const CtXmlTextNode* textNode = element->get_child_text();
                    if (textNode) {
                        CtString textContent = textNode->get_content();
                        if (!textContent.empty()) {
                            widget.contentData = textContent.raw();
                            // Keep in properties for backward compatibility during transition
                            widget.setProperty("_content", textContent.raw());
                        }
                    }
                }

                // Insert widget at its char_offset position so the model
                // is correct regardless of whether the XML has text and
                // widgets interleaved or all text first.
                {
                    const int charOff = std::min(widget.getCharOffset(), static_cast<int>(content.length()));
                    content.insertWidget(charOff, widget);
                }
            }
        }

        ctlog::debug("CtNodeContent::fromXml: parsed {} elements", content.getElements().size());
        return content;
    }
    catch (const std::exception& e) {
        // a part of a page must not look like the page
        ctlog::error("CtNodeContent::fromXmlElement: exception: {}", e.what());
        throw;
    }
}

std::vector<CtTextSpan> CtCellContent::spansBetweenObjects() const
{
    std::set<int> objects;
    for (const CtWidgetDesc& object : embeddedWidgets) objects.insert(object.getCharOffset());
    std::vector<CtTextSpan> ret;
    int position{0};
    for (const CtTextSpan& span : textSpans) {
        CtString text = span.text;
        for (;;) {
            while (objects.count(position)) ++position; // an object is one position
            const auto next = objects.upper_bound(position);
            const int left = static_cast<int>(text.length());
            const int length = next == objects.end() ? left : std::min(left, *next - position);
            ret.emplace_back(text.substr(0, static_cast<size_t>(length)), span.attributes);
            position += length;
            if (length == left) break;
            text = text.substr(static_cast<size_t>(length));
        }
    }
    return ret;
}

CtString CtCellContent::toXml() const
{
    CtString xml;
    for (const auto& span : spansBetweenObjects()) {
        xml += "<rich_text";
        for (const auto& attr : span.attributes) {
            if (!attr.second.empty()) {
                xml += " " + attr.first + "=\"" + str::xml_escape(attr.second) + "\"";
            }
        }
        xml += ">";
        xml += str::xml_escape(span.text);
        xml += "</rich_text>";
    }
    std::vector<int> offsets;
    for (const auto& wd : embeddedWidgets) offsets.push_back(wd.getCharOffset());
    std::vector<int*> pOffsets;
    for (int& offset : offsets) pOffsets.push_back(&offset);
    CtXmlOffsets::to_file(getPlainText(), pOffsets);
    for (size_t i = 0; i < embeddedWidgets.size(); ++i) {
        xml += embeddedWidgets[i].toXml(offsets[i]);
    }
    return xml;
}

CtCellContent CtCellContent::fromXml(const CtString& xml)
{
    CtCellContent cell;
    if (xml.empty()) return cell;

    try {
        CtString wrapped = "<cell>" + xml + "</cell>";
        CtXmlParser parser;
        parse_memory_lenient(parser, wrapped);
        if (!parser) return cell;

        CtXmlElement* root = parser.get_document()->get_root_node();
        if (!root) return cell;
        CtXmlOffsets::from_file(root);

        for (const CtXmlNode* node : root->get_children()) {
            const CtXmlElement* elem = dynamic_cast<const CtXmlElement*>(node);
            if (!elem) continue;

            const std::string name = elem->get_name();
            if (name == "rich_text") {
                std::map<std::string, std::string> attrs;
                for (const auto& attr : elem->get_attributes()) {
                    attrs[attr->get_name()] = attr->get_value();
                }
                CtString text;
                const CtXmlTextNode* tn = elem->get_child_text();
                if (tn) text = str::sanitize_for_editor(tn->get_content());
                cell.textSpans.emplace_back(text, attrs);
            }
            else if (name == "encoded_png" || name == "codebox") {
                CtString childXml;
                childXml += "<" + name;
                for (const auto& attr : elem->get_attributes()) {
                    childXml += " " + attr->get_name() + "=\"" + str::xml_escape(attr->get_value()) + "\"";
                }
                const CtXmlTextNode* tn = elem->get_child_text();
                if (tn && !tn->get_content().empty()) {
                    childXml += ">" + tn->get_content() + "</" + name + ">";
                } else {
                    childXml += "/>";
                }
                cell.embeddedWidgets.push_back(CtWidgetDesc::fromXml(childXml));
            }
        }

        if (cell.textSpans.empty() && cell.embeddedWidgets.empty()) {
            const CtXmlTextNode* tn = root->get_child_text();
            cell.textSpans.emplace_back(tn ? CtString(tn->get_content()) : CtString(""));
        }
    }
    catch (const std::exception& e) {
        ctlog::error("CtCellContent::fromXml: {}", e.what());
    }
    return cell;
}

int CtWidgetDesc::_intProperty(const char* key, int defaultValue) const
{
    return CtStrUtil::stoi_or_default(getProperty(key), defaultValue);
}

int64_t CtWidgetDesc::_int64Property(const char* key) const
{
    return CtStrUtil::stoll_or_default(getProperty(key), 0);
}

CtString CtWidgetDesc::toXml(int charOffset) const
{
    CtString xml;
    const std::string offsetStr = (charOffset >= 0) ? std::to_string(charOffset) : "";

    auto emitProp = [&](const std::pair<std::string, std::string>& prop) {
        if (prop.first == "char_offset" && !offsetStr.empty()) {
            xml += " char_offset=\"" + offsetStr + "\"";
        } else {
            xml += " " + prop.first + "=\"" + str::xml_escape(prop.second) + "\"";
        }
    };

    if (type == CtAnchWidgType::ImagePng ||
        type == CtAnchWidgType::ImageAnchor ||
        type == CtAnchWidgType::ImageLatex ||
        type == CtAnchWidgType::ImageEmbFile ||
        type == CtAnchWidgType::HorizLine) {
        xml += "<encoded_png";
        for (const auto& prop : properties) {
            if (prop.first != "_content") emitProp(prop);
        }
        const std::string content = getContent();
        if (!content.empty()) {
            xml += ">";
            xml += content;
            xml += "</encoded_png>";
        } else {
            xml += "/>";
        }
    }
    else if (type == CtAnchWidgType::CodeBox) {
        xml += "<codebox";
        for (const auto& prop : properties) {
            if (prop.first != "_content") emitProp(prop);
        }
        const std::string content = getContent();
        if (!content.empty()) {
            xml += ">";
            xml += str::xml_escape(content);
            xml += "</codebox>";
        } else {
            xml += "/>";
        }
    }
    else if (type == CtAnchWidgType::TableLight ||
             type == CtAnchWidgType::TableHeavy ||
             type == CtAnchWidgType::TableRich) {
        xml += "<table";
        for (const auto& prop : properties) {
            if (prop.first != "_content" && prop.first != "is_rich") emitProp(prop);
        }

        if (type == CtAnchWidgType::TableRich && hasRichTableData()) {
            xml += " is_rich=\"1\">";
            // Data rows first (skip header at index 0), then header last
            for (size_t rowIdx = 1; rowIdx < richTableData.size(); ++rowIdx) {
                xml += "<row>";
                for (const auto& cell : richTableData[rowIdx]) {
                    xml += "<cell>";
                    xml += cell.toXml();
                    xml += "</cell>";
                }
                xml += "</row>";
            }
            if (!richTableData.empty()) {
                xml += "<row>";
                for (const auto& cell : richTableData[0]) {
                    xml += "<cell>";
                    xml += cell.toXml();
                    xml += "</cell>";
                }
                xml += "</row>";
            }
            xml += "</table>";
        } else if (!tableData.empty()) {
            xml += ">";
            for (size_t rowIdx = 1; rowIdx < tableData.size(); ++rowIdx) {
                xml += "<row>";
                for (const auto& cell : tableData[rowIdx]) {
                    xml += "<cell>";
                    xml += str::xml_escape(cell);
                    xml += "</cell>";
                }
                xml += "</row>";
            }
            if (!tableData.empty()) {
                xml += "<row>";
                for (const auto& cell : tableData[0]) {
                    xml += "<cell>";
                    xml += str::xml_escape(cell);
                    xml += "</cell>";
                }
                xml += "</row>";
            }
            xml += "</table>";
        } else {
            xml += "/>";
        }
    }
    return xml;
}

CtWidgetDesc CtWidgetDesc::fromXml(const CtString& xml)
{
    CtWidgetDesc widget;
    if (xml.empty()) return widget;

    try {
        CtString wrapped = "<root>" + xml + "</root>";
        CtXmlParser parser;
        parse_memory_lenient(parser, wrapped);
        if (!parser) return widget;

        const CtXmlElement* root = parser.get_document()->get_root_node();
        if (!root) return widget;

        const CtXmlElement* element = nullptr;
        for (const CtXmlNode* node : root->get_children()) {
            element = dynamic_cast<const CtXmlElement*>(node);
            if (element) break;
        }
        if (!element) return widget;

        const std::string nodeName = element->get_name();

        if (nodeName == "encoded_png") {
            if (!element->get_attribute_value("anchor").empty()) {
                widget.type = CtAnchWidgType::ImageAnchor;
            } else if (element->get_attribute_value("filename") == "__ct_special.tex") {
                widget.type = CtAnchWidgType::ImageLatex;
            } else if (element->get_attribute_value("filename") == "__ct_horiz_line") {
                widget.type = CtAnchWidgType::HorizLine;
            } else if (!element->get_attribute_value("filename").empty()) {
                widget.type = CtAnchWidgType::ImageEmbFile;
            } else {
                widget.type = CtAnchWidgType::ImagePng;
            }
        } else if (nodeName == "codebox") {
            widget.type = CtAnchWidgType::CodeBox;
        } else if (nodeName == "table") {
            const CtString isRichStr = element->get_attribute_value("is_rich");
            const CtString isLightStr = element->get_attribute_value("is_light");
            if (!isRichStr.empty() && isRichStr == "1") {
                widget.type = CtAnchWidgType::TableRich;
            } else if (!isLightStr.empty() && isLightStr == "1") {
                widget.type = CtAnchWidgType::TableLight;
            } else {
                widget.type = CtAnchWidgType::TableHeavy;
            }
        }

        for (const auto& attr : element->get_attributes()) {
            widget.setProperty(attr->get_name(), attr->get_value());
        }

        if (nodeName == "table") {
            if (widget.type == CtAnchWidgType::TableRich) {
                for (const CtXmlNode* pNodeRow : element->get_children("row")) {
                    std::vector<CtCellContent> row;
                    for (const CtXmlNode* pNodeCell : static_cast<const CtXmlElement*>(pNodeRow)->get_children("cell")) {
                        const CtXmlElement* cellElem = dynamic_cast<const CtXmlElement*>(pNodeCell);
                        if (!cellElem) continue;
                        CtString cellXml;
                        for (const CtXmlNode* child : cellElem->get_children()) {
                            const CtXmlElement* childElem = dynamic_cast<const CtXmlElement*>(child);
                            if (!childElem) continue;
                            // Re-serialize child elements for CtCellContent::fromXml
                            const std::string cn = childElem->get_name();
                            cellXml += "<" + cn;
                            for (const auto& a : childElem->get_attributes()) {
                                cellXml += " " + a->get_name() + "=\"" + str::xml_escape(a->get_value()) + "\"";
                            }
                            const CtXmlTextNode* tn = childElem->get_child_text();
                            if (tn && !tn->get_content().empty()) {
                                cellXml += ">" + CtString(cn == "codebox" ? str::xml_escape(tn->get_content()) : tn->get_content().raw()) + "</" + cn + ">";
                            } else {
                                cellXml += "/>";
                            }
                        }
                        if (cellXml.empty()) {
                            const CtXmlTextNode* tn = cellElem->get_child_text();
                            CtCellContent c;
                            c.textSpans.emplace_back(tn ? CtString(tn->get_content()) : CtString(""));
                            row.push_back(std::move(c));
                        } else {
                            row.push_back(CtCellContent::fromXml(cellXml));
                        }
                    }
                    if (!row.empty()) widget.richTableData.push_back(std::move(row));
                }
                if (!widget.richTableData.empty()) {
                    widget.richTableData.insert(widget.richTableData.begin(), widget.richTableData.back());
                    widget.richTableData.pop_back();
                }
            } else {
                for (const CtXmlNode* pNodeRow : element->get_children("row")) {
                    std::vector<CtString> row;
                    for (const CtXmlNode* pNodeCell : static_cast<const CtXmlElement*>(pNodeRow)->get_children("cell")) {
                        const CtXmlElement* cellElem = dynamic_cast<const CtXmlElement*>(pNodeCell);
                        if (cellElem) {
                            const CtXmlTextNode* tn = cellElem->get_child_text();
                            row.push_back(tn ? CtString(tn->get_content()) : CtString(""));
                        }
                    }
                    if (!row.empty()) widget.tableData.push_back(row);
                }
                if (!widget.tableData.empty()) {
                    widget.tableData.insert(widget.tableData.begin(), widget.tableData.back());
                    widget.tableData.pop_back();
                }
            }
        } else {
            const CtXmlTextNode* tn = element->get_child_text();
            if (tn && !tn->get_content().empty()) {
                widget.contentData = tn->get_content().raw();
                widget.setProperty("_content", widget.contentData);
            }
        }
    }
    catch (const std::exception& e) {
        ctlog::error("CtWidgetDesc::fromXml: {}", e.what());
    }
    return widget;
}

// Serialize content model to XML
CtString CtNodeContent::toXml() const
{
    if (_elements.empty()) {
        return "";
    }

    CtString xml;
    int runningOffset = 0; // in characters, as in files

    for (const auto& elem : _elements) {
        if (elem.isTextSpan()) {
            const auto& span = elem.textSpan;

            // Build <rich_text> element
            xml += "<rich_text";

            // Add attributes in TAG_PROPERTIES order for consistent output
            for (const auto& tag_prop : CtConst::TAG_PROPERTIES) {
                auto it = span.attributes.find(std::string(tag_prop));
                if (it != span.attributes.end() && !it->second.empty()) {
                    xml += " " + it->first + "=\"" + str::xml_escape(it->second) + "\"";
                }
            }

            xml += ">";

            // Add text content (XML-escaped)
            xml += str::xml_escape(span.text);
            xml += "</rich_text>";
            runningOffset += CtOffset::num_chars(span.text);
        }
        else {
            xml += elem.widget.toXml(runningOffset);
            runningOffset += 1;
        }
    }

    return xml;
}
