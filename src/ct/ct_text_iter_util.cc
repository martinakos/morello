/*
 * ct_text_iter_util.cc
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

#include "ct_text_iter_util.h"
#include "ct_const.h"
#include "ct_list.h"

std::map<std::string, std::string> extractAttributesFromIter(const CtTextIter& iter)
{
    return iter.get_attributes();
}

std::optional<CtString> CtTextIterUtil::iter_get_tag_startingwith(const CtTextIter& iter, const CtString& tag_startwith)
{
    for (const auto& iter_tag : iter.get_tags()) {
        if (str::startswith(iter_tag->property_name(), tag_startwith)) {
            return iter_tag->property_name();
        }
    }
    return std::nullopt;
}

CtString CtTextIterUtil::get_selected_text(const CtTextBufferPtr& pTextBuffer)
{
    CtTextIter iter_sel_start, iter_sel_end;
    if (pTextBuffer->get_selection_bounds(iter_sel_start, iter_sel_end)) {
        return pTextBuffer->get_text(iter_sel_start, iter_sel_end);
    }
    return CtString{};
}

bool CtTextIterUtil::startswith(CtTextIter text_iter, const char* pChar)
{
    const std::u32string text = QString::fromUtf8(pChar).toStdU32String();
    for (size_t i = 0; i < text.size(); ++i) {
        if (text_iter.get_char() != text[i]) return false;
        if (i + 1 < text.size() and not text_iter.forward_char()) return false;
    }
    return true;
}

bool CtTextIterUtil::startswith_url(CtTextIter text_iter)
{
    // look for mailto:anything or alpha://anything
    if (CtTextIterUtil::startswith(text_iter, "mailto:")) {
        return true;
    }
    int curr_state{0};
    while (true) {
        const char32_t curr_char = text_iter.get_char();
        if (0 == curr_state) {
            if (not CtChar::is_alpha(curr_char)) {
                if (':' == curr_char) {
                    ++curr_state;
                }
                else return false;
            }
        }
        else if (1 == curr_state or 2 == curr_state) {
            if ('/' == curr_char) {
                ++curr_state;
            }
            else return false;
        }
        else if (3 == curr_state) {
            return true;
        }
        if (not text_iter.forward_char()) {
            return false;
        }
    }
    return false;
}

bool CtTextIterUtil::rich_text_attributes_update(const CtTextIter& text_iter,
                                                 const CtCurrAttributesMap& curr_attributes,
                                                 CtCurrAttributesMap& delta_attributes)
{
    delta_attributes.clear();
    if (not text_iter.toggles_tag()) return false;
    CtTextIter prev_iter = text_iter;
    const std::map<std::string, std::string> before = prev_iter.backward_char() ? prev_iter.get_attributes() : std::map<std::string, std::string>{};
    const std::map<std::string, std::string> here = text_iter.get_attributes();
    for (const std::string_view property : CtConst::TAG_PROPERTIES) {
        const std::string key{property};
        const auto itBefore = before.find(key);
        const auto itHere = here.find(key);
        const std::string valueBefore = itBefore == before.end() ? "" : itBefore->second;
        const std::string valueHere = itHere == here.end() ? "" : itHere->second;
        if (valueBefore != valueHere) delta_attributes[property] = valueHere;
    }
    for (const auto& currDelta : delta_attributes) {
        const auto keyFound = curr_attributes.find(currDelta.first);
        if (keyFound == curr_attributes.end() or keyFound->second != currDelta.second) return true;
    }
    return false;
}

void CtTextIterUtil::generic_process_slot(const CtConfig* const pCtConfig,
                                          const int start_offset,
                                          const int end_offset,
                                          const CtTextBufferPtr& pTextBuffer,
                                          SerializeFunc f_serialize_func,
                                          const bool list_info/*= false*/)
{
    CtCurrAttributesMap curr_attributes;
    CtCurrAttributesMap delta_attributes;
    for (const auto& tag_property : CtConst::TAG_PROPERTIES) {
        curr_attributes[tag_property].clear();
    }
    CtTextIter curr_start_iter = pTextBuffer->get_iter_at_offset(start_offset);
    CtTextIter curr_end_iter = curr_start_iter;
    CtTextIter real_end_iter = end_offset == -1 ? pTextBuffer->end() : pTextBuffer->get_iter_at_offset(end_offset);

    if (CtTextIterUtil::rich_text_attributes_update(curr_end_iter, curr_attributes, delta_attributes)) {
        for (auto& currDelta : delta_attributes) {
            curr_attributes[currDelta.first] = currDelta.second;
        }
    }

    CtListInfo curr_list_info;
    bool last_was_newline{false};
    if (not curr_end_iter.backward_char()) {
        last_was_newline = true;
    }
    else {
        last_was_newline = '\n' == curr_end_iter.get_char();
        curr_end_iter.forward_char();
    }

    while (curr_end_iter.forward_char()) {
        if (curr_end_iter.compare(real_end_iter) >= 0) {
            break;
        }

        if (list_info and last_was_newline) {
            curr_list_info = CtList{pCtConfig, pTextBuffer}.get_paragraph_list_info(curr_end_iter);
        }

        last_was_newline = '\n' == curr_end_iter.get_char();

        if (CtTextIterUtil::rich_text_attributes_update(curr_end_iter, curr_attributes, delta_attributes) or
            (list_info and last_was_newline))
        {
            f_serialize_func(curr_start_iter, curr_end_iter, curr_attributes, &curr_list_info);
            for (auto& currDelta : delta_attributes) curr_attributes[currDelta.first] = currDelta.second;
            curr_start_iter = curr_end_iter;
        }
    }

    if (curr_start_iter.compare(real_end_iter) < 0) {
        f_serialize_func(curr_start_iter, real_end_iter, curr_attributes, &curr_list_info);
    }
}

const char* CtTextIterUtil::get_text_iter_alignment(const CtTextIter& textIter)
{
    const auto attributes = textIter.get_attributes();
    const auto it = attributes.find(CtConst::TAG_JUSTIFICATION);
    if (it != attributes.end()) {
        for (const char* currAlignType : CtConst::TAG_ALIGNMENTS) {
            if (it->second == currAlignType) return currAlignType;
        }
    }
    return CtConst::TAG_PROP_VAL_LEFT;
}

CtTextDirection CtTextIterUtil::get_direction(const CtTextIter& textIter)
{
    {
        CtTextIter backwards{textIter};
        while (backwards.backward_char()) {
            const char32_t wc = backwards.get_char();
            if ('\n' == wc) {
                break;
            }
            CtTextDirection retDir = CtStrUtil::char_direction(wc);
            if (CtTextDirection::Neutral != retDir) {
                return retDir;
            }
        }
    }
    {
        CtTextIter forwards{textIter};
        while (forwards.forward_char()) {
            const char32_t wc = forwards.get_char();
            if ('\n' == wc) {
                break;
            }
            CtTextDirection retDir = CtStrUtil::char_direction(wc);
            if (CtTextDirection::Neutral != retDir) {
                return retDir;
            }
        }
    }
    return CtTextDirection::Neutral;
}

bool CtTextIterUtil::extend_selection_if_collapsed_text(CtTextIter& iter_sel_end)
{
    CtTextIter iter = iter_sel_end;
    if ('\n' != iter.get_char() or not iter.backward_char()) return false;
    const CtChildAnchorPtr pChildAnchor = iter.get_child_anchor();
    if (not pChildAnchor) return false;
    const CtWidgetDesc desc = pChildAnchor->widget_desc(0);
    const int level = CtStrUtil::is_header_anchor_name(desc.getAnchorName());
    if (CtAnchWidgType::ImageAnchor != desc.type or 0 == level or "coll" != desc.getAnchorState()) return false;
    const CtTextTagTablePtr& pTagTable = iter.get_buffer()->get_tag_table();
    const CtTextTagPtr pTagInvisible = pTagTable->lookup(pTagTable->name_exist_or_create(CtConst::TAG_INVISIBLE, "h" + std::to_string(level)));
    iter = iter_sel_end;
    (void)iter.forward_char();
    if (not iter.has_tag(pTagInvisible)) return false;
    (void)iter.forward_to_tag_toggle(pTagInvisible);
    iter_sel_end = iter;
    return true;
}

int CtTextIterUtil::get_words_count(const CtTextBufferPtr& text_buffer)
{
    if (not text_buffer) {
        return 0;
    }
    return get_words_count(text_buffer->get_text(true));
}

CtString CtTextIterUtil::get_line_content(const CtTextBufferPtr& text_buffer, const int match_end_offset)
{
    CtTextIter line_start = text_buffer->get_iter_at_offset(match_end_offset);
    CtTextIter line_end = line_start;
    if (not line_start.backward_char()) return "";
    while (line_start.get_char() != '\n')
        if (not line_start.backward_char())
            break;
    if (line_start.get_char() == '\n')
        line_start.forward_char();
    while (line_end.get_char() != '\n')
        if (not line_end.forward_char())
            break;
    CtString line_content = text_buffer->get_text(line_start, line_end);
    return line_content.size() <= LINE_CONTENT_LIMIT ?
        line_content : line_content.substr(0u, LINE_CONTENT_LIMIT) + "...";
}

CtString CtTextIterUtil::get_first_line_content(const CtTextBufferPtr& text_buffer)
{
    CtTextIter start_iter = text_buffer->get_iter_at_offset(0);
    while (start_iter.get_char() == '\n')
        if (not start_iter.forward_char())
            return "";
    CtTextIter end_iter = start_iter;
    while (end_iter.get_char() != '\n')
        if (not end_iter.forward_char())
            break;
    CtString line_content = text_buffer->get_text(start_iter, end_iter);
    return line_content.size() <= LINE_CONTENT_LIMIT ?
        line_content : line_content.substr(0u, LINE_CONTENT_LIMIT) + "...";
}

CtString CtTextIterUtil::link_check_around_cursor(const CtTextBufferPtr& pTextBuffer, std::optional<CtTextIter> optTextIter/*= std::nullopt*/)
{
    auto link_check_around_cursor_iter = [](const CtTextIter& text_iter)->CtString{
        auto tags = text_iter.get_tags();
        for (auto& tag : tags) {
            CtString tag_name = tag->property_name();
            if (str::startswith(tag_name, CtConst::TAG_LINK)) {
                return tag_name;
            }
        }
        return "";
    };
    CtTextIter text_iter = optTextIter.has_value() ? optTextIter.value() : pTextBuffer->get_insert()->get_iter();
    CtString tag_name = link_check_around_cursor_iter(text_iter);
    if (tag_name.empty()) {
        if (text_iter.get_char() == ' ' and text_iter.backward_char()) {
            tag_name = link_check_around_cursor_iter(text_iter);
            if (tag_name.empty()) return "";
        }
        else {
            return "";
        }
    }
    auto iter_end = text_iter;
    while (iter_end.forward_char()) {
        CtString ret_tag_name = link_check_around_cursor_iter(iter_end);
        if (ret_tag_name != tag_name) {
            break;
        }
    }
    while (text_iter.backward_char()) {
        CtString ret_tag_name = link_check_around_cursor_iter(text_iter);
        if (ret_tag_name != tag_name) {
            text_iter.forward_char();
            break;
        }
    }
    if (text_iter == iter_end) return "";
    pTextBuffer->move_mark(pTextBuffer->get_insert(), iter_end);
    pTextBuffer->move_mark(pTextBuffer->get_selection_bound(), text_iter);
    return tag_name.substr(5);
}
