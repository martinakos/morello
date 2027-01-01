/*
 * ct_clipboard.h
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

#include "ct_node_content.h"
#include "ct_text_buffer.h"
#include <optional>
#include <string>
#include <utility>
#include <vector>

class CtMainWin;
class CtTextView;
class CtTreeIter;
class QMimeData;

// What is copied and pasted. The formats of cherrytree are used too, so that a text can go
// from one program to the other
class CtClipboard
{
public:
    explicit CtClipboard(CtMainWin* pCtMainWin) : _pCtMainWin{pCtMainWin} {}

    // With plain_text the format and the objects are left out
    void copy(CtTextView& view, const bool plain_text = false);
    void cut(CtTextView& view, const bool plain_text = false);
    // It replaces the selected text
    void paste(CtTextView& view, const bool plain_text = false);
    // False when a part of it could not be put there. The user is told what a cell cannot have
    bool paste_mime(CtTextView& view, const QMimeData* pMime, const bool plain_text = false);
    // The caller owns it
    QMimeData* selection_to_mime(const CtTextBufferPtr& pBuffer, const CtTextIter& start, const CtTextIter& end, const bool plain_text = false);

    // A row or a column of a table, as a table of its own
    void table_part_to_clipboard(const CtWidgetDesc& part, const bool is_column);
    // Nothing when the clipboard has something else
    std::optional<CtWidgetDesc> table_part_from_clipboard(const bool is_column);

    void node_link_to_clipboard(const CtTreeIter& node);
    void anchor_link_to_clipboard(const CtTreeIter& node, const CtString& anchor_name);

private:
    std::optional<CtNodeContent> _content_from_mime(const QMimeData* pMime, const CtTextView& view, const bool plain_text);
    CtNodeContent _content_from_text(const CtString& text, const bool with_links);
    CtNodeContent _content_from_uris(const std::vector<CtString>& uris);

    CtMainWin* const _pCtMainWin;
};
