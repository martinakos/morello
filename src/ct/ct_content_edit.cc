/*
 * ct_content_edit.cc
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

#include "ct_content_edit.h"
#include "ct_base.h"
#include "ct_command.h"
#include "ct_misc_utils.h"
#include <QCryptographicHash>
#include <algorithm>
#include <map>

namespace {

// In the XML of an object, in the place of its data
constexpr const char* SAME_DATA{"same_data"};
// Smaller data is always written
constexpr size_t MIN_SAME_DATA{200};

using DataByHash = std::map<std::string, CtContentData>;

template<class DESC, class FUNC> void for_each_object(DESC& desc, const FUNC& f)
{
    f(desc);
    for (auto& row : desc.richTableData) {
        for (auto& cell : row) {
            for (auto& embedded : cell.embeddedWidgets) for_each_object(embedded, f);
        }
    }
}

std::string hash_of(const CtContentData& data)
{
    return QCryptographicHash::hash(QByteArray::fromStdString(data.str()), QCryptographicHash::Sha1).toHex().toStdString();
}

bool has_large_data(const std::vector<CtContentElement>& elements)
{
    bool ret{false};
    for (const CtContentElement& element : elements) {
        if (element.isWidget()) for_each_object(element.widget, [&ret](const CtWidgetDesc& desc) { ret = ret or desc.contentData.size() >= MIN_SAME_DATA; });
    }
    return ret;
}

DataByHash data_of(const std::vector<CtContentElement>& elements)
{
    DataByHash ret;
    for (const CtContentElement& element : elements) {
        if (not element.isWidget()) continue;
        for_each_object(element.widget, [&ret](const CtWidgetDesc& desc) {
            if (desc.contentData.size() >= MIN_SAME_DATA) ret.emplace(hash_of(desc.contentData), desc.contentData);
        });
    }
    return ret;
}

// T<text>:<name>:<value>:<name>:<value>... or W<XML of the object>, all in base64
std::string write_element(const CtContentElement& element, const DataByHash& there)
{
    if (element.isTextSpan()) {
        std::string ret = "T" + CtBase64::encode(element.textSpan.text);
        for (const auto& [name, value] : element.textSpan.attributes) ret += ":" + CtBase64::encode(name) + ":" + CtBase64::encode(value);
        return ret;
    }
    if (there.empty()) return "W" + CtBase64::encode(element.widget.toXml());
    CtWidgetDesc widget = element.widget;
    for_each_object(widget, [&there](CtWidgetDesc& desc) {
        if (desc.contentData.size() < MIN_SAME_DATA) return;
        const std::string hash = hash_of(desc.contentData);
        if (0u == there.count(hash)) return;
        desc.contentData.clear();
        desc.setProperty(SAME_DATA, hash);
    });
    return "W" + CtBase64::encode(widget.toXml());
}

CtContentElement read_element(const std::string& part)
{
    if (part.empty()) throw CtError{"no element"};
    if ('W' == part.front()) {
        const CtWidgetDesc widget = CtWidgetDesc::fromXml(CtBase64::decode(part.substr(1)));
        if (CtAnchWidgType::None == widget.type) throw CtError{"no object"};
        return CtContentElement{widget};
    }
    if ('T' != part.front()) throw CtError{"unknown element"};
    const std::vector<std::string> fields = str::split(part.substr(1), ":");
    CtTextSpan span{CtBase64::decode(fields.at(0))};
    for (size_t i = 1; i + 1 < fields.size(); i += 2) span.attributes[CtBase64::decode(fields[i])] = CtBase64::decode(fields[i + 1]);
    return CtContentElement{span};
}

// A step as it was read
struct Step
{
    Step(const std::vector<std::string>& parts, const size_t first)
     : start{std::stoi(parts.at(first))}
    {
        const size_t numBefore = std::stoul(parts.at(first + 1u));
        for (size_t i = first + 2u; i < parts.size(); ++i) (i < first + 2u + numBefore ? before : after).push_back(read_element(parts[i]));
        if (before.size() != numBefore) throw CtError{"elements are missing"};
    }
    int start;
    std::vector<CtContentElement> before, after;
};

CtNodeContent content_of(const std::vector<CtContentElement>& elements)
{
    CtNodeContent ret;
    for (const CtContentElement& element : elements) {
        if (element.isTextSpan()) ret.append(element.textSpan.text, element.textSpan.attributes);
        else ret.append(element.widget);
    }
    return ret;
}

int num_chars(const CtNodeContent& content) { return content.toFileOffset(static_cast<int>(content.length())).value; }

void replace(CtNodeContent& content, const int start, const int length, const std::vector<CtContentElement>& with)
{
    (void)content.deleteRange(start, length);
    CtDeletedContent added{start};
    added.elements = with;
    content.reinsertContent(added);
}

} // namespace

CtContentEdit::CtContentEdit(const CtNodeContent& before, const CtNodeContent& after)
 : _change{CtDeltaEngine::changedRange(before, after)}
 , _textBefore{qHash(before.getText())}
 , _textAfter{qHash(after.getText())}
{
    if (_change.start < 0) return;
    _changeInFile = CtContentChange{after.toFileOffset(_change.start).value, before.toFileOffset(_change.endBefore).value, after.toFileOffset(_change.endAfter).value};
    _before = before.extractRange(_change.start, _change.endBefore - _change.start).elements;
    _after = after.extractRange(_change.start, _change.endAfter - _change.start).elements;
}

/*static*/CtNodeContent CtContentEdit::as_in_page(const CtNodeContent& content)
{
    const auto f_in_page = [](const CtString& text) { return str::sanitize_for_editor(str::replace(text, "\r\n", "\n")); };
    if (const CtString text = content.getText(); text == f_in_page(text)) return content;
    CtNodeContent ret;
    for (const CtContentElement& element : content.getElements()) {
        if (element.isTextSpan()) ret.append(f_in_page(element.textSpan.text), element.textSpan.attributes);
        else ret.append(element.widget);
    }
    return ret;
}

/*static*/CtNodeContent CtContentEdit::from_cell(const CtCellContent& cell)
{
    std::vector<CtWidgetDesc> objects = cell.embeddedWidgets;
    std::stable_sort(objects.begin(), objects.end(), [](const CtWidgetDesc& a, const CtWidgetDesc& b) { return a.getCharOffset() < b.getCharOffset(); });
    CtNodeContent ret;
    int position{0};
    auto itObject = objects.begin();
    const auto f_objects_here = [&]() {
        for (; itObject != objects.end() and itObject->getCharOffset() <= position; ++itObject, ++position) ret.append(*itObject);
    };
    f_objects_here();
    for (const CtTextSpan& span : cell.textSpans) {
        CtString text = span.text;
        while (not text.empty()) {
            const int left = static_cast<int>(text.length());
            const int length = itObject == objects.end() ? left : std::min(left, itObject->getCharOffset() - position);
            ret.append(text.substr(0, static_cast<size_t>(length)), span.attributes);
            text = text.substr(static_cast<size_t>(length));
            position += length;
            f_objects_here();
        }
    }
    for (; itObject != objects.end(); ++itObject) ret.append(*itObject);
    return ret;
}

/*static*/CtCellContent CtContentEdit::to_cell(const CtNodeContent& content)
{
    CtCellContent ret;
    int position{0};
    for (const CtContentElement& element : content.getElements()) {
        if (element.isWidget()) {
            ret.embeddedWidgets.push_back(element.widget);
            ret.embeddedWidgets.back().setProperty("char_offset", std::to_string(position));
        }
        else if (not ret.textSpans.empty() and ret.textSpans.back().attributes == element.textSpan.attributes) ret.textSpans.back().text += element.textSpan.text;
        else ret.textSpans.push_back(element.textSpan);
        position += static_cast<int>(element.length());
    }
    return ret;
}

CtNodeContent CtContentEdit::_replaced(const CtNodeContent& content, const int end, const std::vector<CtContentElement>& with, const size_t text) const
{
    CtNodeContent ret = as_in_page(content);
    if (text != qHash(ret.getText())) throw CtTextChangedError{"the text is different"};
    if (_change.start >= 0) replace(ret, _change.start, end - _change.start, with);
    return ret;
}

/*static*/bool CtContentEdit::have_same_data(const CtWidgetDesc& before, const CtWidgetDesc& after)
{
    const std::vector<CtContentElement> a{CtContentElement{before}}, b{CtContentElement{after}};
    if (not has_large_data(a) or not has_large_data(b)) return false;
    const DataByHash inA = data_of(a), inB = data_of(b);
    return std::any_of(inA.begin(), inA.end(), [&inB](const auto& data) { return inB.count(data.first) > 0u; });
}

/*static*/std::string CtContentEdit::serialize(const int startInFile, const std::vector<CtContentElement>& before, const std::vector<CtContentElement>& after)
{
    DataByHash inBefore, inAfter;
    if (has_large_data(before) and has_large_data(after)) {
        inBefore = data_of(before);
        inAfter = data_of(after);
    }
    std::string ret = std::to_string(std::max(0, startInFile)) + "|" + std::to_string(before.size());
    for (const CtContentElement& element : before) ret += "|" + write_element(element, inAfter);
    for (const CtContentElement& element : after) ret += "|" + write_element(element, inBefore);
    return ret;
}

/*static*/bool CtContentEdit::replay(CtNodeContent& content, const std::vector<std::string>& parts, const size_t first, const bool isForward)
{
    Step step{parts, first};
    const CtNodeContent removed = content_of(isForward ? step.before : step.after);
    std::vector<CtContentElement>& added = isForward ? step.after : step.before;
    const int start = content.fromFileOffset(CtFileOffset{step.start}), length = static_cast<int>(removed.length());
    if (removed.getText() != content.getText(start, start + length)) return false;
    bool isComplete{true};
    std::optional<DataByHash> there;
    for (CtContentElement& element : added) {
        if (not element.isWidget()) continue;
        for_each_object(element.widget, [&](CtWidgetDesc& desc) {
            const std::string hash = desc.getProperty(SAME_DATA);
            if (hash.empty()) return;
            if (not there) there = data_of(content.extractRange(start, length).elements);
            const auto it = there->find(hash);
            if (it == there->end()) { isComplete = false; return; }
            desc.contentData = it->second;
            desc.properties.erase(SAME_DATA);
        });
    }
    if (not isComplete) return false;
    replace(content, start, length, added);
    return true;
}

/*static*/std::optional<std::string> CtContentEdit::join(const std::vector<std::string>& older, const std::vector<std::string>& newer, const size_t first)
{
    const Step a{older, first}, b{newer, first};
    const CtNodeContent addedA = content_of(a.after), addedB = content_of(b.after), deletedA = content_of(a.before), deletedB = content_of(b.before);
    const auto f_joined = [](const CtNodeContent& one, const CtNodeContent& two) {
        CtNodeContent ret = one;
        ret.append(two);
        return ret.getElements();
    };
    if (deletedA.isEmpty() and deletedB.isEmpty() and b.start == a.start + num_chars(addedA)) return serialize(a.start, {}, f_joined(addedA, addedB));
    if (not addedA.isEmpty() or not addedB.isEmpty()) return std::nullopt;
    // the Delete key, and Backspace
    if (b.start == a.start) return serialize(a.start, f_joined(deletedA, deletedB), {});
    if (b.start + num_chars(deletedB) == a.start) return serialize(b.start, f_joined(deletedB, deletedA), {});
    return std::nullopt;
}

/*static*/std::string CtContentEdit::describe(const CtString& oldText, const CtString& newText)
{
    std::string description;
    if (newText.length() > oldText.length()) {
        // Text was added
        size_t addedLen = newText.length() - oldText.length();

        // Find where text was added by comparing from start
        size_t diffPos = 0;
        while (diffPos < oldText.length() && diffPos < newText.length() &&
               oldText[diffPos] == newText[diffPos]) {
            diffPos++;
        }

        CtString addedText = newText.substr(diffPos, addedLen);

        if (addedText == "\n") {
            description += "Type newline";
        } else if (addedText.find('\n') != CtString::npos) {
            description += "Type text with newlines";
        } else {
            CtString displayText = addedText;
            if (displayText.length() > 1 && displayText[displayText.length() - 1] == ' ') {
                if (displayText.length() < 2 || displayText[displayText.length() - 2] != ' ') {
                    displayText = displayText.substr(0, displayText.length() - 1);
                }
            }
            if (displayText.length() > 30) {
                description += "Type \"" + displayText.substr(0, 30).raw() + "...\"";
            } else {
                description += "Type \"" + displayText.raw() + "\"";
            }
        }
    }
    else if (oldText.length() > newText.length()) {
        size_t deletedLen = oldText.length() - newText.length();
        description += "Delete " + std::to_string(deletedLen) + " chars";
    }
    else {
        description += "Edit text";
    }

    return description;
}
