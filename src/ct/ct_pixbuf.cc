/*
 * ct_pixbuf.cc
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


#include "ct_pixbuf.h"
#include "ct_string.h"
#include <QBuffer>
#include <QImageReader>
#include <QTransform>

// For everything in the program that reads a picture. Qt itself stops at 256 MB, about 67 megapixels
[[maybe_unused]] static const bool s_isLimitSet = []() {
    QImageReader::setAllocationLimit(CtPixbuf::MAX_MEGABYTES);
    return true;
}();

/*static*/CtPixbufPtr CtPixbuf::create(const QImage& image)
{
    return image.isNull() ? CtPixbufPtr{} : std::make_shared<CtPixbuf>(image);
}

/*static*/CtPixbufPtr CtPixbuf::create(const int width, const int height, const bool has_alpha/*= false*/)
{
    QImage image{width, height, has_alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32};
    image.fill(has_alpha ? Qt::transparent : Qt::black);
    return create(image);
}

static CtPixbufPtr read_image(QImageReader& reader, const QSize& size)
{
    reader.setAutoTransform(true);          // photographs that say how the camera was held
    reader.setDecideFormatFromContent(true);
    if (size.isValid()) reader.setScaledSize(size);
    return CtPixbuf::create(reader.read());
}

/*static*/CtPixbufPtr CtPixbuf::create_from_data(const std::string& data)
{
    QByteArray bytes = QByteArray::fromRawData(data.data(), static_cast<qsizetype>(data.size()));
    QBuffer buffer{&bytes};
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader{&buffer};
    return read_image(reader, {});
}

/*static*/CtPixbufPtr CtPixbuf::create_from_file(const std::string& filepath)
{
    QImageReader reader{CtString{filepath}};
    return read_image(reader, {});
}

/*static*/QImage CtPixbuf::scaled(const QImage& image, const QSize& size)
{
    // Older Qt versions lose the colours of a picture with a colour table when they make it much smaller
    const QImage::Format format = image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32;
    return (image.colorCount() > 0 ? image.convertToFormat(format) : image).scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

CtPixbufPtr CtPixbuf::scale_simple(const int width, const int height) const
{
    return create(scaled(_image, {std::max(1, width), std::max(1, height)}));
}

CtPixbufPtr CtPixbuf::rotate_simple(const bool clockwise) const
{
    return create(_image.transformed(QTransform{}.rotate(clockwise ? 90 : -90)));
}

CtPixbufPtr CtPixbuf::flip(const bool horizontal) const
{
    return create(_image.transformed(QTransform::fromScale(horizontal ? -1 : 1, horizontal ? 1 : -1)));
}

std::string CtPixbuf::to_png() const
{
    QByteArray bytes;
    QBuffer buffer{&bytes};
    buffer.open(QIODevice::WriteOnly);
    _image.save(&buffer, "PNG");
    return bytes.toStdString();
}

bool CtPixbuf::save(const std::string& filepath) const
{
    return _image.save(CtString{filepath});
}
