/*
 * ct_list.h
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

#pragma once

#include "ct_text_buffer.h"
#include "ct_types.h"

class CtConfig;

class CtList
{
public:
    CtList(const CtConfig* const pCtConfig,
           CtTextBufferPtr curr_buffer)
     : _pCtConfig{pCtConfig}
     , _curr_buffer{curr_buffer}
    {}

    static int  get_leading_chars_num(CtListType type, int list_info_num);

    void        list_handler(CtListType target_list_num_id);
    CtTextRange list_check_n_remove_old_list_type_leading(CtTextIter iter_start, CtTextIter iter_end);
    CtListInfo  list_get_number_n_level(const CtTextIter iter_first_paragraph);
    int         get_multiline_list_element_end_offset(CtTextIter curr_iter, CtListInfo list_info);
    CtListInfo  get_prev_list_info_on_level(CtTextIter iter_start, int level);
    CtListInfo  get_next_list_info_on_level(CtTextIter iter_start, int level);
    CtListInfo  get_paragraph_list_info(const CtTextIter iter_start_orig, const int count_nl = 0);
    CtTextRange get_paragraph_iters(CtTextIter* force_iter = nullptr);
    bool        is_list_todo_beginning(CtTextIter square_bracket_open_iter);
    void        todo_list_rotate_status(CtTextIter todo_char_iter);
    bool        char_iter_forward_to_newline(CtTextIter& char_iter);
    bool        char_iter_backward_to_newline(CtTextIter& char_iter);
    // The next items become start_num, start_num + 1... as long as they are old_num, old_num + 1... now.
    // Other numbers are not of this list, but dates or years
    void        renumber_following_numbered_items(CtTextIter iter_from, int start_num, int old_num, int level);
    void        list_change_level(CtTextIter iter_insert, const CtListInfo& list_info, bool level_increase);
    bool        selection_indent(CtTextIter iter_sel_start, CtTextIter iter_sel_end, bool level_increase);

private:
    // The new text has the format of the old one, which is not empty
    void        _replace_text(int start_offset, int length, const CtString& text);

    const CtConfig* const _pCtConfig;
    CtTextBufferPtr _curr_buffer;
};
