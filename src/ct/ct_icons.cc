/*
 * ct_icons.cc
 *
 * Copyright 2026
 * martinakos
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
#include "ct_string.h"
#include <QFile>
#include <QMimeDatabase>
#include <map>

static QString s_folder;
static std::map<std::string, QIcon> s_icons;

static QString icon_path(const std::string& name)
{
    const QString file = QString::fromStdString(name) + ".svg";
    if (not s_folder.isEmpty() and QFile::exists(s_folder + file)) return s_folder + file;
    return ":/icons/" + file;
}

void CtIcons::set_icon_set(const std::string& iconSet)
{
    const QString folder = iconSet == "light" ? ":/icons/Breeze_Light_icons/" : iconSet == "dark" ? ":/icons/Breeze_Dark_icons/" : "";
    if (folder == s_folder) return;
    s_folder = folder;
    s_icons.clear();
}

bool CtIcons::exists(const std::string& name)
{
    return QFile::exists(icon_path(name));
}

std::string CtIcons::svg(const std::string& name)
{
    QFile file{icon_path(name)};
    return file.open(QIODevice::ReadOnly) ? file.readAll().toStdString() : std::string{};
}

QIcon CtIcons::icon(const std::string& name)
{
    const auto it = s_icons.find(name);
    if (it != s_icons.end()) return it->second;
    const QString path = icon_path(name);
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
