/*
 * ct_text_buffer.cc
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


#include "ct_text_buffer.h"
#include "ct_config.h"
#include "ct_const.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include <QBrush>
#include <QFontDatabase>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <cmath>

QColor to_qcolor(const std::string& text)
{
    CtColor color;
    if (not color.set(text)) return {};
    return QColor::fromRgbF(static_cast<float>(color.get_red()), static_cast<float>(color.get_green()),
                            static_cast<float>(color.get_blue()), static_cast<float>(color.get_alpha()));
}

// ---- CtTextTagTable

CtTextTagTable::CtTextTagTable(const CtConfig* pCtConfig)
 : _pCtConfig{pCtConfig}
{
    _set_id({}); // set 0
    if (_pCtConfig) {
        _baseFont.setFamilies({CtFontUtil::get_font_family(_pCtConfig->rtFont)});
        _baseFont.setPointSizeF(CtFontUtil::get_font_size_d(_pCtConfig->rtFont));
    }
}

CtTextTagPtr CtTextTagTable::lookup(const CtString& name) const
{
    const auto it = _byName.find(name.raw());
    return it == _byName.end() ? CtTextTagPtr{} : it->second;
}

void CtTextTagTable::add(const CtTextTagPtr& pTag)
{
    if (pTag->_idx >= 0) return;
    pTag->_idx = static_cast<int>(_tags.size());
    if (0 == pTag->_priority) pTag->_priority = 100 + pTag->_idx;
    _tags.push_back(pTag);
    if (not pTag->property_name().empty()) _byName[pTag->property_name().raw()] = pTag;
}

void CtTextTagTable::formats_changed()
{
    for (Set& set : _sets) set.format.reset();
    ++_formatsRevision;
    _signalFormatsChanged.emit();
}

void CtTextTagTable::set_base_font(const QFont& font)
{
    if (font == _baseFont) return;
    _baseFont = font;
    formats_changed();
}

void CtTextTagTable::_sort_set(Set& set) const
{
    std::stable_sort(set.tags.begin(), set.tags.end(), [](const CtTextTagPtr& a, const CtTextTagPtr& b) { return a->_priority < b->_priority; });
}

int CtTextTagTable::_set_id(std::vector<int> idxs)
{
    const auto it = _setIds.find(idxs);
    if (it != _setIds.end()) return it->second;
    Set set;
    for (const int idx : idxs) {
        const CtTextTagPtr& pTag = _tags.at(static_cast<size_t>(idx));
        set.tags.push_back(pTag);
        const std::string name = pTag->property_name().raw();
        for (const std::string_view property : CtConst::TAG_PROPERTIES) {
            if (name.size() > property.size() + 1 and '_' == name[property.size()] and 0 == name.compare(0, property.size(), property)) {
                set.attributes[std::string{property}] = name.substr(property.size() + 1);
                break;
            }
        }
    }
    _sort_set(set);
    set.idxs = idxs;
    const int id = static_cast<int>(_sets.size());
    _sets.push_back(std::move(set));
    _setIds[std::move(idxs)] = id;
    return id;
}

int CtTextTagTable::set_with(const int setId, const CtTextTagPtr& pTag)
{
    if (pTag->_idx < 0) add(pTag);
    const auto [it, isNew] = _withCache.try_emplace({setId, pTag->_idx}, 0);
    if (isNew) {
        std::vector<int> idxs = _sets.at(static_cast<size_t>(setId)).idxs;
        const auto pos = std::lower_bound(idxs.begin(), idxs.end(), pTag->_idx);
        if (pos == idxs.end() or *pos != pTag->_idx) idxs.insert(pos, pTag->_idx);
        it->second = _set_id(std::move(idxs));
    }
    return it->second;
}

int CtTextTagTable::set_without(const int setId, const CtTextTagPtr& pTag)
{
    const auto [it, isNew] = _withoutCache.try_emplace({setId, pTag->_idx}, 0);
    if (isNew) {
        std::vector<int> idxs = _sets.at(static_cast<size_t>(setId)).idxs;
        idxs.erase(std::remove(idxs.begin(), idxs.end(), pTag->_idx), idxs.end());
        it->second = _set_id(std::move(idxs));
    }
    return it->second;
}

int CtTextTagTable::set_common(const int setIdA, const int setIdB)
{
    if (setIdA == setIdB) return setIdA;
    if (0 == setIdA or 0 == setIdB) return 0;
    const auto [it, isNew] = _commonCache.try_emplace({std::min(setIdA, setIdB), std::max(setIdA, setIdB)}, 0);
    if (isNew) {
        const std::vector<int>& a = _sets.at(static_cast<size_t>(setIdA)).idxs;
        const std::vector<int>& b = _sets.at(static_cast<size_t>(setIdB)).idxs;
        std::vector<int> common;
        std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(common));
        it->second = _set_id(std::move(common));
    }
    return it->second;
}

int CtTextTagTable::set_of(const std::map<std::string, std::string>& attributes)
{
    if (attributes.empty()) return 0;
    const auto it = _attributesCache.find(attributes);
    if (it != _attributesCache.end()) return it->second;
    int setId{0};
    for (const std::string_view property : CtConst::TAG_PROPERTIES) {
        const auto itAttr = attributes.find(std::string{property});
        if (itAttr != attributes.end() and not itAttr->second.empty()) {
            setId = set_with(setId, lookup(name_exist_or_create(itAttr->first, itAttr->second)));
        }
    }
    _attributesCache[attributes] = setId;
    return setId;
}

bool CtTextTagTable::set_has(const int setId, const CtTextTagPtr& pTag) const
{
    if (0 == setId or not pTag) return false;
    const std::vector<int>& idxs = _sets.at(static_cast<size_t>(setId)).idxs;
    return std::binary_search(idxs.begin(), idxs.end(), pTag->_idx);
}

/*static*/QString CtTextTagTable::monospace_family()
{
    static const QString family = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    return family;
}

const QTextCharFormat& CtTextTagTable::set_format(const int setId)
{
    Set& set = _sets.at(static_cast<size_t>(setId));
    if (set.format) return *set.format;
    QTextCharFormat format;
    double size{0};       // 0: the one of the base font
    double scale{1.0};
    std::string foreground, background;
    bool isOfTheme{false}; // the colour of the text
    const auto f_valid = [](const std::string& color) { return not color.empty() and to_qcolor(color).isValid(); };
    for (const CtTextTagPtr& pTag : set.tags) {
        if (pTag->weight) format.setFontWeight(*pTag->weight);
        if (pTag->italic) format.setFontItalic(true);
        if (pTag->underline) format.setFontUnderline(*pTag->underline);
        if (pTag->strikethrough) format.setFontStrikeOut(true);
        if (f_valid(pTag->foreground)) {
            foreground = pTag->foreground;
            isOfTheme = str::startswith(pTag->property_name().raw(), std::string{CtConst::TAG_LINK} + "_");
        }
        if (f_valid(pTag->background)) background = pTag->background;
        if (not pTag->font.empty()) {
            format.setFontFamilies({CtFontUtil::get_font_family(pTag->font)});
            size = CtFontUtil::get_font_size_d(pTag->font);
        }
        else if (not pTag->family.empty()) {
            format.setFontFamilies({pTag->family == CtConst::TAG_PROP_VAL_MONOSPACE ? monospace_family() : QString{CtString{pTag->family}}});
        }
        if (CtTextTag::Rise::Sub == pTag->rise) format.setVerticalAlignment(QTextCharFormat::AlignSubScript);
        else if (CtTextTag::Rise::Super == pTag->rise) format.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
        scale *= pTag->scale;
    }
    const CtConfig& config = _config();
    background = config.shown_surface(background);
    if (not background.empty()) format.setBackground(to_qcolor(background));
    if (not foreground.empty()) {
        const bool asItIs = isOfTheme and background.empty();
        format.setForeground(to_qcolor(asItIs ? foreground : config.shown_ink(foreground, background)));
    }
    if (size > 0 or std::abs(scale - 1.0) > 0.001) {
        format.setFontPointSize((size > 0 ? size : _baseFont.pointSizeF()) * scale);
    }
    if (setId > 0) format.setProperty(CtTextBuffer::PROP_TAG_SET, setId);
    set.format = format;
    return *set.format;
}

// Which one is seen when two tags set the same: the colours that the user chooses are the
// strongest, and the ones of the monospace format are the weakest
static int property_priority(const std::string& propertyName)
{
    if (CtConst::TAG_FAMILY == propertyName) return 1;
    if (CtConst::TAG_SCALE == propertyName) return 2;
    if (CtConst::TAG_LINK == propertyName) return 3;
    if (CtConst::TAG_FOREGROUND == propertyName or CtConst::TAG_BACKGROUND == propertyName) return 5;
    return 4;
}

std::string CtTextTagTable::name_exist_or_create(const std::string& propertyName, const std::string& propertyValue)
{
    const std::string tagName{propertyName + "_" + propertyValue};
    if (_byName.count(tagName) > 0) return tagName;
    CtTextTagPtr pTag = CtTextTag::create(tagName);
    _init_tag(*pTag, propertyName, propertyValue);
    pTag->_priority = property_priority(propertyName);
    add(pTag);
    return tagName;
}

const CtConfig& CtTextTagTable::_config() const { return _pCtConfig ? *_pCtConfig : CtConfig::defaults(); }

void CtTextTagTable::_init_tag(CtTextTag& tag, const std::string& propertyName, const std::string& propertyValue) const
{
    const CtConfig& config = _config();
    auto f_scalable = [&tag](const CtScalableTag& scalable) {
        // its colours are not used: they would hide the ones of the text
        tag.scale = scalable.scale;
        if (scalable.bold) tag.weight = QFont::Bold;
        tag.italic = scalable.italic;
        tag.underline.reset();
        if (scalable.underline) tag.underline = true;
    };
    if (CtConst::TAG_INDENT == propertyName) {
        tag.indent = std::max(0, CtStrUtil::stoi_or_default(propertyValue, 0));
    }
    else if (CtConst::TAG_WEIGHT == propertyName) {
        if (CtConst::TAG_PROP_VAL_HEAVY == propertyValue) tag.weight = QFont::Bold;
    }
    else if (CtConst::TAG_FOREGROUND == propertyName) {
        tag.foreground = propertyValue;
    }
    else if (CtConst::TAG_BACKGROUND == propertyName) {
        tag.background = propertyValue;
    }
    else if (CtConst::TAG_SCALE == propertyName) {
        if (CtConst::TAG_PROP_VAL_SMALL == propertyValue) f_scalable(config.scalableSmall);
        else if (CtConst::TAG_PROP_VAL_H1 == propertyValue) f_scalable(config.scalableH1);
        else if (CtConst::TAG_PROP_VAL_H2 == propertyValue) f_scalable(config.scalableH2);
        else if (CtConst::TAG_PROP_VAL_H3 == propertyValue) f_scalable(config.scalableH3);
        else if (CtConst::TAG_PROP_VAL_H4 == propertyValue) f_scalable(config.scalableH4);
        else if (CtConst::TAG_PROP_VAL_H5 == propertyValue) f_scalable(config.scalableH5);
        else if (CtConst::TAG_PROP_VAL_H6 == propertyValue) f_scalable(config.scalableH6);
        else if (CtConst::TAG_PROP_VAL_SUB == propertyValue) tag.rise = CtTextTag::Rise::Sub;
        else if (CtConst::TAG_PROP_VAL_SUP == propertyValue) tag.rise = CtTextTag::Rise::Super;
    }
    else if (CtConst::TAG_STYLE == propertyName) {
        tag.italic = CtConst::TAG_PROP_VAL_ITALIC == propertyValue;
    }
    else if (CtConst::TAG_UNDERLINE == propertyName) {
        if (CtConst::TAG_PROP_VAL_SINGLE == propertyValue) tag.underline = true;
        else if (CtConst::TAG_PROP_VAL_NONE == propertyValue) tag.underline = false;
    }
    else if (CtConst::TAG_JUSTIFICATION == propertyName) {
        tag.justification = propertyValue;
    }
    else if (CtConst::TAG_FAMILY == propertyName) {
        if (CtConst::TAG_PROP_VAL_MONOSPACE == propertyValue) {
            tag.family = propertyValue;
            tag.foreground = config.monospaceFg;
            tag.background = config.monospaceBg;
            tag.font = config.msDedicatedFont ? config.monospaceFont.raw() : "";
        }
    }
    else if (CtConst::TAG_STRIKETHROUGH == propertyName) {
        tag.strikethrough = CtConst::TAG_PROP_VAL_TRUE == propertyValue;
    }
    else if (CtConst::TAG_LINK == propertyName) {
        const std::string linkType = propertyValue.substr(0, 4);
        tag.underline = true;
        if (CtConst::LINK_TYPE_WEBS == linkType) tag.foreground = config.get_colour(CtThemeColour::LinkWeb);
        else if (CtConst::LINK_TYPE_NODE == linkType) tag.foreground = config.get_colour(CtThemeColour::LinkNode);
        else if (CtConst::LINK_TYPE_FILE == linkType) tag.foreground = config.get_colour(CtThemeColour::LinkFile);
        else if (CtConst::LINK_TYPE_FOLD == linkType) tag.foreground = config.get_colour(CtThemeColour::LinkFolder);
    }
}

void CtTextTagTable::update_from_config()
{
    for (const auto& [name, pTag] : _byName) {
        for (const char* property : {CtConst::TAG_SCALE, CtConst::TAG_FAMILY, CtConst::TAG_LINK}) {
            const std::string prefix = std::string{property} + "_";
            if (str::startswith(name, prefix)) _init_tag(*pTag, property, name.substr(prefix.size()));
        }
    }
    formats_changed();
}

// ---- CtTextIter

bool CtTextIter::is_end() const { return not _pBuffer or _offset >= _pBuffer->get_char_count(); }
int CtTextIter::get_line() const { return _pBuffer ? std::max(0, _pBuffer->_pDoc->findBlock(_offset).blockNumber()) : 0; }
int CtTextIter::get_line_offset() const { return _pBuffer ? _offset - _pBuffer->_line_at(_offset).start : 0; }
bool CtTextIter::starts_line() const { return 0 == get_line_offset(); }
bool CtTextIter::ends_line() const { return is_end() or '\n' == get_char(); }

void CtTextIter::set_line_offset(const int offset)
{
    if (not _pBuffer) return;
    const CtTextBuffer::Line& line = _pBuffer->_line_at(_offset);
    const int length = static_cast<int>(line.text.size()) - (line.text.endsWith('\n') ? 1 : 0);
    _offset = _pBuffer->get_iter_at_offset(line.start + std::clamp(offset, 0, length))._offset;
}

char32_t CtTextIter::get_char() const
{
    if (is_end()) return 0;
    const CtTextBuffer::Line& line = _pBuffer->_line_at(_offset);
    const qsizetype i = _offset - line.start;
    const QChar c = line.text.at(i);
    if (c.isHighSurrogate() and i + 1 < line.text.size() and line.text.at(i + 1).isLowSurrogate()) {
        return QChar::surrogateToUcs4(c, line.text.at(i + 1));
    }
    return c.unicode();
}

CtChildAnchorPtr CtTextIter::get_child_anchor() const
{
    if (is_end()) return {};
    const CtTextBuffer::Line::Run* pRun = _pBuffer->_run_at(_offset);
    return pRun and pRun->anchorId > 0 ? _pBuffer->anchor_by_id(pRun->anchorId) : CtChildAnchorPtr{};
}

bool CtTextIter::forward_char()
{
    if (is_end()) return false;
    _offset += get_char() > 0xFFFF ? 2 : 1;
    return not is_end();
}

bool CtTextIter::backward_char()
{
    if (not _pBuffer or _offset <= 0) return false;
    --_offset;
    if (_offset > 0) {
        const CtTextBuffer::Line& line = _pBuffer->_line_at(_offset);
        const qsizetype i = _offset - line.start;
        if (i > 0 and i < line.text.size() and line.text.at(i).isLowSurrogate() and line.text.at(i - 1).isHighSurrogate()) --_offset;
    }
    return true;
}

bool CtTextIter::forward_chars(const int count)
{
    if (count < 0) return backward_chars(-count);
    if (0 == count or is_end()) return false;
    const int wanted = std::min(_offset + count, _pBuffer->get_char_count());
    _offset = _pBuffer->get_iter_at_offset(wanted)._offset;
    if (_offset < wanted) forward_char();
    return not is_end();
}

bool CtTextIter::backward_chars(const int count)
{
    if (count < 0) return forward_chars(-count);
    if (0 == count or not _pBuffer or _offset <= 0) return false;
    _offset = _pBuffer->get_iter_at_offset(std::max(0, _offset - count))._offset;
    return true;
}

bool CtTextIter::forward_line()
{
    if (is_end()) return false;
    const CtTextBuffer::Line& line = _pBuffer->_line_at(_offset);
    _offset = line.start + static_cast<int>(line.text.size());
    return not is_end();
}

bool CtTextIter::backward_line()
{
    if (not _pBuffer or _offset <= 0) return false;
    const int start = _pBuffer->_line_at(_offset).start;
    _offset = start > 0 ? _pBuffer->_line_at(start - 1).start : 0;
    return true;
}

bool CtTextIter::forward_to_line_end()
{
    if (is_end()) return false;
    if ('\n' == get_char()) {
        if (not forward_char()) return false;
        if ('\n' == get_char()) return true;
    }
    const CtTextBuffer::Line& line = _pBuffer->_line_at(_offset);
    _offset = line.start + static_cast<int>(line.text.size()) - (line.text.endsWith('\n') ? 1 : 0);
    return not is_end();
}

bool CtTextIter::forward_word_end()
{
    if (is_end()) return false;
    CtTextIter iter{*this};
    while (true) {
        const CtTextBuffer::Line& line = _pBuffer->_line_at(iter._offset);
        QTextBoundaryFinder finder{QTextBoundaryFinder::Word, line.text};
        finder.setPosition(iter._offset - line.start);
        while (finder.toNextBoundary() >= 0) {
            if (finder.boundaryReasons() & QTextBoundaryFinder::EndOfItem) {
                _offset = line.start + static_cast<int>(finder.position());
                return not is_end();
            }
        }
        if (not iter.forward_line()) return false;
    }
}

bool CtTextIter::backward_word_start()
{
    if (not _pBuffer or _offset <= 0) return false;
    int offset{_offset};
    while (true) {
        const CtTextBuffer::Line& line = _pBuffer->_line_at(offset);
        QTextBoundaryFinder finder{QTextBoundaryFinder::Word, line.text};
        finder.setPosition(offset - line.start);
        while (finder.toPreviousBoundary() >= 0) {
            if (finder.boundaryReasons() & QTextBoundaryFinder::StartOfItem) {
                _offset = line.start + static_cast<int>(finder.position());
                return true;
            }
        }
        if (0 == line.start) return false;
        offset = line.start - 1;
    }
}

int CtTextIter::_set_here() const { return _pBuffer ? _pBuffer->_set_at(_offset) : 0; }
int CtTextIter::_set_before() const { return _pBuffer ? _pBuffer->_set_at(_offset - 1) : 0; }

std::vector<CtTextTagPtr> CtTextIter::get_tags() const
{
    const int setId = _set_here();
    return setId > 0 ? _pBuffer->_pTagTable->set_tags(setId) : std::vector<CtTextTagPtr>{};
}

std::map<std::string, std::string> CtTextIter::get_attributes() const
{
    const int setId = _set_here();
    return setId > 0 ? _pBuffer->_pTagTable->set_attributes(setId) : std::map<std::string, std::string>{};
}

std::vector<CtTextTagPtr> CtTextIter::get_toggled_tags(const bool toggled_on) const
{
    std::vector<CtTextTagPtr> toggled;
    const int here = _set_here();
    const int before = _set_before();
    if (here == before) return toggled;
    const CtTextTagTable& table = *_pBuffer->_pTagTable;
    for (const CtTextTagPtr& pTag : table.set_tags(toggled_on ? here : before)) {
        if (not table.set_has(toggled_on ? before : here, pTag)) toggled.push_back(pTag);
    }
    return toggled;
}

bool CtTextIter::has_tag(const CtTextTagPtr& pTag) const { return _pBuffer and _pBuffer->_pTagTable->set_has(_set_here(), pTag); }

bool CtTextIter::toggles_tag(const CtTextTagPtr& pTag/*= {}*/) const
{
    if (not pTag) return _set_here() != _set_before();
    return _pBuffer and _pBuffer->_pTagTable->set_has(_set_here(), pTag) != _pBuffer->_pTagTable->set_has(_set_before(), pTag);
}

bool CtTextIter::forward_to_tag_toggle(const CtTextTagPtr& pTag/*= {}*/)
{
    while (not is_end()) {
        const CtTextBuffer::Line& line = _pBuffer->_line_at(_offset);
        const CtTextBuffer::Line::Run* pRun = _pBuffer->_run_at(_offset);
        _offset = line.start + pRun->end;
        if (toggles_tag(pTag)) return true;
    }
    return false;
}

bool CtTextIter::backward_to_tag_toggle(const CtTextTagPtr& pTag/*= {}*/)
{
    while (_pBuffer and _offset > 0) {
        const CtTextBuffer::Line& line = _pBuffer->_line_at(_offset - 1);
        const int before = _offset - 1 - line.start;
        int runStart{0};
        for (const auto& run : line.runs) {
            if (run.end > before) break;
            runStart = run.end;
        }
        _offset = line.start + runStart;
        if (toggles_tag(pTag)) return true;
    }
    return false;
}

bool CtTextIter::forward_search(const CtString& text, CtTextIter& match_start, CtTextIter& match_end) const
{
    if (not _pBuffer or text.empty()) return false;
    const CtString slice = _pBuffer->get_slice(*this, _pBuffer->end());
    const size_t pos = slice.find(text);
    if (CtString::npos == pos) return false;
    match_start = CtTextIter{_pBuffer, _offset + static_cast<int>(pos)};
    match_end = CtTextIter{_pBuffer, match_start._offset + static_cast<int>(text.size())};
    return true;
}

// ---- CtTextMark

CtTextIter CtTextMark::get_iter() const
{
    switch (_kind) {
        case Kind::Insert: return CtTextIter{_pBuffer, _pBuffer->_cursor.position()};
        case Kind::SelectionBound: return CtTextIter{_pBuffer, _pBuffer->_cursor.anchor()};
        default: return CtTextIter{_pBuffer, _cursor.position()};
    }
}

// ---- CtTextBuffer

/*static*/CtTextBufferPtr CtTextBuffer::create(const CtTextTagTablePtr& pTagTable/*= {}*/)
{
    return std::make_shared<CtTextBuffer>(pTagTable ? pTagTable : CtTextTagTable::create());
}

CtTextBuffer::CtTextBuffer(const CtTextTagTablePtr& pTagTable)
 : _pTagTable{pTagTable}
 , _pDoc{std::make_unique<QTextDocument>()}
{
    _pDoc->setUndoRedoEnabled(false);
    _pDoc->setDocumentMargin(CtConfig::textMarginLeft);
    _pDoc->setDefaultFont(_pTagTable->get_base_font());
    _pDoc->documentLayout(); // without a layout a document sends no signals
    _formatsRevision = _pTagTable->formats_revision();
    _cursor = QTextCursor{_pDoc.get()};
    _pMarkInsert.reset(new CtTextMark{this, CtTextMark::Kind::Insert, "insert"});
    _pMarkBound.reset(new CtTextMark{this, CtTextMark::Kind::SelectionBound, "selection_bound"});
}

CtTextBuffer::~CtTextBuffer()
{
    for (auto& [id, pAnchor] : _anchors) pAnchor->_deleted = true;
}

void CtTextBuffer::_touched()
{
    _lines[0].start = _lines[1].start = -1;
}

const CtTextBuffer::Line& CtTextBuffer::_line_at(const int offset) const
{
    for (const int i : {_lineLast, 1 - _lineLast}) {
        const Line& line = _lines[i];
        if (line.start >= 0 and offset >= line.start and
            (offset < line.start + line.text.size() or (not line.text.endsWith('\n') and offset == line.start + line.text.size())))
        {
            _lineLast = i;
            return line;
        }
    }
    _lineLast = 1 - _lineLast;
    Line& line = _lines[_lineLast];
    const QTextBlock block = _pDoc->findBlock(std::clamp(offset, 0, get_char_count()));
    line.start = block.position();
    line.text = block.text();
    line.runs.clear();
    auto f_add = [&line](const int end, const QTextCharFormat& format) {
        const int setId = format.intProperty(PROP_TAG_SET);
        const int anchorId = format.intProperty(PROP_ANCHOR_ID);
        if (not line.runs.empty() and line.runs.back().setId == setId and line.runs.back().anchorId == anchorId) line.runs.back().end = end;
        else line.runs.push_back(Line::Run{end, setId, anchorId});
    };
    for (auto it = block.begin(); not it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        f_add(fragment.position() + fragment.length() - line.start, fragment.charFormat());
    }
    const QTextBlock next = block.next();
    if (next.isValid()) {
        line.text += '\n';
        f_add(static_cast<int>(line.text.size()), next.charFormat()); // Qt keeps the format of a line end there
    }
    return line;
}

const CtTextBuffer::Line::Run* CtTextBuffer::_run_at(const int offset) const
{
    if (offset < 0 or offset >= get_char_count()) return nullptr;
    const Line& line = _line_at(offset);
    const int inLine = offset - line.start;
    const auto it = std::upper_bound(line.runs.begin(), line.runs.end(), inLine, [](const int value, const Line::Run& run) { return value < run.end; });
    return it == line.runs.end() ? nullptr : &*it;
}

int CtTextBuffer::_set_at(const int offset) const
{
    const Line::Run* pRun = _run_at(offset);
    return pRun ? pRun->setId : 0;
}

// The tags with the format of the whole line, which its first character decides
int CtTextBuffer::_with_line_format(int setId, const int offset) const
{
    const Line::Run* const pRun = _run_at(offset);
    if (not pRun or 0 == pRun->setId or _line_at(offset).start != offset) return setId;
    const bool isObject = pRun->anchorId > 0;
    const std::vector<CtTextTagPtr> tags = _pTagTable->set_tags(pRun->setId);
    for (const CtTextTagPtr& pTag : tags) {
        const bool isHeading = str::startswith(pTag->property_name().raw(), std::string{CtConst::TAG_SCALE} + "_h");
        // every object has an alignment, also when nobody chose one
        const bool isAlignment = not pTag->justification.empty() and not (isObject and CtConst::TAG_PROP_VAL_LEFT == pTag->justification);
        if (isHeading or isAlignment or pTag->indent > 0) setId = _pTagTable->set_with(setId, pTag);
    }
    return setId;
}

CtFileOffset CtTextBuffer::to_file_offset(const int offset) const
{
    return CtOffset::to_file(_pDoc->toRawText(), offset);
}

int CtTextBuffer::from_file_offset(const CtFileOffset offset) const
{
    return CtOffset::from_file(_pDoc->toRawText(), offset);
}

CtTextIter CtTextBuffer::get_iter_at_offset(const int offset)
{
    const int count = get_char_count();
    int pos = offset < 0 ? count : std::min(offset, count);
    if (pos > 0 and pos < count and _pDoc->characterAt(pos).isLowSurrogate() and _pDoc->characterAt(pos - 1).isHighSurrogate()) --pos;
    return CtTextIter{this, pos};
}

CtTextIter CtTextBuffer::get_iter_at_line(const int line)
{
    if (line < 0 or line >= _pDoc->blockCount()) return end();
    return CtTextIter{this, _pDoc->findBlockByNumber(line).position()};
}

CtChildAnchorPtr CtTextBuffer::anchor_by_id(const int id) const
{
    const auto it = _anchors.find(id);
    return it == _anchors.end() ? CtChildAnchorPtr{} : it->second;
}

std::vector<CtChildAnchorPtr> CtTextBuffer::get_child_anchors() const
{
    std::vector<CtChildAnchorPtr> anchors;
    if (_anchors.empty()) return anchors;
    for (QTextBlock block = _pDoc->begin(); block.isValid() and anchors.size() < _anchors.size(); block = block.next()) {
        for (auto it = block.begin(); not it.atEnd(); ++it) {
            const int id = it.fragment().charFormat().intProperty(PROP_ANCHOR_ID);
            if (id > 0) if (auto pAnchor = anchor_by_id(id)) anchors.push_back(pAnchor);
        }
    }
    return anchors;
}

CtTextIter CtTextBuffer::get_iter_at_child_anchor(const CtChildAnchorPtr& pAnchor)
{
    if (pAnchor and not pAnchor->_deleted) {
        for (QTextBlock block = _pDoc->begin(); block.isValid(); block = block.next()) {
            if (not block.text().contains(QChar::ObjectReplacementCharacter)) continue;
            for (auto it = block.begin(); not it.atEnd(); ++it) {
                if (it.fragment().charFormat().intProperty(PROP_ANCHOR_ID) == pAnchor->_id) return CtTextIter{this, it.fragment().position()};
            }
        }
    }
    return end();
}

CtString CtTextBuffer::get_slice(const CtTextIter& start, const CtTextIter& end) const
{
    const int from = std::min(start.get_offset(), end.get_offset());
    const int to = std::min(std::max(start.get_offset(), end.get_offset()), get_char_count());
    if (from >= to) return {};
    QTextCursor cursor{_pDoc.get()};
    cursor.setPosition(from);
    cursor.setPosition(to, QTextCursor::KeepAnchor);
    QString text = cursor.selectedText();
    return CtString{text.replace(QChar::ParagraphSeparator, '\n')};
}

CtString CtTextBuffer::get_text(const CtTextIter& start, const CtTextIter& end) const
{
    CtString slice = get_slice(start, end);
    if (_anchors.empty()) return slice;
    const int from = std::min(start.get_offset(), end.get_offset());
    const int to = from + static_cast<int>(slice.size());
    QString text;
    for (int pos = from; pos < to; ) {
        const Line& line = _line_at(pos);
        const Line::Run* pRun = _run_at(pos);
        const int runEnd = std::min(to, line.start + pRun->end);
        if (0 == pRun->anchorId) text += line.text.mid(pos - line.start, runEnd - pos);
        pos = runEnd;
    }
    return CtString{text};
}

CtString CtTextBuffer::get_text() const
{
    return get_text(CtTextIter{nullptr, 0}, CtTextIter{nullptr, get_char_count()});
}

void CtTextBuffer::for_each_run(const int start, const int end, const RunFunc& f_run) const
{
    const int last = end < 0 ? get_char_count() : std::min(end, get_char_count());
    static const std::map<std::string, std::string> noAttributes;
    CtString text;
    int textStart{start};
    int textSet{0};
    auto f_flush = [&]() {
        if (not text.empty()) f_run(textStart, text, textSet > 0 ? _pTagTable->set_attributes(textSet) : noAttributes, {});
        text.clear();
    };
    for (int pos = start; pos < last; ) {
        const Line& line = _line_at(pos);
        const Line::Run run = *_run_at(pos);
        const int runEnd = std::min(last, line.start + run.end);
        const CtString part{line.text.mid(pos - line.start, runEnd - pos)};
        if (run.anchorId > 0) {
            f_flush();
            f_run(pos, part, run.setId > 0 ? _pTagTable->set_attributes(run.setId) : noAttributes, anchor_by_id(run.anchorId));
            textStart = runEnd;
        }
        else {
            if (run.setId != textSet) {
                f_flush();
                textSet = run.setId;
            }
            if (text.empty()) textStart = pos;
            text += part;
        }
        pos = runEnd;
    }
    f_flush();
}

QTextCharFormat CtTextBuffer::_format(const int setId, const int anchorId) const
{
    QTextCharFormat format = _pTagTable->set_format(setId);
    if (anchorId > 0) {
        format.setObjectType(OBJECT_TYPE);
        format.setProperty(PROP_ANCHOR_ID, anchorId);
    }
    return format;
}

CtTextIter CtTextBuffer::_insert(const CtTextIter& pos, const CtString& rawText, const int setId)
{
    const CtTextIter start = get_iter_at_offset(pos.get_offset());
    const CtString text = str::sanitize_for_editor(str::replace(rawText, "\r\n", "\n"));
    if (text.empty()) return start;
    const int bytes = static_cast<int>(text.bytes());
    _signalWillChange.emit();
    _insertedSetId = setId;
    _signalInsert._before.emit(start, text, bytes);
    QTextCursor cursor{_pDoc.get()};
    cursor.setPosition(start.get_offset());
    cursor.beginEditBlock();
    cursor.insertText(text, _format(setId, 0));
    _touched();
    const CtTextIter end{this, start.get_offset() + static_cast<int>(text.size())};
    _update_lines(start.get_offset(), end.get_offset());
    cursor.endEditBlock();
    set_modified(true);
    _signalInsert._after.emit(end, text, bytes);
    _signalChanged.emit();
    return end;
}

CtTextIter CtTextBuffer::insert(const CtTextIter& pos, const CtString& text)
{
    const int offset = get_iter_at_offset(pos.get_offset()).get_offset();
    const int setId = _pTagTable->set_common(_set_at(offset - 1), _set_at(offset));
    const int lineSetId = _with_line_format(setId, offset);
    if (lineSetId == setId) return _insert(pos, text, setId);
    // Only what is behind the last line end becomes a part of the line
    const size_t lineEnd = text.rfind("\n");
    if (CtString::npos == lineEnd) return _insert(pos, text, lineSetId);
    return _insert(_insert(pos, text.substr(0, lineEnd + 1), setId), text.substr(lineEnd + 1), lineSetId);
}

CtTextIter CtTextBuffer::insert_with_tags_by_name(const CtTextIter& pos, const CtString& text, const std::vector<CtString>& tag_names)
{
    const int offset = get_iter_at_offset(pos.get_offset()).get_offset();
    int setId = _pTagTable->set_common(_set_at(offset - 1), _set_at(offset));
    std::vector<CtTextTagPtr> tags;
    for (const CtString& name : tag_names) {
        if (const CtTextTagPtr pTag = _pTagTable->lookup(name)) {
            setId = _pTagTable->set_with(setId, pTag);
            tags.push_back(pTag);
        }
        else {
            ctlog::warn("{} no tag '{}'", __FUNCTION__, name.raw().substr(0, name.raw().find(' '))); // after it, a link has its address
        }
    }
    const CtTextIter end = _insert(pos, text, setId);
    const CtTextIter start{this, offset};
    for (const CtTextTagPtr& pTag : tags) _signalApplyTag._after.emit(pTag, start, end);
    return end;
}

CtTextIter CtTextBuffer::insert_with_attributes(const CtTextIter& pos, const CtString& text, const std::map<std::string, std::string>& attributes)
{
    std::vector<CtString> names;
    for (const std::string_view property : CtConst::TAG_PROPERTIES) {
        const auto it = attributes.find(std::string{property});
        if (it != attributes.end() and not it->second.empty()) names.push_back(_pTagTable->name_exist_or_create(it->first, it->second));
    }
    return insert_with_tags_by_name(pos, text, names);
}

CtTextIter CtTextBuffer::insert_with_only_attributes(const CtTextIter& pos, const CtString& text, const std::map<std::string, std::string>& attributes)
{
    return _insert(pos, text, _pTagTable->set_of(attributes));
}

CtTextIter CtTextBuffer::insert_at_cursor(const CtString& text)
{
    return insert(_pMarkInsert->get_iter(), text);
}

CtTextIter CtTextBuffer::erase(const CtTextIter& start_in, const CtTextIter& end_in)
{
    CtTextIter start = get_iter_at_offset(start_in.get_offset());
    CtTextIter end = get_iter_at_offset(end_in.get_offset());
    start.order(end);
    if (start == end) return start;
    _signalWillChange.emit();
    _signalErase._before.emit(start, end);
    std::vector<int> anchorIds;
    if (not _anchors.empty()) {
        for (int pos = start.get_offset(); pos < end.get_offset(); ) {
            const Line& line = _line_at(pos);
            const Line::Run* pRun = _run_at(pos);
            if (pRun->anchorId > 0) anchorIds.push_back(pRun->anchorId);
            pos = line.start + pRun->end;
        }
    }
    QTextCursor cursor{_pDoc.get()};
    cursor.setPosition(start.get_offset());
    cursor.setPosition(end.get_offset(), QTextCursor::KeepAnchor);
    cursor.beginEditBlock();
    cursor.removeSelectedText();
    _touched();
    _update_lines(start.get_offset(), start.get_offset());
    cursor.endEditBlock();
    for (const int id : anchorIds) {
        const auto it = _anchors.find(id);
        if (it == _anchors.end()) continue;
        it->second->_deleted = true;
        _anchors.erase(it);
    }
    set_modified(true);
    _signalErase._after.emit(start, start);
    _signalChanged.emit();
    return start;
}

bool CtTextBuffer::erase_selection()
{
    CtTextIter start, end;
    if (not get_selection_bounds(start, end)) return false;
    erase(start, end);
    return true;
}

void CtTextBuffer::set_text(const CtString& text)
{
    erase(begin(), end());
    insert(begin(), text);
}

CtChildAnchorPtr CtTextBuffer::create_child_anchor(const CtTextIter& pos, const CtWidgetDesc& desc/*= {}*/, const std::map<std::string, std::string>* pAttributes/*= nullptr*/)
{
    const CtTextIter start = get_iter_at_offset(pos.get_offset());
    const int offset = start.get_offset();
    const int setId = pAttributes ? _pTagTable->set_of(*pAttributes) : _pTagTable->set_common(_set_at(offset - 1), _set_at(offset));
    auto pAnchor = std::make_shared<CtChildAnchor>(_nextAnchorId++);
    pAnchor->desc = desc;
    _signalInsertAnchor._before.emit(start, pAnchor);
    _anchors[pAnchor->_id] = pAnchor;
    QTextCursor cursor{_pDoc.get()};
    cursor.setPosition(offset);
    cursor.beginEditBlock();
    cursor.insertText(QString{QChar::ObjectReplacementCharacter}, _format(setId, pAnchor->_id));
    _touched();
    _update_lines(offset, offset + 1);
    cursor.endEditBlock();
    set_modified(true);
    _signalInsertAnchor._after.emit(CtTextIter{this, offset + 1}, pAnchor);
    _signalChanged.emit();
    return pAnchor;
}

void CtTextBuffer::child_anchor_resized(const CtChildAnchorPtr& pAnchor)
{
    const CtTextIter iter = get_iter_at_child_anchor(pAnchor);
    if (not iter.is_end()) _pDoc->markContentsDirty(iter.get_offset(), 1);
}

CtTextTagPtr CtTextBuffer::create_tag(const CtString& name)
{
    CtTextTagPtr pTag = CtTextTag::create(name);
    _pTagTable->add(pTag);
    return pTag;
}

// Gives each run of text between start and end the set of tags that f_new_set returns for the old one
void CtTextBuffer::_change_sets(const int start, const int end, const std::function<int(int)>& f_new_set)
{
    struct Change { int start; int end; int setId; int anchorId; };
    std::vector<Change> changes;
    for (int pos = start; pos < end; ) {
        const Line& line = _line_at(pos);
        const Line::Run* pRun = _run_at(pos);
        const int runEnd = std::min(end, line.start + pRun->end);
        const int setId = f_new_set(pRun->setId);
        if (setId != pRun->setId) {
            if (not changes.empty() and changes.back().end == pos and changes.back().setId == setId and changes.back().anchorId == pRun->anchorId) changes.back().end = runEnd;
            else changes.push_back(Change{pos, runEnd, setId, pRun->anchorId});
        }
        pos = runEnd;
    }
    if (changes.empty()) return;
    QTextCursor cursor{_pDoc.get()};
    cursor.beginEditBlock();
    for (const Change& change : changes) {
        cursor.setPosition(change.start);
        cursor.setPosition(change.end, QTextCursor::KeepAnchor);
        cursor.setCharFormat(_format(change.setId, change.anchorId));
    }
    _touched();
    _update_lines(start, end);
    cursor.endEditBlock();
}

void CtTextBuffer::_set_tag(const CtTextTagPtr& pTag, const CtTextIter& start_in, const CtTextIter& end_in, const bool on)
{
    if (not pTag) return;
    CtTextIter start = get_iter_at_offset(start_in.get_offset());
    CtTextIter end = get_iter_at_offset(end_in.get_offset());
    start.order(end);
    if (start == end) return;
    auto& signal = on ? _signalApplyTag : _signalRemoveTag;
    signal._before.emit(pTag, start, end);
    _change_sets(start.get_offset(), end.get_offset(), [&](const int setId) {
        return on ? _pTagTable->set_with(setId, pTag) : _pTagTable->set_without(setId, pTag);
    });
    signal._after.emit(pTag, start, end);
}

void CtTextBuffer::apply_tag(const CtTextTagPtr& pTag, const CtTextIter& start, const CtTextIter& end) { _set_tag(pTag, start, end, true); }
void CtTextBuffer::remove_tag(const CtTextTagPtr& pTag, const CtTextIter& start, const CtTextIter& end) { _set_tag(pTag, start, end, false); }

void CtTextBuffer::apply_tag_by_name(const CtString& name, const CtTextIter& start, const CtTextIter& end)
{
    const CtTextTagPtr pTag = _pTagTable->lookup(name);
    if (pTag) apply_tag(pTag, start, end);
    else ctlog::warn("{} no tag '{}'", __FUNCTION__, name.raw().substr(0, name.raw().find(' '))); // after it, a link has its address
}

void CtTextBuffer::remove_tag_by_name(const CtString& name, const CtTextIter& start, const CtTextIter& end)
{
    if (const CtTextTagPtr pTag = _pTagTable->lookup(name)) remove_tag(pTag, start, end);
}

void CtTextBuffer::remove_all_tags(const CtTextIter& start_in, const CtTextIter& end_in)
{
    CtTextIter start = get_iter_at_offset(start_in.get_offset());
    CtTextIter end = get_iter_at_offset(end_in.get_offset());
    start.order(end);
    std::vector<CtTextTagPtr> tags;
    for (int pos = start.get_offset(); pos < end.get_offset(); ) {
        const Line& line = _line_at(pos);
        const Line::Run* pRun = _run_at(pos);
        for (const CtTextTagPtr& pTag : _pTagTable->set_tags(pRun->setId)) {
            if (not vec::exists(tags, pTag)) tags.push_back(pTag);
        }
        pos = line.start + pRun->end;
    }
    for (const CtTextTagPtr& pTag : tags) remove_tag(pTag, start, end);
}

// Alignment and indentation belong to the line in Qt. The first character of the line decides
void CtTextBuffer::_update_lines(const int start, const int end)
{
    for (QTextBlock block = _pDoc->findBlock(start); block.isValid() and block.position() <= end; block = block.next()) {
        const Line::Run* const pRun = _run_at(block.position());
        const int setId = pRun ? pRun->setId : 0;
        const bool isObject = pRun and pRun->anchorId > 0;
        std::optional<Qt::Alignment> alignment; // none is the alignment of the cell, in a table
        int indent{0};
        if (setId > 0) {
            for (const CtTextTagPtr& pTag : _pTagTable->set_tags(setId)) {
                if (CtConst::TAG_PROP_VAL_RIGHT == pTag->justification) alignment = Qt::AlignRight;
                else if (CtConst::TAG_PROP_VAL_CENTER == pTag->justification) alignment = Qt::AlignHCenter;
                else if (CtConst::TAG_PROP_VAL_FILL == pTag->justification) alignment = Qt::AlignJustify;
                // every object has an alignment, also when nobody chose one
                else if (CtConst::TAG_PROP_VAL_LEFT == pTag->justification and not isObject) alignment = Qt::AlignLeft;
                if (pTag->indent > 0) indent = pTag->indent;
            }
        }
        QTextBlockFormat format;
        if (alignment) format.setAlignment(*alignment);
        const int margin = indent * CtConst::INDENT_MARGIN + _wrappingIndent;
        if (margin > 0) format.setLeftMargin(margin);
        if (_wrappingIndent > 0) format.setTextIndent(-_wrappingIndent);
        if (format != block.blockFormat()) {
            QTextCursor{block}.setBlockFormat(format);
        }
    }
}

void CtTextBuffer::set_wrapping_indent(const int pixels)
{
    if (pixels == _wrappingIndent) return;
    _wrappingIndent = pixels;
    QTextCursor cursor{_pDoc.get()};
    cursor.beginEditBlock();
    _update_lines(0, get_char_count());
    cursor.endEditBlock();
}

void CtTextBuffer::update_formats()
{
    if (_formatsRevision == _pTagTable->formats_revision()) return;
    _formatsRevision = _pTagTable->formats_revision();
    _pDoc->setDefaultFont(_pTagTable->get_base_font());
    struct Change { int start; int end; int setId; int anchorId; };
    std::vector<Change> changes;
    for (int pos = 0; pos < get_char_count(); ) {
        const Line& line = _line_at(pos);
        const Line::Run* pRun = _run_at(pos);
        const int runEnd = line.start + pRun->end;
        if (pRun->setId > 0) changes.push_back(Change{pos, runEnd, pRun->setId, pRun->anchorId});
        pos = runEnd;
    }
    if (changes.empty()) return;
    QTextCursor cursor{_pDoc.get()};
    cursor.beginEditBlock();
    for (const Change& change : changes) {
        cursor.setPosition(change.start);
        cursor.setPosition(change.end, QTextCursor::KeepAnchor);
        cursor.setCharFormat(_format(change.setId, change.anchorId));
    }
    cursor.endEditBlock();
}

CtTextMarkPtr CtTextBuffer::create_mark(const CtString& name, const CtTextIter& pos, const bool left_gravity/*= true*/)
{
    CtTextMarkPtr pMark{new CtTextMark{this, CtTextMark::Kind::Other, name}};
    pMark->_cursor = QTextCursor{_pDoc.get()};
    pMark->_cursor.setPosition(get_iter_at_offset(pos.get_offset()).get_offset());
    pMark->_cursor.setKeepPositionOnInsert(left_gravity);
    return pMark;
}

void CtTextBuffer::move_mark(const CtTextMarkPtr& pMark, const CtTextIter& pos)
{
    const int offset = get_iter_at_offset(pos.get_offset()).get_offset();
    if (CtTextMark::Kind::Other == pMark->_kind) {
        pMark->_cursor.setPosition(offset);
    }
    else {
        const int anchor = CtTextMark::Kind::SelectionBound == pMark->_kind ? offset : _cursor.anchor();
        const int insert = CtTextMark::Kind::Insert == pMark->_kind ? offset : _cursor.position();
        _cursor.setPosition(anchor);
        _cursor.setPosition(insert, QTextCursor::KeepAnchor);
        _signalCursorSet.emit();
    }
    _signalMarkSet.emit(CtTextIter{this, offset}, pMark);
}

void CtTextBuffer::select_range(const CtTextIter& insert, const CtTextIter& bound)
{
    _cursor.setPosition(get_iter_at_offset(bound.get_offset()).get_offset());
    _cursor.setPosition(get_iter_at_offset(insert.get_offset()).get_offset(), QTextCursor::KeepAnchor);
    _signalCursorSet.emit();
    _signalMarkSet.emit(_pMarkInsert->get_iter(), _pMarkInsert);
    _signalMarkSet.emit(_pMarkBound->get_iter(), _pMarkBound);
}

void CtTextBuffer::cursor_moved_by_view(const QTextCursor& cursor)
{
    const bool insertMoved = cursor.position() != _cursor.position();
    const bool boundMoved = cursor.anchor() != _cursor.anchor();
    if (not insertMoved and not boundMoved) return;
    _cursor.setPosition(cursor.anchor());
    _cursor.setPosition(cursor.position(), QTextCursor::KeepAnchor);
    if (insertMoved) _signalMarkSet.emit(_pMarkInsert->get_iter(), _pMarkInsert);
    if (boundMoved) _signalMarkSet.emit(_pMarkBound->get_iter(), _pMarkBound);
}

bool CtTextBuffer::get_selection_bounds(CtTextIter& start, CtTextIter& end)
{
    start = CtTextIter{this, _cursor.selectionStart()};
    end = CtTextIter{this, _cursor.selectionEnd()};
    return _cursor.hasSelection();
}

void CtTextBuffer::begin_user_action()
{
    QTextCursor{_pDoc.get()}.beginEditBlock();
}

void CtTextBuffer::end_user_action()
{
    QTextCursor{_pDoc.get()}.endEditBlock();
}

void CtTextBuffer::set_modified(const bool modified/*= true*/)
{
    if (modified == _modified) return;
    _modified = modified;
    _signalModifiedChanged.emit();
}
