/*
 * ct_style.h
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

#include <QColor>
#include <QHash>
#include <QFont>
#include <QProxyStyle>
#include <optional>

class QAbstractScrollArea;
class CtConfig;
class QApplication;
class QScrollBar;
class QVariantAnimation;

// Shows a scroll bar while the mouse moves over what it scrolls, or while that is scrolled
class CtScrollBarFader : public QObject
{
    Q_OBJECT
public:
    CtScrollBarFader(QScrollBar* pBar, QAbstractScrollArea* pArea);
    // From 0, hidden, to 1
    qreal get_opacity() const { return _opacity; }

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;
    void timerEvent(QTimerEvent* pEvent) override;

private:
    void _show();
    void _fade_to(qreal opacity);

    QScrollBar* const  _pBar;
    QVariantAnimation* _pAnimation;
    qreal              _opacity{0.};
    int                _timerId{0};
};

// The colours of the program, in the light theme and in the dark one
struct CtStyleColours
{
    QColor page, side, strip, tabs, line, text, quiet, accent, onAccent, selection, hover, field, fieldLine;

    static const CtStyleColours& get(bool isDark);
    static const CtStyleColours& get(const QPalette& palette);
    // With the ones that the user has changed in the configuration
    static void read(const CtConfig& config);
};

// True for a button that is filled with the accent, as the one of a dialog that Enter presses, in a window where Enter does
// something else. False for one that Enter presses and that is plain
constexpr const char* MAIN_BUTTON_PROPERTY{"ct_main_button"};

// The look of the GTK programs: how the buttons, the fields, the menus, the scroll bars... are drawn
class CtStyle : public QProxyStyle
{
    Q_OBJECT
public:
    CtStyle();

    // For all the program, with the font of the desktop
    static void apply(QApplication& app);
    // For all the windows that are open too
    static void set_theme(const CtConfig& config);
    // Whether the desktop prefers dark programs
    static bool is_desktop_dark();

    using QProxyStyle::polish;
    using QProxyStyle::unpolish;
    void polish(QPalette& palette) override;
    void polish(QWidget* pWidget) override;
    void unpolish(QWidget* pWidget) override;

    void drawPrimitive(PrimitiveElement element, const QStyleOption* pOption, QPainter* pPainter, const QWidget* pWidget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption* pOption, QPainter* pPainter, const QWidget* pWidget = nullptr) const override;
    void drawComplexControl(ComplexControl control, const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget = nullptr) const override;
    QRect subElementRect(SubElement element, const QStyleOption* pOption, const QWidget* pWidget = nullptr) const override;
    QRect subControlRect(ComplexControl control, const QStyleOptionComplex* pOption, SubControl subControl, const QWidget* pWidget = nullptr) const override;
    QSize sizeFromContents(ContentsType type, const QStyleOption* pOption, const QSize& contentsSize, const QWidget* pWidget = nullptr) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption* pOption = nullptr, const QWidget* pWidget = nullptr) const override;
    int styleHint(StyleHint hint, const QStyleOption* pOption = nullptr, const QWidget* pWidget = nullptr, QStyleHintReturn* pReturn = nullptr) const override;
    QPixmap generatedIconPixmap(QIcon::Mode mode, const QPixmap& pixmap, const QStyleOption* pOption) const override;
    QIcon standardIcon(StandardPixmap standardIcon, const QStyleOption* pOption = nullptr, const QWidget* pWidget = nullptr) const override;
    QPixmap standardPixmap(StandardPixmap standardPixmap, const QStyleOption* pOption = nullptr, const QWidget* pWidget = nullptr) const override;

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    void _draw_menu_item(const QStyleOption* pOption, QPainter* pPainter, const QWidget* pWidget) const;
    void _draw_scroll_bar(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const;
    void _draw_spin_box(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const;
    void _draw_combo_box(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const;
    void _draw_group_box(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const;

    QHash<const QObject*, CtScrollBarFader*> _faders;
    std::optional<QFont> _font; // the one of the desktop
    std::optional<bool> _isDark; // the theme
    bool   _roundMenus{false}; // only where the corners of a window can be transparent
    bool   _altIsDown{false};  // the letters to press are underlined
};
