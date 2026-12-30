/*
 * ct_screen_scale.h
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

#include <QSize>
#include <QString>
#include <vector>

class QWidget;

namespace CtScreenScale {

// A screen as GNOME on Wayland has it
struct Monitor {
    QString name;
    QSize   pixels;     // of the hardware
    double  scale{1.0}; // hardware pixels for each unit of the layout of the desktop
};

// Pixels of a screen capture for each unit of the size of a widget: a capture of N pixels has to be shown N / scale
// wide to be as big as it was on the screen
double of_captures(const QWidget& widget);

// The same for a program that GNOME shows through X11. There a screen has other pixels than the hardware, and GNOME
// resizes the window: for a scale of 1.33 the program draws at 2. Captures have the pixels of the hardware, at the
// biggest scale of all screens. qtScale is returned when the screen is not among the monitors
double of_captures_through_x11(const std::vector<Monitor>& monitors, const QString& screenName, const QSize& x11Pixels, const double qtScale);

} // namespace CtScreenScale
