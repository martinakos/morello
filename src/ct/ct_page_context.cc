/*
 * ct_page_context.cc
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


#include "ct_page_context.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_text_view.h"
#include <QMimeData>
#include <cmath>

CtTextBufferPtr CtPageContext::get_new_text_buffer(const CtString& text/*= ""*/) const
{
    CtTextBufferPtr pBuffer = CtTextBuffer::create(_pTagTable);
    if (not text.empty()) {
        pBuffer->set_text(text);
        pBuffer->set_modified(false);
    }
    return pBuffer;
}

double CtPageContext::get_rt_zoom_scale_factor() const
{
    const int resetSize = _pCtConfig->rtResetFontSize;
    const double size = CtFontUtil::get_font_size_d(_pCtConfig->rtFont);
    return resetSize > 0 and size > 0.0 ? size / resetSize : 1.0;
}

void CtPageContext::apply_fonts()
{
    QFont font{CtFontUtil::get_font_family(_pCtConfig->rtFont)};
    const double size = CtFontUtil::get_font_size_d(_pCtConfig->rtFont);
    if (size > 0.0) font.setPointSizeF(size);
    if (not _pCtConfig->fallbackFontFamily.empty()) font.setFamilies(QStringList{font.family(), _pCtConfig->fallbackFontFamily});
    _pTagTable->set_base_font(font);
    _pTagTable->update_from_config();
}

void CtPageContext::_remember_normal_font_sizes()
{
    if (0 == _pCtConfig->rtResetFontSize) _pCtConfig->rtResetFontSize = static_cast<int>(std::round(CtFontUtil::get_font_size_d(_pCtConfig->rtFont)));
    if (_has_monospace_font() and 0 == _pCtConfig->msResetFontSize) {
        _pCtConfig->msResetFontSize = static_cast<int>(std::round(CtFontUtil::get_font_size_d(_pCtConfig->monospaceFont)));
    }
}

bool CtPageContext::_has_monospace_font() const
{
    return _pCtConfig->msDedicatedFont and not _pCtConfig->monospaceFont.empty();
}

void CtPageContext::zoom_text(const std::optional<bool> is_increase, const std::optional<QPoint> globalPos/*= std::nullopt*/)
{
    constexpr double ZOOM_STEP_PT{0.5};
    // Below this part of the normal size the text cannot be read
    constexpr double ZOOM_OUT_MIN_RATIO{0.10};

    if (not is_increase.has_value()) {
        zoom_text_to(100);
        return;
    }
    _remember_normal_font_sizes();
    const double step = is_increase.value() ? ZOOM_STEP_PT : -ZOOM_STEP_PT;
    const double size = CtFontUtil::get_font_size_d(_pCtConfig->rtFont) + step;
    if (not is_increase.value() and size < ZOOM_OUT_MIN_RATIO * _pCtConfig->rtResetFontSize) return;
    _set_font_sizes(size, _has_monospace_font() ? CtFontUtil::get_font_size_d(_pCtConfig->monospaceFont) + step : 0., globalPos);
}

void CtPageContext::zoom_text_to(const int percent)
{
    _remember_normal_font_sizes();
    _set_font_sizes(_pCtConfig->rtResetFontSize * percent / 100., _has_monospace_font() ? _pCtConfig->msResetFontSize * percent / 100. : 0., std::nullopt);
}

// The monospace one is for when it has a font of its own
void CtPageContext::_set_font_sizes(const double size, double monospaceSize, const std::optional<QPoint>& globalPos)
{
    const bool withMonospace = _has_monospace_font();
    monospaceSize = std::max(1., monospaceSize);
    if (size == CtFontUtil::get_font_size_d(_pCtConfig->rtFont) and
        (not withMonospace or monospaceSize == CtFontUtil::get_font_size_d(_pCtConfig->monospaceFont))) return;
    _pCtConfig->rtFont = CtFontUtil::get_font_str(CtFontUtil::get_font_family(_pCtConfig->rtFont), size);
    if (withMonospace) _pCtConfig->monospaceFont = CtFontUtil::get_font_str(CtFontUtil::get_font_family(_pCtConfig->monospaceFont), monospaceSize);
    const std::function<void()> f_keep_place = keep_place_in_zoom(globalPos);
    apply_fonts();
    on_zoom_changed();
    if (f_keep_place) f_keep_place();
}

void CtPageContext::apply_tag_to_selection(CtTextView& view, const std::string& property, const std::string& value)
{
    const CtTextBufferPtr& pBuffer = view.get_buffer();
    CtTextIter start, end;
    if (not pBuffer->get_selection_bounds(start, end)) return;
    std::vector<CtTextTagPtr> old;
    CtTextIter iter = start;
    do {
        for (const CtTextTagPtr& pTag : iter.get_tags()) {
            if (str::startswith(pTag->property_name(), property + "_") and not vec::exists(old, pTag)) old.push_back(pTag);
        }
    } while (iter.forward_to_tag_toggle() and iter < end);
    for (const CtTextTagPtr& pTag : old) pBuffer->remove_tag(pTag, start, end);
    if (not value.empty()) pBuffer->apply_tag_by_name(_pTagTable->name_exist_or_create(property, value), start, end);
}

CtString CtPageContext::get_link_tooltip(const CtString& link) const
{
    const CtLinkEntry entry = CtMiscUtil::get_link_entry_from_property(link);
    switch (entry.type) {
        case CtLinkType::Webs: return str::replace(entry.webs, "amp;", "");
        case CtLinkType::File: return entry.file;
        case CtLinkType::Fold: return entry.fold;
        default: return str::replace(link, "amp;", "");
    }
}

QMimeData* CtPageContext::selection_to_mime(CtTextView& view)
{
    auto pMime = new QMimeData;
    CtTextIter start, end;
    if (view.get_buffer()->get_selection_bounds(start, end)) pMime->setText(view.get_buffer()->get_text(start, end));
    return pMime;
}

bool CtPageContext::mime_dropped(CtTextView& view, const QMimeData* pData)
{
    if (not pData->hasText()) return false;
    view.get_buffer()->insert_at_cursor(pData->text());
    return true;
}
