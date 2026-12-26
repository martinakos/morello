/*
 * ct_drawing_types.h
 *
 * Copyright 2009-2026
 * Giuseppe Penone <giuspen@gmail.com>
 * Evgenii Gurianov <https://github.com/txe>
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

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

enum class CtDrawingElementType {
    Freehand,
    Line,
    Rectangle,
    Ellipse,
    Text,
    Polyline,
    Triangle,
    Diamond,
    RoundedRectangle,
    BezierCurve,
    Arrow,
    DoubleArrow
};

enum class CtDrawingLineStyle {
    Solid,
    Dashed,
    Dotted,
    DashDot
};

enum class CtDrawingArrowHead { None, Start, End, Both };
enum class CtDrawingArrowStyle { Solid, Open };

enum class CtDrawingTool {
    Pencil,
    Line,
    Shape,
    Text,
    Rubber,
    Move,
    Rotate,
    Select,
    Scale
};

struct CtDrawingPoint {
    double x;
    double y;
    bool operator==(const CtDrawingPoint& o) const { return x == o.x && y == o.y; }
    bool operator!=(const CtDrawingPoint& o) const { return !(*this == o); }
};

struct CtFontTransform {
    double a{1.0}, b{0.0}, c{0.0}, d{1.0};
    bool isIdentity() const {
        return std::abs(a-1.0)<1e-6 && std::abs(b)<1e-6 && std::abs(c)<1e-6 && std::abs(d-1.0)<1e-6;
    }
    bool operator==(const CtFontTransform& o) const { return a==o.a && b==o.b && c==o.c && d==o.d; }
    bool operator!=(const CtFontTransform& o) const { return !(*this == o); }
};

struct CtDrawingStroke {
    std::vector<CtDrawingPoint> points;
    std::string color{"#000000"};
    std::string fillColor{"#ffffff"};
    double lineWidth{2.0};
    double opacity{1.0};
    CtDrawingElementType type{CtDrawingElementType::Freehand};
    CtDrawingLineStyle lineStyle{CtDrawingLineStyle::Solid};
    bool filled{false};
    std::string textContent;
    std::string fontFamily{"Sans"};
    double fontSize{14.0};
    CtFontTransform fontTransform;
    double rotation{0.0};
    CtDrawingArrowHead arrowHead{CtDrawingArrowHead::None};
    CtDrawingArrowStyle arrowStyle{CtDrawingArrowStyle::Solid};
};

struct CtDrawingCanvas {
    double x{0.0};
    double y{0.0};
    double width{300.0};
    double height{250.0};
    double cornerRadius{8.0};
    std::string name;
    std::string bgColor{"#ffffff"};
    double bgOpacity{0.15};
    bool showBorderWhenInactive{false};
    int64_t tsCreation{0};
    int64_t tsLastSave{0};
    std::vector<CtDrawingStroke> strokes;
};
