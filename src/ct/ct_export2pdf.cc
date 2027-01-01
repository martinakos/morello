/*
 * ct_export2pdf.cc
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

#include "ct_export2pdf.h"
#include "ct_headings.h"
#include "ct_buffer_converter.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_drawing.h"
#include "ct_icons.h"
#include "ct_image.h"
#include "ct_key_file.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_screen_page.h"
#include "ct_status_bar.h"
#include "ct_table_ops.h"
#include "ct_table_style.h"
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QSaveFile>
#include <QUrl>
#include <cairo-pdf.h>
#include <cmath>

namespace {

constexpr double TABLE_SIDE_MARGIN{36.0};
constexpr double CELL_PADDING{3.0};
constexpr double LINE_SPACE{2.0};

// ---- links

// The attributes of the tags of Cairo are text in quotes. Cairo only takes ASCII in them, and after
// one that it does not take the PDF file has no end, and nothing can open it
std::string quoted(const std::string& text)
{
    std::string ret{"'"};
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte <= 0x20u or byte >= 0x7fu) {
            ret += "%" + QByteArray(1, c).toHex().toUpper().toStdString();
            continue;
        }
        if ('\'' == c or '\\' == c) ret += '\\';
        ret += c;
    }
    return ret + "'";
}

std::string dest_name(const int64_t node_id, const std::string& anchor_name = "")
{
    return "n." + std::to_string(node_id) + (anchor_name.empty() ? "" : "." + anchor_name);
}

// The attributes of a link tag, empty when it is not a link that a PDF can have
std::string link_attributes(CtMainWin* const pCtMainWin, const CtString& property)
{
    const CtLinkEntry entry = CtMiscUtil::get_link_entry_from_property(property);
    switch (entry.type) {
        case CtLinkType::Node:
            if (const CtTreeIter node = entry.anch.empty() ? CtTreeIter{} : pCtMainWin->get_tree_store().get_node_from_node_id(entry.node_id)) {
                if (const auto heading = CtHeadings::find(node.get_node_text_buffer(), entry.anch)) return "dest=" + quoted(dest_name(entry.node_id, heading->export_name()));
            }
            return "dest=" + quoted(dest_name(entry.node_id, entry.anch));
        case CtLinkType::Webs:
            return "uri=" + quoted(str::trim(entry.webs));
        case CtLinkType::File:
        case CtLinkType::Fold: {
            const std::string path = CtLinkType::File == entry.type ? entry.file.raw() : entry.fold.raw();
            const QByteArray encoded = fs::path_is_absolute(path) ? QUrl::fromLocalFile(CtString{path}).toEncoded() :
                QUrl::toPercentEncoding(CtString{path}, "/\\:");
            return "uri=" + quoted(encoded.toStdString());
        }
        default:
            return {};
    }
}

void add_link(CtCairo& cr, const std::string& attributes, double x, double y, double width, double height)
{
    // The place of a link is on the page, before any change of scale
    double right{x + width}, bottom{y + height};
    cairo_user_to_device(cr.cobj(), &x, &y);
    cairo_user_to_device(cr.cobj(), &right, &bottom);
    const auto f_num = [](const double num) { return QByteArray::number(num, 'f', 2).toStdString(); };
    const std::string all = "rect=[" + f_num(x) + " " + f_num(y) + " " + f_num(right - x) + " " + f_num(bottom - y) + "] " + attributes;
    cairo_tag_begin(cr.cobj(), CAIRO_TAG_LINK, all.c_str());
    cairo_tag_end(cr.cobj(), CAIRO_TAG_LINK);
}

void add_link_target(CtCairo& cr, const std::string& name, double x, double y)
{
    cairo_user_to_device(cr.cobj(), &x, &y);
    const std::string all = "name=" + name + " x=" + QByteArray::number(x, 'f', 2).toStdString() + " y=" + QByteArray::number(y, 'f', 2).toStdString();
    cairo_tag_begin(cr.cobj(), CAIRO_TAG_DEST, all.c_str());
    cairo_tag_end(cr.cobj(), CAIRO_TAG_DEST);
}

// ---- drawing

bool set_color(CtCairo& cr, const std::string& color)
{
    const QColor qColor = to_qcolor(color);
    if (not qColor.isValid()) return false;
    cr.set_source_rgb(qColor.redF(), qColor.greenF(), qColor.blueF());
    return true;
}

void draw_image(CtCairo& cr, QImage image, const double x, const double y, const double width, const double height)
{
    if (image.isNull() or width <= 0 or height <= 0) return;
    // More than 216 dots per inch only makes the file bigger
    const QSize limit{qCeil(width * 3.0), qCeil(height * 3.0)};
    constexpr int MAX_SIDE{32767}; // of Cairo
    if (image.width() > limit.width() and image.height() > limit.height()) {
        image = CtPixbuf::scaled(image, limit);
    }
    else if (std::max(image.width(), image.height()) > MAX_SIDE) {
        image = CtPixbuf::scaled(image, image.size().boundedTo(limit));
    }
    const bool alpha = image.hasAlphaChannel();
    image = image.convertToFormat(alpha ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    if (image.isNull()) return; // no memory for it: the page stays good
    cairo_surface_t* const pSurface = cairo_image_surface_create_for_data(image.bits(), alpha ? CAIRO_FORMAT_ARGB32 : CAIRO_FORMAT_RGB24,
                                                                          image.width(), image.height(), static_cast<int>(image.bytesPerLine()));
    cr.save();
    cr.translate(x, y);
    cr.scale(width / image.width(), height / image.height());
    cairo_set_source_surface(cr.cobj(), pSurface, 0, 0);
    cr.paint();
    cr.restore();
    // Cairo copies the pixels that it still needs
    cairo_surface_finish(pSurface);
    cairo_surface_destroy(pSurface);
}

PangoContext* new_pango_context()
{
    PangoContext* const pContext = pango_font_map_create_context(pango_cairo_font_map_get_default());
    cairo_font_options_t* const pOptions = cairo_font_options_create();
    cairo_font_options_set_hint_metrics(pOptions, CAIRO_HINT_METRICS_OFF);
    cairo_font_options_set_hint_style(pOptions, CAIRO_HINT_STYLE_NONE);
    pango_cairo_context_set_font_options(pContext, pOptions);
    cairo_font_options_destroy(pOptions);
    pango_cairo_context_set_resolution(pContext, 72.0); // one unit is a point
    return pContext;
}

double to_points(const int pangoUnits) { return static_cast<double>(pangoUnits) / PANGO_SCALE; }

} // namespace

// ---- the page setup

static const char* const PAGE_SETUP_GROUP{"page"};

QPageLayout CtPageSetup::load()
{
    CtKeyFile file;
    const fs::path filepath = fs::get_cherrytree_print_page_setup_cfg_filepath();
    if (fs::is_regular_file(filepath)) (void)file.load_from_file(filepath.string());
    // Room for the page number at the bottom
    QMarginsF margins{18.0, 18.0, 18.0, 40.0};
    margins.setLeft(file.get_double(PAGE_SETUP_GROUP, "margin_left").value_or(margins.left()));
    margins.setTop(file.get_double(PAGE_SETUP_GROUP, "margin_top").value_or(margins.top()));
    margins.setRight(file.get_double(PAGE_SETUP_GROUP, "margin_right").value_or(margins.right()));
    margins.setBottom(file.get_double(PAGE_SETUP_GROUP, "margin_bottom").value_or(margins.bottom()));
    const double width = file.get_double(PAGE_SETUP_GROUP, "width").value_or(0.0);
    const double height = file.get_double(PAGE_SETUP_GROUP, "height").value_or(0.0);
    QPageSize size = width > 0 and height > 0 ? QPageSize{QSizeF{width, height}, QPageSize::Point} : QPageSize{QPageSize::A4};
    if (not size.isValid()) size = QPageSize{QPageSize::A4};
    const bool landscape = file.get_boolean(PAGE_SETUP_GROUP, "landscape").value_or(false);
    const QPageLayout layout{size, landscape ? QPageLayout::Landscape : QPageLayout::Portrait, margins, QPageLayout::Point};
    const QRectF area = layout.paintRect(QPageLayout::Point);
    if (area.width() < 100 or area.height() < 100) return QPageLayout{size, layout.orientation(), QMarginsF{18, 18, 18, 40}, QPageLayout::Point};
    return layout;
}

bool CtPageSetup::save(const QPageLayout& layout)
{
    CtKeyFile file;
    const QMarginsF margins = layout.margins(QPageLayout::Point);
    const QSizeF size = layout.pageSize().size(QPageSize::Point);
    file.set_double(PAGE_SETUP_GROUP, "width", size.width());
    file.set_double(PAGE_SETUP_GROUP, "height", size.height());
    file.set_boolean(PAGE_SETUP_GROUP, "landscape", QPageLayout::Landscape == layout.orientation());
    file.set_double(PAGE_SETUP_GROUP, "margin_left", margins.left());
    file.set_double(PAGE_SETUP_GROUP, "margin_top", margins.top());
    file.set_double(PAGE_SETUP_GROUP, "margin_right", margins.right());
    file.set_double(PAGE_SETUP_GROUP, "margin_bottom", margins.bottom());
    const fs::path filepath = fs::get_cherrytree_print_page_setup_cfg_filepath();
    (void)fs::mkdir_with_parents(filepath.parent_path().string());
    return file.save_to_file(filepath.string());
}

// ---- CtPrintText

CtPrintText::CtPrintText(const CtConfig* pCtConfig, PangoContext* pContext)
 : _pCtConfig{pCtConfig}
 , _pContext{pContext}
 , _pAttributes{pango_attr_list_new()}
 , _layout{pango_layout_new(pContext)}
{
    _set_font(_pCtConfig->rtFont, _pCtConfig->rtResetFontSize);
}

CtPrintText::~CtPrintText()
{
    pango_attr_list_unref(_pAttributes);
}

// The size that the font has without the zoom of the page
static double unzoomed_size(const CtString& font, const int resetSize)
{
    return resetSize > 0 ? resetSize : std::max(1, CtFontUtil::get_font_size(font));
}

void CtPrintText::_set_font(const CtString& font, const int resetSize)
{
    std::string family = CtFontUtil::get_font_family(font);
    if (not _pCtConfig->fallbackFontFamily.empty()) family += "," + _pCtConfig->fallbackFontFamily.raw();
    _layout.set_font(family, unzoomed_size(font, resetSize));
}

void CtPrintText::_add_attribute(PangoAttribute* pAttribute, const size_t start, const size_t end)
{
    pAttribute->start_index = static_cast<guint>(start);
    pAttribute->end_index = static_cast<guint>(end);
    pango_attr_list_insert(_pAttributes, pAttribute);
}

void CtPrintText::add_text(const CtString& text, const std::map<std::string, std::string>& attributes, const std::string& link)
{
    if (text.empty()) return;
    const size_t start = _text.size();
    // A character 0 is the end of the text for Pango
    _text += QString{text}.remove(QChar{u'\0'}).toStdString();
    const size_t end = _text.size();
    const auto f_get = [&attributes](const std::string_view name) {
        const auto it = attributes.find(std::string{name});
        return attributes.end() != it ? it->second : std::string{};
    };
    const auto f_color = [&](const std::string& color, decltype(pango_attr_foreground_new)* f_new) {
        const QColor qColor = to_qcolor(color);
        if (qColor.isValid()) {
            _add_attribute(f_new(qColor.rgba64().red(), qColor.rgba64().green(), qColor.rgba64().blue()), start, end);
        }
    };
    const auto f_foreground = [&](const std::string& color) { f_color(color, pango_attr_foreground_new); };
    const auto f_background = [&](const std::string& color) { f_color(color, pango_attr_background_new); };
    // Of two attributes of the same kind the last one is used: what the user chose for this text comes after the style
    if (not link.empty()) {
        f_foreground("#0000ff");
        if (CtConst::TAG_PROP_VAL_NONE != f_get(CtConst::TAG_UNDERLINE)) _add_attribute(pango_attr_underline_new(PANGO_UNDERLINE_SINGLE), start, end);
        _links.push_back({start, end, link});
    }
    if (not f_get(CtConst::TAG_FAMILY).empty()) {
        std::string family{"monospace"};
        if (_pCtConfig->msDedicatedFont and not _pCtConfig->monospaceFont.empty()) {
            family = CtFontUtil::get_font_family(_pCtConfig->monospaceFont).raw() + ",monospace";
            _add_attribute(pango_attr_size_new(static_cast<int>(unzoomed_size(_pCtConfig->monospaceFont, _pCtConfig->msResetFontSize) * PANGO_SCALE)), start, end);
        }
        _add_attribute(pango_attr_family_new(family.c_str()), start, end);
        if (not _pCtConfig->monospaceBg.empty()) {
            // The colours go together: the default one of the text is for a dark background
            f_background(_pCtConfig->monospaceBg);
            if (not _pCtConfig->monospaceFg.empty()) f_foreground(_pCtConfig->monospaceFg);
        }
    }
    const std::string scale = f_get(CtConst::TAG_SCALE);
    if (CtConst::TAG_PROP_VAL_SUP == scale or CtConst::TAG_PROP_VAL_SUB == scale) {
        _add_attribute(pango_attr_scale_new(PANGO_SCALE_XX_SMALL), start, end);
        _add_attribute(pango_attr_rise_new(CtConst::TAG_PROP_VAL_SUP == scale ? 5000 : -5000), start, end);
    }
    else if (not scale.empty()) {
        const std::array<const char*, 7> names{CtConst::TAG_PROP_VAL_H1, CtConst::TAG_PROP_VAL_H2, CtConst::TAG_PROP_VAL_H3, CtConst::TAG_PROP_VAL_H4,
                                               CtConst::TAG_PROP_VAL_H5, CtConst::TAG_PROP_VAL_H6, CtConst::TAG_PROP_VAL_SMALL};
        for (size_t i = 0; i < names.size(); ++i) {
            if (scale != names[i]) continue;
            const CtScalableTag* const pTag = _pCtConfig->scalablesTags.at(i);
            const double size = unzoomed_size(_pCtConfig->rtFont, _pCtConfig->rtResetFontSize) * pTag->scale;
            _add_attribute(pango_attr_size_new(static_cast<int>(size * PANGO_SCALE)), start, end);
            f_foreground(pTag->foreground);
            f_background(pTag->background);
            if (pTag->bold) _add_attribute(pango_attr_weight_new(PANGO_WEIGHT_HEAVY), start, end);
            if (pTag->italic) _add_attribute(pango_attr_style_new(PANGO_STYLE_ITALIC), start, end);
            if (pTag->underline) _add_attribute(pango_attr_underline_new(PANGO_UNDERLINE_SINGLE), start, end);
        }
    }
    if (not f_get(CtConst::TAG_WEIGHT).empty()) _add_attribute(pango_attr_weight_new(PANGO_WEIGHT_HEAVY), start, end);
    if (not f_get(CtConst::TAG_STYLE).empty()) _add_attribute(pango_attr_style_new(PANGO_STYLE_ITALIC), start, end);
    if (CtConst::TAG_PROP_VAL_SINGLE == f_get(CtConst::TAG_UNDERLINE)) _add_attribute(pango_attr_underline_new(PANGO_UNDERLINE_SINGLE), start, end);
    if (not f_get(CtConst::TAG_STRIKETHROUGH).empty()) _add_attribute(pango_attr_strikethrough_new(TRUE), start, end);
    f_foreground(f_get(CtConst::TAG_FOREGROUND));
    f_background(f_get(CtConst::TAG_BACKGROUND));
}

void CtPrintText::add_picture(const CtPrintPicture& picture)
{
    const size_t start = _text.size();
    _text += "\xEF\xBF\xBC"; // U+FFFC
    if (not picture.link.empty()) _links.push_back({start, _text.size(), picture.link});
    _pictures.push_back({start, picture, 1.0, 0.0, nullptr});
}

void CtPrintText::set_bold()
{
    _add_attribute(pango_attr_weight_new(PANGO_WEIGHT_BOLD), 0, G_MAXUINT);
}

void CtPrintText::set_big_title()
{
    set_bold();
    _add_attribute(pango_attr_style_new(PANGO_STYLE_ITALIC), 0, G_MAXUINT);
    _add_attribute(pango_attr_scale_new(PANGO_SCALE_XX_LARGE), 0, G_MAXUINT);
}

bool CtPrintText::lay_out(const double width, const double max_picture_width, const double max_picture_height, const std::string& alignment)
{
    bool reduced{false};
    PangoAttrList* const pAttributes = pango_attr_list_copy(_pAttributes);
    for (Picture& picture : _pictures) {
        double label_width{0};
        if (not picture.picture.label.empty()) {
            picture.pLabel = std::make_shared<CtPangoLayout>(pango_layout_new(_pContext));
            pango_layout_set_font_description(picture.pLabel->cobj(), pango_layout_get_font_description(_layout.cobj()));
            picture.pLabel->set_text(picture.picture.label);
            PangoAttrList* const pLabelAttributes = pango_attr_list_new();
            pango_attr_list_insert(pLabelAttributes, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
            pango_attr_list_insert(pLabelAttributes, pango_attr_scale_new(PANGO_SCALE_SMALL));
            pango_layout_set_attributes(picture.pLabel->cobj(), pLabelAttributes);
            pango_attr_list_unref(pLabelAttributes);
            picture.pLabel->set_width(static_cast<int>(max_picture_width * PANGO_SCALE));
            PangoRectangle rect;
            pango_layout_get_extents(picture.pLabel->cobj(), nullptr, &rect);
            label_width = to_points(rect.width);
            picture.label_height = to_points(rect.height);
        }
        picture.scale = std::min({1.0, max_picture_width / std::max(1.0, picture.picture.width),
                                  (max_picture_height - picture.label_height) / std::max(1.0, picture.picture.height)});
        picture.scale = std::max(picture.scale, 0.001);
        if (picture.scale < 0.999) reduced = true;
        const int height = static_cast<int>((picture.picture.height * picture.scale + picture.label_height) * PANGO_SCALE);
        PangoRectangle rect{0, -height, static_cast<int>(std::max(label_width, picture.picture.width * picture.scale) * PANGO_SCALE), height};
        PangoAttribute* const pShape = pango_attr_shape_new(&rect, &rect);
        pShape->start_index = static_cast<guint>(picture.pos);
        pShape->end_index = static_cast<guint>(picture.pos + 3);
        pango_attr_list_insert(pAttributes, pShape);
    }
    _layout.set_text(_text);
    pango_layout_set_attributes(_layout.cobj(), pAttributes);
    pango_attr_list_unref(pAttributes);
    _layout.set_width(width < 0 ? -1 : static_cast<int>(width * PANGO_SCALE));
    pango_layout_set_wrap(_layout.cobj(), PANGO_WRAP_WORD_CHAR);
    if (CtConst::TAG_PROP_VAL_CENTER == alignment) _layout.set_alignment(PANGO_ALIGN_CENTER);
    else if (CtConst::TAG_PROP_VAL_RIGHT == alignment) _layout.set_alignment(PANGO_ALIGN_RIGHT);
    else if (CtConst::TAG_PROP_VAL_FILL == alignment) pango_layout_set_justify(_layout.cobj(), TRUE);

    _lines.clear();
    PangoLayoutIter* const pIter = pango_layout_get_iter(_layout.cobj());
    do {
        PangoRectangle rect;
        pango_layout_iter_get_line_extents(pIter, nullptr, &rect);
        const PangoLayoutLine* const pLine = pango_layout_iter_get_line_readonly(pIter);
        _lines.push_back({to_points(rect.x), to_points(rect.y), to_points(rect.width), to_points(rect.height),
                          to_points(pango_layout_iter_get_baseline(pIter) - rect.y), pLine->start_index, pLine->start_index + pLine->length});
    }
    while (pango_layout_iter_next_line(pIter));
    pango_layout_iter_free(pIter);
    return reduced;
}

double CtPrintText::width() const
{
    double left{0}, right{0};
    for (const Line& line : _lines) {
        left = &line == &_lines.front() ? line.x : std::min(left, line.x);
        right = std::max(right, line.x + line.width);
    }
    return std::max(0.0, right - left);
}

void CtPrintText::draw(CtCairo& cr, const double x, const double y, const std::set<std::string>* pLinkTargets) const
{
    for (size_t i = 0; i < _lines.size(); ++i) draw_line(cr, i, x, y + _lines[i].y, pLinkTargets);
}

void CtPrintText::draw_line(CtCairo& cr, const size_t idx, const double x, const double y, const std::set<std::string>* pLinkTargets) const
{
    const Line& line = _lines.at(idx);
    PangoLayoutLine* const pLine = pango_layout_get_line_readonly(_layout.cobj(), static_cast<int>(idx));
    const bool last = idx + 1 == _lines.size();
    const double baseline = y + line.baseline;
    const auto f_here = [&line, last](const size_t pos) {
        const int byte = static_cast<int>(pos);
        return byte >= line.start and (byte < line.end or (byte == line.end and (last or line.start == line.end)));
    };
    if (pLinkTargets) {
        for (const Dest& dest : _dests) {
            if (f_here(dest.pos)) add_link_target(cr, dest.name, x + line.x, y);
        }
    }
    cr.set_source_rgb(0, 0, 0);
    cr.move_to(x + line.x, baseline);
    pango_cairo_show_layout_line(cr.cobj(), pLine);

    for (const Picture& picture : _pictures) {
        if (static_cast<int>(picture.pos) < line.start or static_cast<int>(picture.pos) >= line.end) continue;
        PangoRectangle rect;
        pango_layout_index_to_pos(_layout.cobj(), static_cast<int>(picture.pos), &rect);
        const double left = x + to_points(std::min(rect.x, rect.x + rect.width));
        const double height = picture.picture.height * picture.scale;
        if (picture.pLabel) {
            cr.set_source_rgb(0, 0, 0);
            cr.move_to(left, baseline - height - picture.label_height);
            picture.pLabel->show_in_cairo_context(cr);
        }
        draw_image(cr, picture.picture.f_image(), left, baseline - height, picture.picture.width * picture.scale, height);
    }
    if (not pLinkTargets) return;
    for (const Link& link : _links) {
        const int start = std::max(static_cast<int>(link.start), line.start);
        const int end = std::min(static_cast<int>(link.end), line.end);
        // A link to a page that is not in the file is only text
        if (start >= end or (0 == link.attributes.rfind("dest=", 0) and 0 == pLinkTargets->count(link.attributes.substr(5)))) continue;
        int* pRanges{nullptr};
        int count{0};
        pango_layout_line_get_x_ranges(pLine, start, end, &pRanges, &count);
        for (int i = 0; i < count; ++i) {
            const double left = std::max(line.x, to_points(pRanges[2 * i]));
            const double right = std::min(line.x + line.width, to_points(pRanges[2 * i + 1]));
            if (right > left) add_link(cr, link.attributes, x + left, y, right - left, line.height);
        }
        g_free(pRanges);
    }
}

// ---- CtPrintPages

CtPrintPages::CtPrintPages(CtMainWin* pCtMainWin, const QPageLayout& pageLayout, std::function<void()> f_alive/*= {}*/)
 : _pCtMainWin{pCtMainWin}
 , _pCtConfig{pCtMainWin->get_ct_config()}
 , _pContext{new_pango_context()}
 , _paper{pageLayout.fullRect(QPageLayout::Point).size()}
 , _area{pageLayout.paintRect(QPageLayout::Point)}
 , _fAlive{std::move(f_alive)}
{
}

CtPrintPages::~CtPrintPages()
{
    _pages.clear();
    g_object_unref(_pContext);
}

void CtPrintPages::new_page()
{
    _pages.emplace_back();
    _y = 0;
}

void CtPrintPages::add_space()
{
    for (int i = 0; i < 3; ++i) {
        const auto pText = std::make_shared<CtPrintText>(_pCtConfig, _pContext);
        _add_text(pText, 0, "");
    }
}

void CtPrintPages::_place(const double height, const std::function<DrawFunc(double y)>& f_draw)
{
    if (_y > 0 and _y + height > _area.height()) new_page();
    _pages.back().push_back(f_draw(_y));
    _y += height + LINE_SPACE;
}

void CtPrintPages::_add_text(const std::shared_ptr<CtPrintText>& pText, const double indent, const std::string& alignment)
{
    if (_fAlive) _fAlive();
    const double width = std::max(50.0, _area.width() - indent);
    if (pText->lay_out(width, width, _area.height() * 0.95, alignment)) _picturesReduced = true;
    _placed.clear();
    for (size_t i = 0; i < pText->lines().size(); ++i) {
        _place(pText->lines()[i].height, [&](const double y) {
            _placed.push_back({size() - 1, y});
            return [pText, i, indent, y](CtCairo& cr, const std::set<std::string>* pLinkTargets) { pText->draw_line(cr, i, indent, y, pLinkTargets); };
        });
    }
}

void CtPrintPages::_add_dest(CtPrintText& text, const std::string& name)
{
    // The same name two times is not allowed: the first one is used
    const std::string quotedName = quoted(name);
    if (_linkTargets.insert(quotedName).second) text.add_dest(quotedName);
}

CtPrintPicture CtPrintPages::_picture_of(const CtWidgetDesc& desc) const
{
    CtPrintPicture picture;
    const CtConfig* const pCtConfig = _pCtConfig;
    if (CtAnchWidgType::ImagePng == desc.type) {
        const QSize size = CtImagePng::display_size_of(desc);
        picture.width = size.width();
        picture.height = size.height();
        if (not desc.getLink().empty()) picture.link = link_attributes(_pCtMainWin, desc.getLink());
        picture.f_image = [desc]() {
            const CtPixbufPtr pixbuf = CtImagePng::pixbuf_of(desc);
            return pixbuf ? pixbuf->image() : QImage{};
        };
    }
    else if (CtAnchWidgType::ImageLatex == desc.type) {
        const CtPixbufPtr pixbuf = CtImageLatex::get_latex_image(pCtConfig, desc.getContent());
        if (not pixbuf) return picture;
        picture.width = pixbuf->get_width();
        picture.height = pixbuf->get_height();
        picture.f_image = [desc, pCtConfig]() {
            const CtPixbufPtr big = CtImageLatex::get_latex_image(pCtConfig, desc.getContent(), CtImageLatex::PrintZoom);
            return big ? big->image() : QImage{};
        };
    }
    else {
        picture.width = picture.height = CtConfig::embfileIconSize;
        picture.label = desc.getFileName();
        picture.f_image = [name = desc.getFileName()]() { return CtIcons::file_icon(name).pixmap(QSize{CtConfig::embfileIconSize, CtConfig::embfileIconSize} * 3).toImage(); };
    }
    return picture;
}

void CtPrintPages::_add_buffer(const CtTextBufferPtr& pBuffer, const int start, const int end, const int64_t node_id, const std::string& first_dest)
{
    const auto f_new = [this]() { return std::make_shared<CtPrintText>(_pCtConfig, _pContext); };
    std::shared_ptr<CtPrintText> pText = f_new();
    if (not first_dest.empty()) _add_dest(*pText, first_dest);
    double indent{0};
    std::string alignment;
    bool line_empty{true};       // nothing in this line of the document yet
    int line_start{start};       // of what is in pText
    const auto f_end_line = [&](const int line_end) {
        if (_uScreen) _keep_canvases_whole(line_start, line_end);
        _add_text(pText, indent, alignment);
        if (_uScreen) _note_text(*pText, line_start, line_end, indent);
        line_start = line_end;
        pText = f_new();
        line_empty = true;
    };
    const auto f_get = [](const std::map<std::string, std::string>& attributes, const std::string_view name) {
        const auto it = attributes.find(std::string{name});
        return attributes.end() != it ? it->second : std::string{};
    };
    std::map<int, std::string> headings; // where the links to them go
    for (const CtHeading& heading : CtHeadings::of_page(pBuffer)) headings[heading.offset] = dest_name(node_id, heading.export_name());
    bool after_block{false};     // a table takes its line: what is after it in the line starts another one
    pBuffer->for_each_run(start, end, [&](int offset, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
        const auto f_line_style = [&]() {
            if (not line_empty) return;
            alignment = f_get(attributes, CtConst::TAG_JUSTIFICATION);
            indent = std::min(CtConst::INDENT_MARGIN * CtStrUtil::stoi_or_default(f_get(attributes, CtConst::TAG_INDENT), 0), qFloor(_area.width() / 2));
            line_empty = false;
        };
        if (pAnchor) {
            const CtWidgetDesc desc = pAnchor->widget_desc(0);
            if (CtAnchWidgType::TableRich == desc.type or CtAnchWidgType::HorizLine == desc.type) {
                if (not line_empty) f_end_line(offset);
                f_line_style();
                line_start = offset + 1;
                if (CtAnchWidgType::TableRich == desc.type) _add_table(desc, offset, indent, alignment.empty() ? desc.getJustification() : alignment);
                else _add_rule(indent);
                line_empty = true;
                after_block = true;
                return;
            }
            after_block = false;
            f_line_style();
            if (CtAnchWidgType::ImageAnchor == desc.type) {
                _add_dest(*pText, dest_name(node_id, desc.getAnchorName()));
            }
            else {
                const CtPrintPicture picture = _picture_of(desc);
                if (picture.f_image) pText->add_picture(picture);
            }
            return;
        }
        const std::string link = link_attributes(_pCtMainWin, f_get(attributes, CtConst::TAG_LINK));
        const QStringList lines = QString{text}.split('\n');
        for (int i = 0; i < lines.size(); ++i) {
            if (i > 0) {
                offset += static_cast<int>(lines[i - 1].size()) + 1;
                if (after_block) after_block = false;
                else f_end_line(offset - 1);
                line_start = offset;
            }
            if (lines[i].isEmpty()) {
                // An empty line may still have the tags of the alignment
                if (i + 1 < lines.size()) f_line_style();
                continue;
            }
            after_block = false;
            f_line_style();
            if (const auto it = headings.find(offset); headings.end() != it) _add_dest(*pText, it->second);
            pText->add_text(lines[i], attributes, link);
        }
    });
    if (not line_empty) f_end_line(end);
}

void CtPrintPages::add_node(const CtTreeIter& tree_iter, const bool include_node_name, const int sel_start, const int sel_end)
{
    const CtTextBufferPtr pBuffer = tree_iter.get_node_text_buffer();
    if (not pBuffer) throw std::runtime_error(str::format(_("Failed to retrieve the content of the node '%s'"), tree_iter.get_node_name()));
    // The links to the page need a place to go to also without its name
    const std::string dest = dest_name(tree_iter.get_node_id());
    if (include_node_name) {
        const auto pTitle = std::make_shared<CtPrintText>(_pCtConfig, _pContext);
        pTitle->add_text(tree_iter.get_node_name(), {});
        pTitle->set_big_title();
        _add_dest(*pTitle, dest);
        _add_text(pTitle, 0, "");
        _add_text(std::make_shared<CtPrintText>(_pCtConfig, _pContext), 0, "");
    }
    if (sel_end < 0) _canvases = tree_iter.get_drawing_canvases();
    _canvases.erase(std::remove_if(_canvases.begin(), _canvases.end(), [](const CtDrawingCanvas& canvas) { return canvas.width <= 0.0 or canvas.height <= 0.0; }), _canvases.end());
    if (not _canvases.empty()) _uScreen = std::make_unique<CtScreenPage>(_pCtMainWin, tree_iter);
    _add_buffer(pBuffer, std::max(0, sel_start), sel_end < 0 ? pBuffer->get_char_count() : sel_end, tree_iter.get_node_id(), include_node_name ? "" : dest);
    if (_uScreen) _add_canvases(_canvases);
    _uScreen.reset();
    _canvases.clear();
    _items.clear();
}

void CtPrintPages::add_contents(const std::vector<CtTreeIter>& top_nodes)
{
    constexpr int INDENT_STEP{18};
    constexpr int INDENT_MAX_DEPTH{8}; // the tree can be deeper than the page is wide
    const auto pTitle = std::make_shared<CtPrintText>(_pCtConfig, _pContext);
    pTitle->add_text(_("Table of Contents"), {});
    pTitle->set_big_title();
    _add_text(pTitle, 0, "");
    _add_text(std::make_shared<CtPrintText>(_pCtConfig, _pContext), 0, "");
    std::function<void(const CtTreeIter&, int)> f_node = [&](const CtTreeIter& tree_iter, const int depth) {
        const auto pText = std::make_shared<CtPrintText>(_pCtConfig, _pContext);
        pText->add_text(tree_iter.get_node_name(), {}, "dest=" + quoted(dest_name(tree_iter.get_node_id())));
        _add_text(pText, std::min(depth, INDENT_MAX_DEPTH) * INDENT_STEP, "");
        for (CtTreeIter child = tree_iter.first_child(); child; ++child) f_node(child, depth + 1);
    };
    for (const CtTreeIter& tree_iter : top_nodes) f_node(tree_iter, 0);
    new_page();
}

void CtPrintPages::_add_rule(const double indent)
{
    const double width = _area.width() - indent;
    _place(12.0, [=](const double y) {
        return [=](CtCairo& cr, const std::set<std::string>*) {
            cr.set_source_rgb(0.5, 0.5, 0.5);
            cr.set_line_width(1.0);
            cr.move_to(indent, y + 6.0);
            cr.line_to(indent + width, y + 6.0);
            cr.stroke();
        };
    });
}

// ---- The canvases, over the same text as in the window

void CtPrintPages::_note_text(const CtPrintText& text, const int start, const int end, const double indent)
{
    const CtScreenPage::Place shown = _uScreen->place_of_text(start, end);
    const std::vector<CtPrintText::Line>& lines = text.lines();
    double total{0.0};
    for (const CtPrintText::Line& line : lines) total += line.height;
    // one item for the lines that are on the same page, with its part of the height in the window
    double before{0.0};
    for (size_t i = 0; i < lines.size();) {
        const size_t first = i;
        double height{0.0}, left{lines[i].x}, right{lines[i].x + lines[i].width};
        for (; i < lines.size() and _placed[i].page == _placed[first].page; ++i) {
            height += lines[i].height;
            left = std::min(left, lines[i].x);
            right = std::max(right, lines[i].x + lines[i].width);
        }
        const double top = _placed[first].y, bottom = _placed[i - 1].y + lines[i - 1].height + LINE_SPACE;
        QRectF screen = shown.rect;
        if (total > 0.0) {
            screen.setTop(shown.rect.top() + shown.rect.height() * before / total);
            screen.setHeight(shown.rect.height() * height / total);
        }
        before += height;
        _items.push_back({screen, _placed[first].page, QRectF{QPointF{indent + left, top}, QPointF{indent + right, bottom}}, shown.isOneLine and 1u == lines.size()});
    }
}

void CtPrintPages::_keep_canvases_whole(const int start, const int end)
{
    // the text on paper is a little smaller than in the window, and the pictures are not
    constexpr double SIZE_ON_PAPER{0.9};
    const QRectF text = _uScreen->place_of_text(start, end).rect;
    for (const CtDrawingCanvas& canvas : _canvases) {
        if (canvas.y < text.top() or canvas.y >= text.bottom()) continue;
        const double needed = (canvas.y + canvas.height - text.top()) * SIZE_ON_PAPER;
        if (_y > 0 and needed <= _area.height() and _y + needed > _area.height()) return new_page();
    }
}

// paper is the place of the whole canvas. Only the part between these heights is drawn
void CtPrintPages::_draw_canvas(const CtDrawingCanvas& canvas, const int page, const QRectF& paper, const double fromTop, const double toBottom)
{
    const auto pCanvas = std::make_shared<CtDrawingCanvas>(canvas);
    const QRectF part{-_area.x(), fromTop, _paper.width(), toBottom - fromTop};
    _pages.at(static_cast<size_t>(page)).push_back([pCanvas, paper, part](CtCairo& cr, const std::set<std::string>*) {
        cr.save();
        cr.rectangle(part.x(), part.y(), part.width(), part.height());
        cr.clip();
        cr.translate(paper.x(), paper.y());
        cr.scale(paper.width() / pCanvas->width, paper.height() / pCanvas->height);
        CtDrawingOverlay::render_for_export(cr, *pCanvas, 0.0, 0.0, 1.0);
        cr.restore();
    });
}

void CtPrintPages::_add_canvases(const std::vector<CtDrawingCanvas>& canvases)
{
    const double scale = _uScreen->text_scale();
    const double margin = _uScreen->margin();
    const double screenEnd = _items.empty() ? margin : _items.back().screen.bottom();
    const double paperEnd = _y; // on the last page
    const int lastPage = size() - 1;
    // What comes after this node is below its canvases
    const auto f_ends_at = [this](const int page, const double y) { if (page == size() - 1) _y = std::max(_y, std::min(y, _area.height())); };
    std::vector<const CtDrawingCanvas*> below; // those after the end of the text
    for (const CtDrawingCanvas& canvas : canvases) {
        const QRectF shown{canvas.x, canvas.y, canvas.width, canvas.height};
        std::vector<const Item*> items;
        for (const Item& item : _items) if (item.screen.bottom() > shown.top() and item.screen.top() < shown.bottom()) items.push_back(&item);
        if (items.empty()) {
            below.push_back(&canvas);
            continue;
        }
        // A frame around a word that touches the line above or below it is not cut because of that
        constexpr double TOUCHES{14.0};
        const auto f_is_touched = [&](const int page) {
            double covered{0.0};
            for (const Item* const pItem : items) if (pItem->page == page) covered += pItem->screen.intersected(QRectF{pItem->screen.left(), shown.top(), pItem->screen.width(), shown.height()}).height();
            return covered < TOUCHES;
        };
        if (items.front()->page != items.back()->page and f_is_touched(items.front()->page)) {
            for (const int page = items.front()->page; items.front()->page == page;) items.erase(items.begin());
        }
        if (items.front()->page != items.back()->page and f_is_touched(items.back()->page)) {
            for (const int page = items.back()->page; items.back()->page == page;) items.pop_back();
        }
        for (size_t i = 0; i < items.size();) {
            // the part of it that is over the text of one page
            const size_t first = i;
            const int page = items[i]->page;
            while (i < items.size() and items[i]->page == page) ++i;
            const auto f_y = [&](const double y) {
                const Item* pItem = items[first];
                for (size_t n = first; n < i and items[n]->screen.top() <= y; ++n) pItem = items[n];
                if (y > pItem->screen.bottom()) return pItem->paper.bottom() + (y - pItem->screen.bottom()) * scale;
                if (y < pItem->screen.top()) return pItem->paper.top() - (pItem->screen.top() - y) * scale;
                return pItem->paper.top() + (y - pItem->screen.top()) * pItem->paper.height() / std::max(1.0, pItem->screen.height());
            };
            const double from = 0u == first ? shown.top() : items[first]->screen.top();
            const double to = items.size() == i ? shown.bottom() : items[i - 1]->screen.bottom();
            const double top = f_y(from), bottom = f_y(to);
            double scaleY = to > from ? (bottom - top) / (to - from) : scale;

            // sideways it follows what it covers most
            const Item* pBelow{nullptr};
            double most{0.0};
            for (size_t n = first; n < i; ++n) {
                const QRectF covered = items[n]->screen.intersected(shown);
                if (covered.width() * covered.height() <= most) continue;
                most = covered.width() * covered.height();
                pBelow = items[n];
            }
            if (not pBelow) pBelow = items[first];
            double scaleX = pBelow->isOneLine and pBelow->screen.width() > 20.0 ? pBelow->paper.width() / pBelow->screen.width() : scale;
            double x = pBelow->paper.left() + (shown.left() - pBelow->screen.left()) * scaleX;
            // a little wider or higher keeps it over its text. More than that and a circle is no circle any more
            if (scaleX / scaleY > 1.3 or scaleY / scaleX > 1.3) scaleX = scaleY = std::min(scaleX, scaleY);
            if (shown.width() * scaleX > _area.width()) {
                const double smaller = _area.width() / (shown.width() * scaleX);
                scaleX *= smaller;
                scaleY *= smaller;
                _picturesReduced = true;
            }
            x = std::clamp(x, -_area.x(), std::max(-_area.x(), _area.width() - shown.width() * scaleX));
            const QRectF paper{x, top - (from - shown.top()) * scaleY, shown.width() * scaleX, shown.height() * scaleY};
            const double end = items.size() == i ? paper.bottom() : bottom;
            // a little of it can be in the margins of the paper
            const bool isInMargin = items.size() == i and end <= _area.height() + TOUCHES;
            _draw_canvas(canvas, page, paper, 0u == first ? paper.top() : top, isInMargin ? end : std::min(end, _area.height()));
            if (isInMargin) {
                f_ends_at(page, end);
                continue;
            }
            // what goes beyond the end of the page is on the next one
            if (items.size() != i) continue;
            int nextPage{page};
            for (double done = _area.height(); end > done; done += _area.height()) {
                ++nextPage;
                while (nextPage >= size()) new_page();
                _draw_canvas(canvas, nextPage, paper.translated(0.0, -done), 0.0, std::min(end - done, _area.height()));
            }
            f_ends_at(nextPage, end - (nextPage - page) * _area.height());
        }
    }
    if (below.empty()) return;

    // Together, as they are in the window, for an arrow from one to the other
    double top{below.front()->y}, bottom{0.0}, right{0.0};
    for (const CtDrawingCanvas* const pCanvas : below) {
        top = std::min(top, pCanvas->y);
        bottom = std::max(bottom, pCanvas->y + pCanvas->height);
        right = std::max(right, pCanvas->x + pCanvas->width - margin);
    }
    const double fitting = std::min(scale, _area.width() / std::max(1.0, right));
    if (fitting < scale * 0.999) _picturesReduced = true;
    const double height = (bottom - top) * fitting;
    const double wanted = (size() - 1 == lastPage ? paperEnd : _y) + (top - screenEnd) * fitting;
    double start = std::max(wanted, 0.0);
    if (start + height > _area.height()) {
        if (_y > 0 and height <= _area.height()) new_page();
        start = height <= _area.height() ? 0.0 : std::min(start, std::max(0.0, _area.height() - 50.0));
    }
    const int firstPage = size() - 1;
    for (int n = 0; n * _area.height() < start + height; ++n) {
        while (firstPage + n >= size()) new_page();
        for (const CtDrawingCanvas* const pCanvas : below) {
            const QRectF paper{(pCanvas->x - margin) * fitting, start + (pCanvas->y - top) * fitting - n * _area.height(), pCanvas->width * fitting, pCanvas->height * fitting};
            if (paper.bottom() > 0.0 and paper.top() < _area.height()) _draw_canvas(*pCanvas, firstPage + n, paper, std::max(0.0, paper.top()), std::min(paper.bottom(), _area.height()));
        }
        _y = std::min(_area.height(), start + height - n * _area.height() + LINE_SPACE);
    }
}

namespace {

// A table with its cells laid out at their natural size. When it is too wide for the page all of it is drawn smaller
struct PrintTable
{
    struct Cell { std::shared_ptr<CtPrintText> pText; CtCellBorders borders; std::string bgColor, valign; };
    std::vector<std::vector<Cell>> rows;
    std::vector<double> colWidths, rowHeights;

    static double pad(const CtTableBorder& border) { return CELL_PADDING + std::max(0, border.width); }
    double width() const { return std::accumulate(colWidths.begin(), colWidths.end(), 0.0); }

    void draw_row(CtCairo& cr, const size_t row, const double y, const std::set<std::string>* pLinkTargets) const
    {
        const double height = rowHeights[row];
        double x{0};
        for (size_t col = 0; col < rows[row].size(); ++col) {
            const Cell& cell = rows[row][col];
            const double cellWidth = colWidths[col];
            if (not cell.bgColor.empty() and set_color(cr, cell.bgColor)) {
                cr.rectangle(x, y, cellWidth, height);
                cr.fill();
            }
            const double free = std::max(0.0, height - pad(cell.borders.top) - pad(cell.borders.bottom) - cell.pText->height());
            const double down = "middle" == cell.valign or "center" == cell.valign ? free / 2 : ("bottom" == cell.valign ? free : 0.0);
            cell.pText->draw(cr, x + pad(cell.borders.left), y + pad(cell.borders.top) + down, pLinkTargets);
            x += cellWidth;
        }
    }
    // After the cells, that would paint over the borders of the ones before them. first is the top row of this part
    void draw_borders(CtCairo& cr, const size_t row, const double y, const bool first) const
    {
        const double height = rowHeights[row];
        const auto f_side = [&cr](const CtTableBorder& border, const double x, const double top, const double w, const double h) {
            if (border.width > 0 and set_color(cr, border.color)) {
                cr.rectangle(x, top, w, h);
                cr.fill();
            }
        };
        double x{0};
        for (size_t col = 0; col < rows[row].size(); ++col) {
            const CtCellBorders& borders = rows[row][col].borders;
            const double cellWidth = colWidths[col];
            const double bottom = borders.bottom.width;
            // The first row on a page takes the line that is under the row before it
            const CtTableBorder& top = first and row > 0 and 0 == borders.top.width ? borders.bottom : borders.top;
            if (first or row == 0) f_side(top, x, y, cellWidth, top.width);
            f_side(borders.left, x, y, borders.left.width, height);
            f_side(borders.right, x + cellWidth - borders.right.width, y, borders.right.width, height);
            f_side(borders.bottom, x, y + height - bottom, cellWidth, bottom);
            x += cellWidth;
        }
    }
};

} // namespace

void CtPrintPages::_add_table(const CtWidgetDesc& table, const int offset, const double indent, const std::string& alignment)
{
    const size_t numRows = CtTableOps::num_rows(table);
    const size_t numCols = CtTableOps::num_cols(table);
    if (0 == numRows or 0 == numCols) return;
    const CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    const auto pTable = std::make_shared<PrintTable>();
    const CtTextBufferPtr pBuffer = _pCtMainWin->get_new_text_buffer();
    pTable->rows.resize(numRows);
    for (size_t row = 0; row < numRows; ++row) {
        if (_fAlive) _fAlive();
        for (size_t col = 0; col < numCols; ++col) {
            PrintTable::Cell cell;
            cell.pText = std::make_shared<CtPrintText>(_pCtConfig, _pContext);
            cell.borders = get_cell_borders(style, row, col, numRows, numCols);
            cell.bgColor = get_cell_bg_color(style, row, col);
            cell.valign = get_cell_valign(style, row, col);
            if (col < table.richTableData[row].size()) {
                buildBufferFromCell(table.richTableData[row][col], pBuffer);
                pBuffer->for_each_run(0, pBuffer->get_char_count(), [&](const int /*offset*/, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor) {
                    if (not pAnchor) {
                        const auto it = attributes.find(CtConst::TAG_LINK);
                        cell.pText->add_text(text, attributes, attributes.end() != it ? link_attributes(_pCtMainWin, it->second) : "");
                        return;
                    }
                    const CtWidgetDesc desc = pAnchor->widget_desc(0);
                    if (CtAnchWidgType::ImagePng != desc.type and CtAnchWidgType::ImageLatex != desc.type and CtAnchWidgType::ImageEmbFile != desc.type) return;
                    const CtPrintPicture picture = _picture_of(desc);
                    if (picture.f_image) cell.pText->add_picture(picture);
                });
            }
            if (0 == row and numRows > 1) cell.pText->set_bold(); // the old code boxes have only one row
            pTable->rows[row].push_back(std::move(cell));
        }
    }
    const double available = std::max(50.0, _area.width() - indent - 2 * TABLE_SIDE_MARGIN);
    const double defaultWidth = std::max(8, table.getColWidthDefault());
    // As on the screen, the longest line of a cell without wrapping makes its column wider. When the
    // table is then too wide for the page, the cells where the user did not choose it do wrap
    for (const bool wrap_default : {CtConfig::tableLineWrapping, true}) {
        pTable->colWidths.clear();
        for (const int width : CtTableOps::col_widths(table)) pTable->colWidths.push_back(width > 0 ? width : defaultWidth);
        pTable->colWidths.resize(numCols, defaultWidth);
        for (size_t row = 0; row < numRows; ++row) {
            for (size_t col = 0; col < numCols; ++col) {
                if (get_cell_wrap(style, row, col, wrap_default)) continue;
                const PrintTable::Cell& cell = pTable->rows[row][col];
                (void)cell.pText->lay_out(-1, _area.width(), _area.height() * 0.8, "");
                pTable->colWidths[col] = std::max(pTable->colWidths[col],
                    std::ceil(cell.pText->width()) + PrintTable::pad(cell.borders.left) + PrintTable::pad(cell.borders.right) + 1.0);
            }
        }
        if (pTable->width() <= available) break;
    }
    for (size_t row = 0; row < numRows; ++row) {
        double height = get_row_min_height(style, row);
        for (size_t col = 0; col < numCols; ++col) {
            const PrintTable::Cell& cell = pTable->rows[row][col];
            const double width = std::max(8.0, pTable->colWidths[col] - PrintTable::pad(cell.borders.left) - PrintTable::pad(cell.borders.right));
            (void)cell.pText->lay_out(width, width, _area.height() * 0.8, get_cell_halign(style, row, col));
            height = std::max(height, cell.pText->height() + PrintTable::pad(cell.borders.top) + PrintTable::pad(cell.borders.bottom));
        }
        pTable->rowHeights.push_back(height);
    }

    const double scale = std::min(1.0, available / pTable->width());
    const double drawnWidth = pTable->width() * scale;
    double x = indent + TABLE_SIDE_MARGIN;
    if (CtConst::TAG_PROP_VAL_CENTER == alignment) x += (available - drawnWidth) / 2;
    else if (CtConst::TAG_PROP_VAL_RIGHT == alignment) x += available - drawnWidth;

    if (_uScreen) _keep_canvases_whole(offset, offset + 1);
    // As many rows as there is room for on each page, always with the header above them
    size_t next{1};
    bool headerDrawn{false};
    do {
        std::vector<size_t> part{0};
        double height = pTable->rowHeights[0] * scale;
        const auto f_room = [&]() { return _area.height() - _y; };
        const auto f_fill = [&]() {
            size_t row{next};
            part = {0};
            height = pTable->rowHeights[0] * scale;
            for (; row < numRows and height + pTable->rowHeights[row] * scale <= f_room(); ++row) {
                part.push_back(row);
                height += pTable->rowHeights[row] * scale;
            }
            return row;
        };
        size_t end = f_fill();
        if (_y > 0 and (height > f_room() or (end == next and next < numRows))) {
            new_page();
            end = f_fill();
        }
        double partScale{scale};
        if (end == next and next < numRows) {
            // This row has no room below the header on any page. Above the first one the header is alone
            const size_t row = headerDrawn ? next : 0u;
            part = {row};
            height = pTable->rowHeights[row] * scale;
            end = row + 1;
        }
        const bool isFirstPart = not headerDrawn;
        headerDrawn = true;
        if (height > _area.height()) {
            partScale = scale * _area.height() / height;
            height = _area.height();
            _picturesReduced = true;
        }
        _place(height, [&](const double y) {
            if (_uScreen) {
                double rowY{y};
                for (const size_t row : part) {
                    const double rowHeight = pTable->rowHeights[row] * partScale;
                    // the header above the other parts is not in the window
                    if (row > 0u or isFirstPart) _items.push_back({_uScreen->rect_of_row(offset, row), size() - 1, QRectF{x, rowY, pTable->width() * partScale, rowHeight}, true});
                    rowY += rowHeight;
                }
            }
            return [pTable, part, x, y, partScale](CtCairo& cr, const std::set<std::string>* pLinkTargets) {
                cr.save();
                cr.translate(x, y);
                cr.scale(partScale, partScale);
                double rowY{0};
                for (const size_t row : part) {
                    pTable->draw_row(cr, row, rowY, pLinkTargets);
                    rowY += pTable->rowHeights[row];
                }
                rowY = 0;
                for (const size_t row : part) {
                    pTable->draw_borders(cr, row, rowY, row == part.front());
                    rowY += pTable->rowHeights[row];
                }
                cr.restore();
            };
        });
        next = end;
    }
    while (next < numRows);
}

void CtPrintPages::_draw_page(CtCairo& cr, const int page, const std::set<std::string>* pLinkTargets) const
{
    cr.save();
    cr.translate(_area.x(), _area.y());
    for (const DrawFunc& f_draw : _pages.at(static_cast<size_t>(page))) f_draw(cr, pLinkTargets);

    CtPangoLayout number{pango_layout_new(_pContext)};
    number.set_font(CtFontUtil::get_font_family(_pCtConfig->rtFont).raw(), unzoomed_size(_pCtConfig->rtFont, _pCtConfig->rtResetFontSize));
    number.set_text(std::to_string(page + 1) + "/" + std::to_string(size()));
    PangoRectangle rect;
    pango_layout_get_extents(number.cobj(), nullptr, &rect);
    const double bottom = _paper.height() - _area.y();
    cr.set_source_rgb(0.5, 0.5, 0.5);
    cr.move_to((_area.width() - to_points(rect.width)) / 2, std::min(_area.height() + 4.0, bottom - to_points(rect.height)));
    number.show_in_cairo_context(cr);
    cr.restore();
}

void CtPrintPages::write_pdf(const fs::path& filepath, const std::vector<int>& pages/*= {}*/, const std::function<void(size_t)>& f_page/*= {}*/) const
{
    const auto f_fail = [&filepath](const std::string& reason) {
        throw std::runtime_error(str::format(_("Write to %s Failed"), filepath.string()) + (reason.empty() ? "" : "\n" + reason));
    };
    // The file that was there stays until the new one is complete
    QSaveFile file{CtString{filepath.string()}};
    if (not file.open(QIODevice::WriteOnly)) f_fail(CtString{file.errorString()});
    cairo_surface_t* const pSurface = cairo_pdf_surface_create_for_stream([](void* pFile, const unsigned char* pData, const unsigned int length) {
        const bool ok = static_cast<QSaveFile*>(pFile)->write(reinterpret_cast<const char*>(pData), length) == static_cast<qint64>(length);
        return ok ? CAIRO_STATUS_SUCCESS : CAIRO_STATUS_WRITE_ERROR;
    }, &file, _paper.width(), _paper.height());
    std::string error;
    {
        CtCairo cr{pSurface};
        const size_t num = pages.empty() ? _pages.size() : pages.size();
        try {
            for (size_t i = 0; i < num; ++i) {
                if (f_page) f_page(i);
                // a link to a page that is not there, or that is there two times, is an error
                _draw_page(cr, pages.empty() ? static_cast<int>(i) : pages[i], pages.empty() ? &_linkTargets : nullptr);
                cairo_show_page(cr.cobj());
            }
        }
        catch (...) {
            cairo_surface_finish(pSurface);
            cairo_surface_destroy(pSurface);
            throw; // the file that was there stays
        }
        error = cr.error();
    }
    cairo_surface_finish(pSurface);
    if (error.empty() and CAIRO_STATUS_SUCCESS != cairo_surface_status(pSurface)) error = cairo_status_to_string(cairo_surface_status(pSurface));
    cairo_surface_destroy(pSurface);
    if (not error.empty()) f_fail(error);
    if (not file.flush() or not file.commit()) f_fail(CtString{file.errorString()});
}

// ---- CtExport2Pdf

// The printer, or the file, that the user chooses. None when the window is cancelled
static std::unique_ptr<QPrinter> ask_printer(CtMainWin* pCtMainWin, const QPageLayout& pageLayout, int& first, int& last)
{
    static QString s_printerName; // the last one that was used
    auto uPrinter = std::make_unique<QPrinter>(QPrinter::HighResolution);
    if (not s_printerName.isEmpty()) uPrinter->setPrinterName(s_printerName);
    uPrinter->setPageLayout(pageLayout);
    uPrinter->setFullPage(true);
    QPrintDialog dialog{uPrinter.get(), pCtMainWin};
    // the number of pages is not known yet: to count them takes long in a large document
    constexpr int MAX_PAGE{99999};
    dialog.setMinMax(1, MAX_PAGE);
    dialog.setOptions(QAbstractPrintDialog::PrintPageRange | QAbstractPrintDialog::PrintToFile | QAbstractPrintDialog::PrintCollateCopies);
    CtDialogs::fit_dialog_of_qt(dialog);
    if (QDialog::Accepted != dialog.exec()) return {};
    s_printerName = uPrinter->printerName();
    uPrinter->setFullPage(true);
    first = 1;
    last = MAX_PAGE;
    if (QAbstractPrintDialog::PageRange == dialog.printRange()) {
        first = std::max(1, uPrinter->fromPage());
        if (uPrinter->toPage() > 0) last = std::max(first, uPrinter->toPage());
    }
    return uPrinter;
}

// The pages to print, one after the other
static std::vector<int> pages_to_print(const QPrinter& printer, const int first, const int last, const int copies)
{
    std::vector<int> pages;
    for (int page = first; page <= last; ++page) pages.push_back(page - 1);
    if (QPrinter::LastPageFirst == printer.pageOrder()) std::reverse(pages.begin(), pages.end());
    std::vector<int> ret;
    if (copies <= 1 or printer.collateCopies()) {
        for (int copy = 0; copy < std::max(1, copies); ++copy) ret.insert(ret.end(), pages.begin(), pages.end());
    }
    else {
        for (const int page : pages) ret.insert(ret.end(), static_cast<size_t>(copies), page);
    }
    return ret;
}

static void print_pages(const CtPrintPages& pages, QPrinter& printer, const std::vector<int>& toPrint, const std::function<void(size_t)>& f_page)
{
    QPainter painter;
    if (not painter.begin(&printer)) throw std::runtime_error(_("The Printer Does Not Work"));
    // Each page is painted as a picture: the printer gets the same page that the PDF file has
    const double dpi = std::clamp(printer.resolution(), 150, 300);
    try {
        for (size_t i = 0; i < toPrint.size(); ++i) {
            f_page(i);
            if (i > 0) printer.newPage();
            QImage image{(pages.paper_size() * dpi / 72.0).toSize(), QImage::Format_ARGB32_Premultiplied};
            image.fill(Qt::white);
            {
                CtCairo cr{image};
                cr.scale(dpi / 72.0, dpi / 72.0);
                pages.draw_page(cr, toPrint[i]);
            }
            const QRectF paper = printer.pageLayout().fullRectPixels(printer.resolution());
            painter.drawImage(QRectF{QPointF{0, 0}, image.size().scaled(paper.size().toSize(), Qt::KeepAspectRatio)}, image);
        }
    }
    catch (...) {
        printer.abort(); // nothing is printed
        throw;
    }
    painter.end();
    if (QPrinter::Error == printer.printerState()) throw std::runtime_error(_("The Printer Does Not Work"));
}

void CtExport2Pdf::_finish(const fs::path& pdf_filepath, const size_t numNodes, const std::function<void(CtPrintPages& pages, const std::function<void()>& f_done)>& f_add)
{
    QPageLayout pageLayout = CtPageSetup::load();
    std::unique_ptr<QPrinter> uPrinter;
    int first{1}, last{1};
    if (pdf_filepath.empty()) {
        if (_pCtMainWin->no_gui()) return;
        uPrinter = ask_printer(_pCtMainWin, pageLayout, first, last);
        if (not uPrinter) return;
        // the paper can be another one now
        pageLayout.setPageSize(uPrinter->pageLayout().pageSize(), pageLayout.minimumMargins());
        pageLayout.setOrientation(uPrinter->pageLayout().orientation());
    }
    bool isReduced{false};
    {
        std::optional<CtBusyWindow> busy;
        if (not _pCtMainWin->no_gui()) busy.emplace(_pCtMainWin, CtBusyWindow::s_exportAfter, false/*withKeyboard*/);
        const auto f_step = [&busy](const size_t done, const size_t total, const CtString& what) {
            if (busy and not busy->step(done, total, what + ": " + std::to_string(done) + " / " + std::to_string(total))) throw CtExportStopped{};
        };
        size_t done{0};
        const CtString preparing = _("Preparing the Pages"), printing = _("Printing"), writing = _("Export To PDF");
        CtPrintPages pages{_pCtMainWin, pageLayout, [&]() { f_step(done, numNodes, preparing); }};
        f_add(pages, [&done]() { ++done; });
        if (not uPrinter) {
            pages.write_pdf(pdf_filepath, {}, [&](const size_t page) { f_step(page, static_cast<size_t>(pages.size()), writing); });
        }
        else {
            if (first > pages.size()) throw std::runtime_error(str::format(_("The document has only %s pages."), pages.size()));
            const bool isFile = QPrinter::PdfFormat == uPrinter->outputFormat() and not uPrinter->outputFileName().isEmpty();
            const int copies = not isFile and uPrinter->supportsMultipleCopies() ? 1 : uPrinter->copyCount();
            const std::vector<int> toPrint = pages_to_print(*uPrinter, first, std::min(last, pages.size()), copies);
            const auto f_page = [&](const size_t page) { f_step(page, toPrint.size(), printing); };
            // a file gets the text as text, as in an export: it is smaller, and much faster than pages that are pictures
            if (isFile) {
                const bool isAll = 1 == copies and 1 == first and last >= pages.size() and QPrinter::FirstPageFirst == uPrinter->pageOrder();
                pages.write_pdf(fs::path{uPrinter->outputFileName().toStdString()}, isAll ? std::vector<int>{} : toPrint, f_page);
            }
            else print_pages(pages, *uPrinter, toPrint, f_page);
        }
        isReduced = pages.pictures_reduced();
    }
    if (isReduced) _pCtMainWin->get_status_bar().update_status(_("Warning: One or More Images Were Reduced to Enter the Page!"));
}

void CtExport2Pdf::node_export_print(const fs::path& pdf_filepath, const CtTreeIter& tree_iter, const CtExportOptions& options, const int sel_start, const int sel_end)
{
    _finish(pdf_filepath, 1u, [&](CtPrintPages& pages, const std::function<void()>&) { pages.add_node(tree_iter, options.include_node_name, sel_start, sel_end); });
}

void CtExport2Pdf::node_and_subnodes_export_print(const fs::path& pdf_filepath, const CtTreeIter& tree_iter, const CtExportOptions& options)
{
    _nodes_export_print(pdf_filepath, {tree_iter}, options);
}

void CtExport2Pdf::tree_export_print(const fs::path& pdf_filepath, const CtExportOptions& options)
{
    std::vector<CtTreeIter> top_nodes;
    for (CtTreeIter tree_iter = _pCtMainWin->get_tree_store().get_ct_iter_first(); tree_iter; ++tree_iter) top_nodes.push_back(tree_iter);
    _nodes_export_print(pdf_filepath, top_nodes, options);
}

void CtExport2Pdf::_nodes_export_print(const fs::path& pdf_filepath, const std::vector<CtTreeIter>& top_nodes, const CtExportOptions& options)
{
    size_t numNodes{0};
    std::function<void(const CtTreeIter&)> f_count = [&](const CtTreeIter& tree_iter) {
        ++numNodes;
        for (CtTreeIter child = tree_iter.first_child(); child; ++child) f_count(child);
    };
    for (const CtTreeIter& tree_iter : top_nodes) f_count(tree_iter);
    _finish(pdf_filepath, numNodes, [&](CtPrintPages& pages, const std::function<void()>& f_done) {
        // A single page has nothing to go to
        if (top_nodes.size() > 1 or (not top_nodes.empty() and top_nodes.front().first_child())) pages.add_contents(top_nodes);
        bool first{true};
        std::function<void(const CtTreeIter&)> f_node = [&](const CtTreeIter& tree_iter) {
            if (first) first = false;
            else if (options.new_node_page) pages.new_page();
            else pages.add_space();
            pages.add_node(tree_iter, options.include_node_name);
            f_done();
            for (CtTreeIter child = tree_iter.first_child(); child; ++child) f_node(child);
        };
        for (const CtTreeIter& tree_iter : top_nodes) f_node(tree_iter);
    });
}
