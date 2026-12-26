/*
 * ct_text_iter_util.h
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

#include "ct_config.h"
#include "ct_misc_utils.h"
#include "ct_text_buffer.h"
#include <functional>
#include <optional>

namespace CtTextIterUtil {

std::optional<CtString> iter_get_tag_startingwith(const CtTextIter& iter, const CtString& tag_startwith);

bool startswith(CtTextIter text_iter, const char* pChar);

bool startswith_url(CtTextIter text_iter);

CtString get_selected_text(const CtTextBufferPtr& pTextBuffer);

template<class container>
bool startswith_any(CtTextIter text_iter, const container& str_list)
{
    for (const auto& text : str_list) {
        if (startswith(text_iter, std::string{text}.c_str())) return true;
    }
    return false;
}

bool rich_text_attributes_update(const CtTextIter& text_iter, const CtCurrAttributesMap& curr_attributes, CtCurrAttributesMap& delta_attributes);

using SerializeFunc = std::function<void(CtTextIter& start_iter,
                                         CtTextIter& end_iter,
                                         CtCurrAttributesMap& curr_attributes,
                                         CtListInfo* pCurrListInfo)>;
void generic_process_slot(const CtConfig* const pCtConfig,
                          const int start_offset,
                          const int end_offset,
                          const CtTextBufferPtr& pTextBuffer,
                          SerializeFunc serialize_func,
                          const bool list_info = false);

const char* get_text_iter_alignment(const CtTextIter& textIter);

// Direction of the line at textIter
CtTextDirection get_direction(const CtTextIter& textIter);

// When the selection ends in a heading that hides its text, moves the end after the hidden text
bool extend_selection_if_collapsed_text(CtTextIter& iter_sel_end);

int get_words_count(const CtTextBufferPtr& text_buffer);

CtString get_line_content(const CtTextBufferPtr& text_buffer, const int match_end_offset);
CtString get_first_line_content(const CtTextBufferPtr& text_buffer);

// If the cursor is on a link, selects the link and returns its property
CtString link_check_around_cursor(const CtTextBufferPtr& pTextBuffer, std::optional<CtTextIter> optTextIter = std::nullopt);

} // namespace CtTextIterUtil

// The attributes of the document at a position, such as weight: heavy
std::map<std::string, std::string> extractAttributesFromIter(const CtTextIter& iter);
