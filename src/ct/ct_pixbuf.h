/*
 * ct_pixbuf.h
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
#include <cstdint>
#include <memory>
#include <string>

class CtPixbuf;
using CtPixbufPtr = std::shared_ptr<CtPixbuf>;

// A picture in memory
class CtPixbuf
{
public:
    // A picture that needs more memory is not read: about 268 megapixels
    static constexpr int MAX_MEGABYTES{1024};

    explicit CtPixbuf(const QImage& image) : _image{image} {}

    // All of them return nothing when there is no picture in what they are given
    static CtPixbufPtr create(const QImage& image);
    static CtPixbufPtr create(int width, int height, bool has_alpha = false);
    static CtPixbufPtr create_from_data(const std::string& data);
    static CtPixbufPtr create_from_file(const std::string& filepath);

    int  get_width() const { return _image.width(); }
    int  get_height() const { return _image.height(); }
    const QImage& image() const { return _image; }

    // Smooth, and with the colours of the picture
    static QImage scaled(const QImage& image, const QSize& size);
    CtPixbufPtr scale_simple(int width, int height) const;
    CtPixbufPtr rotate_simple(bool clockwise) const;
    CtPixbufPtr flip(bool horizontal) const;
    void fill(uint32_t rgba) { _image.fill(QColor{static_cast<int>(rgba >> 24), static_cast<int>(rgba >> 16 & 0xff), static_cast<int>(rgba >> 8 & 0xff), static_cast<int>(rgba & 0xff)}); }
    std::string to_png() const;
    bool save(const std::string& filepath) const;     // the extension says the format

private:
    QImage _image;
};
