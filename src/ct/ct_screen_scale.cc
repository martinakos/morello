/*
 * ct_screen_scale.cc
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


#include "ct_screen_scale.h"
#include <QGuiApplication>
#include <QScreen>
#include <QWidget>
#include <algorithm>
#if !defined(_WIN32) && !defined(__APPLE__)
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <map>
#endif

#if !defined(_WIN32) && !defined(__APPLE__)
// Empty when the desktop is not GNOME
static std::vector<CtScreenScale::Monitor> monitors_of_gnome()
{
    QDBusMessage call = QDBusMessage::createMethodCall("org.gnome.Mutter.DisplayConfig", "/org/gnome/Mutter/DisplayConfig",
                                                       "org.gnome.Mutter.DisplayConfig", "GetCurrentState");
    call.setAutoStartService(false);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 1000/*ms*/);
    if (reply.type() != QDBusMessage::ReplyMessage or reply.signature() != "ua((ssss)a(siiddada{sv})a{sv})a(iiduba(ssss)a{sv})a{sv}") return {};
    const QVariantList values = reply.arguments();

    std::map<QString, QSize> pixels; // by the name of the connector
    const auto monitors = values.at(1).value<QDBusArgument>();
    for (monitors.beginArray(); not monitors.atEnd();) {
        QString connector, vendor, product, serial;
        monitors.beginStructure();
        monitors.beginStructure();
        monitors >> connector >> vendor >> product >> serial;
        monitors.endStructure();
        for (monitors.beginArray(); not monitors.atEnd();) {
            QString id;
            int width{0}, height{0};
            double refresh{0.}, preferredScale{0.};
            QList<double> scales;
            QVariantMap properties;
            monitors.beginStructure();
            monitors >> id >> width >> height >> refresh >> preferredScale >> scales >> properties;
            monitors.endStructure();
            if (properties.value("is-current").toBool()) pixels[connector] = QSize{width, height};
        }
        monitors.endArray();
        QVariantMap properties;
        monitors >> properties;
        monitors.endStructure();
    }
    monitors.endArray();

    QVariantMap desktop;
    values.at(3).value<QDBusArgument>() >> desktop;
    // 2: the layout is in pixels of the hardware, and a screen is captured as it is
    const bool layoutInPixels = desktop.value("layout-mode").toUInt() == 2u;

    std::vector<CtScreenScale::Monitor> result;
    const auto logical = values.at(2).value<QDBusArgument>();
    for (logical.beginArray(); not logical.atEnd();) {
        int x{0}, y{0};
        double scale{1.};
        uint transform{0};
        bool primary{false};
        QVariantMap properties;
        logical.beginStructure();
        logical >> x >> y >> scale >> transform >> primary;
        for (logical.beginArray(); not logical.atEnd();) {
            QString connector, vendor, product, serial;
            logical.beginStructure();
            logical >> connector >> vendor >> product >> serial;
            logical.endStructure();
            const auto it = pixels.find(connector);
            if (it != pixels.end()) result.push_back({connector, it->second, layoutInPixels ? 1. : scale});
        }
        logical.endArray();
        logical >> properties;
        logical.endStructure();
    }
    logical.endArray();
    return result;
}
#endif

double CtScreenScale::of_captures_through_x11(const std::vector<Monitor>& monitors, const QString& screenName, const QSize& x11Pixels, const double qtScale)
{
    double captureScale{0.};
    for (const Monitor& monitor : monitors) captureScale = std::max(captureScale, monitor.scale);
    for (const Monitor& monitor : monitors) {
        if (monitor.name != screenName) continue;
        // width and height together: they are the other way round when the screen is turned
        const double hardware = monitor.pixels.width() + monitor.pixels.height();
        const double x11 = x11Pixels.width() + x11Pixels.height();
        if (hardware <= 0. or x11 <= 0. or monitor.scale <= 0.) break;
        const double x11Scale = x11 * monitor.scale / hardware; // X11 pixels for each unit of the layout
        return captureScale * qtScale / x11Scale;
    }
    return qtScale;
}

double CtScreenScale::of_captures(const QWidget& widget)
{
    const double qtScale = widget.devicePixelRatioF();
#if !defined(_WIN32) && !defined(__APPLE__)
    const QScreen* const pScreen = widget.screen();
    if (pScreen and QGuiApplication::platformName() == "xcb" and not qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        const QSize x11Pixels = (QSizeF{pScreen->size()} * pScreen->devicePixelRatio()).toSize();
        return of_captures_through_x11(monitors_of_gnome(), pScreen->name(), x11Pixels, qtScale);
    }
#endif
    return qtScale;
}
