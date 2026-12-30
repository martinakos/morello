/*
 * ct_export2txt.h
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

#include "ct_buffer_converter.h"
#include "ct_filesystem.h"
#include "ct_treestore.h"
#include "ct_types.h"

class CtMainWin;

class CtExport2Txt
{
public:
    explicit CtExport2Txt(CtMainWin* pCtMainWin) : _pCtMainWin{pCtMainWin} {}

    // Also writes it to filepath, when it is not empty
    CtString node_export_to_txt(const CtTreeIter& tree_iter, const fs::path& filepath, const CtExportOptions& export_options, const int sel_start, const int sel_end);
    // One file for each node in export_dir, or all in single_txt_filepath
    void     nodes_all_export_to_txt(const bool all_tree, const fs::path& export_dir, const fs::path& single_txt_filepath, const CtExportOptions& export_options);
    // With check_link_target, for a text that is only a link it is where the link goes
    CtString selection_export_to_txt(const CtTextBufferPtr& text_buffer, const int sel_start, const int sel_end, const bool check_link_target);

    static CtString get_table_plain(const CtWidgetDesc& table);
    static CtString get_latex_plain(const CtWidgetDesc& latex);

private:
    CtMainWin* const _pCtMainWin;
};
