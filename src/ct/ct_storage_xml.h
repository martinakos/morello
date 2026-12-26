/*
 * ct_storage_xml.h
 *
 * Copyright 2009-2026
 * Giuseppe Penone <giuspen@gmail.com>
 * Evgenii Gurianov <https://github.com/txe>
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

#include "ct_types.h"
#include "ct_widgets.h"
#include "ct_filesystem.h"
#include "ct_node_content.h"
#include "ct_drawing.h"
#include <glibmm/refptr.h>
#include <gtkmm/treeiter.h>
#include <gtkmm/textbuffer.h>

namespace xmlpp {

class Element;
class Node;

} // namespace xmlpp

class CtAnchoredWidget;
class CtMainWin;
class CtTreeIter;
class CtStorageCache;

class CtStorageXml : public CtStorageEntity
{
public:
    CtStorageXml(CtMainWin* pCtMainWin)
     : _pCtMainWin{pCtMainWin}
    {}

    void close_connect() override {}
    void reopen_connect() override {}
    void test_connection() override {}
    void try_reopen() override {}
    void vacuum() override {}

    static std::unique_ptr<CtXmlParser> get_parser(const fs::path& file_path);
    static std::unique_ptr<CtXmlParser> get_parser_header_only(const fs::path &file_path);

    bool populate_treestore(const fs::path& file_path, CtString& error) override;
    bool save_treestore(const fs::path& file_path,
                        const CtStorageSyncPending& syncPending,
                        CtString& error,
                        const CtExporting export_type,
                        const std::map<int64_t, int64_t>* pExpoMasterReassign = nullptr,
                        const int start_offset = 0,
                        const int end_offset = -1) override;
    void import_nodes(const fs::path& path, const CtTreeRowIter& parent_iter) override;

    CtTextBufferPtr get_delayed_text_buffer(const int64_t node_id,
                                                          const std::string& syntax,
                                                          std::list<CtAnchoredWidget*>& widgets) const override;

    fs::path get_embedded_filepath(const CtTreeIter&/*ct_tree_iter*/, const std::string&/*filename*/) const override { return ""; }

private:
    void _nodes_to_xml(CtTreeIter* ct_tree_iter,
                       CtXmlElement* p_node_parent,
                       CtStorageCache* storage_cache,
                       const CtExporting export_type,
                       const std::map<int64_t, int64_t>* pExpoMasterReassign = nullptr,
                       const int start_offset = 0,
                       const int end_offset =-1);

private:
    CtMainWin* const _pCtMainWin;
    mutable CtDelayedTextBufferMap _delayed_text_buffers;
};

class CtStorageXmlHelper
{
public:
    CtStorageXmlHelper(CtMainWin* pCtMainWin)
     : _pCtMainWin{pCtMainWin}
    {}

    CtXmlElement* node_to_xml(const CtTreeIter* ct_tree_iter,
                                CtXmlElement* p_node_parent,
                                const std::string& multifile_dir,
                                CtStorageCache* storage_cache,
                                const CtExporting export_type,
                                const std::map<int64_t, int64_t>* pExpoMasterReassign = nullptr,
                                const int start_offset = 0,
                                const int end_offset = -1);
    CtTreeRowIter node_from_xml(const CtXmlElement* xml_element,
                                const int64_t sequence,
                                const CtTreeRowIter parent_iter,
                                const int64_t new_id,
                                bool* pHasDuplicatedId,
                                bool* pIsSharedNonMaster,
                                std::map<int64_t,int64_t>* pImportedIdsRemap,
                                CtDelayedTextBufferMap& delayed_text_buffers,
                                const bool isDryRun,
                                const std::string& multifile_dir);

    CtTextBufferPtr create_buffer_and_widgets_from_xml(const CtXmlElement* parent_xml_element,
                                                                     const CtString& syntax,
                                                                     std::list<CtAnchoredWidget*>& widgets,
                                                                     CtTextIter* text_insert_pos,
                                                                     const int force_offset,
                                                                     const std::string& multifile_dir);

    bool get_text_buffer_one_slot_from_xml(CtTextBufferPtr buffer,
                                           CtXmlNode* slot_node,
                                           std::list<CtAnchoredWidget*>& widgets,
                                           CtTextIter* text_insert_pos,
                                           const int force_offset,
                                           const std::string& multifile_dir,
                                           const CtString& overrideJustification = "");

    CtTextBufferPtr create_buffer_no_widgets(const CtString& syntax, const char* xml_content);

    bool populate_table_matrix(CtTableMatrix& tableMatrix,
                               const char* xml_content,
                               CtTableColWidths& tableColWidths,
                               bool& is_light);
    bool populate_table_matrix(CtTableMatrix& tableMatrix,
                               CtXmlElement* xml_element,
                               CtTableColWidths& tableColWidths,
                               bool& is_light);
    void save_buffer_no_widgets_to_xml(CtXmlElement* p_node_parent,
                                       CtTextBufferPtr buffer,
                                       int start_offset,
                                       int end_offset,
                                       const char change_case);

    CtAnchoredWidget* _create_rich_table_from_xml(CtXmlElement* xml_element, int charOffset, const CtString& justification, int colWidthDefault, const CtTableColWidths& colWidths);

private:
    void              _add_rich_text_from_xml(CtTextBufferPtr buffer, CtXmlElement* xml_element, CtTextIter* text_insert_pos);
    CtAnchoredWidget* _create_image_from_xml(CtXmlElement* xml_element, int charOffset, const CtString& justification, const std::string& multifile_dir);
    CtAnchoredWidget* _create_codebox_from_xml(CtXmlElement* xml_element, int charOffset, const CtString& justification);
    CtAnchoredWidget* _create_table_from_xml(CtXmlElement* xml_element, int charOffset, const CtString& justification);
    CtWidgetDesc      _parse_embedded_widget_xml(CtXmlElement* elem);

private:
    CtMainWin* const _pCtMainWin;
};
