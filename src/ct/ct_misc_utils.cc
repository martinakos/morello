/*
 * ct_misc_utils.cc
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

/*
 * ct_misc_utils.cc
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

#include "ct_misc_utils.h"
#include "ct_const.h"
#include "ct_filesystem.h"
#include <QMimeDatabase>
#include <QStringDecoder>
#include <QTextBoundaryFinder>
#include <cmath>
#include <cstring>
#include <ctime>
#include <future>
#include <list>
#include <thread>
#ifndef __APPLE__
#include <uchardet/uchardet.h>
#else
#include <uchardet.h>
#endif // __APPLE__
#ifdef _WIN32
#include <windows.h>
#else // !_WIN32
#include <sys/wait.h> // WEXITSTATUS
#endif // !_WIN32

CtCSV::CtStringTable CtCSV::table_from_csv(const std::string& filepath)
{
    CtStringTable tbl_matrix;

    std::vector<std::string> tbl_row;
    constexpr char cell_tag = '"';
    constexpr char cell_sep = ',';
    constexpr char esc = '\\';
    bool in_string = false;
    bool escape_next = false;

    std::string input = fs::file_get_contents(filepath);
    std::string cell_buff;

    for (auto ch : input) {

        if (ch == '\0') break;
        if (escape_next) {
            escape_next = false;
            cell_buff += ch;
            continue;
        }
        if (ch == esc ) {
            // `\` escapes anything `"` escapes a quote
            escape_next = true;
            continue;
        }
        bool is_newline = ch == '\n';
        if ((ch == cell_sep || is_newline) && !in_string) {
            // Close the cell
            tbl_row.emplace_back(cell_buff);
            cell_buff.clear();

            if (is_newline) {
                tbl_matrix.emplace_back(tbl_row);
                tbl_row.clear();
                continue;
            }
        }
        else if (ch == cell_tag) {
            in_string = !in_string;
        }
        else {
            cell_buff += ch;
        }
    }

    return tbl_matrix;
}

std::string CtCSV::table_to_csv(const CtStringTable& table)
{
    std::string ret_str;
    for (const auto& row : table) {
        const size_t numCols = row.size();
        for (size_t i = 0u; i < numCols; ++i) {
            ret_str += ct_format("\"{}\"", str::replace(row.at(i), std::string{"\""}, std::string{"\\\""}));

            if (i < (numCols - 1u)) ret_str += ",";
        }
        ret_str += "\n";
    }
    return ret_str;
}

std::string CtMiscUtil::get_ct_language()
{
    std::string retLang{CtConst::LANG_DEFAULT};
    const fs::path langcfgFilepath = fs::get_cherrytree_langcfg_filepath();
    if (fs::is_regular_file(langcfgFilepath)) {
        const std::string langTxt = str::trim(fs::file_get_contents(langcfgFilepath.string()));
        if (vec::exists(CtConst::AVAILABLE_LANGS, langTxt)) {
            retLang = langTxt;
        }
        else {
            ctlog::critical("Unexpected {} file content {}", langcfgFilepath.string(), langTxt);
        }
    }
    return retLang;
}

std::string CtMiscUtil::get_doc_extension(const CtDocType ctDocType, const CtDocEncrypt ctDocEncrypt)
{
    std::string ret_val;
    if (CtDocType::XML == ctDocType) {
        if (CtDocEncrypt::False == ctDocEncrypt) {
            ret_val = CtConst::CTDOC_XML_NOENC;
        }
        else if (CtDocEncrypt::True == ctDocEncrypt) {
            ret_val = CtConst::CTDOC_XML_ENC;
        }
    }
    else if (CtDocType::SQLite == ctDocType) {
        if (CtDocEncrypt::False == ctDocEncrypt) {
            ret_val = CtConst::CTDOC_SQLITE_NOENC;
        }
        else if (CtDocEncrypt::True == ctDocEncrypt) {
            ret_val = CtConst::CTDOC_SQLITE_ENC;
        }
    }
    return ret_val;
}

void CtMiscUtil::filepath_extension_fix(const CtDocType ctDocType, const CtDocEncrypt ctDocEncrypt, std::string& filepath)
{
    const std::string docExt{get_doc_extension(ctDocType, ctDocEncrypt)};
    if (docExt.empty() or not str::endswith(filepath, docExt)) {
        // Strip any existing cherrytree extension (new 5-char first, then legacy 4-char)
        for (const auto& ext : {CtConst::CTDOC_XML_NOENC, CtConst::CTDOC_XML_ENC,
                                 CtConst::CTDOC_SQLITE_NOENC, CtConst::CTDOC_SQLITE_ENC,
                                 CtConst::CTDOC_XML_NOENC_LEGACY, CtConst::CTDOC_XML_ENC_LEGACY,
                                 CtConst::CTDOC_SQLITE_NOENC_LEGACY, CtConst::CTDOC_SQLITE_ENC_LEGACY}) {
            if (str::endswith(filepath, ext)) {
                filepath = filepath.substr(0, filepath.length() - ext.length());
                break;
            }
        }
        if (not docExt.empty()) {
            filepath += docExt;
        }
    }
}

std::string CtMiscUtil::clean_from_chars_not_for_filename(std::string filename)
{
    filename = str::replace(filename, CtConst::CHAR_SLASH, CtConst::CHAR_MINUS);
    filename = str::replace(filename, CtConst::CHAR_BSLASH, CtConst::CHAR_MINUS);
    for (auto& str: {CtConst::CHAR_STAR, CtConst::CHAR_QUESTION, CtConst::CHAR_COLON, CtConst::CHAR_LESSER,
         CtConst::CHAR_GREATER, CtConst::CHAR_PIPE, CtConst::CHAR_DQUOTE, CtConst::CHAR_NEWLINE, CtConst::CHAR_CR}) {
        filename = str::replace(filename, str, "");
    }
    filename = str::trim(filename);
    filename = str::replace(filename, " ", CtConst::CHAR_USCORE);
    return filename;
}

CtLinkEntry CtMiscUtil::get_link_entry_from_property(const CtString& link)
{
    CtLinkEntry link_entry{};
    std::vector<CtString> link_vec = str::split(link, " ");
    if (link_vec.empty()) return link_entry;
    if (CtConst::LINK_TYPE_WEBS == link_vec[0]) {
        link_entry.type = CtLinkType::Webs;
        CtString webs_url = link_vec[1];
        // Strip control characters (e.g. newlines from &#10; in XML) that cause
        // Cairo PDF generation failures on stricter library versions (e.g. since Debian 13, was tolerated in Debian 12)
        CtString webs_url_clean;
        for (auto ch : webs_url) {
            if (ch >= 0x20) { // keep only printable chars; strip control chars (\n, \r, \t, etc.)
                webs_url_clean += ch;
            }
        }
        if (webs_url_clean != webs_url) {
            ctlog::warn("stripped control characters from webs URL: '{}'", webs_url.raw());
        }
        link_entry.webs = webs_url_clean;
    }
    else if (CtConst::LINK_TYPE_FILE == link_vec[0]) {
        link_entry.type = CtLinkType::File;
        link_entry.file = CtBase64::decode(link_vec[1]);
    }
    else if (CtConst::LINK_TYPE_FOLD == link_vec[0]) {
        link_entry.type = CtLinkType::Fold;
        link_entry.fold = CtBase64::decode(link_vec[1]);
    }
    else if (CtConst::LINK_TYPE_NODE == link_vec[0]) {
        link_entry.type = CtLinkType::Node;
        link_entry.node_id = std::stol(link_vec[1]);
        if (link_vec.size() >= 3) {
            if (link_vec.size() == 3) link_entry.anch = link_vec[2];
            else link_entry.anch = link.substr(link_vec[0].size() + link_vec[1].size() + 2);
        }
    }
    return link_entry;
}

CtString CtMiscUtil::get_link_property_from_entry(const CtLinkEntry& link_entry)
{
    CtString property_value;
    if (CtLinkType::Webs == link_entry.type) {
        std::string link_url = link_entry.webs;
        if (not link_url.empty()) {
            if (not str::startswith_url(link_url.c_str())) {
                link_url = "http://" + link_url;
            }
            property_value = CtConst::LINK_TYPE_WEBS + CtConst::CHAR_SPACE + link_url;
        }
    }
    else if (CtLinkType::File == link_entry.type or CtLinkType::Fold == link_entry.type) {
        CtString link_uri = CtLinkType::File == link_entry.type ? link_entry.file : link_entry.fold;
        if (not link_uri.empty()) {
            link_uri = CtBase64::encode(link_uri);
            property_value = link_entry.get_type_str() + CtConst::CHAR_SPACE + link_uri;
        }
    }
    else if (CtLinkType::Node == link_entry.type) {
        int64_t node_id = link_entry.node_id;
        if (node_id != -1) {
            auto link_anchor = link_entry.anch;
            property_value = CtConst::LINK_TYPE_NODE + CtConst::CHAR_SPACE + std::to_string(node_id);
            if (not link_anchor.empty()) property_value += CtConst::CHAR_SPACE + link_anchor;
        }
    }
    return property_value;
}

bool CtMiscUtil::mime_type_contains(const std::string &filepath, const char* type)
{
    const QMimeType mime_type = QMimeDatabase{}.mimeTypeForFile(CtString{filepath});
    return mime_type.name().contains(type) or (0 == strcmp("text/", type) and mime_type.inherits("text/plain"));
}

bool CtMiscUtil::text_file_set_contents_add_cr_on_win(const std::string& filepath, const std::string& text_content)
{
#if defined(_WIN32)
    return fs::file_set_contents(filepath, str::replace(text_content, "\n", "\r\n"));
#else
    return fs::file_set_contents(filepath, text_content);
#endif // _WIN32
}

CtMiscUtil::URI_TYPE CtMiscUtil::get_uri_type(const std::string &uri)
{
    constexpr std::array<std::string_view, 2> http_ids = {"https://", "http://"};
    constexpr std::array<std::string_view, 2> fs_ids = {"/", "C:\\\\"};
    if (str::startswith_any(uri, http_ids)) return URI_TYPE::WEB_URL;
    else if (str::startswith_any(uri, fs_ids) || fs::exists(uri)) return URI_TYPE::LOCAL_FILEPATH;
    else return URI_TYPE::UNKNOWN;
}

bool CtMiscUtil::system_cmd(const char* shell_cmd, const char* cwd)
{
    bool success{false};
#ifdef _WIN32
    std::wstring utf16_command = QString::fromUtf8(shell_cmd).toStdWString();
    const std::wstring utf16_cwd = QString::fromUtf8(cwd).toStdWString();
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    success = CreateProcessW(NULL/*lpApplicationName*/,
                             utf16_command.data(),
                             NULL/*lpProcessAttributes*/,
                             NULL/*lpThreadAttributes*/,
                             false/*bInheritHandles*/,
                             CREATE_NO_WINDOW/*dwCreationFlags*/,
                             NULL/*lpEnvironment*/,
                             utf16_cwd.empty() ? NULL : utf16_cwd.c_str(),
                             &si, &pi);
    if (success) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD exit_code;
        GetExitCodeProcess(pi.hProcess, &exit_code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (0 != exit_code) {
            ctlog::error("!! GetExitCodeProcess(cmd='{}' cwd='{}') returned {}", shell_cmd, cwd, exit_code);
            success = false;
        }
    }
    else {
        ctlog::error("!! CreateProcessW(cmd='{}' cwd='{}')", shell_cmd, cwd);
    }
#else /* !_WIN32 */
    (void)cwd;
    const int retVal = std::system(shell_cmd);
    if (WEXITSTATUS(retVal) != 0) {
        ctlog::error("!! system({}) returned {}", shell_cmd, retVal);
    }
    else {
        success = true;
    }
#endif /* !_WIN32 */
    return success;
}

// analog to tbb::parallel_for
void CtMiscUtil::parallel_for(size_t first, size_t last, std::function<void(size_t)> f)
{
    size_t concur_num = std::thread::hardware_concurrency();
    if (concur_num == 0) concur_num = 4;
    if (first == last) return;
    if (last < first) return;
    if (last - first < concur_num) // to make slice calc simpler
        concur_num = last - first;
    size_t slice_item_num = (last - first) / concur_num;
    size_t slice_leftover = (last - first) % concur_num;

    std::list<std::thread> td_tasks;
    size_t td_first = first;
    for  (size_t thread_index = 0; thread_index < concur_num; ++thread_index)
    {
        std::packaged_task<void(size_t, size_t)> task([f](size_t slice_start, size_t slice_end)
        {
            for (size_t index = slice_start; index < slice_end; ++index)
                f(index);
        });

        size_t td_slice = slice_item_num;
        if (slice_leftover != 0) {
            td_slice += 1;
            slice_leftover -= 1;
        }
        if (td_first + td_slice > last)
            td_slice = last - td_first;

        td_tasks.emplace_back(std::thread(std::move(task), td_first, td_first + td_slice));
        td_first += td_slice;
    }

    for (auto& task: td_tasks)
        task.join();
}

bool str::startswith_url(const char* pChar)
{
    // look for mailto:anything or alpha://anything
    static const CtRegexPtr re = CtRegex::create("^(mailto:|[[:alpha:]]*://)", CtRegex::DOTALL);
    return re->match(pChar);
}

int CtTextIterUtil::get_words_count(const CtString& text)
{
    if (text.empty()) {
        return 0;
    }

    int words{0};
    QTextBoundaryFinder finder{QTextBoundaryFinder::Word, text};
    while (true) {
        if (finder.boundaryReasons() & QTextBoundaryFinder::StartOfItem) ++words;
        if (finder.toNextBoundary() < 0) break;
    }
    return words;
}

CtString CtTextIterUtil::get_line_content(const CtString& text_multiline, const int match_end_offset)
{
    std::vector<CtString> splitted = str::split(text_multiline, "\n");
    int sum_rows_chars{0};
    for (const CtString& line_content : splitted) {
        sum_rows_chars += line_content.size();
        ++sum_rows_chars; // newline
        if (sum_rows_chars >= match_end_offset) {
            return line_content.size() <= LINE_CONTENT_LIMIT ?
                line_content : line_content.substr(0u, LINE_CONTENT_LIMIT) + "...";
        }
    }
    ctlog::warn("!! {} offs {}", __FUNCTION__, match_end_offset);
    return "!?";
}

CtTextDirection CtStrUtil::char_direction(const char32_t ch)
{
    switch (QChar::direction(ch)) {
        case QChar::DirL: case QChar::DirLRE: case QChar::DirLRO: return CtTextDirection::LTR;
        case QChar::DirR: case QChar::DirAL: case QChar::DirRLE: case QChar::DirRLO: return CtTextDirection::RTL;
        default: return CtTextDirection::Neutral;
    }
}

CtTextDirection CtStrUtil::find_base_dir(const CtString& text)
{
    for (const char32_t ch : text.toUcs4()) {
        const CtTextDirection dir = char_direction(ch);
        if (CtTextDirection::Neutral != dir) return dir;
    }
    return CtTextDirection::Neutral;
}

int CtStrUtil::find_start_of_dir(const CtString& text, const CtTextDirection dir)
{
    int pos{0};
    for (const char32_t ch : text.toUcs4()) {
        if (char_direction(ch) == dir) return pos;
        pos += ch > 0xFFFF ? 2 : 1;
    }
    return -1;
}

std::vector<bool> CtStrUtil::get_rtl_for_lines(const CtString& text)
{
    std::vector<bool> ret_vec;
    for (const CtString& curr_line : str::split(text, "\n")) {
        ret_vec.push_back(CtTextDirection::RTL == find_base_dir(curr_line));
    }
    return ret_vec;
}

bool CtStrUtil::is_str_true(const CtString& inStr)
{
    bool retVal{false};
    if (CtConst::TAG_PROP_VAL_TRUE == inStr.lowercase() or
        "1" == inStr)
    {
        retVal = true;
    }
    return retVal;
}

std::vector<std::pair<size_t, size_t>> CtStrUtil::get_web_links_offsets(const CtString& plain_text)
{
    std::vector<std::pair<size_t, size_t>> web_links;
    const QString& text = plain_text;
    const auto f_link_starts = [&text](const qsizetype pos) {
        for (const std::string_view starter : CtConst::WEB_LINK_STARTERS) {
            if (QStringView{text}.mid(pos).startsWith(QLatin1String{starter.data(), static_cast<int>(starter.size())})) return true;
        }
        return false;
    };
    static const QString invalid{CtConst::URL_INVALID_CHARS};
    for (qsizetype pos = 0; pos + 7 < text.size(); ++pos) {
        if (not f_link_starts(pos)) continue;
        // An address in brackets ends where they close
        const QChar before = pos > 0 ? text[pos - 1] : QChar{};
        const QChar closing = '(' == before ? QChar{')'} : ('[' == before ? QChar{']'} : QChar{});
        qsizetype end = pos + 3;
        while (end < text.size() and not invalid.contains(text[end]) and (closing.isNull() or text[end] != closing)) ++end;
        web_links.emplace_back(static_cast<size_t>(pos), static_cast<size_t>(end));
        pos = end;
    }
    return web_links;
}

int CtStrUtil::is_header_anchor_name(const CtString& anchorName)
{
    static CtRegexPtr pRegExpAnchorNamePattern = CtRegex::create("h(\\d+)-\\d+");
    CtMatchInfo matchInfo;
    if (pRegExpAnchorNamePattern->match(anchorName, matchInfo)) {
        const int h_num = atoi(matchInfo.fetch(1).c_str());
        if (h_num >= 1 and h_num <= 6) {
            return h_num;
        }
    }
    return 0;
}

bool CtStrUtil::is_256sum(const CtString& in_string)
{
    if (64 == in_string.size()) {
        static CtRegexPtr pRegExp256sum = CtRegex::create("^[0-9a-f]+$");
        return pRegExp256sum->match(in_string);
    }
    return false;
}

int64_t CtStrUtil::gint64_from_gstring(const char* inGstring, bool hexPrefix)
{
    return strtoll(inGstring, nullptr, hexPrefix or strstr(inGstring, "0x") ? 16 : 10);
}

int CtStrUtil::stoi_or_default(const std::string& inStr, int defaultVal)
{
    const int64_t val = stoll_or_default(inStr, static_cast<int64_t>(defaultVal));
    if (val < std::numeric_limits<int>::min() or val > std::numeric_limits<int>::max()) {
        return defaultVal;
    }
    return static_cast<int>(val);
}

int64_t CtStrUtil::stoll_or_default(const std::string& inStr, int64_t defaultVal)
{
    if (inStr.empty()) {
        return defaultVal;
    }
    errno = 0;
    char* endptr = nullptr;
    const int64_t val = strtoll(inStr.c_str(), &endptr, 10);
    if (errno == ERANGE or endptr == inStr.c_str()) {
        return defaultVal;
    }
    return val;
}

uint32_t CtStrUtil::guint32_from_hex_chars(const char* hexChars, uint8_t numChars)
{
    char hexstring[9];
    if (numChars > 8)
    {
        numChars = 8;
    }
    strncpy(hexstring, hexChars, numChars);
    hexstring[numChars] = 0;
    return (uint32_t)strtoul(hexstring, nullptr, 16);
}

std::vector<int> CtStrUtil::gstring_split_to_int(const char* inStr, const char* delimiter, int max_tokens)
{
    std::vector<int> retVec;
    for (const std::string& token : str::split(std::string{inStr}, delimiter)) {
        if (max_tokens > 0 and static_cast<int>(retVec.size()) >= max_tokens) break;
        retVec.push_back(static_cast<int>(gint64_from_gstring(token.c_str())));
    }
    return retVec;
}
std::vector<int64_t> CtStrUtil::gstring_split_to_int64(const char* inStr, const char* delimiter, int max_tokens)
{
    std::vector<int64_t> retVec;
    for (const std::string& token : str::split(std::string{inStr}, delimiter)) {
        if (max_tokens > 0 and static_cast<int>(retVec.size()) >= max_tokens) break;
        retVec.push_back(static_cast<int64_t>(gint64_from_gstring(token.c_str())));
    }
    return retVec;
}

std::vector<int64_t> CtStrUtil::version_split(const std::string& text)
{
    static const auto re = CtRegex::create("^v?(\\d+)\\.(\\d+)\\.(\\d+)$");
    const CtString searched{text}; // match refers to it
    CtMatchInfo match;
    if (not re->match(searched, match)) return {};
    std::vector<int64_t> version;
    for (int i = 1; i <= 3; ++i) version.push_back(std::stoll(match.fetch(i)));
    return version;
}

int CtStrUtil::natural_compare(const CtString& left, const CtString& right)
{
    enum mode_t { STRING, NUMBER } mode = STRING;
    auto l = left.begin();
    auto r = right.begin();
    while (l != left.end() && r != right.end())
    {
        if (mode == STRING)
        {
            while (l != left.end() && r != right.end())
            {
                auto l_char = *l, r_char = *r;
                const int l_digit = CtChar::digit_value(l_char), r_digit = CtChar::digit_value(r_char);
                if (l_digit != -1 && r_digit != -1)
                {
                    mode = NUMBER;
                    break;
                }
                if (l_digit != -1) return -1;       // if only the left character is a digit, we have a result
                if(r_digit != -1) return +1;        // if only the right character is a digit, we have a result
                const int diff = CtString(1, l_char).compare(CtString(1, r_char)); // compute the difference of both characters
                if (diff != 0) return diff;         // if they differ we have a result
                // otherwise process the next characters
                ++l;
                ++r;
            }
        }
        else // mode = NUMBER
        {
            CtString l_number;
            for (; l != left.end() && CtChar::digit_value(*l) != -1; ++l)
                l_number += *l;
            CtString r_number;
            for (; r != right.end() && CtChar::digit_value(*r) != -1; ++r)
                r_number += *r;
            // converting number to integer can give INT overflow, so comparing them as strings
            int max_str_len = std::max(l_number.size(), r_number.size());
            l_number = str::repeat("0", max_str_len - l_number.size()) + l_number; // padding with '0' for easer comparing
            r_number = str::repeat("0", max_str_len - r_number.size()) + r_number; // padding with '0' for easer comparing
            const int diff = l_number.compare(r_number);
            if (diff != 0)
                return diff;
            // continue the next substring
            mode = STRING;
        }
    }
    if (l != left.end()) return +1;
    if (r != right.end()) return -1;
    return 0;
}

CtString CtStrUtil::highlight_words(const CtString& text,
                                         std::vector<CtString> words,
                                         const CtString& markup_tag/*= "b"*/)
{
    if (words.empty()) {
        return str::xml_escape(text);
    }

    for (auto& word : words) {
        word = str::re_escape(word);
    }

    // Build a regular expression of the form "(word1|word2|...)", matching any of the words.
    // The outer parentheses also define a capturing group, which is important (see below).
    CtString pattern = "(" + str::join(words, "|") + ")";
    auto regex = CtRegex::create(pattern, CtRegex::CASELESS);

    CtString builder;
    // Regex.split also returns capturing group matches from the "delimiter",
    // and since the entire pattern is a capturing group, the result is all of the text,
    // split into matches and non-matches of words
    for (auto part : regex->split(text)) {
        auto part_markup = str::xml_escape(part);

        // Note that while Regex.match looks for matches anywhere within a string,
        // partial matches cannot occur here because the parts are already split
        // along pattern boundaries
        if (regex->match(part)) {
            builder += "<" + markup_tag + ">";
            builder += part_markup;
            builder += "</" + markup_tag + ">";
        } else {
            builder += part_markup;
        }
    }

    return builder;
}

std::string CtStrUtil::get_internal_link_from_http_url(std::string link_url)
{
    if (str::startswith_url(link_url.c_str()))      return "webs " + link_url;
    else if (str::startswith(link_url, "file://"))  return "file " + CtBase64::encode(link_url.substr(7));
    else                                            return "webs http://" + link_url;
}

// UTF-8 text with characters outside of ASCII. Text in other encodings almost never has such
// bytes in an order that is right for UTF-8. NUL is only in UTF-16 and UTF-32
static bool is_utf8_beyond_ascii(const QByteArrayView data)
{
    if (std::none_of(data.begin(), data.end(), [](const char c) { return static_cast<unsigned char>(c) >= 0x80u; })) return false;
    return not data.contains('\0') and QString::fromUtf8(data).toUtf8() == data;
}

std::string CtStrUtil::get_encoding(const char* const pData, const size_t dataLen)
{
    auto g_str_has_prefix = [dataLen](const char* p, const char* prefix) { return dataLen >= strlen(prefix) and 0 == memcmp(p, prefix, strlen(prefix)); };
    std::string charset;
    // look at the BOM first if present
    // https://en.wikipedia.org/wiki/Byte_order_mark
    if      (g_str_has_prefix(pData,             "\xEF\xBB\xBF"))        { charset = "UTF-8"; }
    else if (dataLen >= 4 and 0 == memcmp(pData, "\x00\x00\xFE\xFF", 4)) { charset = "UTF-32BE"; }
    else if (dataLen >= 4 and 0 == memcmp(pData, "\xFF\xFE\x00\x00", 4)) { charset = "UTF-32LE"; }
    else if (g_str_has_prefix(pData,             "\xFE\xFF"))            { charset = "UTF-16BE"; }
    else if (g_str_has_prefix(pData,             "\xFF\xFE"))            { charset = "UTF-16LE"; }
    else if (g_str_has_prefix(pData,             "\x2B\x2F\x76"))        { charset = "UTF-7"; }
    else if (g_str_has_prefix(pData,             "\xF7\x64\x4C"))        { charset = "UTF-1"; }
    else if (g_str_has_prefix(pData,             "\xDD\x73\x66\x73"))    { charset = "UTF-EBCDIC"; }
    else if (g_str_has_prefix(pData,             "\x0E\xFE\xFF"))        { charset = "SCSU"; }
    else if (g_str_has_prefix(pData,             "\xFB\xEE\x28"))        { charset = "BOCU-1"; }
    else if (g_str_has_prefix(pData,             "\x84\x31\x95\x33"))    { charset = "GB-18030"; }
    else if (is_utf8_beyond_ascii(QByteArrayView{pData, static_cast<qsizetype>(dataLen)})) { charset = "UTF-8"; } // uchardet can take it for another one
    else {
        // no BOM, try with uchardet
        uchardet_t handle = uchardet_new();
        if (0 == uchardet_handle_data(handle, pData, dataLen)) {
            uchardet_data_end(handle);
            charset = uchardet_get_charset(handle);
        }
        uchardet_delete(handle);
    }
    ctlog::debug("{} -> charset: {}", dataLen, charset);
    return charset;
}

bool CtStrUtil::is_codeset_not_utf8(const std::string& codeset)
{
    return not codeset.empty() and codeset != "ASCII" and codeset != "UTF-8";
}

// Text in one of the encodings that Qt knows. False when it does not know it
static bool _decode(const std::string& text, const std::string& codeset, CtString& decoded)
{
    QStringDecoder decoder{codeset.c_str(), QStringDecoder::Flag::Default};
    if (not decoder.isValid()) return false;
    decoded = QString{decoder.decode(QByteArrayView{text.data(), static_cast<qsizetype>(text.size())})};
    return true;
}

void CtStrUtil::convert_if_not_utf8(std::string& inOutText, const bool sanitise)
{
    const std::string codeset = CtStrUtil::get_encoding(inOutText.c_str(), inOutText.size());
    if (CtStrUtil::is_codeset_not_utf8(codeset)) {
        CtString decoded;
        if (not _decode(inOutText, codeset, decoded)) {
            ctlog::debug("!! {} unknown encoding {}", __FUNCTION__, codeset);
            return;
        }
        inOutText = decoded.raw();
    }
    if (str::startswith(inOutText, "\xEF\xBB\xBF")) {
        // remove UTF-8 BOM
        inOutText = inOutText.substr(3);
    }
    if (sanitise) {
        inOutText = str::sanitize_bad_symbols(inOutText);
    }
}

bool CtStrUtil::string_any_encoding_to_utf8(const std::string& text, CtString& utf8_text)
{
    const std::string codeset = CtStrUtil::get_encoding(text.data(), text.size());
    if (not CtStrUtil::is_codeset_not_utf8(codeset) or not _decode(text, codeset, utf8_text)) {
        if (not _decode(text, "UTF-8", utf8_text)) return false;
    }
    if (0xFEFF == utf8_text[0]) utf8_text = utf8_text.substr(1); // BOM
    utf8_text.QString::replace("\r\n", "\n").replace('\r', '\n');
    if (utf8_text.endsWith('\n')) utf8_text.chop(1); // the end of the last line does not begin another one
    return true;
}

bool CtStrUtil::file_any_encoding_to_utf8(const std::string& filepath, CtString& utf8_text)
{
    try {
        return CtStrUtil::string_any_encoding_to_utf8(fs::file_get_contents(filepath), utf8_text);
    }
    catch (const CtError& error) {
        ctlog::warn("!! {} {}", __FUNCTION__, error.what());
        return false;
    }
}

// "DejaVu Sans Bold 11.5": the size is the last word, when it is a number
static bool _split_font(const CtString& fontStr, CtString& family, double& size)
{
    const QString trimmed = fontStr.trimmed();
    const qsizetype space = trimmed.lastIndexOf(' ');
    bool ok{false};
    const double value = trimmed.mid(space + 1).remove("px").toDouble(&ok);
    family = ok ? trimmed.left(std::max<qsizetype>(space, 0)).trimmed() : trimmed;
    size = ok ? value : 0;
    return ok;
}

CtString CtFontUtil::get_font_family(const CtString& fontStr)
{
    CtString family;
    double size;
    (void)_split_font(fontStr, family, size);
    return family;
}

int CtFontUtil::get_font_size(const CtString& fontStr)
{
    return static_cast<int>(get_font_size_d(fontStr));
}

CtString CtFontUtil::get_font_str(const CtString& fontFamily, const int fontSize)
{
    return fontFamily + CtConst::CHAR_SPACE + std::to_string(fontSize);
}

double CtFontUtil::get_font_size_d(const CtString& fontStr)
{
    CtString family;
    double size;
    if (not _split_font(fontStr, family, size)) {
        ctlog::warn("{} {}", __FUNCTION__, fontStr.raw());
    }
    return size;
}

CtString CtFontUtil::get_font_str(const CtString& fontFamily, const double fontSize)
{
    // If size is whole, emit as integer for backward-compatible config files.
    // Otherwise emit one decimal — Pango parses "Family 11.5" natively.
    if (std::abs(fontSize - std::round(fontSize)) < 0.001) {
        return fontFamily + CtConst::CHAR_SPACE + std::to_string((int)std::round(fontSize));
    }
    // ct_format uses '.' as decimal separator regardless of LC_NUMERIC,
    // unlike snprintf("%.1f"). Pango font-description parsing requires '.'
    // (e.g. "Sans 11,5" gets parsed as size 5 in a comma-decimal locale),
    // so use fmt to stay locale-independent.
    return fontFamily + CtConst::CHAR_SPACE + ct_format("{:.1f}", fontSize);
}

static constexpr size_t RGB24_STR_SIZE = 8; // "#rrggbb" and the end

void CtRgbUtil::set_rgb24str_from_rgb24int(uint32_t rgb24Int, char* rgb24StrOut)
{
    uint8_t r = (rgb24Int >> 16) & 0xff;
    uint8_t g = (rgb24Int >> 8) & 0xff;
    uint8_t b = rgb24Int & 0xff;
    snprintf(rgb24StrOut, RGB24_STR_SIZE, "#%.2x%.2x%.2x", r, g, b);
}

uint32_t CtRgbUtil::get_rgb24int_from_rgb24str(const char* rgb24Str)
{
    const char* scanStart = '#' == rgb24Str[0] ? rgb24Str + 1 : rgb24Str;
    uint32_t r = CtStrUtil::guint32_from_hex_chars(scanStart, 2);
    uint32_t g = CtStrUtil::guint32_from_hex_chars(scanStart+2, 2);
    uint32_t b = CtStrUtil::guint32_from_hex_chars(scanStart+4, 2);
    return (r << 16 | g << 8 | b);
}

char* CtRgbUtil::set_rgb24str_from_str_any(const char* rgbStrAny, char* rgb24StrOut)
{
    if (0 == strncmp(rgbStrAny, "rgb", 3)) {
        const CtColor rgba{CtString{rgbStrAny}};
        uint16_t r = rgba.get_red_u();
        uint16_t g = rgba.get_green_u();
        uint16_t b = rgba.get_blue_u();
        r >>= 8;
        g >>= 8;
        b >>= 8;
        snprintf(rgb24StrOut, RGB24_STR_SIZE, "#%.2x%.2x%.2x", r, g, b);
        return rgb24StrOut;
    }
    const char* scanStart = '#' == rgbStrAny[0] ? rgbStrAny + 1 : rgbStrAny;
    switch (strlen(scanStart)) {
        case 12: {
            uint16_t r = (uint16_t)CtStrUtil::guint32_from_hex_chars(scanStart, 4);
            uint16_t g = (uint16_t)CtStrUtil::guint32_from_hex_chars(scanStart+4, 4);
            uint16_t b = (uint16_t)CtStrUtil::guint32_from_hex_chars(scanStart+8, 4);
            r >>= 8;
            g >>= 8;
            b >>= 8;
            snprintf(rgb24StrOut, RGB24_STR_SIZE, "#%.2x%.2x%.2x", r, g, b);
        } break;
        case 6: {
            snprintf(rgb24StrOut, RGB24_STR_SIZE, "#%s", scanStart);
        } break;
        case 3: {
            snprintf(rgb24StrOut, RGB24_STR_SIZE, "#%c%c%c%c%c%c", scanStart[0], scanStart[0], scanStart[1], scanStart[1], scanStart[2], scanStart[2]);
        } break;
        default:
            ctlog::error("!! set_rgb24str_from_str_any {}", rgbStrAny);
            snprintf(rgb24StrOut, RGB24_STR_SIZE, "#");
    }
    return rgb24StrOut;
}


CtString CtRgbUtil::rgb_to_no_white(CtString in_rgb)
{
    char out_rgb[16] = {};
    const std::string in_str = in_rgb;
    const char* scanStart = '#' == in_str[0] ? in_str.c_str() + 1 : in_str.c_str();
    if (strlen(scanStart) == 12)
    {
        uint32_t r = CtStrUtil::guint32_from_hex_chars(scanStart, 4);
        uint32_t g = CtStrUtil::guint32_from_hex_chars(scanStart+4, 4);
        uint32_t b = CtStrUtil::guint32_from_hex_chars(scanStart+8, 4);
        // r+g+b black is 0
        // r+g+b white is 3*65535
        uint32_t max_48 = 65535;
        if (r+g+b > 2.2 * max_48)
        {
            r = max_48 - r;
            g = max_48 - g;
            b = max_48 - b;
            snprintf(out_rgb, sizeof(out_rgb), "#%.4x%.4x%.4x", r, g, b);
            return out_rgb;
        }
    }
    else
    {
        uint32_t rgb24Int = get_rgb24int_from_str_any(scanStart);
        uint32_t r = (rgb24Int >> 16) & 0xff;
        uint32_t g = (rgb24Int >> 8) & 0xff;
        uint32_t b = rgb24Int & 0xff;
        // r+g+b black is 0
        // r+g+b white is 3*255
        uint32_t max_24 = 255;
        if (r+g+b > 2.2*max_24)
        {
            r = max_24 - r;
            g = max_24 - g;
            b = max_24 - b;
            snprintf(out_rgb, sizeof(out_rgb), "#%.2x%.2x%.2x", r, g, b);
            return out_rgb;
        }
    }
    return in_rgb;
}

std::string CtRgbUtil::get_rgb24str_from_str_any(const std::string& rgbStrAny)
{
    char rgb24Str[8];
    set_rgb24str_from_str_any(rgbStrAny.c_str(), rgb24Str);
    return rgb24Str;
}


uint32_t CtRgbUtil::get_rgb24int_from_str_any(const char* rgbStrAny)
{
    char rgb24Str[8];
    set_rgb24str_from_str_any(rgbStrAny, rgb24Str);
    return get_rgb24int_from_rgb24str(rgb24Str);
}

std::string CtRgbUtil::rgb_to_string_48(const CtColor& color)
{
    char rgbStrOut[14];
    snprintf(rgbStrOut, sizeof(rgbStrOut), "#%.4x%.4x%.4x", color.get_red_u(), color.get_green_u(), color.get_blue_u());
    return rgbStrOut;
}

std::string CtRgbUtil::rgb_to_string_24(const CtColor& color)
{
    char rgb24StrOut[16];
    set_rgb24str_from_str_any(CtRgbUtil::rgb_to_string_48(color).c_str(), rgb24StrOut);
    return rgb24StrOut;
}

double CtRgbUtil::get_relative_luminance(const CtColor& rgba)
{
    auto sRGBtoLin = [](double colorChannel) {
        if (colorChannel <= 0.04045) return colorChannel / 12.92;
        return std::pow((colorChannel + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * sRGBtoLin(rgba.get_red()) +
           0.7152 * sRGBtoLin(rgba.get_green()) +
           0.0722 * sRGBtoLin(rgba.get_blue());
}

double CtRgbUtil::get_contrast_ratio(const CtColor& c1, const CtColor& c2)
{
    double l1 = get_relative_luminance(c1);
    double l2 = get_relative_luminance(c2);
    if (l1 < l2) std::swap(l1, l2);
    return (l1 + 0.05) / (l2 + 0.05);
}

CtColor CtRgbUtil::ensure_contrast(const CtColor& fg, const CtColor& bg, double min_contrast)
{
    if (get_contrast_ratio(fg, bg) >= min_contrast) {
        return fg;
    }

    double r = fg.get_red();
    double g = fg.get_green();
    double b = fg.get_blue();
    double max_c = std::max({r, g, b});
    double min_c = std::min({r, g, b});
    double h = 0.0, s = 0.0, l = (max_c + min_c) / 2.0;

    if (max_c != min_c) {
        double d = max_c - min_c;
        s = l > 0.5 ? d / (2.0 - max_c - min_c) : d / (max_c + min_c);
        if (max_c == r) {
            h = (g - b) / d + (g < b ? 6.0 : 0.0);
        } else if (max_c == g) {
            h = (b - r) / d + 2.0;
        } else {
            h = (r - g) / d + 4.0;
        }
        h /= 6.0;
    }

    double bg_lum = get_relative_luminance(bg);
    bool bg_is_light = (bg_lum > 0.5);

    auto hsl2rgb = [](double h, double s, double l, double a) -> CtColor {
        auto hue2rgb = [](double p, double q, double t) {
            if (t < 0.0) t += 1.0;
            if (t > 1.0) t -= 1.0;
            if (t < 1.0 / 6.0) return p + (q - p) * 6.0 * t;
            if (t < 1.0 / 2.0) return q;
            if (t < 2.0 / 3.0) return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
            return p;
        };

        CtColor out;
        if (s == 0.0) {
            out.set_rgba(l, l, l, a);
        } else {
            double q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
            double p = 2.0 * l - q;
            out.set_rgba(hue2rgb(p, q, h + 1.0 / 3.0),
                         hue2rgb(p, q, h),
                         hue2rgb(p, q, h - 1.0 / 3.0),
                         a);
        }
        return out;
    };

    CtColor adjusted = fg;
    if (bg_is_light) {
        for (double target_l = std::min(l, 0.45); target_l >= 0.05; target_l -= 0.05) {
            adjusted = hsl2rgb(h, s, target_l, fg.get_alpha());
            if (get_contrast_ratio(adjusted, bg) >= min_contrast) {
                return adjusted;
            }
        }
    } else {
        for (double target_l = std::max(l, 0.55); target_l <= 0.95; target_l += 0.05) {
            adjusted = hsl2rgb(h, s, target_l, fg.get_alpha());
            if (get_contrast_ratio(adjusted, bg) >= min_contrast) {
                return adjusted;
            }
        }
    }

    return adjusted;
}

bool str::startswith(const std::string& str, const std::string& starting)
{
    if (str.length() >= starting.length())
        return (0 == str.compare(0, starting.length(), starting));
    return false;
}

bool str::endswith(const std::string& str, const std::string& ending)
{
    if (str.length() >= ending.length())
        return (0 == str.compare(str.length() - ending.length(), ending.length(), ending));
    return false;
}

int str::indexOf(const CtString& str, const CtString& lookup_str)
{
    size_t index = str.find(lookup_str);
    return index != CtString::npos ? static_cast<int>(index) : -1;
}

int str::indexOf(const CtString& str, const char32_t uc)
{
    size_t index = str.find(uc);
    return index != CtString::npos ? static_cast<int>(index) : -1;
}

std::string str::xml_escape(const CtString& text)
{
    std::string buffer;
    for (const char ch : text.raw()) {
        switch (ch) {
            case '&':  buffer += "&amp;";  break;
            case '\"': buffer += "&quot;"; break;
            case '\'': buffer += "&#39;";  break;
            case '<':  buffer += "&lt;";   break;
            case '>':  buffer += "&gt;";   break;
            default:   buffer += ch;       break;
        }
    }
    return buffer;
}

CtString str::sanitize_bad_symbols(const CtString& xml_content)
{
    // remove everything forbidden by XML 1.0 specifications
    QString ret;
    ret.reserve(static_cast<qsizetype>(xml_content.size()));
    const QChar* const p = xml_content.constData();
    for (size_t i = 0; i < xml_content.size(); ++i) {
        const char16_t c = p[i].unicode();
        if (p[i].isHighSurrogate()) {
            if (i + 1 < xml_content.size() and p[i + 1].isLowSurrogate()) {
                ret.append(p[i]).append(p[i + 1]);
                ++i;
            }
        }
        else if (0x09 == c or 0x0A == c or 0x0D == c or
                 (c >= 0x20 and not p[i].isLowSurrogate() and not (c >= 0xFDD0 and c <= 0xFDDF) and c < 0xFFFE)) {
            ret.append(p[i]);
        }
    }
    return ret;
}

CtString str::sanitize_for_editor(const CtString& text)
{
    auto f_is_bad = [](const char16_t c) { return '\r' == c or 0x2029 == c or 0xFDD0 == c or 0xFDD1 == c or 0 == c; };
    const auto itFirst = std::find_if(text.cbegin(), text.cend(), [&](const QChar c) { return f_is_bad(c.unicode()); });
    if (itFirst == text.cend()) return text;
    QString ret{text};
    for (qsizetype i = itFirst - text.cbegin(); i < ret.size(); ++i) {
        const char16_t c = ret.at(i).unicode();
        if (not f_is_bad(c)) continue;
        const bool isLineEnd = 0x2029 == c or ('\r' == c and not (i + 1 < ret.size() and '\n' == ret.at(i + 1).unicode()));
        ret[i] = isLineEnd ? QChar{'\n'} : QChar{' '};
    }
    return ret;
}

struct DiacrToAscii {
    DiacrToAscii(const char* replacement_, const char* pattern_)
     : replacement{replacement_}
     , pattern{pattern_}
    {}
    CtString replacement;
    CtString pattern;
    CtRegexPtr pRegExp;
};
static std::list<DiacrToAscii> list_DiacrToAscii{
    {"a", "[àáâãäåāăąạ]"},
    {"A", "[ÀÁÂÃÄÅĀĂĄẠ]"},
    {"b", "[ḅ]"},
    {"B", "[Ḅ]"},
    {"c", "[çćĉċč]"},
    {"C", "[ÇĆĈĊČ]"},
    {"d", "[ďđḍ]"},
    {"D", "[ĎĐḌ]"},
    {"e", "[èéêëēĕėęěẹ]"},
    {"E", "[ÈÉÊËĒĔĖĘĚẸ]"},
    {"g", "[ĝğġģ]"},
    {"G", "[ĜĞĠĢ]"},
    {"h", "[ĥħḥ]"},
    {"H", "[ĤĦḤ]"},
    {"i", "[ìíîïĩīĭįıị]"},
    {"I", "[ÌÍÎÏĨĪĬĮİỊ]"},
    {"j", "[ĵ]"},
    {"J", "[Ĵ]"},
    {"k", "[ķḳ]"},
    {"K", "[ĶḲ]"},
    {"l", "[ĺļľŀłḷ]"},
    {"L", "[ĹĻĽĿŁḶ]"},
    {"m", "[ṃ]"},
    {"M", "[Ṃ]"},
    {"n", "[ñńņňŉṇ]"},
    {"N", "[ÑŃŅŇṆ]"},
    {"o", "[òóôõöøōŏőọ]"},
    {"O", "[ÒÓÔÕÖØŌŎŐỌ]"},
    {"r", "[ŕŗřṛ]"},
    {"R", "[ŔŖŘṚ]"},
    {"s", "[śŝşšṣ]"},
    {"S", "[ŚŜŞŠṢ]"},
    {"t", "[ţťŧṭ]"},
    {"T", "[ŢŤŦṬ]"},
    {"u", "[ùúûüũūŭůűųụ]"},
    {"U", "[ÙÚÛÜŨŪŬŮŰŲỤ]"},
    {"w", "[ŵẉ]"},
    {"W", "[ŴẈ]"},
    {"y", "[ýŷÿỵ]"},
    {"Y", "[ÝŶŸỴ]"},
    {"z", "[źżžẓ]"},
    {"Z", "[ŹŻŽẒ]"},
};
static bool list_DiacrToAscii_initialised{false};

// https://docs.oracle.com/cd/E29584_01/webhelp/mdex_basicDev/src/rbdv_chars_mapping.html
CtString str::diacritical_to_ascii(const CtString& in_text)
{
    CtString tmp_str{in_text};
    if (not list_DiacrToAscii_initialised) {
        list_DiacrToAscii_initialised = true;
        for (DiacrToAscii& curr_DiacrToAscii : list_DiacrToAscii) {
            curr_DiacrToAscii.pRegExp = CtRegex::create(curr_DiacrToAscii.pattern);
        }
    }
    for (DiacrToAscii& curr_DiacrToAscii : list_DiacrToAscii) {
        if (curr_DiacrToAscii.pRegExp->match(tmp_str)) {
            tmp_str = curr_DiacrToAscii.pRegExp->replace(tmp_str, curr_DiacrToAscii.replacement);
        }
    }
    return tmp_str;
}

CtString str::re_escape(const CtString& text)
{
    return CtRegex::escape_string(text);
}

CtString str::no_markup(const CtString& text)
{
    QString ret = text;
    ret.remove("<b>").remove("</b>");
    return ret;
}

CtString str::time_format(const std::string& format, const time_t& time)
{
    std::tm* localtime = std::localtime(&time);
    if (not localtime) return "";
    char buffer[256];
    size_t len = strftime(buffer, sizeof(buffer), format.c_str(), localtime);
    if (len == 0)
        len = strftime(buffer, sizeof(buffer), CtConst::TIMESTAMP_FORMAT_DEFAULT, localtime);
    if (len == 0) return "";
    QStringDecoder from_utf8{QStringDecoder::Utf8};
    const QString text = from_utf8.decode(QByteArrayView{buffer, static_cast<qsizetype>(len)});
    return from_utf8.hasError() ? QString::fromLocal8Bit(buffer, static_cast<qsizetype>(len)) : text;
}

CtString str::swapcase(const CtString& text)
{
    QString ret_text;
    for (const char32_t c : text.toUcs4()) {
        const QString symbol = QString::fromUcs4(&c, 1);
        const QString upper = symbol.toUpper();
        ret_text += symbol == upper ? symbol.toLower() : upper;
    }
    return ret_text;
}

CtString str::repeat(const CtString& input, int num)
{
    return num <= 0 ? CtString{} : CtString{input.repeated(num)};
}
