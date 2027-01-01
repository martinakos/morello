/*
 * ct_actions_format.cc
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

#include "ct_actions.h"
#include "ct_code_colours.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_list.h"
#include "ct_misc_utils.h"
#include "ct_text_iter_util.h"
#include "ct_text_view.h"

namespace {

// Calls the function for each part of the text that has the same tags
void for_each_tags_run(const CtTextBufferPtr& pBuffer, const int start, const int end,
                       const std::function<void(const CtTextIter&, const CtTextIter&, const std::vector<CtTextTagPtr>&)>& func)
{
    CtTextIter iter = pBuffer->get_iter_at_offset(start);
    while (iter.get_offset() < end) {
        CtTextIter next = iter;
        if (not next.forward_to_tag_toggle() or next.get_offset() > end) next = pBuffer->get_iter_at_offset(end);
        if (next.get_offset() <= iter.get_offset()) break;
        func(iter, next, iter.get_tags());
        iter = next;
    }
}

// The prefix of the names of the tags of a property
std::string tag_prefix(const std::string& tag_property)
{
    return tag_property + "_";
}

// The properties that "Remove Formatting" removes, and that the last format remembers
const std::vector<std::string>& format_properties()
{
    static const std::vector<std::string> properties{
        CtConst::TAG_WEIGHT, CtConst::TAG_FOREGROUND, CtConst::TAG_BACKGROUND, CtConst::TAG_STYLE, CtConst::TAG_UNDERLINE,
        CtConst::TAG_STRIKETHROUGH, CtConst::TAG_INDENT, CtConst::TAG_SCALE, CtConst::TAG_JUSTIFICATION, CtConst::TAG_FAMILY};
    return properties;
}

int indent_of(const CtTextIter& iter)
{
    for (const CtTextTagPtr& pTag : iter.get_tags()) {
        const std::string name = pTag->property_name();
        if (str::startswith(name, CtConst::TAG_INDENT_PREFIX)) return std::atoi(name.substr(CtConst::TAG_INDENT_PREFIX.size()).c_str());
    }
    return 0;
}

// Whether all the text has the attribute. The ends of the lines do not count
bool all_text_has(const CtTextBufferPtr& pBuffer, const int start, const int end, const CtString& tagName)
{
    bool anyText{false}, allHaveIt{true};
    for_each_tags_run(pBuffer, start, end, [&](const CtTextIter& from, const CtTextIter& to, const std::vector<CtTextTagPtr>& tags) {
        const QString text = pBuffer->get_slice(from, to);
        if (std::all_of(text.begin(), text.end(), [](const QChar c) { return '\n' == c or '\r' == c; })) return;
        anyText = true;
        if (std::none_of(tags.begin(), tags.end(), [&](const CtTextTagPtr& pTag) { return pTag->property_name() == tagName; })) allHaveIt = false;
    });
    return anyText and allHaveIt;
}

// The word where the cursor is, or the one that ends there
std::optional<std::pair<CtTextIter, CtTextIter>> word_at(CtTextIter iter_start)
{
    const auto f_in_word = [](const char32_t c) { return CtChar::is_alnum(c) or (0 != c and CtString::npos != CtConst::SELWORD_CHARS_DEFAULT.find(c)); };
    const auto f_only_joins = [](const char32_t c) { return not CtChar::is_alnum(c); };
    CtTextIter iter_end = iter_start;
    if (not f_in_word(iter_end.get_char())) {
        // the cursor may be just after the word
        if (not iter_start.backward_char() or not f_in_word(iter_start.get_char())) return std::nullopt;
        iter_end = iter_start;
    }
    while (f_in_word(iter_end.get_char()) and iter_end.forward_char()) {}
    while (iter_start.backward_char()) {
        if (not f_in_word(iter_start.get_char())) {
            iter_start.forward_char();
            break;
        }
    }
    // Characters such as - only join letters
    while (iter_start < iter_end and f_only_joins(iter_start.get_char())) iter_start.forward_char();
    while (iter_start < iter_end) {
        CtTextIter last = iter_end;
        last.backward_char();
        if (not f_only_joins(last.get_char())) break;
        iter_end = last;
    }
    if (iter_end <= iter_start) return std::nullopt;
    return std::make_pair(iter_start, iter_end);
}

} // namespace

CtTextView& CtActions::_active_view() const
{
    return _pCtMainWin->active_text_view();
}

bool CtActions::_can_format_or_error()
{
    return _is_there_selected_node_or_error() and _is_curr_node_not_read_only_or_error();
}

void CtActions::_format_selection(const char* name, const CtString& tag_property, const CtString& value)
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    _pCtMainWin->format_change(view, name, [&]() {
        apply_tag(tag_property, value, std::nullopt, std::nullopt, view.get_buffer());
    });
}

void CtActions::_format_paragraph(const char* name, const CtString& tag_property, const CtString& value)
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextRange range = CtList{_pCtConfig, view.get_buffer()}.get_paragraph_iters();
    if (not range.iter_start) return;
    _pCtMainWin->format_change(view, name, [&]() {
        apply_tag(tag_property, value, range.iter_start, range.iter_end, view.get_buffer());
    });
}

CtActions::FormatState CtActions::get_format_state() const
{
    FormatState ret;
    const CtTextBufferPtr pBuffer = _active_view().get_buffer();
    if (not pBuffer) return ret;
    // The names of the tags that all the text has, and the sizes that some of it has
    std::vector<std::string> common;
    std::set<std::string> scales;
    const auto f_look_at = [&](const int start, const int end) {
        common.clear();
        scales.clear();
        bool isFirst{true};
        for_each_tags_run(pBuffer, start, end, [&](const CtTextIter& from, const CtTextIter& to, const std::vector<CtTextTagPtr>& tags) {
            // the ends of the lines do not count, as for the commands
            bool hasText{false};
            for (CtTextIter iter = from; not hasText and iter < to; ) {
                hasText = '\n' != iter.get_char() and '\r' != iter.get_char();
                if (not iter.forward_char()) break;
            }
            if (not hasText) return;
            std::vector<std::string> names;
            std::string scale;
            for (const CtTextTagPtr& pTag : tags) {
                names.push_back(pTag->property_name());
                if (str::startswith(names.back(), CtConst::TAG_SCALE_PREFIX)) scale = names.back().substr(CtConst::TAG_SCALE_PREFIX.size());
            }
            scales.insert(scale);
            if (isFirst) common = names;
            else common.erase(std::remove_if(common.begin(), common.end(), [&names](const std::string& name) { return not vec::exists(names, name); }), common.end());
            isFirst = false;
        });
    };

    CtTextIter start, end;
    const CtTextIter cursor = pBuffer->get_insert()->get_iter();
    if (not pBuffer->get_selection_bounds(start, end)) {
        const auto word = word_at(cursor);
        end = word ? word->second : cursor;
        start = word ? word->first : cursor;
        // between words, the format of what is before
        if (not word) start.backward_char();
    }
    f_look_at(start.get_offset(), end.get_offset());
    static const std::vector<std::tuple<const char*, const char*, const char*>> formats{
        {"fmt_bold", CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY}, {"fmt_italic", CtConst::TAG_STYLE, CtConst::TAG_PROP_VAL_ITALIC},
        {"fmt_underline", CtConst::TAG_UNDERLINE, CtConst::TAG_PROP_VAL_SINGLE}, {"fmt_strikethrough", CtConst::TAG_STRIKETHROUGH, CtConst::TAG_PROP_VAL_TRUE},
        {"fmt_monospace", CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE}, {"fmt_superscript", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUP},
        {"fmt_subscript", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUB}, {"fmt_small", CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SMALL}};
    for (const auto& [command, property, value] : formats) {
        if (vec::exists(common, tag_prefix(property) + value)) ret.commands.insert(command);
    }
    ret.scale = ret.commands.count("fmt_small") ? CtConst::TAG_PROP_VAL_SMALL : "";

    // These belong to the lines
    CtList list{_pCtConfig, pBuffer};
    const CtTextRange range = list.get_paragraph_iters();
    if (range.iter_start) {
        f_look_at(range.iter_start.get_offset(), range.iter_end.get_offset());
        const auto f_is_heading = [](const std::string& scale) { return 2u == scale.size() and 'h' == scale.front(); };
        const auto itHeading = std::find_if(scales.begin(), scales.end(), f_is_heading);
        if (itHeading != scales.end()) {
            if (1u == scales.size()) {
                ret.scale = *itHeading;
                ret.commands.insert("fmt_" + *itHeading);
            }
            else ret.scale.reset();
        }
        std::string justification{CtConst::TAG_PROP_VAL_LEFT};
        for (const std::string& name : common) {
            if (str::startswith(name, CtConst::TAG_JUSTIFICATION_PREFIX)) justification = name.substr(CtConst::TAG_JUSTIFICATION_PREFIX.size());
        }
        ret.commands.insert("fmt_justify_" + justification);
    }
    switch (list.get_paragraph_list_info(pBuffer->get_selection_bounds(start, end) ? start : cursor).type) {
        case CtListType::Bullet: ret.commands.insert("handle_bull_list"); break;
        case CtListType::Number: ret.commands.insert("handle_num_list"); break;
        case CtListType::Todo:   ret.commands.insert("handle_todo_list"); break;
        case CtListType::None:   break;
    }
    return ret;
}

void CtActions::set_text_scale(const CtString& scale)
{
    if (not _can_format_or_error()) return;
    const CtTextBufferPtr pBuffer = _active_view().get_buffer();
    const CtTextRange range = CtList{_pCtConfig, pBuffer}.get_paragraph_iters();
    const auto f_paragraph_has = [&](const CtString& value) {
        return range.iter_start and all_text_has(pBuffer, range.iter_start.get_offset(), range.iter_end.get_offset(), CtConst::TAG_SCALE_PREFIX + value);
    };
    static const std::vector<const char*> headings{CtConst::TAG_PROP_VAL_H1, CtConst::TAG_PROP_VAL_H2, CtConst::TAG_PROP_VAL_H3,
                                                   CtConst::TAG_PROP_VAL_H4, CtConst::TAG_PROP_VAL_H5, CtConst::TAG_PROP_VAL_H6};
    if (scale.empty()) {
        const bool isHeading = std::any_of(headings.begin(), headings.end(), [&](const char* heading) { return f_paragraph_has(heading); });
        if (isHeading) _format_paragraph("normal_text", CtConst::TAG_SCALE, "-");
        else _format_selection("normal_text", CtConst::TAG_SCALE, "-");
        return;
    }
    // the commands remove the format that the text already has
    for (const char* heading : headings) {
        if (scale == heading and not f_paragraph_has(scale)) _format_paragraph(heading, CtConst::TAG_SCALE, scale);
    }
    if (scale != CtConst::TAG_PROP_VAL_SMALL) return;
    CtTextIter start, end;
    if (pBuffer->get_selection_bounds(start, end) and all_text_has(pBuffer, start.get_offset(), end.get_offset(), CtConst::TAG_SCALE_PREFIX + scale)) return;
    _format_selection(CtConst::TAG_PROP_VAL_SMALL, CtConst::TAG_SCALE, scale);
}

void CtActions::_change_indent(const int change)
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    const CtTextRange range = CtList{_pCtConfig, pBuffer}.get_paragraph_iters();
    if (not range.iter_start) return;
    const int newIndent = indent_of(range.iter_start) + change;
    if (newIndent < 0) return;
    _pCtMainWin->format_change(view, change > 0 ? "indent" : "unindent", [&]() {
        // "-" removes the attribute
        apply_tag(CtConst::TAG_INDENT, newIndent > 0 ? std::to_string(newIndent) : "-", range.iter_start, range.iter_end, pBuffer);
    });
}

void CtActions::_list_handler(const CtListType listType)
{
    if (_can_format_or_error()) CtList{_pCtConfig, _active_view().get_buffer()}.list_handler(listType);
}

// ---- The format of another text

void CtActions::_save_tags_as_latest(const CtTextBufferPtr& pTextBuffer, const int offset)
{
    std::vector<std::string> properties, values;
    for (const CtTextTagPtr& pTag : pTextBuffer->get_iter_at_offset(offset).get_tags()) {
        const std::string name = pTag->property_name();
        for (const std::string& property : format_properties()) {
            if (not str::startswith(name, tag_prefix(property))) continue;
            properties.push_back(property);
            values.push_back(name.substr(property.size() + 1u));
        }
    }
    if (properties.empty()) return;
    _pCtConfig->latestTagProp = str::join(properties, ",");
    _pCtConfig->latestTagVal = str::join(values, ",");
}

void CtActions::save_tags_at_cursor_as_latest()
{
    if (not _is_there_selected_node_or_error()) return;
    const CtTextBufferPtr pBuffer = _active_view().get_buffer();
    _save_tags_as_latest(pBuffer, pBuffer->get_insert()->get_iter().get_offset());
}

void CtActions::apply_tags_latest()
{
    if (not _can_format_or_error()) return;
    if (_pCtConfig->latestTagProp.empty()) {
        CtDialogs::warning_dialog(_("No Previous Text Format Was Performed During This Session."), *_pCtMainWin);
        return;
    }
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    if (not pBuffer->get_has_selection() and not apply_tag_try_automatic_bounds(pBuffer, pBuffer->get_insert()->get_iter())) {
        CtDialogs::warning_dialog(_("No Text is Selected."), *_pCtMainWin);
        return;
    }
    // One step for the undo, also when there are many attributes
    _pCtMainWin->format_change(view, "apply_latest", [&]() {
        CtTextIter start, end;
        pBuffer->get_selection_bounds(start, end);
        const int startOffset = start.get_offset();
        const int endOffset = end.get_offset();
        _remove_format_tags(pBuffer, startOffset, endOffset, false/*dismiss_link*/);
        const std::vector<std::string> properties = str::split(_pCtConfig->latestTagProp, ",");
        const std::vector<std::string> values = str::split(_pCtConfig->latestTagVal, ",");
        for (size_t i = 0u; i < std::min(properties.size(), values.size()); ++i) {
            apply_tag(properties[i], values[i], pBuffer->get_iter_at_offset(startOffset), pBuffer->get_iter_at_offset(endOffset), pBuffer);
        }
    });
}

void CtActions::_remove_format_tags(const CtTextBufferPtr& text_buffer, const int start, const int end, const bool dismiss_link)
{
    for_each_tags_run(text_buffer, start, end, [&](const CtTextIter& from, const CtTextIter& to, const std::vector<CtTextTagPtr>& tags) {
        for (const CtTextTagPtr& pTag : tags) {
            const std::string name = pTag->property_name();
            bool remove{false};
            if (dismiss_link) {
                remove = str::startswith(name, CtConst::TAG_LINK_PREFIX);
            }
            else {
                remove = str::startswith(name, CtConst::TAG_INVISIBLE_PREFIX);
                for (const std::string& property : format_properties()) remove = remove or str::startswith(name, tag_prefix(property));
            }
            if (remove) text_buffer->remove_tag(pTag, from, to);
        }
    });
}

void CtActions::_remove_text_formatting(const bool dismiss_link)
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    if (not pBuffer->get_has_selection() and not apply_tag_try_automatic_bounds(pBuffer, pBuffer->get_insert()->get_iter())) {
        CtDialogs::warning_dialog(_("No Text is Selected."), *_pCtMainWin);
        return;
    }
    CtTextIter start, end;
    pBuffer->get_selection_bounds(start, end);
    const int startOffset = start.get_offset();
    const int endOffset = end.get_offset();
    _pCtMainWin->format_change(view, "remove_formatting", [&]() {
        _remove_format_tags(pBuffer, startOffset, endOffset, dismiss_link);
    });
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, true/*new_machine_state*/);
}

// ---- One attribute

bool CtActions::apply_tag_try_automatic_bounds(const CtTextBufferPtr& text_buffer, const CtTextIter& iter_cursor)
{
    const auto word = word_at(iter_cursor);
    if (word) text_buffer->select_range(word->first, word->second);
    return word.has_value();
}

void CtActions::apply_tag(const CtString& tag_property,
                          CtString property_value,
                          std::optional<CtTextIter> iter_sel_start,
                          std::optional<CtTextIter> iter_sel_end,
                          CtTextBufferPtr text_buffer)
{
    const std::string property = tag_property;
    if (not text_buffer) text_buffer = _active_view().get_buffer();
    if (not text_buffer) return;

    int restoreCursorOffset{-1};
    bool isNewLink{true};
    if (not iter_sel_start or not iter_sel_end) {
        if (not text_buffer->get_has_selection()) {
            const CtTextIter iterCursor = text_buffer->get_insert()->get_iter();
            if (CtConst::TAG_LINK != property) {
                restoreCursorOffset = iterCursor.get_offset();
                if (not apply_tag_try_automatic_bounds(text_buffer, iterCursor)) {
                    CtDialogs::warning_dialog(_("No Text is Selected."), *_pCtMainWin);
                    return;
                }
            }
            else {
                // The link where the cursor is, the word where it is, or the text that is asked for
                const CtString currLink = CtTextIterUtil::link_check_around_cursor(text_buffer);
                if (not currLink.empty()) {
                    isNewLink = false;
                    _link_entry = CtMiscUtil::get_link_entry_from_property(currLink);
                    if (CtLinkType::None == _link_entry.type) {
                        CtDialogs::error_dialog(str::format("Tag Name Not Recognized! (%s)", currLink), *_pCtMainWin);
                        _link_entry.type = CtLinkType::Webs;
                        return;
                    }
                }
                else if (not apply_tag_try_automatic_bounds(text_buffer, iterCursor)) {
                    const CtString linkName = CtDialogs::img_n_entry_dialog(*_pCtMainWin, _("Link Name"), "", "ct_link_handle");
                    if (linkName.empty()) return;
                    const int start = iterCursor.get_offset();
                    const CtTextIter iterEnd = text_buffer->insert(iterCursor, linkName);
                    text_buffer->select_range(text_buffer->get_iter_at_offset(start), iterEnd);
                }
            }
        }
        else if (CtConst::TAG_LINK == property and property_value.empty()) {
            // The selected text may be a link
            CtTextIter start, end;
            text_buffer->get_selection_bounds(start, end);
            const std::optional<CtString> link = CtTextIterUtil::iter_get_tag_startingwith(start, CtConst::TAG_LINK);
            if (link and all_text_has(text_buffer, start.get_offset(), end.get_offset(), *link)) {
                isNewLink = false;
                _link_entry = CtMiscUtil::get_link_entry_from_property(link->substr(5));
            }
        }
        CtTextIter start, end;
        text_buffer->get_selection_bounds(start, end);
        iter_sel_start = start;
        iter_sel_end = end;
    }
    const int startOffset = iter_sel_start->get_offset();
    const int endOffset = iter_sel_end->get_offset();

    if (property_value.empty()) {
        if (CtConst::TAG_LINK == property) {
            if (isNewLink and CtTextIterUtil::startswith_any(*iter_sel_start, CtConst::WEB_LINK_STARTERS)) {
                _link_entry.type = CtLinkType::Webs;
                _link_entry.webs = text_buffer->get_text(*iter_sel_start, *iter_sel_end);
            }
            if (not CtDialogs::link_handle_dialog(*_pCtMainWin, isNewLink, _link_entry)) return;
            property_value = CtMiscUtil::get_link_property_from_entry(_link_entry);
            if (property_value.empty()) return;
        }
        else {
            const bool isForeground = CtConst::TAG_FOREGROUND == property;
            CtString colour = isForeground ? _pCtConfig->currColour_fg : _pCtConfig->currColour_bg;
            switch (CtDialogs::colour_pick_dialog(_pCtMainWin, isForeground ? _("Pick a Foreground Color") : _("Pick a Background Color"),
                                                  colour, true/*allow_remove_colour*/)) {
                case CtDialogs::CtPickDlgState::CANCEL: return;
                case CtDialogs::CtPickDlgState::REMOVE_COLOR: property_value = "-"; break;
                case CtDialogs::CtPickDlgState::SELECTED:
                    (isForeground ? _pCtConfig->currColour_fg : _pCtConfig->currColour_bg) = colour;
                    property_value = colour;
                    break;
            }
        }
    }

    // An attribute that all the text has already is removed
    static const std::set<std::string> toggles{CtConst::TAG_WEIGHT, CtConst::TAG_STYLE, CtConst::TAG_UNDERLINE,
                                               CtConst::TAG_STRIKETHROUGH, CtConst::TAG_FAMILY, CtConst::TAG_SCALE};
    if (0u != toggles.count(property)) {
        const CtString tagName = tag_prefix(property) + property_value.toStdString();
        if (all_text_has(text_buffer, startOffset, endOffset, tagName)) property_value = "-";
    }

    // A character has one value of an attribute
    for_each_tags_run(text_buffer, startOffset, endOffset, [&](const CtTextIter& from, const CtTextIter& to, const std::vector<CtTextTagPtr>& tags) {
        for (const CtTextTagPtr& pTag : tags) {
            if (str::startswith(pTag->property_name(), CtString{tag_prefix(property)})) text_buffer->remove_tag(pTag, from, to);
        }
    });
    if ("-" != property_value) {
        text_buffer->apply_tag_by_name(text_buffer->get_tag_table()->name_exist_or_create(property, property_value),
                                       text_buffer->get_iter_at_offset(startOffset), text_buffer->get_iter_at_offset(endOffset));
    }

    if (restoreCursorOffset >= 0) text_buffer->place_cursor(text_buffer->get_iter_at_offset(restoreCursorOffset));
    if (_pCtMainWin->user_active()) {
        _save_tags_as_latest(text_buffer, startOffset);
        _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, true/*new_machine_state*/);
    }
}

// ---- Code

void CtActions::highlight_as_code()
{
    if (not _can_format_or_error() or not _is_there_text_selection_or_error()) return;
    const std::vector<CtCodeColours::Language>& languages = CtCodeColours::languages();
    // The last ones used come first
    std::vector<std::string> used = str::split(_pCtConfig->codeLanguagesUsed, ";");
    std::vector<std::string> names;
    std::vector<CtDialogs::CtChooseItem> items;
    for (const std::string& name : used) {
        const auto it = std::find_if(languages.begin(), languages.end(), [&name](const auto& language) { return language.name == name; });
        if (it == languages.end()) continue;
        names.push_back(name);
        items.push_back({"ct_done", it->label});
    }
    for (const CtCodeColours::Language& language : languages) {
        if (vec::exists(used, language.name)) continue;
        names.push_back(language.name);
        items.push_back({"", language.label});
    }
    const std::optional<size_t> choice = CtDialogs::choose_item_dialog(*_pCtMainWin, _("Highlight as Code"), items, 0u, false/*as_grid*/, true/*with_filter*/);
    if (not choice) return;
    const std::string language = names[*choice];
    std::string newUsed = language;
    int count{1};
    for (const std::string& name : used) if (not name.empty() and name != language and ++count <= 8) newUsed += ";" + name;
    _pCtConfig->codeLanguagesUsed = newUsed;
    highlight_selection_as_code(language);
}

void CtActions::highlight_selection_as_code(const std::string& language)
{
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    CtTextIter start, end;
    if (not pBuffer->get_selection_bounds(start, end)) return;
    const int startOffset = start.get_offset();
    const int endOffset = end.get_offset();
    // The background where the text is
    std::string background = _pCtConfig->get_colour(CtThemeColour::PageBackground, false/*isDark*/);
    if (const auto pTable = dynamic_cast<const CtTableRich*>(view.parentWidget())) {
        size_t row{0u}, col{0u};
        if (pTable->find_cell(&view, row, col)) {
            if (const std::string cell = get_cell_bg_color(pTable->getTableStyle(), row, col); not cell.empty()) background = cell;
        }
    }
    const QColor colour = to_qcolor(background);
    const bool dark = colour.isValid() and colour.lightness() < 128;
    const std::vector<CtCodeColours::Part> parts = CtCodeColours::colour(pBuffer->get_slice(start, end), language, dark);
    _pCtMainWin->text_change(view, CtMainWin::TextChange::Other, "Highlight as code", [&]() {
        QTextCursor batch{pBuffer->document()};
        batch.beginEditBlock();
        // Only the colours of the code remain, so that a second time gives the same result
        for_each_tags_run(pBuffer, startOffset, endOffset, [&](const CtTextIter& from, const CtTextIter& to, const std::vector<CtTextTagPtr>& tags) {
            for (const CtTextTagPtr& pTag : tags) {
                for (const char* property : {CtConst::TAG_FOREGROUND, CtConst::TAG_WEIGHT, CtConst::TAG_STYLE, CtConst::TAG_UNDERLINE, CtConst::TAG_FAMILY}) {
                    if (str::startswith(pTag->property_name(), tag_prefix(property))) pBuffer->remove_tag(pTag, from, to);
                }
            }
        });
        pBuffer->apply_tag_by_name(pBuffer->get_tag_table()->name_exist_or_create(CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE),
                                   pBuffer->get_iter_at_offset(startOffset), pBuffer->get_iter_at_offset(endOffset));
        for (const CtCodeColours::Part& part : parts) {
            for (const auto& [property, value] : part.attributes) {
                pBuffer->apply_tag_by_name(pBuffer->get_tag_table()->name_exist_or_create(property, value),
                                           pBuffer->get_iter_at_offset(startOffset + part.start), pBuffer->get_iter_at_offset(startOffset + part.end));
            }
        }
        batch.endEditBlock();
    });
    pBuffer->select_range(pBuffer->get_iter_at_offset(startOffset), pBuffer->get_iter_at_offset(endOffset));
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, true/*new_machine_state*/);
}
