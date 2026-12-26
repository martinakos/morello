/*
 * ct_parser.h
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

#include "ct_pixbuf.h"
#include "ct_misc_utils.h"
#include "ct_types.h"
#include "ct_xml.h"
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class CtConfig;

/**
 * @class CtParseError
 * @brief Thrown when an exception occures during parsing
 */
class CtParseError : public std::runtime_error
{
public:
    explicit CtParseError(const std::string& msg) : std::runtime_error("[Parse Exception]: " + msg) {}
};

class CtParserInterface
{
public:
    virtual void feed(const CtString&) = 0;
    virtual ~CtParserInterface() = default;
};

/**
 * @brief Base class for parsers
 */
class CtDocumentBuilder
{
    using broken_links_t = std::map<CtString, std::vector<CtXmlElement*>>;

public:
    enum class checkbox_state
    {
        unchecked = 0,
        ticked = 1,
        marked = 2
    };

    explicit CtDocumentBuilder(const CtConfig* pCtConfig);

    void add_scale_tag(int level, std::optional<std::string> data);
    void add_weight_tag(const CtString& level, std::optional<std::string> data);
    void add_italic_tag(std::optional<std::string> data);
    void add_strikethrough_tag(std::optional<std::string> data);
    void add_list(uint8_t level, const std::string& data);
    void add_ordered_list(unsigned int level, const std::string &data);
    void add_todo_list(checkbox_state state, const std::string& data);
    /// Add a link, text should contain the full qualified name (e.g https://example.com)
    void add_link(const std::string& text);
    void add_superscript_tag(std::optional<std::string> text);
    void add_subscript_tag(std::optional<std::string> text);
    void add_text(std::string text, bool close_tag = true);
    void close_current_tag();
    void add_newline();
    void add_monospace_tag(std::optional<std::string> text);
    void add_tag_data(std::string_view, std::string data);
    /// Code goes in a table with one cell
    void add_code(const std::string& text);
    void add_table(const std::vector<std::vector<CtString>>& table_matrix);
    void add_image(const std::string& path);
    void add_horizontal_line();
    void add_broken_link(const std::string& link);

    /// Rollback to last element and run func
    void with_last_element(const std::function<void()>& func);

    [[nodiscard]] constexpr bool tag_empty() const
    {
        if (!_current_element) return true;
        else                   return !_current_element->get_child_text();
    }

    std::string to_string() { return _document->write_to_string(); }
    CtXmlNode* root_node() const { return _document->get_root_node(); }
    const broken_links_t& broken_links() const { return _broken_links; }
    std::shared_ptr<CtXmlDocument> document() const { return _document; }

    void wipe();

private:
    const CtConfig* const _pCtConfig;
    std::unordered_map<std::string_view, bool> _open_tags;

    CtXmlElement* _build_root_el();

    // XML generation
    std::shared_ptr<CtXmlDocument> _document{std::make_unique<CtXmlDocument>()};

    CtXmlElement* _current_element = nullptr;
    CtXmlElement* _last_element = nullptr;
    broken_links_t _broken_links;
    int _currOffset{0};
};

class CtDocBuildingParser : public CtParserInterface
{
public:
    explicit CtDocBuildingParser(CtConfig* config) : _doc_builder{config} {}
    void wipe_doc() { _doc_builder.wipe(); }

    constexpr const CtDocumentBuilder& doc() const { return _doc_builder; }

    std::string xml_doc_string() { return _doc_builder.to_string(); }

protected:
    constexpr CtDocumentBuilder& doc_builder() { return _doc_builder; }

private:
    CtDocumentBuilder _doc_builder;
};

/**
 * @brief Markdown parser
 * @class CtMDParser
 */
class CtMDParser : public CtDocBuildingParser
{
public:
    explicit CtMDParser(CtConfig* config) : CtDocBuildingParser{config} {}

    void feed(const CtString& stream) override;

    /// Why the last feed() stopped early, empty if it parsed everything
    const std::string& last_error() const { return _lastError; }

private:
    /// Add one line of text with its inline formatting; scaleLevel > 0 makes it a heading
    void _add_spans(const std::string& text, const int scaleLevel);

    std::string _lastError;
};

class CtHtmlParser
{
public:
    struct html_attr
    {
        std::string_view name;
        std::string_view value;
    };

public:
    CtHtmlParser() = default;
    virtual ~CtHtmlParser() = default;

    virtual void feed(const CtString& html);

    virtual void handle_starttag(std::string_view tag, const char** atts) = 0;
    virtual void handle_endtag(std::string_view tag) = 0;
    virtual void handle_data(const std::string& text) = 0;

public:
    static std::list<html_attr> char2list_attrs(const char** atts);
};

class CtHtml2Xml : public CtHtmlParser
{
private:
    enum class ParserState {WAIT_BODY, PARSING_BODY, PARSING_TABLE};
    struct tag_style
    {
        int         tag_id;
        std::string style;
        std::string value;
    };
    struct cell_span
    {
        std::map<std::string, std::string> attrs;
        std::string                        text;
    };
    struct table_cell
    {
        int                    rowspan;
        int                    colspan;
        std::vector<cell_span> spans;
        std::string plain_text() const {
            std::string s;
            for (const auto& sp : spans) s += sp.text;
            return s;
        }
    };
    struct slot_styles
    {
        int slot_style_id;
        std::map<std::string, std::string> styles;
    };

    static const std::set<std::string> HTML_A_TAGS;

public:
    CtHtml2Xml(CtConfig* config,
               std::string image_referrer = "",
               bool use_image_origin_as_referrer = false);

public:
    // virtuals of CtHtmlParser
    void feed(const CtString& html) override;
    void handle_starttag(std::string_view tag, const char** atts) override;
    void handle_endtag(std::string_view tag) override;
    void handle_data(const std::string& text) override;

public:
    void set_local_dir(const std::string& dir)    { _local_dir = dir; }
    void set_outter_xml_doc(CtXmlDocument* doc) { _outter_doc = doc; }
    // Called with a text while an image is being downloaded, and with an empty one afterwards
    void set_status_func(std::function<void(const std::string&)> f_status) { _f_status = std::move(f_status); }
    void set_fallback_pixbuf(CtPixbufPtr pixbuf) { _fallbackPixbuf = std::move(pixbuf); }

    CtString to_string() { return _xml_doc->write_to_string(); }
    const CtXmlDocument& doc() const { return *_xml_doc; }

private:
    void _parse_style_attribute(const CtString& style_data);
    void _parse_font(const char** atts);
    void _start_adding_tag_styles();
    void _add_tag_style(const std::string& style, const std::string& value);
    void _end_adding_tag_styles();
    void _pop_tag_styles();
    int  _get_tag_style_id();
    void _put_tag_styles_on_top_cache();

    CtColor   _get_current_bg_color() const;
    std::map<std::string, std::string> _current_cell_attrs() const;
    std::string _convert_html_color(const std::string& html_color, const std::optional<CtColor>& bg_color = std::nullopt);
    void        _insert_image(std::string img_path, std::string trailing_chars);
    void        _insert_table();
    void        _rich_text_serialize(const std::string& text);
    void        _rich_text_save_pending();

private:
    CtConfig* const       _pCtConfig;
    std::function<void(const std::string&)> _f_status;
    std::string           _local_dir;
    std::string           _image_referrer;
    bool                  _use_image_origin_as_referrer{false};
    CtPixbufPtr _fallbackPixbuf;

    // releated to parsing html
    ParserState           _state;
    int                   _tag_id_generator;
    std::list<tag_style>  _tag_styles;
    bool                  _html_pre_tag_open;
    bool                  _html_td_tag_open;
    bool                  _parsing_valid_tag;
    int                   _html_a_tag_counter;
    char                  _list_type;
    int                   _list_num;
    int                   _list_level;
    std::list<std::list<table_cell>> _table;

    // related to generating xml
    CtXmlDocument        _temp_doc;
    CtXmlDocument*       _outter_doc{nullptr};
    CtXmlDocument*       _xml_doc{nullptr};
    CtXmlElement*        _slot_root;
    int                    _char_offset;
    std::string            _slot_text;
    int                    _slot_style_id;
    std::list<slot_styles> _slot_styles_cache;
};
