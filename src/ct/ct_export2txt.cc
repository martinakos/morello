/*
 * ct_export2txt.cc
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

#include "ct_export2txt.h"
#include "ct_image.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"

CtString CtExport2Txt::node_export_to_txt(const CtTreeIter& tree_iter, const fs::path& filepath, const CtExportOptions& export_options, const int sel_start, const int sel_end)
{
    const CtTextBufferPtr pTextBuffer = tree_iter.get_node_text_buffer();
    if (not pTextBuffer) throw std::runtime_error(str::format(_("Failed to retrieve the content of the node '%s'"), tree_iter.get_node_name()));
    CtString plain_text;
    if (export_options.include_node_name) {
        plain_text = str::repeat("#", 1 + tree_iter.get_depth()) + CtConst::CHAR_SPACE + tree_iter.get_node_name() + CtConst::CHAR_NEWLINE;
    }
    plain_text += selection_export_to_txt(pTextBuffer, sel_start, sel_end, false/*check_link_target*/);
    plain_text += str::repeat(CtConst::CHAR_NEWLINE, 2);
    if (not filepath.empty() and not CtMiscUtil::text_file_set_contents_add_cr_on_win(filepath.string(), plain_text)) {
        throw std::runtime_error(str::format(_("Write to %s Failed"), filepath.string()));
    }
    return plain_text;
}

void CtExport2Txt::nodes_all_export_to_txt(const bool all_tree, const fs::path& export_dir, const fs::path& single_txt_filepath, const CtExportOptions& export_options)
{
    CtString tree_plain_text;
    std::function<void(const CtTreeIter&)> f_node = [&](const CtTreeIter& tree_iter) {
        if (export_dir.empty()) {
            tree_plain_text += node_export_to_txt(tree_iter, "", export_options, -1, -1);
        }
        else {
            const fs::path filepath = export_dir / CtMiscUtil::get_node_hierarchical_name(tree_iter, "--"/*separator*/,
                true/*for_filename*/, true/*root_to_leaf*/, true/*trail_node_id*/, ".txt"/*trailer*/);
            (void)node_export_to_txt(tree_iter, filepath, export_options, -1, -1);
        }
        for (CtTreeIter child = tree_iter.first_child(); child; ++child) f_node(child);
    };
    CtTreeIter tree_iter = all_tree ? _pCtMainWin->get_tree_store().get_ct_iter_first() : _pCtMainWin->curr_tree_iter();
    for (; tree_iter; ++tree_iter) {
        f_node(tree_iter);
        if (not all_tree) break;
    }
    if (not single_txt_filepath.empty() and not CtMiscUtil::text_file_set_contents_add_cr_on_win(single_txt_filepath.string(), tree_plain_text)) {
        throw std::runtime_error(str::format(_("Write to %s Failed"), single_txt_filepath.string()));
    }
}

CtString CtExport2Txt::selection_export_to_txt(const CtTextBufferPtr& text_buffer, const int sel_start, const int sel_end, const bool check_link_target)
{
    const int start = std::max(0, sel_start);
    const int end = sel_end < 0 ? text_buffer->get_char_count() : sel_end;
    const auto f_text = [&text_buffer](const int from, const int to) {
        return text_buffer->get_text(text_buffer->get_iter_at_offset(from), text_buffer->get_iter_at_offset(to));
    };
    const std::vector<CtWidgetDesc> objects = get_objects(text_buffer, start, end);
    if (check_link_target and objects.empty() and end > start) {
        const auto f_link = [&text_buffer](const int offset) {
            const auto attributes = text_buffer->get_iter_at_offset(offset).get_attributes();
            const auto it = attributes.find(std::string{CtConst::TAG_LINK});
            return attributes.end() != it ? CtString{it->second} : CtString{};
        };
        const CtString link = f_link(start);
        if (not link.empty() and not str::startswith(link, CtConst::LINK_TYPE_NODE) and link == f_link((start + end) / 2) and link == f_link(end - 1)) {
            return _pCtMainWin->get_link_tooltip(link);
        }
    }
    CtString plain_text;
    int from{start};
    for (const CtWidgetDesc& desc : objects) {
        plain_text += f_text(from, desc.getCharOffset());
        if (CtAnchWidgType::HorizLine == desc.type) plain_text += "---";
        else if (CtAnchWidgType::TableRich == desc.type) plain_text += get_table_plain(desc);
        else if (CtAnchWidgType::ImageLatex == desc.type) plain_text += get_latex_plain(desc);
        from = desc.getCharOffset() + 1;
    }
    return plain_text + f_text(from, end);
}

/*static*/CtString CtExport2Txt::get_table_plain(const CtWidgetDesc& table)
{
    CtString table_plain = CtConst::CHAR_NEWLINE;
    for (const auto& row : table.richTableData) {
        table_plain += CtConst::CHAR_PIPE;
        for (const CtCellContent& cell : row) {
            table_plain += CtConst::CHAR_SPACE + cell.getPlainText() + CtConst::CHAR_SPACE + CtConst::CHAR_PIPE;
        }
        table_plain += CtConst::CHAR_NEWLINE;
    }
    return table_plain;
}

/*static*/CtString CtExport2Txt::get_latex_plain(const CtWidgetDesc& latex)
{
    std::string latex_text = latex.getContent();
    static const std::string begin{"\\begin{document}"};
    const size_t begin_doc = latex_text.find(begin);
    const size_t end_doc = latex_text.rfind("\\end{document}");
    if (std::string::npos != begin_doc and std::string::npos != end_doc and end_doc > begin_doc + begin.size()) {
        latex_text = latex_text.substr(begin_doc + begin.size(), end_doc - begin_doc - begin.size());
    }
    return CtConst::CHAR_NEWLINE + str::trim(CtString{latex_text}) + CtConst::CHAR_NEWLINE;
}
