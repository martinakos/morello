/*
 * ct_cairo.h
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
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

#include <QImage>
#include <cairo.h>
#include <pango/pangocairo.h>
#include <string>
#include <utility>
#include <vector>

// Cairo and Pango paint the canvases and write the PDF files. These two classes call their C
// functions, under the names of the functions, and free what was made
class CtCairo
{
public:
    // Paints on the surface
    explicit CtCairo(cairo_surface_t* pSurface) : _cr{cairo_create(pSurface)} {}
    // Paints on the picture, which must be ARGB32_Premultiplied
    explicit CtCairo(QImage& image)
    {
        Q_ASSERT(QImage::Format_ARGB32_Premultiplied == image.format());
        cairo_surface_t* const pSurface = cairo_image_surface_create_for_data(image.bits(), CAIRO_FORMAT_ARGB32, image.width(), image.height(),
                                                                              static_cast<int>(image.bytesPerLine()));
        _cr = cairo_create(pSurface);
        cairo_surface_destroy(pSurface);
    }
    // Another owner of the same context
    explicit CtCairo(cairo_t* cr) : _cr{cairo_reference(cr)} {}
    ~CtCairo() { cairo_destroy(_cr); }
    CtCairo(const CtCairo&) = delete;
    CtCairo& operator=(const CtCairo&) = delete;

    cairo_t* cobj() const { return _cr; }
    // Empty when everything went well
    std::string error() const
    {
        const cairo_status_t status = cairo_status(_cr);
        return CAIRO_STATUS_SUCCESS == status ? "" : cairo_status_to_string(status);
    }

    void save()    { cairo_save(_cr); }
    void restore() { cairo_restore(_cr); }
    void clip()    { cairo_clip(_cr); }

    void translate(const double x, const double y) { cairo_translate(_cr, x, y); }
    void scale(const double x, const double y)     { cairo_scale(_cr, x, y); }
    void rotate(const double radians)              { cairo_rotate(_cr, radians); }
    void transform(const cairo_matrix_t& matrix)   { cairo_transform(_cr, &matrix); }

    void begin_new_path()     { cairo_new_path(_cr); }
    void begin_new_sub_path() { cairo_new_sub_path(_cr); }
    void close_path()         { cairo_close_path(_cr); }
    void move_to(const double x, const double y) { cairo_move_to(_cr, x, y); }
    void line_to(const double x, const double y) { cairo_line_to(_cr, x, y); }
    void curve_to(const double x1, const double y1, const double x2, const double y2, const double x3, const double y3) { cairo_curve_to(_cr, x1, y1, x2, y2, x3, y3); }
    void arc(const double x, const double y, const double radius, const double from, const double to) { cairo_arc(_cr, x, y, radius, from, to); }
    void rectangle(const double x, const double y, const double width, const double height) { cairo_rectangle(_cr, x, y, width, height); }

    void set_source_rgb(const double r, const double g, const double b)                  { cairo_set_source_rgb(_cr, r, g, b); }
    void set_source_rgba(const double r, const double g, const double b, const double a) { cairo_set_source_rgba(_cr, r, g, b, a); }
    void set_line_width(const double width)            { cairo_set_line_width(_cr, width); }
    void set_line_cap(const cairo_line_cap_t cap)      { cairo_set_line_cap(_cr, cap); }
    void set_line_join(const cairo_line_join_t join)   { cairo_set_line_join(_cr, join); }
    void set_fill_rule(const cairo_fill_rule_t rule)   { cairo_set_fill_rule(_cr, rule); }
    void set_dash(const std::vector<double>& dashes, const double offset) { cairo_set_dash(_cr, dashes.data(), static_cast<int>(dashes.size()), offset); }
    void unset_dash() { cairo_set_dash(_cr, nullptr, 0, 0.0); }

    void stroke()        { cairo_stroke(_cr); }
    void fill()          { cairo_fill(_cr); }
    void fill_preserve() { cairo_fill_preserve(_cr); }
    void paint()         { cairo_paint(_cr); }

private:
    cairo_t* _cr{nullptr};
};

class CtPangoLayout
{
public:
    explicit CtPangoLayout(const CtCairo& cairo) : _pLayout{pango_cairo_create_layout(cairo.cobj())} {}
    // Takes the reference
    explicit CtPangoLayout(PangoLayout* pLayout) : _pLayout{pLayout} {}
    ~CtPangoLayout() { if (_pLayout) g_object_unref(_pLayout); }
    CtPangoLayout(CtPangoLayout&& other) noexcept : _pLayout{std::exchange(other._pLayout, nullptr)} {}
    CtPangoLayout(const CtPangoLayout&) = delete;
    CtPangoLayout& operator=(const CtPangoLayout&) = delete;

    PangoLayout* cobj() const { return _pLayout; }

    void set_text(const std::string& text) { pango_layout_set_text(_pLayout, text.c_str(), static_cast<int>(text.size())); }
    void set_font(const std::string& family, const double points)
    {
        PangoFontDescription* const pFont = pango_font_description_new();
        pango_font_description_set_family(pFont, family.c_str());
        pango_font_description_set_size(pFont, static_cast<int>(points * PANGO_SCALE));
        pango_layout_set_font_description(_pLayout, pFont);
        pango_font_description_free(pFont);
    }
    // In the units of Pango
    void set_width(const int width)                         { pango_layout_set_width(_pLayout, width); }
    void set_ellipsize(const PangoEllipsizeMode mode)       { pango_layout_set_ellipsize(_pLayout, mode); }
    void set_alignment(const PangoAlignment alignment)      { pango_layout_set_alignment(_pLayout, alignment); }
    void get_pixel_size(int& width, int& height) const      { pango_layout_get_pixel_size(_pLayout, &width, &height); }
    void show_in_cairo_context(CtCairo& cairo) const        { pango_cairo_show_layout(cairo.cobj(), _pLayout); }

private:
    PangoLayout* _pLayout;
};
