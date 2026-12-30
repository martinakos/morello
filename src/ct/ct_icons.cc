/*
 * ct_icons.cc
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


#include "ct_icons.h"
#include "ct_style.h"
#include "ct_string.h"
#include <QFile>
#include <QIconEngine>
#include <QMimeDatabase>
#include <QPainter>
#include <QSvgRenderer>
#include <algorithm>
#include <map>
#include <vector>

static bool s_isDark{false};
static std::map<std::string, QIcon> s_icons;

static QString icon_path(const std::string& name, const bool isDark)
{
    const QString file = QString::fromStdString(name) + ".svg";
    const QString forDark = ":/icons/Breeze_Dark_icons/" + file;
    return isDark and QFile::exists(forDark) ? forDark : ":/icons/" + file;
}

static QByteArray read_svg(const QString& path)
{
    QFile file{path};
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

void CtIcons::set_dark(const bool isDark)
{
    s_icons.clear(); // the colours of the theme may be others
    s_isDark = isDark;
}

static QString line_icon_path(const std::string& command, const std::string& image)
{
    for (const std::string& name : {command, image}) {
        const QString path = ":/icons/Strip/" + QString::fromStdString(name) + ".svg";
        if (not name.empty() and QFile::exists(path)) return path;
    }
    return {};
}

bool CtIcons::has_line_icon(const std::string& command, const std::string& image)
{
    return not line_icon_path(command, image).isEmpty();
}

namespace {

// Draws the lines at the size that is asked for, and with the colour of the state
class LineIconEngine : public QIconEngine
{
public:
    LineIconEngine(QByteArray svg, const QColor& colour, const QColor& checkedColour, const QColor& disabledColour)
     : _svg{std::move(svg)}, _colour{colour}, _checkedColour{checkedColour}, _disabledColour{disabledColour} {}
    QIconEngine* clone() const override { return new LineIconEngine{_svg, _colour, _checkedColour, _disabledColour}; }
    void paint(QPainter* pPainter, const QRect& rect, const QIcon::Mode mode, const QIcon::State state) override {
        const qreal ratio = pPainter->device()->devicePixelRatioF();
        QPixmap picture = pixmap((QSizeF{rect.size()} * ratio).toSize(), mode, state);
        picture.setDevicePixelRatio(ratio);
        pPainter->drawPixmap(rect.topLeft(), picture);
    }
    QPixmap pixmap(const QSize& size, const QIcon::Mode mode, const QIcon::State state) override {
        if (size.isEmpty()) return {};
        const int place = QIcon::Disabled == mode ? 2 : QIcon::On == state ? 1 : 0;
        for (const Picture& picture : _pictures) {
            if (picture.place == place and picture.pixmap.size() == size) return picture.pixmap;
        }
        const QColor& colour = 2 == place ? _disabledColour : 1 == place ? _checkedColour : _colour;
        QSvgRenderer renderer{QByteArray{_svg}.replace("currentColor", colour.name().toLatin1())};
        QPixmap picture{size};
        picture.fill(Qt::transparent);
        QPainter painter{&picture};
        const int side = std::min(size.width(), size.height());
        renderer.render(&painter, QRectF{(size.width() - side) / 2.0, (size.height() - side) / 2.0, qreal(side), qreal(side)});
        painter.end();
        _pictures.push_back({place, picture});
        return picture;
    }
private:
    struct Picture { int place; QPixmap pixmap; };
    const QByteArray     _svg;
    const QColor         _colour, _checkedColour, _disabledColour;
    std::vector<Picture> _pictures;
};

} // namespace

static QIcon coloured_icon(const QByteArray& svg, const QColor& colour, const QColor& checkedColour, const QColor& disabledColour)
{
    return QIcon{new LineIconEngine{svg, colour, checkedColour, disabledColour}};
}

QIcon CtIcons::line_icon(const std::string& command, const std::string& image, const QColor& colour, const QColor& checkedColour, const QColor& disabledColour)
{
    const QByteArray svg = read_svg(line_icon_path(command, image));
    return svg.isEmpty() ? QIcon{} : coloured_icon(svg, colour, checkedColour, disabledColour);
}

QIcon CtIcons::command_icon(const std::string& image, const std::string& command/*= ""*/)
{
    if ("ct_shield" == image) return icon(image);
    const std::string key = "/" + command + "/" + image;
    const auto it = s_icons.find(key);
    if (it != s_icons.end()) return it->second;
    const CtStyleColours& colours = CtStyleColours::get(s_isDark);
    const bool isBin = "ct_edit_delete" == image;
    const QColor colour = not isBin ? colours.text : s_isDark ? QColor{0xfff2777a} : QColor{0xffc01c28};
    // as a disabled text is
    const QColor disabled = QColor::fromRgbF((colours.text.redF() + colours.strip.redF()) / 2, (colours.text.greenF() + colours.strip.greenF()) / 2,
                                             (colours.text.blueF() + colours.strip.blueF()) / 2);
    const QIcon lines = line_icon(command, image, colour, colour, disabled);
    return s_icons[key] = lines.isNull() ? icon(image) : lines;
}

QPixmap CtIcons::command_pixmap(const std::string& image, const int size, const qreal devicePixelRatio/*= 1.0*/)
{
    return command_icon(image).pixmap(QSize{size, size}, devicePixelRatio);
}

bool CtIcons::exists(const std::string& name)
{
    return QFile::exists(icon_path(name, s_isDark));
}

std::string CtIcons::export_svg(const std::string& name)
{
    return read_svg(icon_path(name, false/*isDark*/)).toStdString();
}

CtPixbufPtr CtIcons::export_pixbuf(const std::string& name, const int size)
{
    return CtPixbuf::create(QIcon{icon_path(name, false/*isDark*/)}.pixmap(QSize{size, size}, 1.0).toImage());
}

QIcon CtIcons::icon(const std::string& name)
{
    const auto it = s_icons.find(name);
    if (it != s_icons.end()) return it->second;
    const QString path = icon_path(name, s_isDark);
    if (s_isDark) {
        // the ones without a colour of their own would be black. The red and the orange ones have it
        if (const QByteArray svg = read_svg(path);
            svg.contains("currentColor") and not svg.contains("ColorScheme-NegativeText") and not svg.contains("ColorScheme-NeutralText")) {
            const CtStyleColours& colours = CtStyleColours::get(true/*isDark*/);
            return s_icons[name] = coloured_icon(svg, colours.text, colours.text, colours.quiet);
        }
    }
    return s_icons[name] = QFile::exists(path) ? QIcon{path} : QIcon{};
}

QPixmap CtIcons::pixmap(const std::string& name, const int size, const qreal devicePixelRatio/*= 1.0*/)
{
    return icon(name).pixmap(QSize{size, size}, devicePixelRatio);
}

CtPixbufPtr CtIcons::pixbuf(const std::string& name, const int size)
{
    return CtPixbuf::create(pixmap(name, size).toImage());
}

QIcon CtIcons::file_icon(const std::string& filename)
{
    const QMimeType type = QMimeDatabase{}.mimeTypeForFile(CtString{filename}, QMimeDatabase::MatchExtension);
    if (not type.isDefault()) {
        for (const QString& name : {type.iconName(), type.genericIconName()}) {
            const QIcon icon = QIcon::fromTheme(name);
            if (not icon.isNull()) return icon;
        }
    }
    return CtIcons::icon("ct_file_icon");
}
