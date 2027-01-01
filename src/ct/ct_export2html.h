/*
 * ct_export2html.h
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
#include "ct_busy_window.h"
#include "ct_config.h"
#include "ct_filesystem.h"
#include "ct_headings.h"
#include "ct_treestore.h"
#include "ct_types.h"
#include <list>
#include <optional>
#include <set>

class CtMainWin;

class CtExport2Html
{
public:
    explicit CtExport2Html(CtMainWin* pCtMainWin);

    static CtString html_process_slot(const CtConfig* const pCtConfig,
                                      CtMainWin* const pCtMainWin, // the unit tests may pass nullptr here!
                                      const int start_offset,
                                      const int end_offset,
                                      const CtTextBufferPtr& curr_buffer,
                                      const bool single_file);

    // The exports of nodes show how far they are from now on, and throw CtExportStopped when the user stops them
    void     show_progress(size_t numNodes);
    void     node_export_to_html(const CtTreeIter& tree_iter, const CtExportOptions& options, const CtString& index, const int sel_start, const int sel_end);
    void     nodes_all_export_to_multiple_html(const bool all_tree, const CtExportOptions& options);
    void     nodes_all_export_to_single_html(const bool all_tree, const CtExportOptions& options);
    // For the clipboard: the pictures are inside the text
    CtString selection_export_to_html(const CtTextBufferPtr& text_buffer, const CtTextIter& start_iter, const CtTextIter& end_iter);
    CtString table_export_to_html(const CtWidgetDesc& table);
    // Makes the folder of the export, and gives its path: without overwrite it gets a number when there is one with this name
    fs::path prepare_html_folder(const fs::path& dir_place, const fs::path& new_folder, const bool export_overwrite);

    static std::string link_process_filepath(const std::string& filepath_raw, const std::string& relative_to, const bool forHtml);
    static std::string link_process_folderpath(const std::string& folderpath_raw, const std::string& relative_to, const bool forHtml);

private:
    // What is being written. Without a node it is for the clipboard
    struct Page {
        const CtTreeIter* pNode{nullptr};
        bool              single_file{false};
        int               images_count{0};
    };
    // The text and the objects between two offsets. The lines are separated by \n
    CtString _get_text_html(const CtTextBufferPtr& pBuffer, const int start, const int end, Page& page);
    CtString _get_object_html(const CtWidgetDesc& desc, Page& page);
    CtString _get_page_html(const CtTreeIter& tree_iter, const int sel_start, const int sel_end, const bool single_file);
    CtString _get_embfile_html(const CtWidgetDesc& desc, const CtTreeIter& tree_iter);
    CtString _get_image_html(const CtWidgetDesc& desc, Page& page);
    CtString _get_canvases_html(const CtTreeIter& tree_iter, Page& page);
    CtString _get_table_html(const CtWidgetDesc& table, Page& page);
    CtString _get_doc_css() const;
    void     _step();
    CtString _get_node_icon_html(const CtTreeIter& tree_iter);
    void     _tree_links_text_iter(const CtTreeIter& tree_iter, CtString& tree_links_text, const bool index_in_page);
    void     _write_file(const fs::path& filepath, const CtString& html_text) const;

    static CtString _wrap_html_line(CtString line, const bool is_rtl);
    static int _html_process_list_info_change(CtString& html,
                                              std::list<CtListType>& nested_list_types,
                                              CtListInfo* pListInfoFrom,
                                              const CtListInfo* pListInfoTo);
    static CtString _html_text_serialize(CtMainWin* const pCtMainWin,
                                         const CtTextIter& start_iter,
                                         const CtTextIter& end_iter,
                                         const CtCurrAttributesMap& curr_attributes,
                                         const bool single_file);
    static std::string _heading_name(int64_t node_id, const CtHeading& heading);
    static std::string _get_href_from_link_prop_val(CtMainWin* const pCtMainWin, const CtString& link_prop_val, const bool single_file);
    static CtString _get_html_filename(const CtTreeIter& tree_iter);

    CtMainWin* const _pCtMainWin;
    const CtConfig* const _pCtConfig;
    fs::path _export_dir;
    fs::path _images_dir;
    fs::path _embed_dir;
    fs::path _res_dir;
    std::set<std::string> _exported_icon_names;
    std::set<std::string> _embfile_names; // in lower case
    std::optional<CtBusyWindow> _busy;
    size_t _numNodes{0}, _numDone{0};
};
