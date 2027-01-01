/*
 * tests_decimals.h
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

#include "ct_drawing_types.h"
#include "gtest/gtest.h"
#include <QProcess>
#include <QTemporaryDir>
#include <clocale>
#include <string>

namespace UT {

inline void set_decimal_point() { std::setlocale(LC_NUMERIC, "C"); }

// The numbers of C and C++ have a comma from now on. False when the computer has no such language
inline bool set_decimal_comma()
{
    const auto f_is_set = []() { return ',' == *std::localeconv()->decimal_point; };
    for (const char* name : {"de_DE.UTF-8", "fr_FR.UTF-8", "es_ES.UTF-8", "it_IT.UTF-8", "pl_PL.UTF-8"}) {
        if (std::setlocale(LC_NUMERIC, name) and f_is_set()) return true;
    }
#ifdef __GLIBC__
    // made for the test
    static const QTemporaryDir dir;
    const QString path = dir.filePath("de_DE.UTF-8");
    (void)QProcess::execute("localedef", {"--quiet", "-i", "de_DE", "-f", "UTF-8", path});
    qputenv("LOCPATH", dir.path().toUtf8());
    const bool isSet = std::setlocale(LC_NUMERIC, "de_DE.UTF-8") and f_is_set();
    qunsetenv("LOCPATH");
    if (isSet) return true;
#endif
    set_decimal_point();
    return false;
}

inline void expect_same_drawing(const CtDrawingCanvas& a, const CtDrawingCanvas& b)
{
    EXPECT_DOUBLE_EQ(a.x, b.x);
    EXPECT_DOUBLE_EQ(a.y, b.y);
    EXPECT_DOUBLE_EQ(a.width, b.width);
    EXPECT_DOUBLE_EQ(a.height, b.height);
    EXPECT_DOUBLE_EQ(a.cornerRadius, b.cornerRadius);
    EXPECT_DOUBLE_EQ(a.bgOpacity, b.bgOpacity);
    ASSERT_EQ(a.strokes.size(), b.strokes.size());
    for (size_t i = 0; i < a.strokes.size(); ++i) {
        const CtDrawingStroke &s = a.strokes[i], &t = b.strokes[i];
        ASSERT_EQ(s.points.size(), t.points.size());
        for (size_t p = 0; p < s.points.size(); ++p) {
            EXPECT_DOUBLE_EQ(s.points[p].x, t.points[p].x);
            EXPECT_DOUBLE_EQ(s.points[p].y, t.points[p].y);
        }
        EXPECT_DOUBLE_EQ(s.lineWidth, t.lineWidth);
        EXPECT_DOUBLE_EQ(s.opacity, t.opacity);
        EXPECT_DOUBLE_EQ(s.rotation, t.rotation);
        EXPECT_DOUBLE_EQ(s.fontSize, t.fontSize);
        EXPECT_DOUBLE_EQ(s.fontTransform.a, t.fontTransform.a);
        EXPECT_DOUBLE_EQ(s.fontTransform.b, t.fontTransform.b);
        EXPECT_EQ(s.textContent, t.textContent);
    }
}

// Every number of it has decimals
inline CtDrawingCanvas drawing_with_decimals()
{
    CtDrawingCanvas canvas;
    canvas.x = 10.5; canvas.y = 20.25; canvas.width = 300.75; canvas.height = 200.125;
    canvas.cornerRadius = 7.5;
    canvas.bgOpacity = 0.25;
    CtDrawingStroke stroke;
    stroke.points = {{12.5, 30.25}, {13.75, -31.5}};
    stroke.lineWidth = 2.5;
    stroke.opacity = 0.75;
    stroke.rotation = 1.25;
    CtDrawingStroke text = stroke;
    text.type = CtDrawingElementType::Text;
    text.textContent = "1,5";
    text.fontSize = 14.5;
    text.fontTransform.a = 0.5;
    text.fontTransform.b = 0.25;
    canvas.strokes = {stroke, text};
    return canvas;
}

} // namespace UT
