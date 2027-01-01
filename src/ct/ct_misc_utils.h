/*
 * ct_misc_utils.h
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

#include "ct_i18n.h"
#include "ct_logging.h"
#include "ct_types.h"
#include <algorithm>
#include <functional>
#include <numeric>

namespace CtCSV {

using CtStringTable = std::vector<std::vector<std::string>>;

CtStringTable table_from_csv(const std::string& filepath);

std::string table_to_csv(const CtStringTable& table);

} // namespace CtCSV

namespace CtMiscUtil {

std::string get_ct_language();

// The log has no content of the document: without the name of the node that an error can have
std::string error_for_log(const std::string& error);

std::string get_doc_extension(const CtDocType ctDocType, const CtDocEncrypt ctDocEncrypt);

void filepath_extension_fix(const CtDocType ctDocType, const CtDocEncrypt ctDocEncrypt, std::string& filepath);

std::string clean_from_chars_not_for_filename(std::string filename);

CtLinkEntry get_link_entry_from_property(const CtString& link);
CtString get_link_property_from_entry(const CtLinkEntry& link_entry);

/**
 * @brief Check if the the mime for a file contains a given string
 * @return
 */
bool mime_type_contains(const std::string& filepath, const char* type);

enum class URI_TYPE { LOCAL_FILEPATH, WEB_URL, UNKNOWN };
URI_TYPE get_uri_type(const std::string& uri);

bool text_file_set_contents_add_cr_on_win(const std::string& filepath, const std::string& text_content);

} // namespace CtMiscUtil

namespace CtTextIterUtil {

template<class type>
const char* get_str_pointer(const type& str)
{
    return str;
}

template<>
inline const char* get_str_pointer<std::string_view>(const std::string_view& str)
{
    return str.data();
}

int get_words_count(const CtString& text);

} // namespace CtTextIterUtil

enum class CtTextDirection { LTR, RTL, Neutral };

namespace CtStrUtil {

CtTextDirection char_direction(const char32_t ch);
// Direction of the first character that has one
CtTextDirection find_base_dir(const CtString& text);

std::vector<bool> get_rtl_for_lines(const CtString& text);

bool is_str_true(const CtString& inStr);

int is_header_anchor_name(const CtString& anchorName);

// The web addresses in a text: start and end of each one
std::vector<std::pair<size_t, size_t>> get_web_links_offsets(const CtString& plain_text);

int64_t gint64_from_gstring(const char* inGstring, bool hexPrefix=false);

int stoi_or_default(const std::string& inStr, int defaultVal = 0);
int64_t stoll_or_default(const std::string& inStr, int64_t defaultVal = 0);

uint32_t guint32_from_hex_chars(const char* hexChars, uint8_t numChars);

std::vector<int> gstring_split_to_int(const char* inStr, const char* delimiter, int max_tokens=-1);

// 1.0.0, v1.0.0 or 1.0.0-beta1 as four numbers, where a beta is less than its final version. Empty for something else
std::vector<int64_t> version_split(const std::string& text);

template<class type>
int custom_compare(const type& str, const char* el)
{
    return strcmp(str, el);
}

template<>
inline int custom_compare<std::string_view>(const std::string_view& str, const char* el)
{
    return strcmp(str.data(), el);
}

template<class container>
bool contains(const container& array, const char* el)
{
    for (auto it = std::begin(array); it != std::end(array); ++it)
        if (0 == custom_compare(*it, el))
            return true;
    return false;
}

// https://stackoverflow.com/questions/642213/how-to-implement-a-natural-sort-algorithm-in-c
int natural_compare(const CtString& left, const CtString& right);

std::string get_internal_link_from_http_url(std::string link_url);

std::string get_encoding(const char* const pData, const size_t dataLen);

bool is_codeset_not_utf8(const std::string& codeset);

void convert_if_not_utf8(std::string& inOutText, const bool sanitise);

// The text in UTF-8 without the mark at the beginning (BOM), with \n at the end of the lines
bool string_any_encoding_to_utf8(const std::string& text, CtString& utf8_text);

bool file_any_encoding_to_utf8(const std::string& filepath, CtString& utf8_text);

// The text of a file with HTML or Markdown, in the encoding that it has or that an HTML page says.
// Without the characters that XML does not allow
CtString markup_to_text(const std::string& bytes);

// For nodes that got other numbers: a link "node 12", or "node 12 name of the anchor", with the new number.
// Any other link stays. Empty when newIds does not have the node
std::string link_with_new_node_id(const std::string& link, const std::map<int64_t, int64_t>& newIds);

} // namespace CtStrUtil

namespace CtFontUtil {

CtString get_font_family(const CtString& fontStr);

int get_font_size(const CtString& fontStr);

// Read font size as fractional pt (preserves precision through PANGO_SCALE).
double get_font_size_d(const CtString& fontStr);

CtString get_font_str(const CtString& fontFamily, const int fontSize);

// Fractional-pt overload: emits decimal pt when size has a fractional part
// (e.g. "Sans 11.5"). Pango parses decimal sizes natively, so the resulting
// string round-trips through Pango::FontDescription.
CtString get_font_str(const CtString& fontFamily, const double fontSize);

} // namespace CtFontUtil

namespace CtRgbUtil {

// todo: normalized color function, better use RGBA as inner presentation instead of strings

void set_rgb24str_from_rgb24int(uint32_t rgb24Int, char* rgb24StrOut);

uint32_t get_rgb24int_from_rgb24str(const char* rgb24Str);

char* set_rgb24str_from_str_any(const char* rgbStrAny, char* rgb24StrOut);

CtString rgb_to_no_white(CtString in_rgb);

std::string get_rgb24str_from_str_any(const std::string& rgbStrAny);

uint32_t get_rgb24int_from_str_any(const char* rgbStrAny);

std::string rgb_to_string_48(const CtColor& color);

std::string rgb_to_string_24(const CtColor& color);

double get_relative_luminance(const CtColor& rgba);

double get_contrast_ratio(const CtColor& c1, const CtColor& c2);

CtColor ensure_contrast(const CtColor& fg, const CtColor& bg, double min_contrast = 3.5);

} // namespace CtRgbUtil

namespace str {

bool startswith(const std::string& str, const std::string& starting);

bool startswith_url(const char* pChar);

template<class container>
bool startswith_any(const CtString& text, const container& chars_list)
{
    for (auto it = std::begin(chars_list); it != std::end(chars_list); ++it)
        if (str::startswith(text, CtTextIterUtil::get_str_pointer(*it)))
            return true;
    return false;
}

bool endswith(const std::string& str, const std::string& ending);

int indexOf(const CtString& str, const CtString& lookup_str);

int indexOf(const CtString& str, const char32_t uc);

template <typename T, size_t size>
int indexOf(const std::array<T, size>& array, const T& uc)
{
    for (size_t i = 0; i < size; ++i)
        if (array[i] == uc)
            return (int)i;
    return -1;
}

std::string xml_escape(const CtString& text);

CtString sanitize_bad_symbols(const CtString& xml_content);

// Replaces the characters that QTextDocument does not keep as they are (carriage returns,
// paragraph separators, its own marks) or that a file cannot have (control characters) with one character each, so no position changes
CtString sanitize_for_editor(const CtString& text);

CtString diacritical_to_ascii(const CtString& in_text);

// Without the <b> that some translated texts have
CtString no_markup(const CtString& text);

CtString time_format(const std::string& format, const time_t& time);


template<class STRING>
inline STRING replace(const STRING& subjectStr, const std::string& searchStr, const std::string& replaceStr)
{
    STRING text = subjectStr;
    const STRING search{searchStr};
    const STRING replacement{replaceStr};
    size_t pos = 0;
    while ((pos = text.find(search, pos)) != STRING::npos)
    {
        text.replace(pos, search.size(), replacement);
        pos += replacement.size();
    }
    return text;
}

inline CtString trim(const CtString& s)
{
    return static_cast<const QString&>(s).trimmed();
}

// "%s" and "{}" are replaced with the arguments
template<typename ...Args>
std::string format(const std::string& in_str, const Args&... args)
{
    return ct_format(str::replace(in_str, "%s", "{}"), args...);
}

template<class STRING>
std::vector<STRING> split(const STRING& strToSplit, const char* delimiter, const bool compress = false)
{
    std::vector<STRING> vecOfStrings;
    if (strToSplit.empty()) return vecOfStrings;
    const STRING delim{delimiter};
    size_t start{0};
    while (true) {
        const size_t end = strToSplit.find(delim, start);
        STRING curr_str = strToSplit.substr(start, STRING::npos == end ? STRING::npos : end - start);
        if (not compress or not curr_str.empty()) {
            vecOfStrings.push_back(std::move(curr_str));
        }
        if (STRING::npos == end) break;
        start = end + delim.size();
    }
    return vecOfStrings;
}

template<class STRLIST>
std::string join(const STRLIST& cnt, const std::string& delim)
{
    std::string retStr;
    bool firstTime{true};
    for (auto& v : cnt) {
        if (not firstTime) retStr += delim;
        else firstTime = false;
        retStr += v;
    }
    return retStr;
}

CtString repeat(const CtString& input, int num);

} // namespace str

namespace vec {

template<class VEC, class VAL>
void remove(VEC& v, const VAL& val)
{
    auto it = std::find(v.begin(), v.end(), val);
    if (it != v.end())
    {
        v.erase(it);
    }
}

template<class VEC, class VAL>
bool exists(const VEC& v, const VAL& val)
{
    return std::find(v.begin(), v.end(), val) != v.end();
}

/**
 * Extend a vector with elements, without destroying source one.
 */
template<typename VEC, typename CONTAINER>
void vector_extend(std::vector<VEC>& v, const CONTAINER& ext)
{
    v.reserve(v.size() + ext.size());
    v.insert(std::end(v), std::begin(ext), std::end(ext));
}

/**
 * Extend a vector with elements with move semantics.
 */
template<typename VEC>
void vector_extend(std::vector<VEC>& v, std::vector<VEC>&& ext)
{
    if (v.empty())
    {
        v = std::move(ext);
    }
    else
    {
        v.reserve(v.size() + ext.size());
        std::move(std::begin(ext), std::end(ext), std::back_inserter(v));
        ext.clear();
    }
}

} // namespace vec

namespace set {

template<class SET, class VAL>
bool remove(SET& s, const VAL& val)
{
    auto it = s.find(val);
    if (it != s.end())
    {
        s.erase(it);
        return true;
    }
    return false;
}

} // namespace set

namespace map {

template<class MAP, class KEY>
bool exists(const MAP& m, const KEY& key)
{
    return m.find(key) != m.end();
}

} // namespace map
