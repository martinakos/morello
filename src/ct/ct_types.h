/*
 * ct_types.h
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

#include <string>
#include <list>
#include <set>
#include <unordered_map>
#include <deque>
#include <mutex>
#include <optional>
#include <condition_variable>
#include <type_traits>
#include <array>
#include <vector>
#include <cmath>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <unordered_set>
#include "ct_base.h"
#include "ct_xml.h"
#include "ct_const.h"

namespace fs {
class path;
}

enum class CtYesNoCancel { Yes, No, Cancel };

enum class CtDocType { None, XML, SQLite, MultiFile };

enum class CtDocEncrypt { None, True, False };

#ifndef CTANCH_WIDG_TYPE_DEFINED
#define CTANCH_WIDG_TYPE_DEFINED
enum class CtAnchWidgType { None, CodeBox, TableHeavy, TableLight, TableRich, ImagePng, ImageAnchor, ImageLatex, ImageEmbFile, Link, HorizLine };
#endif

enum class CtAnchorExpCollState { None, Expanded, Collapsed };

enum class CtPixTabCBox { Pixbuf, Table, CodeBox };

enum class CtSaveNeededUpdType { None, nbuf, npro, ndel, book };

enum class CtXmlNodeType { None, RichText, EncodedPng, Table, CodeBox };

enum class CtExporting { NONESAVE, NONESAVEAS, SELECTED_TEXT, CURRENT_NODE, CURRENT_NODE_AND_SUBNODES, ALL_TREE };

enum class CtListType { None, Todo, Bullet, Number };

enum class CtDuplicateShared { None, Duplicate, Shared };

enum class CtRestoreExpColl : int { FROM_STR=0, ALL_EXP=1, ALL_COLL=2 };

enum class CtMatchType { None, Content, NameNTags, DrawingCanvases, TextInImages };

using CtDelayedTextBufferMap = std::unordered_map<int64_t, std::shared_ptr<CtXmlDocument>>;
using CtCurrAttributesMap = std::unordered_map<std::string_view, std::string>;
using CtSharedNodesMap = std::map<int64_t, std::set<int64_t>>;

enum class CtLinkType { None, Webs, File, Fold, Node };

struct CtLinkEntry
{
    CtLinkType    type{CtLinkType::None};
    int64_t        node_id{-1};
    CtString webs;
    CtString file;
    CtString fold;
    CtString anch;
    const CtString& get_target_searchable() const {
        if (CtLinkType::Webs == type) return webs;
        if (CtLinkType::File == type) return file;
        if (CtLinkType::Fold == type) return fold;
        return anch;
    }
    void set_target_searchable(const CtString& target_searchable) {
        if (CtLinkType::Webs == type) webs = target_searchable;
        else if (CtLinkType::File == type) file = target_searchable;
        else if (CtLinkType::Fold == type) fold = target_searchable;
        else anch = target_searchable;
    }
    const char* get_type_str() const {
        if (CtLinkType::Webs == type) return "webs";
        if (CtLinkType::File == type) return "file";
        if (CtLinkType::Fold == type) return "fold";
        if (CtLinkType::Node == type) return "node";
        return "none";
    }
};

struct CtListInfo
{
    CtListType type{CtListType::None};
    int        num_seq{-1};
    int        level{-1};
    int        aux{-1};
    int        startoffs{-1};
    int        count_nl{-1};
    friend inline bool operator==(const CtListInfo& lhs, const CtListInfo& rhs) {
        return lhs.type == rhs.type and
               lhs.num_seq == rhs.num_seq and
               lhs.level == rhs.level and
               lhs.startoffs == rhs.startoffs and
               lhs.count_nl == rhs.count_nl;
    }
    friend inline bool operator!=(const CtListInfo& lhs, const CtListInfo& rhs) { return !(lhs == rhs); }
    operator bool() const { return type != CtListType::None; }
};

struct CtTimelineEntry
{
    int64_t      nodeId{0};
    int64_t      timestamp{0};
    int         useDay{0};
    CtFileOffset cursorPos{0};
    int         scrollPos{0};
    std::string actionDescription;
    std::string actionType;
    CtFileOffset regionOffset{-1};
    int         regionLength{0}; // in characters
    int         canvasIdx{-1};
    std::string deltaData;
    // the node's name and path ("Parent / Node") when the entry was made, shown once
    // the node is deleted
    std::string nodeName;
    std::string nodePath;
};

struct CtRecentDocRestore
{
    std::string   exp_coll_str;   // list of expanded nodes
    std::string   node_path;      // the current node
    CtFileOffset  cursor_pos{0};  // cursor position in the current node
    int           v_adj_val{0};   // text vertical scrollbar position in the current node
};
using CtRecentDocsRestore = std::unordered_map<std::string, CtRecentDocRestore>;

using CtTableColWidths = std::vector<int>;

template<class TYPE>
class CtMaxSizedList : public std::list<TYPE>
{
public:
    CtMaxSizedList(const int size) : maxSize{size} {}
    const int maxSize;
    void move_or_push_back(const TYPE& element)
    {
        std::list<TYPE>::remove(element);
        std::list<TYPE>::push_back(element);
        _check_size();
    }
    void move_or_push_front(const TYPE& element)
    {
        std::list<TYPE>::remove(element);
        std::list<TYPE>::push_front(element);
        _check_size();
    }
private:
    void _check_size()
    {
        while (std::list<TYPE>::size() > (size_t)maxSize)
        {
            std::list<TYPE>::pop_back();
        }
    }
};

struct CtScalableTag
{
    const std::string sep{";"};
    CtScalableTag(const char* serialised, const char* fallback = "") {
        deserialise(serialised, fallback);
    }
    void deserialise(const char* serialised, const char* fallback = "") {
        if (strchr(serialised, '.') or strchr(serialised, ',')) {
            serialised = fallback; // legacy scale stored as double was not locale proof
        }
        std::vector<std::string> fields{""};
        for (const char* p = serialised; *p; ++p) {
            if (sep[0] == *p) fields.emplace_back(); else fields.back() += *p;
        }
        if (fields.front().empty()) return;
        scale = static_cast<double>(std::stoi(fields[0]))/1000;
        if (fields.size() > 1) foreground = fields[1];
        if (fields.size() > 2) background = fields[2];
        if (fields.size() > 3) bold = std::stoi(fields[3]);
        if (fields.size() > 4) italic = std::stoi(fields[4]);
        if (fields.size() > 5) underline = std::stoi(fields[5]);
    }
    std::string serialise() const {
        return std::to_string(static_cast<unsigned>(round(scale*1000))) + sep +
               foreground + sep +
               background + sep +
               std::to_string(bold) + sep +
               std::to_string(italic) + sep +
               std::to_string(underline);
    }
    double scale{1.0};
    std::string foreground;
    std::string background;
    bool bold{false};
    bool italic{false};
    bool underline{false};
};

struct CtLatestSearches : public CtMaxSizedList<CtString>
{
    CtLatestSearches() : CtMaxSizedList<CtString>{10} {}
};

struct CtColoursUserPalette : public CtMaxSizedList<CtColor>
{
    CtColoursUserPalette() : CtMaxSizedList<CtColor>{18} {}
    CtColor* at(const int i) {
        int idx{0};
        for (CtColor& element : *this) {
            if (i == idx) return &element;
            ++idx;
        }
        return nullptr;
    }
};

class CtStringSplittable
{
private:
    using vect_t = std::vector<CtString>;

public:
    CtStringSplittable(const CtString& str) : _string_cache(str) {
        for (const auto ch : _string_cache) {
            _internal_vec.emplace_back(1, ch);
        }
    }

    const CtString& operator[](size_t index) const { return _internal_vec[index]; }

    size_t size() const { return _internal_vec.size(); }

    template<typename T>
    typename vect_t::const_iterator find(const T& item) const { return std::find(_internal_vec.begin(), _internal_vec.end(), item); }

    template<typename T>
    bool contains(const T& item) const { return std::find(_internal_vec.begin(), _internal_vec.end(), item) != _internal_vec.end(); }

    typename vect_t::const_iterator end() const { return _internal_vec.end(); }
    typename vect_t::const_iterator begin() const { return _internal_vec.begin(); }

    const CtString& item() const { return _string_cache; }

private:
    CtString _string_cache;
    vect_t        _internal_vec;
};

struct CtStorageNodeState
{
    bool is_update_of_existing{false};
    bool prop{false};
    bool buff{false};
    bool hier{false};
};

struct CtStorageSyncPending
{
    bool                                           fix_db_tables{true};
    bool                                           bookmarks_to_write{false};
    bool                                           timeline_to_write{false};
    std::unordered_map<int64_t, int64_t>             timeline_nodes_to_hide; // nodes now password protected, and their area
    std::unordered_map<int64_t, CtStorageNodeState> nodes_to_write_dict;
    std::unordered_set<int64_t>                     nodes_to_rm_set;
};

struct CtStockIcon
{
    static const char* at(const size_t i) {
        if (i < CtConst::_NODE_CUSTOM_ICONS.size()) {
            const char* retVal = CtConst::_NODE_CUSTOM_ICONS.at(i);
            if (retVal) {
                return retVal;
            }
        }
        return CtConst::_NODE_CUSTOM_ICONS.at(CtConst::NODE_ICON_NO_ICON_ID);
    }
    static size_t size() { return CtConst::_NODE_CUSTOM_ICONS.size(); }
};

struct CtExportOptions
{
    bool include_node_name{true};
    bool new_node_page{false};
    bool index_in_page{true};
    bool single_file{false};
};

struct CtSummaryInfo
{
    size_t nodes_rich_text_num{0u};
    size_t nodes_plain_text_num{0u};
    size_t nodes_code_num{0u};
    size_t nodes_shared_tot{0u};
    size_t nodes_shared_groups{0u};
    size_t images_num{0u};
    size_t latexes_num{0u};
    size_t embfile_num{0u};
    size_t heavytables_num{0u};
    size_t lighttables_num{0u};
    size_t codeboxes_num{0u};
    size_t anchors_num{0u};
};

template<class F> auto scope_guard(F&& f) {
    return std::unique_ptr<void, typename std::decay<F>::type>{(void*)1, std::forward<F>(f)};
}

template <class T, size_t MAX> class ThreadSafeDEQueue
{
public:
    bool push_back(T t) {
        std::lock_guard<std::mutex> lock(m);
        if (q.size() < MAX) {
            q.push_back(t);
            c.notify_one();
            return true;
        }
        return false;
    }
    bool push_front(T t, bool force = false) {
        std::lock_guard<std::mutex> lock(m);
        if (not force and q.size() >= MAX) {
            return false;
        }
        q.push_front(t);
        c.notify_one();
        return true;
    }
    T pop_front() {
        std::unique_lock<std::mutex> lock(m);
        while (q.empty()) {
            c.wait(lock);
        }
        T val = q.front();
        q.pop_front();
        return val;
    }
    std::optional<T> try_pop_front() {
        std::lock_guard<std::mutex> lock(m);
        if (q.empty()) return std::nullopt;
        T val = q.front();
        q.pop_front();
        return val;
    }
    std::optional<T> peek() const {
        std::optional<T> retVal;
        std::lock_guard<std::mutex> lock(m);
        if (not q.empty()) {
            retVal = q.front();
        }
        return retVal;
    }
    bool empty() const {
        std::lock_guard<std::mutex> lock(m);
        return q.empty();
    }
    size_t size() const {
        std::lock_guard<std::mutex> lock(m);
        return q.size();
    }
    void clear() {
        std::lock_guard<std::mutex> lock(m);
        q.clear();
    }

private:
    std::deque<T> q{};
    mutable std::mutex m{};
    std::condition_variable c{};
};

struct CtSearchOptions {
    struct time_search {
        std::time_t time;
        bool        on;
    };

    time_search ts_cre_after;
    time_search ts_cre_before;
    time_search ts_mod_after;
    time_search ts_mod_before;
    std::string str_find;
    std::string str_replace;
    bool        match_case{false};
    bool        reg_exp{false};
    bool        accent_insensitive{false};
    bool        override_exclusions{false};
    bool        whole_word{false};
    bool        start_word{false};
    int*        pMultipleWordsSearchType{nullptr}; // 0: exact match, 1: disregard order (AND), 2: match any (OR)
    bool        direction_fw{true};
    int         all_firstsel_firstall{0};
    bool        iterative_dialog{true};
    bool        only_sel_n_subnodes{false};
    bool        node_content{true};
    bool        node_name_n_tags{true};
    bool        drawing_canvases{true};
    bool        text_in_images{true};
    bool        replace_in_link_targets{false};
};

struct CtMatchRowData {
    int64_t          node_id;
    CtString   node_name;
    CtString   node_hier_name;
    int             start_offset;
    int             end_offset;
    int             line_num;
    CtString   line_content;
    CtAnchWidgType  anch_type;
    int             anch_cell_idx;
    int             anch_offs_start;
    int             anch_offs_end;
};
