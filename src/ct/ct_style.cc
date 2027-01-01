/*
 * ct_style.cc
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

#include "ct_style.h"
#include "ct_config.h"
#include "ct_dialog_widgets.h"
#include "ct_icons.h"
#include "ct_text_buffer.h"
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QStyleHints>
#include <QStyleOption>
#include <QTimerEvent>
#include <QToolButton>
#include <QVariantAnimation>
#include <algorithm>
#include <cmath>
#if !defined(_WIN32) && !defined(__APPLE__)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#endif

namespace {

// ---- sizes, the ones of the GTK theme of Ubuntu
constexpr int CONTROL_HEIGHT{34};     // buttons and fields
constexpr int SPIN_BUTTON_WIDTH{35};
constexpr int INDICATOR_SIZE{16};     // check boxes
constexpr int INDICATOR_GAP{4};       // before and after them
constexpr int CHECK_HEIGHT{22};
constexpr int SCROLL_BAR_WIDTH{16};
constexpr int SCROLL_SLIDER_MIN{40};
constexpr int MENU_ITEM_HEIGHT{26};
constexpr int MENU_ICON_COLUMN{32};
constexpr int TAB_HEIGHT{37};
constexpr int GROUP_TITLE_HEIGHT{22};
constexpr int FRAME_BUTTONS_WIDTH{115};
constexpr qreal RADIUS{5.5};

// ---- colours. They come from the ones of the program, so that a dark desktop has dark controls

QColor mix(const QColor& a, const QColor& b, const qreal part)
{
    return QColor::fromRgbF(static_cast<float>(a.redF() + (b.redF() - a.redF()) * part),
                            static_cast<float>(a.greenF() + (b.greenF() - a.greenF()) * part),
                            static_cast<float>(a.blueF() + (b.blueF() - a.blueF()) * part));
}
bool is_dark(const QPalette& palette) { return palette.color(QPalette::Window).lightness() < 128; }
QColor border_colour(const QStyleOption* pOption)
{
    const QColor border = pOption->palette.color(QPalette::Mid);
    return pOption->state & QStyle::State_Enabled ? border : mix(border, pOption->palette.color(QPalette::Window), 0.3);
}
QColor line_colour(const QStyleOption* pOption) { return pOption->palette.color(QPalette::Midlight); }
QColor accent_colour(const QStyleOption* pOption)
{
    // a view may have other colours for its selection
    const QPalette palette = QApplication::palette();
    const QColor accent = palette.color(QPalette::Active, QPalette::Highlight);
    return pOption->state & QStyle::State_Enabled ? accent : mix(palette.color(QPalette::Window), accent, 0.4);
}
QColor button_colour(const QStyleOption* pOption)
{
    const QPalette& palette = pOption->palette;
    if (not (pOption->state & QStyle::State_Enabled)) return palette.color(QPalette::Window);
    const QColor base = palette.color(QPalette::Button);
    const QColor text = palette.color(QPalette::ButtonText);
    if (pOption->state & (QStyle::State_Sunken | QStyle::State_On)) return mix(base, text, 0.18);
    return pOption->state & QStyle::State_MouseOver ? mix(base, text, 0.05) : base;
}

// Close, Cancel, No, Discard: plain, also when the Enter key presses them
bool is_way_out(const QWidget* pWidget)
{
    const auto pButton = qobject_cast<const QAbstractButton*>(pWidget);
    const auto pBox = pButton ? qobject_cast<const QDialogButtonBox*>(pButton->parentWidget()) : nullptr;
    if (not pBox) return false;
    const QDialogButtonBox::ButtonRole role = pBox->buttonRole(const_cast<QAbstractButton*>(pButton));
    return QDialogButtonBox::RejectRole == role or QDialogButtonBox::NoRole == role or QDialogButtonBox::DestructiveRole == role;
}

// The button that does what the window is for
bool is_main_button(const QStyleOption* pOption, const QWidget* pWidget)
{
    const auto pButton = qstyleoption_cast<const QStyleOptionButton*>(pOption);
    if (not pButton or not (pOption->state & QStyle::State_Enabled) or pButton->features & QStyleOptionButton::Flat) return false;
    if (const QVariant isMain = pWidget ? pWidget->property(MAIN_BUTTON_PROPERTY) : QVariant{}; isMain.isValid()) return isMain.toBool();
    return pButton->features & QStyleOptionButton::DefaultButton and not is_way_out(pWidget);
}

// A line of one pixel around
void draw_box(QPainter* pPainter, const QRect& rect, const QColor& fill, const QColor& border, const qreal radius = RADIUS)
{
    pPainter->save();
    pPainter->setRenderHint(QPainter::Antialiasing);
    pPainter->setPen(QPen{border, 1.0});
    pPainter->setBrush(fill.isValid() ? QBrush{fill} : QBrush{Qt::NoBrush});
    pPainter->drawRoundedRect(QRectF{rect}.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    pPainter->restore();
}

void draw_lines(QPainter* pPainter, const QList<QPointF>& points, const QColor& color, const qreal width)
{
    pPainter->save();
    pPainter->setRenderHint(QPainter::Antialiasing);
    pPainter->setPen(QPen{color, width, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin});
    pPainter->drawPolyline(QPolygonF{points});
    pPainter->restore();
}

// In a square of INDICATOR_SIZE
void draw_tick(QPainter* pPainter, const QPointF& origin, const QColor& color)
{
    draw_lines(pPainter, {origin + QPointF{4, 8.2}, origin + QPointF{7, 11}, origin + QPointF{12.2, 5}}, color, 1.6);
}

// An arrow without a tail, in the middle of the rectangle
void draw_arrow(QPainter* pPainter, const QRect& rect, const Qt::ArrowType type, const QColor& color, const qreal half = 4.5)
{
    const QPointF c = QRectF{rect}.center();
    const qreal d = half / 2;
    switch (type) {
        case Qt::DownArrow:  draw_lines(pPainter, {c + QPointF{-half, -d}, c + QPointF{0, d}, c + QPointF{half, -d}}, color, 1.3); break;
        case Qt::UpArrow:    draw_lines(pPainter, {c + QPointF{-half, d}, c + QPointF{0, -d}, c + QPointF{half, d}}, color, 1.3); break;
        case Qt::LeftArrow:  draw_lines(pPainter, {c + QPointF{d, -half}, c + QPointF{-d, 0}, c + QPointF{d, half}}, color, 1.3); break;
        case Qt::RightArrow: draw_lines(pPainter, {c + QPointF{-d, -half}, c + QPointF{d, 0}, c + QPointF{-d, half}}, color, 1.3); break;
        default: break;
    }
}

QFont bold(QFont font)
{
    font.setBold(true);
    return font;
}

bool is_in_view(const QWidget* pWidget)
{
    return pWidget and pWidget->parentWidget() and qobject_cast<const QAbstractItemView*>(pWidget->parentWidget()->parentWidget());
}

#if !defined(_WIN32) && !defined(__APPLE__)
// A setting of the desktop. Not valid when the desktop does not tell
QVariant desktop_setting(const QString& space, const QString& key)
{
    QDBusMessage call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                                       "org.freedesktop.portal.Settings", "Read");
    call.setAutoStartService(false);
    call << space << key;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 500/*ms*/);
    if (reply.type() != QDBusMessage::ReplyMessage or reply.arguments().isEmpty()) return {};
    QVariant value = reply.arguments().front();
    while (value.metaType() == QMetaType::fromType<QDBusVariant>()) value = value.value<QDBusVariant>().variant();
    return value;
}
#endif

// The pictures of the messages: a sign inside a circle, or inside a triangle
QPixmap message_picture(const QStyle::StandardPixmap picture, const QColor& color)
{
    constexpr int size{48}, scale{3};
    QPixmap pixmap{size * scale, size * scale};
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen{color, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
    if (QStyle::SP_MessageBoxWarning == picture) {
        painter.drawPolygon(QPolygonF{{QPointF{24, 4}, QPointF{45, 44}, QPointF{3, 44}}});
        painter.drawLine(QPointF{24, 17}, QPointF{24, 30});
        painter.drawPoint(QPointF{24, 37});
        return pixmap;
    }
    painter.drawEllipse(QRectF{2, 2, 44, 44});
    if (QStyle::SP_MessageBoxCritical == picture) {
        painter.drawLine(QPointF{15, 15}, QPointF{33, 33});
        painter.drawLine(QPointF{33, 15}, QPointF{15, 33});
    }
    else if (QStyle::SP_MessageBoxInformation == picture) {
        painter.setPen(QPen{color, 5.0, Qt::SolidLine, Qt::FlatCap});
        painter.drawLine(QPointF{24, 20}, QPointF{24, 36});
        painter.drawLine(QPointF{24, 11.5}, QPointF{24, 16.5});
    }
    else {
        QPainterPath path{QPointF{17.5, 18.5}};
        path.cubicTo(QPointF{17.5, 8}, QPointF{31, 9}, QPointF{31, 18});
        path.cubicTo(QPointF{31, 24}, QPointF{24, 23.5}, QPointF{24, 30});
        painter.drawPath(path);
        painter.drawPoint(QPointF{24, 37});
    }
    return pixmap;
}

} // namespace

// ---- CtScrollBarFader

CtScrollBarFader::CtScrollBarFader(QScrollBar* pBar, QAbstractScrollArea* pArea)
 : QObject{pBar}
 , _pBar{pBar}
 , _pAnimation{new QVariantAnimation{this}}
{
    pBar->installEventFilter(this);
    pArea->viewport()->setAttribute(Qt::WA_Hover);
    pArea->viewport()->installEventFilter(this);
    connect(pBar, &QScrollBar::valueChanged, this, [this]() { _show(); });
    connect(_pAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        _opacity = value.toReal();
        _pBar->update();
    });
}

bool CtScrollBarFader::eventFilter(QObject*, QEvent* pEvent)
{
    switch (pEvent->type()) {
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::MouseMove:
        case QEvent::Wheel: _show(); break;
        default: break;
    }
    return false;
}

void CtScrollBarFader::_show()
{
    if (_pBar->isVisible()) _fade_to(1.);
    if (0 != _timerId) killTimer(_timerId);
    _timerId = startTimer(1000);
}

void CtScrollBarFader::_fade_to(const qreal opacity)
{
    if (qFuzzyCompare(1. + _pAnimation->endValue().toReal(), 1. + opacity)) return;
    _pAnimation->stop();
    _pAnimation->setStartValue(_opacity);
    _pAnimation->setEndValue(opacity);
    _pAnimation->setDuration(opacity > 0. ? 100 : 300);
    _pAnimation->start();
}

void CtScrollBarFader::timerEvent(QTimerEvent* pEvent)
{
    if (pEvent->timerId() != _timerId) return;
    if (_pBar->isSliderDown() or _pBar->underMouse()) return;
    killTimer(_timerId);
    _timerId = 0;
    _fade_to(0.);
}

// ---- CtStyleColours

static CtStyleColours colours_of(const CtConfig& config, const bool isDark)
{
    const auto f_get = [&](const CtThemeColour colour) { return to_qcolor(config.get_colour(colour, isDark)); };
    return {.page = f_get(CtThemeColour::PageBackground), .side = f_get(CtThemeColour::PanelBackground), .strip = f_get(CtThemeColour::WindowBackground),
            .tabs = f_get(CtThemeColour::TabsBackground), .line = f_get(CtThemeColour::Line), .text = f_get(CtThemeColour::Text),
            .quiet = f_get(CtThemeColour::QuietText), .accent = f_get(CtThemeColour::Accent), .onAccent = f_get(CtThemeColour::TextOnAccent),
            .selection = f_get(CtThemeColour::Selection), .hover = f_get(CtThemeColour::Hover), .field = f_get(CtThemeColour::FieldBackground),
            .fieldLine = f_get(CtThemeColour::FieldBorder)};
}

static std::array<CtStyleColours, 2>& style_colours()
{
    static std::array<CtStyleColours, 2> colours{colours_of(CtConfig::defaults(), false), colours_of(CtConfig::defaults(), true)};
    return colours;
}

const CtStyleColours& CtStyleColours::get(const bool isDark) { return style_colours()[isDark]; }

void CtStyleColours::read(const CtConfig& config)
{
    for (const bool isDark : {false, true}) style_colours()[isDark] = colours_of(config, isDark);
}

const CtStyleColours& CtStyleColours::get(const QPalette& palette) { return get(is_dark(palette)); }

// ---- CtStyle

CtStyle::CtStyle()
 : QProxyStyle{"Fusion"}
{
}

void CtStyle::apply(QApplication& app)
{
    auto pStyle = new CtStyle; // the program owns it
#if !defined(_WIN32) && !defined(__APPLE__)
    const QVariant fontName = desktop_setting("org.gnome.desktop.interface", "font-name");
    if (fontName.isValid()) {
        // such as "Ubuntu Sans 11", with the size in points
        const QString text = fontName.toString();
        bool isNumber{false};
        const double size = text.section(' ', -1).toDouble(&isNumber);
        QFont font{text.section(' ', 0, -2)};
        if (isNumber and size > 0. and not font.family().isEmpty()) {
            font.setPointSizeF(size);
            QApplication::setFont(font);
            pStyle->_font = font;
        }
    }
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':');
    pStyle->_roundMenus = QGuiApplication::platformName().startsWith("wayland") or desktops.contains("GNOME") or desktops.contains("KDE");
#endif
    app.setStyle(pStyle);
    app.installEventFilter(pStyle);
}

/*static*/bool CtStyle::is_desktop_dark()
{
#if !defined(_WIN32) && !defined(__APPLE__)
    const QVariant scheme = desktop_setting("org.freedesktop.appearance", "color-scheme");
    if (scheme.isValid()) return 1u == scheme.toUInt();
#endif
    return is_dark(QGuiApplication::palette());
}

/*static*/void CtStyle::set_theme(const CtConfig& config)
{
    CtStyleColours::read(config);
    auto pStyle = qobject_cast<CtStyle*>(QApplication::style());
    if (not pStyle) return;
    pStyle->_isDark = config.is_dark();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // for what the system draws: the title bars and the file dialogs
    QGuiApplication::styleHints()->setColorScheme(config.is_dark() ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
#endif
    QPalette palette = pStyle->standardPalette();
    pStyle->polish(palette);
    if (QApplication::palette() == palette) return;
    QApplication::setPalette(palette);
    // Before the program starts to wait for events, Qt does not tell the windows that are there
    for (QWidget* pWidget : QApplication::topLevelWidgets()) {
        QEvent event{QEvent::ApplicationPaletteChange};
        QCoreApplication::sendEvent(pWidget, &event);
    }
}

void CtStyle::polish(QPalette& palette)
{
    const CtStyleColours& colours = CtStyleColours::get(_isDark.value_or(is_dark(palette)));
    const QColor window = colours.strip;
    const QColor text = colours.text;
    const auto f_all = [&palette](const QPalette::ColorRole role, const QColor& color) {
        for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) palette.setColor(group, role, color);
    };
    f_all(QPalette::Window, window);
    f_all(QPalette::Base, colours.field);
    f_all(QPalette::AlternateBase, mix(colours.field, text, 0.03));
    f_all(QPalette::Button, colours.field);
    f_all(QPalette::WindowText, text);
    f_all(QPalette::ButtonText, text);
    f_all(QPalette::Text, text);
    f_all(QPalette::Mid, colours.fieldLine);  // around a control
    f_all(QPalette::Midlight, colours.line);  // between parts
    f_all(QPalette::Dark, mix(colours.fieldLine, text, 0.1));
    f_all(QPalette::Light, mix(colours.field, text, 0.02));
    f_all(QPalette::Highlight, colours.accent);
    f_all(QPalette::HighlightedText, colours.onAccent);
    f_all(QPalette::Link, colours.accent);
    f_all(QPalette::ToolTipBase, QColor{0xff303030});
    f_all(QPalette::ToolTipText, Qt::white);
    f_all(QPalette::PlaceholderText, colours.quiet);
    const QColor disabled = mix(window, text, 0.5);
    for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::ButtonText, QPalette::Text}) palette.setColor(QPalette::Disabled, role, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Base, window);
    palette.setColor(QPalette::Disabled, QPalette::Button, window);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, window);
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);
}

void CtStyle::polish(QWidget* pWidget)
{
    QProxyStyle::polish(pWidget);
    if (auto pBar = qobject_cast<QScrollBar*>(pWidget)) {
        // the bar is over what it scrolls
        pBar->setAttribute(Qt::WA_OpaquePaintEvent, false);
        QWidget* const pContainer = pBar->parentWidget();
        auto pArea = pContainer ? qobject_cast<QAbstractScrollArea*>(pContainer->parentWidget()) : nullptr;
        if (pArea and pArea->viewport() and not _faders.contains(pBar)) {
            _faders.insert(pBar, new CtScrollBarFader{pBar, pArea});
            connect(pBar, &QObject::destroyed, this, [this](const QObject* pObject) { _faders.remove(pObject); });
        }
    }
    else if (qobject_cast<QMenu*>(pWidget)) {
        if (_roundMenus) pWidget->setAttribute(Qt::WA_TranslucentBackground);
    }
    else if (qobject_cast<QAbstractButton*>(pWidget) or qobject_cast<QComboBox*>(pWidget) or qobject_cast<QAbstractSpinBox*>(pWidget)) {
        pWidget->setAttribute(Qt::WA_Hover);
    }
    else if (qobject_cast<QDialog*>(pWidget) and pWidget->isWindow()) {
        // Room for the title, that is in the middle, and for the buttons of the frame at its right
        const int title = QFontMetrics{bold(QApplication::font())}.horizontalAdvance(pWidget->windowTitle());
        pWidget->setMinimumWidth(std::max(pWidget->minimumWidth(), std::min(title, 300) + 2 * FRAME_BUTTONS_WIDTH));
    }
}

void CtStyle::unpolish(QWidget* pWidget)
{
    if (CtScrollBarFader* const pFader = _faders.take(pWidget)) delete pFader;
    QProxyStyle::unpolish(pWidget);
}

bool CtStyle::eventFilter(QObject* pObject, QEvent* pEvent)
{
    const QEvent::Type type = pEvent->type();
    if (QEvent::ThemeChange == type and _font and QApplication::font("QLabel") != *_font) {
        // Qt has gone back to its own fonts for some of the controls
        QApplication::setFont(*_font);
        // Before the program starts to wait for events, Qt does not tell the controls that are there
        for (QWidget* pWidget : QApplication::allWidgets()) {
            QEvent event{QEvent::ApplicationFontChange};
            QCoreApplication::sendEvent(pWidget, &event);
        }
    }
    const bool isAlt = (QEvent::KeyPress == type or QEvent::KeyRelease == type) and Qt::Key_Alt == static_cast<QKeyEvent*>(pEvent)->key();
    if (isAlt or (_altIsDown and QEvent::WindowDeactivate == type)) {
        const bool isDown = isAlt and QEvent::KeyPress == type;
        if (isDown != _altIsDown) {
            _altIsDown = isDown;
            for (QWidget* pTop : QApplication::topLevelWidgets()) {
                if (not pTop->isVisible()) continue;
                pTop->update();
                for (QWidget* pChild : pTop->findChildren<QWidget*>()) {
                    if (qobject_cast<QAbstractButton*>(pChild)) pChild->update();
                }
            }
        }
    }
    return QProxyStyle::eventFilter(pObject, pEvent);
}

// ---- sizes and places

int CtStyle::pixelMetric(const PixelMetric metric, const QStyleOption* pOption, const QWidget* pWidget) const
{
    switch (metric) {
        case PM_LayoutLeftMargin:
        case PM_LayoutTopMargin:
        case PM_LayoutRightMargin:
        case PM_LayoutBottomMargin:           return 3;
        case PM_LayoutHorizontalSpacing:
        case PM_LayoutVerticalSpacing:        return 4;
        case PM_ButtonIconSize:
        case PM_SmallIconSize:
        case PM_ListViewIconSize:             return 16;
        case PM_ButtonShiftHorizontal:
        case PM_ButtonShiftVertical:          return 0;
        case PM_ButtonMargin:                 return 8;
        case PM_MenuButtonIndicator:          return 18;
        case PM_IndicatorWidth:
        case PM_IndicatorHeight:
        case PM_ExclusiveIndicatorWidth:
        case PM_ExclusiveIndicatorHeight:     return INDICATOR_SIZE;
        case PM_CheckBoxLabelSpacing:
        case PM_RadioButtonLabelSpacing:      return INDICATOR_GAP;
        case PM_ScrollBarExtent:
        case PM_ScrollView_ScrollBarOverlap:  return SCROLL_BAR_WIDTH;
        case PM_ScrollView_ScrollBarSpacing:  return 0;
        case PM_ScrollBarSliderMin:           return SCROLL_SLIDER_MIN;
        case PM_SplitterWidth:                return 5;
        case PM_DefaultFrameWidth:            return 1;
        case PM_MenuHMargin:
        case PM_MenuVMargin:                  return 0;
        case PM_MenuPanelWidth:               return 1;
        case PM_TabBarTabShiftVertical:
        case PM_TabBarTabShiftHorizontal:
        case PM_TabBarBaseOverlap:            return 0;
        case PM_FocusFrameHMargin:            return 2;
        case PM_TreeViewIndentation:          return 16;
        case PM_ToolTipLabelFrameWidth:       return 6;
        case PM_MessageBoxIconSize:           return 48;
        default:                              return QProxyStyle::pixelMetric(metric, pOption, pWidget);
    }
}

int CtStyle::styleHint(const StyleHint hint, const QStyleOption* pOption, const QWidget* pWidget, QStyleHintReturn* pReturn) const
{
    switch (hint) {
        case SH_DialogButtonLayout:              return QDialogButtonBox::GnomeLayout;
        case SH_DialogButtonBox_ButtonsHaveIcons:return 0;
        case SH_UnderlineShortcut:               return _altIsDown ? 1 : 0;
        case SH_EtchDisabledText:                return 0;
        case SH_ScrollBar_Transient:             return 0; // CtScrollBarFader does it
        case SH_ScrollBar_LeftClickAbsolutePosition: return 1;
        case SH_ItemView_ChangeHighlightOnFocus: return 0;
        case SH_ItemView_ShowDecorationSelected: return 1;
        case SH_Menu_SupportsSections:           return 1;
        case SH_MessageBox_CenterButtons:        return 0;
        case SH_TitleBar_NoBorder:               return 1;
        case SH_FormLayoutFormAlignment:         return Qt::AlignLeft | Qt::AlignTop;
        case SH_FormLayoutLabelAlignment:        return Qt::AlignLeft;
        case SH_Menu_Mask:
        case SH_ToolTip_Mask:                    return 0;
        default:                                 return QProxyStyle::styleHint(hint, pOption, pWidget, pReturn);
    }
}

QSize CtStyle::sizeFromContents(const ContentsType type, const QStyleOption* pOption, const QSize& contentsSize, const QWidget* pWidget) const
{
    switch (type) {
        case CT_PushButton: {
            const auto pButton = qstyleoption_cast<const QStyleOptionButton*>(pOption);
            if (not pButton) break;
            const bool hasIcon = not pButton->icon.isNull();
            const bool hasText = not pButton->text.isEmpty();
            const int icon = pButton->iconSize.width();
            int width = hasText or not hasIcon ? contentsSize.width() + (hasIcon ? 26 : 34) : icon + (icon > 20 ? 14 : 20);
            if (pButton->features & QStyleOptionButton::HasMenu) width += 14;
            if (pWidget and qobject_cast<const QDialogButtonBox*>(pWidget->parentWidget())) width = std::max(width, 90);
            return QSize{width, std::max(CONTROL_HEIGHT, contentsSize.height() + 12)};
        }
        case CT_ToolButton: {
            const auto pButton = qstyleoption_cast<const QStyleOptionToolButton*>(pOption);
            if (not pButton) break;
            const bool isFlat = pButton->state & State_AutoRaise;
            const bool hasMenu = pButton->features & QStyleOptionToolButton::MenuButtonPopup;
            if (not isFlat) return QSize{contentsSize.width() + 14 + (hasMenu ? 4 : 0), std::max(CONTROL_HEIGHT, contentsSize.height() + 12)};
            return QSize{contentsSize.width() + (hasMenu ? 4 : 3), contentsSize.height() + 6};
        }
        case CT_LineEdit: {
            const auto pFrame = qstyleoption_cast<const QStyleOptionFrame*>(pOption);
            if (not pFrame or pFrame->lineWidth <= 0 or is_in_view(pWidget)) return contentsSize;
            return QSize{contentsSize.width() + 16, std::max(CONTROL_HEIGHT, contentsSize.height() + 10)};
        }
        case CT_SpinBox:
            return QSize{std::max(contentsSize.width() + 18, 48) + 2 * SPIN_BUTTON_WIDTH, CONTROL_HEIGHT};
        case CT_ComboBox: {
            const auto pCombo = qstyleoption_cast<const QStyleOptionComboBox*>(pOption);
            const bool isEditable = pCombo and pCombo->editable;
            return QSize{contentsSize.width() + (isEditable ? 18 + SPIN_BUTTON_WIDTH : 44), std::max(CONTROL_HEIGHT, contentsSize.height() + 8)};
        }
        case CT_CheckBox:
        case CT_RadioButton:
            return QSize{contentsSize.width() + INDICATOR_SIZE + 3 * INDICATOR_GAP, std::max(CHECK_HEIGHT, contentsSize.height() + 2)};
        case CT_MenuItem: {
            const auto pItem = qstyleoption_cast<const QStyleOptionMenuItem*>(pOption);
            if (not pItem) break;
            if (QStyleOptionMenuItem::Separator == pItem->menuItemType and pItem->text.isEmpty()) return QSize{10, 9};
            // For a row of a drop-down the size is the one of its list, and the height of the text is not in it
            if (qobject_cast<const QComboBox*>(pWidget)) {
                const int content = std::max(pItem->fontMetrics.height(), pItem->icon.isNull() ? 0 : INDICATOR_SIZE);
                return QSize{contentsSize.width(), std::max(MENU_ITEM_HEIGHT, content + 6)};
            }
            if (qobject_cast<const CtValuesMenu*>(pWidget)) return QSize{contentsSize.width() + 20, std::max(MENU_ITEM_HEIGHT, contentsSize.height() + 6)};
            // the width of the text comes with a tab for the shortcut
            const int shortcut = pItem->text.contains('\t') ? 24 : 0;
            return QSize{contentsSize.width() + MENU_ICON_COLUMN + shortcut + (QStyleOptionMenuItem::SubMenu == pItem->menuItemType ? 28 : 12),
                         std::max(MENU_ITEM_HEIGHT, contentsSize.height() + 6)};
        }
        case CT_TabBarTab: {
            const auto pTab = qstyleoption_cast<const QStyleOptionTab*>(pOption);
            const int textWidth = pTab ? pTab->fontMetrics.horizontalAdvance(pTab->text) : contentsSize.width();
            return QSize{textWidth + (pTab and not pTab->icon.isNull() ? 20 : 0) + 32, TAB_HEIGHT};
        }
        case CT_ItemViewItem: {
            const QSize size = QProxyStyle::sizeFromContents(type, pOption, contentsSize, pWidget);
            const auto pItem = qstyleoption_cast<const QStyleOptionViewItem*>(pOption);
            // a grid of pictures has its own sizes
            if (pItem and QStyleOptionViewItem::Top == pItem->decorationPosition) return size;
            return QSize{size.width() + 4, std::max(pOption->fontMetrics.height() + 7, size.height() + 2)};
        }
        case CT_HeaderSection: {
            const QSize size = QProxyStyle::sizeFromContents(type, pOption, contentsSize, pWidget);
            return QSize{size.width() + 8, std::max(26, size.height())};
        }
        case CT_GroupBox: {
            const auto pGroup = qstyleoption_cast<const QStyleOptionGroupBox*>(pOption);
            const int title = pGroup ? QFontMetrics{bold(QApplication::font())}.horizontalAdvance(pGroup->text) + 16 : 0;
            return QSize{std::max(contentsSize.width() + 4, title), contentsSize.height() + GROUP_TITLE_HEIGHT + 2};
        }
        default: break;
    }
    return QProxyStyle::sizeFromContents(type, pOption, contentsSize, pWidget);
}

QRect CtStyle::subElementRect(const SubElement element, const QStyleOption* pOption, const QWidget* pWidget) const
{
    const QRect& rect = pOption->rect;
    switch (element) {
        case SE_CheckBoxIndicator:
        case SE_RadioButtonIndicator:
            return visualRect(pOption->direction, rect, QRect{rect.x() + INDICATOR_GAP, rect.y() + (rect.height() - INDICATOR_SIZE) / 2, INDICATOR_SIZE, INDICATOR_SIZE});
        case SE_CheckBoxContents:
        case SE_RadioButtonContents:
            return visualRect(pOption->direction, rect, rect.adjusted(INDICATOR_SIZE + 2 * INDICATOR_GAP, 0, 0, 0));
        case SE_CheckBoxClickRect:
        case SE_RadioButtonClickRect:
        case SE_CheckBoxLayoutItem:
        case SE_RadioButtonLayoutItem:
        case SE_PushButtonLayoutItem:
        case SE_ComboBoxLayoutItem:
        case SE_SpinBoxLayoutItem:
        case SE_ToolButtonLayoutItem:
        case SE_LabelLayoutItem:
        case SE_GroupBoxLayoutItem:
            return rect;
        case SE_LineEditContents: {
            const auto pFrame = qstyleoption_cast<const QStyleOptionFrame*>(pOption);
            if (pFrame and pFrame->lineWidth > 0 and not is_in_view(pWidget)) return rect.adjusted(7, 1, -7, -1);
            return rect;
        }
        case SE_PushButtonContents:
            return rect.adjusted(5, 2, -5, -2);
        case SE_TabWidgetTabPane:
            return rect; // the frame is also around the tabs
        case SE_TabWidgetTabBar:
        case SE_TabWidgetTabContents:
            if (const auto pTabs = qstyleoption_cast<const QStyleOptionTabWidgetFrame*>(pOption)) {
                if (pTabs->lineWidth <= 0) break; // without a frame
                const int bar = pTabs->tabBarSize.height();
                if (SE_TabWidgetTabContents == element) return rect.adjusted(1, bar + 2, -1, -1);
                return visualRect(pOption->direction, rect, QRect{rect.x() + 8, rect.y() + 1, std::min(pTabs->tabBarSize.width(), rect.width() - 9), bar});
            }
            break;
        default:
            break;
    }
    return QProxyStyle::subElementRect(element, pOption, pWidget);
}

QRect CtStyle::subControlRect(const ComplexControl control, const QStyleOptionComplex* pOption, const SubControl subControl, const QWidget* pWidget) const
{
    const QRect& rect = pOption->rect;
    if (CC_SpinBox == control) {
        const auto pSpin = qstyleoption_cast<const QStyleOptionSpinBox*>(pOption);
        const bool hasButtons = not pSpin or QAbstractSpinBox::NoButtons != pSpin->buttonSymbols;
        const int buttons = hasButtons ? 2 * SPIN_BUTTON_WIDTH : 0;
        QRect ret;
        switch (subControl) {
            case SC_SpinBoxDown:
                ret = hasButtons ? QRect{rect.right() + 1 - buttons, rect.y(), SPIN_BUTTON_WIDTH, rect.height()} : QRect{};
                break;
            case SC_SpinBoxUp:
                ret = hasButtons ? QRect{rect.right() + 1 - SPIN_BUTTON_WIDTH, rect.y(), SPIN_BUTTON_WIDTH, rect.height()} : QRect{};
                break;
            case SC_SpinBoxEditField: ret = rect.adjusted(6, 1, -buttons - 1, -1); break;
            default: ret = rect; break;
        }
        return visualRect(pOption->direction, rect, ret);
    }
    if (CC_ComboBox == control) {
        const auto pCombo = qstyleoption_cast<const QStyleOptionComboBox*>(pOption);
        const bool isEditable = pCombo and pCombo->editable;
        const int arrow = isEditable ? SPIN_BUTTON_WIDTH : 32;
        switch (subControl) {
            case SC_ComboBoxArrow:
                return visualRect(pOption->direction, rect, QRect{rect.right() + 1 - arrow, rect.y(), arrow, rect.height()});
            case SC_ComboBoxEditField:
                return visualRect(pOption->direction, rect, rect.adjusted(isEditable ? 6 : 11, 1, -arrow, -1));
            default: return rect;
        }
    }
    if (CC_GroupBox == control) {
        const auto pGroup = qstyleoption_cast<const QStyleOptionGroupBox*>(pOption);
        const bool isFlat = pGroup and pGroup->features & QStyleOptionFrame::Flat;
        switch (subControl) {
            case SC_GroupBoxLabel: {
                const int width = pGroup ? QFontMetrics{bold(pWidget ? pWidget->font() : QApplication::font())}.horizontalAdvance(pGroup->text) + 2 : 0;
                return visualRect(pOption->direction, rect, QRect{rect.x(), rect.y(), std::min(width, rect.width()), GROUP_TITLE_HEIGHT});
            }
            case SC_GroupBoxFrame:
                return isFlat ? QRect{} : rect.adjusted(0, GROUP_TITLE_HEIGHT / 2, 0, 0);
            case SC_GroupBoxContents:
                return rect.adjusted(isFlat ? 0 : 1, pGroup and pGroup->text.isEmpty() ? 1 : GROUP_TITLE_HEIGHT, isFlat ? 0 : -1, isFlat ? 0 : -1);
            default: break;
        }
    }
    if (CC_ScrollBar == control) {
        const auto pSlider = qstyleoption_cast<const QStyleOptionSlider*>(pOption);
        if (not pSlider) return {};
        const bool isHorizontal = Qt::Horizontal == pSlider->orientation;
        const int length = isHorizontal ? rect.width() : rect.height();
        const int64_t range = static_cast<int64_t>(pSlider->maximum) - pSlider->minimum;
        int slider = length;
        if (range > 0) {
            slider = static_cast<int>(static_cast<int64_t>(pSlider->pageStep) * length / (range + pSlider->pageStep));
            slider = std::clamp(slider, std::min(SCROLL_SLIDER_MIN, length), length);
        }
        const int start = sliderPositionFromValue(pSlider->minimum, pSlider->maximum, pSlider->sliderPosition, length - slider, pSlider->upsideDown);
        const auto f_part = [&](const int from, const int size) {
            return isHorizontal ? visualRect(pOption->direction, rect, QRect{rect.x() + from, rect.y(), size, rect.height()}) :
                                  QRect{rect.x(), rect.y() + from, rect.width(), size};
        };
        switch (subControl) {
            case SC_ScrollBarSlider:  return f_part(start, slider);
            case SC_ScrollBarSubPage: return f_part(0, start);
            case SC_ScrollBarAddPage: return f_part(start + slider, length - start - slider);
            case SC_ScrollBarGroove:  return rect;
            default:                  return {}; // no buttons at the ends
        }
    }
    if (CC_ToolButton == control) {
        const auto pButton = qstyleoption_cast<const QStyleOptionToolButton*>(pOption);
        if (pButton and pButton->features & QStyleOptionToolButton::MenuButtonPopup) {
            const int arrow = proxy()->pixelMetric(PM_MenuButtonIndicator, pOption, pWidget);
            if (SC_ToolButtonMenu == subControl) return visualRect(pOption->direction, rect, QRect{rect.right() + 1 - arrow, rect.y(), arrow, rect.height()});
            if (SC_ToolButton == subControl) return visualRect(pOption->direction, rect, rect.adjusted(0, 0, -arrow, 0));
        }
    }
    return QProxyStyle::subControlRect(control, pOption, subControl, pWidget);
}

// ---- drawing

namespace {

// The row of a list: dark icons can be seen on the light colour of a selection, and not on the accent.
// Lists with colours of their own, such as the tree of the nodes, keep them
bool with_light_selection(const QStyleOption* pOption, const QWidget* pWidget, QStyleOptionViewItem& row)
{
    const auto pItem = qstyleoption_cast<const QStyleOptionViewItem*>(pOption);
    if (not pItem or not (pItem->state & QStyle::State_Selected) or not qobject_cast<const QAbstractItemView*>(pWidget)) return false;
    const CtStyleColours& colours = CtStyleColours::get(pItem->palette);
    if (pItem->palette.color(QPalette::Highlight) != colours.accent) return false;
    row = *pItem;
    row.palette.setColor(QPalette::Highlight, colours.selection);
    row.palette.setColor(QPalette::HighlightedText, colours.text);
    return true;
}

} // namespace

void CtStyle::drawPrimitive(const PrimitiveElement element, const QStyleOption* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    if (QStyleOptionViewItem row; (PE_PanelItemViewItem == element or PE_PanelItemViewRow == element or PE_IndicatorBranch == element) and with_light_selection(pOption, pWidget, row)) {
        drawPrimitive(element, &row, pPainter, pWidget);
        return;
    }
    const QRect& rect = pOption->rect;
    const QPalette& palette = pOption->palette;
    switch (element) {
        case PE_PanelButtonCommand:
        case PE_PanelButtonBevel: {
            const auto pButton = qstyleoption_cast<const QStyleOptionButton*>(pOption);
            const bool isPressed = pOption->state & (State_Sunken | State_On);
            if (pButton and pButton->features & QStyleOptionButton::Flat and not isPressed and not (pOption->state & State_MouseOver)) return;
            const bool showFocus = pOption->state & State_HasFocus and pOption->state & State_KeyboardFocusChange;
            if (is_main_button(pOption, pWidget)) {
                const QColor accent = accent_colour(pOption), text = palette.color(QPalette::HighlightedText);
                const QColor fill = isPressed ? mix(accent, text, 0.2) : pOption->state & State_MouseOver ? mix(accent, text, 0.1) : accent;
                draw_box(pPainter, rect, fill, showFocus ? palette.color(QPalette::Text) : fill);
                return;
            }
            draw_box(pPainter, rect, button_colour(pOption), showFocus ? accent_colour(pOption) : border_colour(pOption));
            return;
        }
        case PE_PanelButtonTool: {
            const bool isFlat = pOption->state & State_AutoRaise;
            if (isFlat and not (pOption->state & State_Enabled)) return;
            if (isFlat and not (pOption->state & (State_MouseOver | State_Sunken | State_On))) return;
            if (not isFlat) {
                draw_box(pPainter, rect, button_colour(pOption), border_colour(pOption));
                return;
            }
            const QColor fill = mix(palette.color(QPalette::Window), palette.color(QPalette::ButtonText), pOption->state & (State_Sunken | State_On) ? 0.18 : 0.08);
            draw_box(pPainter, rect, fill, fill);
            return;
        }
        case PE_IndicatorButtonDropDown:
            return; // the arrow is enough
        case PE_FrameFocusRect:
        case PE_FrameDefaultButton:
        case PE_FrameButtonBevel:
        case PE_FrameButtonTool:
        case PE_FrameStatusBarItem:
            return;
        case PE_IndicatorCheckBox:
        case PE_IndicatorItemViewItemCheck:
        case PE_IndicatorRadioButton: {
            const bool isRadio = PE_IndicatorRadioButton == element;
            const bool isOn = pOption->state & (State_On | State_NoChange);
            const QRect box = QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, QSize{INDICATOR_SIZE, INDICATOR_SIZE}, rect);
            const QColor fill = isOn ? accent_colour(pOption) : button_colour(pOption);
            draw_box(pPainter, box, fill, isOn ? fill : palette.color(QPalette::Dark), isRadio ? INDICATOR_SIZE / 2. : 2.5);
            const QPointF origin = box.topLeft();
            if (pOption->state & State_NoChange) draw_lines(pPainter, {origin + QPointF{4, 8}, origin + QPointF{12, 8}}, pOption->palette.color(QPalette::Active, QPalette::HighlightedText), 2.0);
            else if (isOn and isRadio) {
                pPainter->save();
                pPainter->setRenderHint(QPainter::Antialiasing);
                pPainter->setPen(Qt::NoPen);
                pPainter->setBrush(pOption->palette.color(QPalette::Active, QPalette::HighlightedText));
                pPainter->drawEllipse(origin + QPointF{8, 8}, 2.5, 2.5);
                pPainter->restore();
            }
            else if (isOn) draw_tick(pPainter, origin, pOption->palette.color(QPalette::Active, QPalette::HighlightedText));
            return;
        }
        case PE_PanelLineEdit: {
            const auto pFrame = qstyleoption_cast<const QStyleOptionFrame*>(pOption);
            if (pFrame and pFrame->lineWidth > 0) {
                if (is_in_view(pWidget)) pPainter->fillRect(rect, palette.color(QPalette::Base));
                draw_box(pPainter, rect, palette.color(QPalette::Base), border_colour(pOption),
                         is_in_view(pWidget) ? 0. : RADIUS);
            }
            return;
        }
        case PE_FrameLineEdit:
            return; // drawn with the panel
        case PE_Frame:
        case PE_FrameTabWidget:
        case PE_FrameWindow: {
            const auto pFrame = qstyleoption_cast<const QStyleOptionFrame*>(pOption);
            if (PE_Frame == element and pFrame and pFrame->lineWidth <= 0) return;
            pPainter->save();
            pPainter->setPen(border_colour(pOption));
            pPainter->setBrush(Qt::NoBrush);
            pPainter->drawRect(rect.adjusted(0, 0, -1, -1));
            pPainter->restore();
            if (const auto pTabs = qstyleoption_cast<const QStyleOptionTabWidgetFrame*>(pOption); pTabs and PE_FrameTabWidget == element) {
                pPainter->fillRect(QRect{rect.x(), rect.y() + pTabs->tabBarSize.height() + 1, rect.width(), 1}, border_colour(pOption));
            }
            return;
        }
        case PE_FrameMenu:
        case PE_PanelMenu: {
            const bool isRound = _roundMenus and qobject_cast<const QMenu*>(pWidget);
            // drawn twice, for the panel and for the frame
            draw_box(pPainter, rect, PE_PanelMenu == element ? palette.color(QPalette::Window) : QColor{}, mix(border_colour(pOption), palette.color(QPalette::WindowText), 0.25),
                     isRound ? 7. : 0.);
            return;
        }
        case PE_PanelTipLabel:
            pPainter->fillRect(rect, palette.color(QPalette::ToolTipBase));
            return;
        case PE_IndicatorArrowDown:  draw_arrow(pPainter, rect, Qt::DownArrow, palette.color(QPalette::ButtonText), 4.); return;
        case PE_IndicatorArrowUp:    draw_arrow(pPainter, rect, Qt::UpArrow, palette.color(QPalette::ButtonText), 4.); return;
        case PE_IndicatorArrowLeft:  draw_arrow(pPainter, rect, Qt::LeftArrow, palette.color(QPalette::ButtonText), 4.); return;
        case PE_IndicatorArrowRight: draw_arrow(pPainter, rect, Qt::RightArrow, palette.color(QPalette::ButtonText), 4.); return;
        case PE_IndicatorHeaderArrow:
            if (const auto pHeader = qstyleoption_cast<const QStyleOptionHeader*>(pOption)) {
                draw_arrow(pPainter, rect, pHeader->sortIndicator & QStyleOptionHeader::SortUp ? Qt::UpArrow : Qt::DownArrow, palette.color(QPalette::ButtonText), 4.);
            }
            return;
        case PE_IndicatorBranch:
            if (pOption->state & State_Children) {
                const bool isSelected = pOption->state & State_Selected;
                draw_arrow(pPainter, rect, pOption->state & State_Open ? Qt::DownArrow : Qt::RightToLeft == pOption->direction ? Qt::LeftArrow : Qt::RightArrow,
                           palette.color(isSelected ? QPalette::HighlightedText : QPalette::Text), 4.5);
            }
            return;
        default: break;
    }
    QProxyStyle::drawPrimitive(element, pOption, pPainter, pWidget);
}

void CtStyle::_draw_menu_item(const QStyleOption* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    const auto pItem = qstyleoption_cast<const QStyleOptionMenuItem*>(pOption);
    if (not pItem) return;
    const QRect& rect = pItem->rect;
    const QPalette& palette = pItem->palette;
    if (QStyleOptionMenuItem::Separator == pItem->menuItemType and pItem->text.isEmpty()) {
        pPainter->fillRect(QRect{rect.x(), rect.center().y(), rect.width(), 1}, line_colour(pOption));
        return;
    }
    const bool isEnabled = pItem->state & State_Enabled;
    if (isEnabled and pItem->state & State_Selected) pPainter->fillRect(rect, mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.12));
    const QColor text = palette.color(isEnabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    const auto f_place = [&](const int x, const int width) { return visualRect(pItem->direction, rect, QRect{x, rect.y(), width, rect.height()}); };
    const QRect iconPlace = f_place(rect.x() + 8, INDICATOR_SIZE);
    const bool isDropDown = qobject_cast<const QComboBox*>(pWidget);
    if (isDropDown and pItem->icon.isNull()) {
        // a tick at the current one, and no boxes, because only one can be chosen
        if (pItem->checked) draw_tick(pPainter, QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, QSize{INDICATOR_SIZE, INDICATOR_SIZE}, iconPlace).topLeft(), text);
    }
    else if (not isDropDown and QStyleOptionMenuItem::NotCheckable != pItem->checkType and (pItem->icon.isNull() or pItem->checked)) {
        QStyleOption check = *pOption;
        check.rect = iconPlace;
        check.state = (isEnabled ? State_Enabled : State_None) | (pItem->checked ? State_On : State_Off);
        proxy()->drawPrimitive(QStyleOptionMenuItem::Exclusive == pItem->checkType ? PE_IndicatorRadioButton : PE_IndicatorCheckBox, &check, pPainter, pWidget);
    }
    else if (not pItem->icon.isNull()) {
        const QRect place = QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, QSize{INDICATOR_SIZE, INDICATOR_SIZE}, iconPlace);
        pItem->icon.paint(pPainter, place, Qt::AlignCenter, isEnabled ? QIcon::Normal : QIcon::Disabled, pItem->checked ? QIcon::On : QIcon::Off);
    }
    pPainter->save();
    pPainter->setFont(pItem->font);
    pPainter->setPen(text);
    const int flags = Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip | (proxy()->styleHint(SH_UnderlineShortcut, pOption, pWidget) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic);
    if (qobject_cast<const CtValuesMenu*>(pWidget)) {
        pPainter->drawText(rect, flags | Qt::AlignHCenter, pItem->text);
        pPainter->restore();
        return;
    }
    const qsizetype tab = pItem->text.indexOf('\t');
    const QRect textPlace = f_place(rect.x() + MENU_ICON_COLUMN, rect.width() - MENU_ICON_COLUMN - 9);
    pPainter->drawText(textPlace, flags | static_cast<int>(visualAlignment(pItem->direction, Qt::AlignLeft)), tab < 0 ? pItem->text : pItem->text.left(tab));
    if (tab >= 0) {
        pPainter->setPen(mix(palette.color(QPalette::Window), text, 0.55));
        pPainter->drawText(textPlace, flags | static_cast<int>(visualAlignment(pItem->direction, Qt::AlignRight)), pItem->text.mid(tab + 1));
    }
    pPainter->restore();
    if (QStyleOptionMenuItem::SubMenu == pItem->menuItemType) {
        draw_arrow(pPainter, f_place(rect.right() - 22, 16), Qt::RightToLeft == pItem->direction ? Qt::LeftArrow : Qt::RightArrow, text);
    }
}

void CtStyle::drawControl(const ControlElement element, const QStyleOption* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    if (QStyleOptionViewItem row; CE_ItemViewItem == element and with_light_selection(pOption, pWidget, row)) {
        QProxyStyle::drawControl(element, &row, pPainter, pWidget);
        return;
    }
    const QRect& rect = pOption->rect;
    const QPalette& palette = pOption->palette;
    switch (element) {
        case CE_PushButtonBevel:
            proxy()->drawPrimitive(PE_PanelButtonCommand, pOption, pPainter, pWidget);
            if (const auto pButton = qstyleoption_cast<const QStyleOptionButton*>(pOption); pButton and pButton->features & QStyleOptionButton::HasMenu) {
                draw_arrow(pPainter, visualRect(pOption->direction, rect, QRect{rect.right() - 22, rect.y(), 16, rect.height()}), Qt::DownArrow, palette.color(QPalette::ButtonText));
            }
            return;
        case CE_PushButtonLabel:
            if (const auto pButton = qstyleoption_cast<const QStyleOptionButton*>(pOption); pButton and is_main_button(pOption, pWidget)) {
                QStyleOptionButton button{*pButton};
                button.palette.setColor(QPalette::ButtonText, QApplication::palette().color(QPalette::Active, QPalette::HighlightedText));
                QProxyStyle::drawControl(element, &button, pPainter, pWidget);
                return;
            }
            break;
        case CE_MenuItem:
            _draw_menu_item(pOption, pPainter, pWidget);
            return;
        case CE_MenuEmptyArea:
            return;
        case CE_TabBarTabShape: {
            const auto pTab = qstyleoption_cast<const QStyleOptionTab*>(pOption);
            if (not pTab) break;
            const bool isWest = QTabBar::RoundedWest == pTab->shape;
            const bool isSelected = pTab->state & State_Selected;
            if (not isSelected and not (pTab->state & State_MouseOver)) return;
            const QColor colour = isSelected ? accent_colour(pOption) : palette.color(QPalette::Mid);
            if (isWest) pPainter->fillRect(QRect{rect.right() - 2, rect.y() + 4, 3, rect.height() - 8}, colour);
            else pPainter->fillRect(QRect{rect.x() + 4, rect.bottom() - 2, rect.width() - 8, 3}, colour);
            return;
        }
        case CE_HeaderSection: {
            const auto pHeader = qstyleoption_cast<const QStyleOptionHeader*>(pOption);
            pPainter->fillRect(rect, palette.color(QPalette::Base));
            pPainter->fillRect(QRect{rect.x(), rect.bottom(), rect.width(), 1}, line_colour(pOption));
            if (pHeader and QStyleOptionHeader::End != pHeader->position and QStyleOptionHeader::OnlyOneSection != pHeader->position) {
                pPainter->fillRect(QRect{rect.right(), rect.y(), 1, rect.height()}, line_colour(pOption));
            }
            return;
        }
        case CE_HeaderLabel: {
            const auto pHeader = qstyleoption_cast<const QStyleOptionHeader*>(pOption);
            if (not pHeader) break;
            pPainter->save();
            pPainter->setFont(bold(pPainter->font()));
            pPainter->setPen(mix(palette.color(QPalette::Base), palette.color(QPalette::WindowText), 0.65));
            pPainter->drawText(rect.adjusted(4, 0, -4, 0), static_cast<int>(pHeader->textAlignment | Qt::AlignVCenter) | Qt::TextSingleLine, pHeader->text);
            pPainter->restore();
            return;
        }
        case CE_ShapedFrame: {
            const auto pFrame = qstyleoption_cast<const QStyleOptionFrame*>(pOption);
            if (not pFrame) break;
            if (QFrame::HLine == pFrame->frameShape) {
                pPainter->fillRect(QRect{rect.x(), rect.center().y(), rect.width(), 1}, line_colour(pOption));
                return;
            }
            if (QFrame::VLine == pFrame->frameShape) {
                pPainter->fillRect(QRect{rect.center().x(), rect.y(), 1, rect.height()}, line_colour(pOption));
                return;
            }
            break;
        }
        case CE_Splitter:
            pPainter->fillRect(rect, palette.color(QPalette::Window));
            return;
        case CE_ProgressBarGroove:
            draw_box(pPainter, rect, mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.08), border_colour(pOption), 3.);
            return;
        case CE_ProgressBarContents: {
            const auto pBar = qstyleoption_cast<const QStyleOptionProgressBar*>(pOption);
            if (not pBar or pBar->maximum <= pBar->minimum) break;
            const double part = static_cast<double>(static_cast<int64_t>(pBar->progress) - pBar->minimum) / (static_cast<int64_t>(pBar->maximum) - pBar->minimum);
            const int width = static_cast<int>(std::round(std::clamp(part, 0., 1.) * rect.width()));
            if (width > 0) draw_box(pPainter, visualRect(pOption->direction, rect, QRect{rect.x(), rect.y(), width, rect.height()}), accent_colour(pOption), accent_colour(pOption), 3.);
            return;
        }
        case CE_ComboBoxLabel: {
            const auto pCombo = qstyleoption_cast<const QStyleOptionComboBox*>(pOption);
            if (not pCombo or pCombo->editable) break;
            QRect place = proxy()->subControlRect(CC_ComboBox, pCombo, SC_ComboBoxEditField, pWidget);
            if (not pCombo->currentIcon.isNull()) {
                const QRect icon = QStyle::alignedRect(pCombo->direction, Qt::AlignLeft | Qt::AlignVCenter, pCombo->iconSize, place);
                pCombo->currentIcon.paint(pPainter, icon, Qt::AlignCenter, pCombo->state & State_Enabled ? QIcon::Normal : QIcon::Disabled);
                place = visualRect(pCombo->direction, place, place.adjusted(pCombo->iconSize.width() + 6, 0, 0, 0));
            }
            const QString text = pCombo->fontMetrics.elidedText(pCombo->currentText, Qt::ElideRight, place.width());
            proxy()->drawItemText(pPainter, place, static_cast<int>(visualAlignment(pCombo->direction, Qt::AlignLeft | Qt::AlignVCenter)), palette,
                                  pCombo->state & State_Enabled, text, QPalette::ButtonText);
            return;
        }
        default: break;
    }
    QProxyStyle::drawControl(element, pOption, pPainter, pWidget);
}

void CtStyle::_draw_scroll_bar(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    const auto pSlider = qstyleoption_cast<const QStyleOptionSlider*>(pOption);
    if (not pSlider or pSlider->maximum <= pSlider->minimum) return;
    const CtScrollBarFader* const pFader = _faders.value(pWidget);
    const qreal opacity = pFader ? pFader->get_opacity() : 1.;
    if (opacity <= 0.) return;
    // Over a light page it is dark, and over a dark page it is light
    const QWidget* const pArea = pWidget and pWidget->parentWidget() ? pWidget->parentWidget()->parentWidget() : nullptr;
    const bool isDarkPage = (pArea ? pArea->palette() : pOption->palette).color(QPalette::Base).lightness() < 128;
    const bool isPressed = pSlider->activeSubControls & SC_ScrollBarSlider and pSlider->state & State_Sunken;
    const bool isOver = pSlider->state & State_MouseOver;
    QColor colour = isDarkPage ? QColor{Qt::white} : QColor{Qt::black};
    colour.setAlphaF(static_cast<float>(opacity * (isPressed ? 0.55 : isOver ? 0.45 : 0.31)));
    const QRect slider = proxy()->subControlRect(CC_ScrollBar, pOption, SC_ScrollBarSlider, pWidget).adjusted(1, 1, -1, -1);
    pPainter->save();
    pPainter->setRenderHint(QPainter::Antialiasing);
    pPainter->setPen(Qt::NoPen);
    pPainter->setBrush(colour);
    const qreal radius = std::min(slider.width(), slider.height()) / 2.;
    pPainter->drawRoundedRect(slider, radius, radius);
    pPainter->restore();
}

void CtStyle::_draw_spin_box(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    const auto pSpin = qstyleoption_cast<const QStyleOptionSpinBox*>(pOption);
    if (not pSpin) return;
    draw_box(pPainter, pSpin->rect, pSpin->palette.color(QPalette::Base), border_colour(pOption));
    if (QAbstractSpinBox::NoButtons == pSpin->buttonSymbols) return;
    for (const SubControl part : {SC_SpinBoxDown, SC_SpinBoxUp}) {
        const QRect place = proxy()->subControlRect(CC_SpinBox, pSpin, part, pWidget);
        const bool isRtl = Qt::RightToLeft == pSpin->direction;
        const bool canStep = pSpin->state & State_Enabled and pSpin->stepEnabled & (SC_SpinBoxDown == part ? QAbstractSpinBox::StepDownEnabled : QAbstractSpinBox::StepUpEnabled);
        if (canStep and pSpin->activeSubControls & part) {
            pPainter->fillRect(place.adjusted(1, 1, -2, -1), mix(pSpin->palette.color(QPalette::Base), pSpin->palette.color(QPalette::WindowText), pSpin->state & State_Sunken ? 0.18 : 0.06));
        }
        pPainter->fillRect(QRect{isRtl ? place.right() : place.x(), place.y() + 1, 1, place.height() - 2}, mix(pSpin->palette.color(QPalette::Base), line_colour(pOption), 0.6));
        const QColor sign = pSpin->palette.color(canStep ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
        const QPoint c = place.center();
        pPainter->fillRect(QRect{c.x() - 5, c.y(), 11, 1}, sign);
        if (SC_SpinBoxUp == part) pPainter->fillRect(QRect{c.x(), c.y() - 5, 1, 11}, sign);
    }
}

void CtStyle::_draw_combo_box(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    const auto pCombo = qstyleoption_cast<const QStyleOptionComboBox*>(pOption);
    if (not pCombo) return;
    const QRect arrow = proxy()->subControlRect(CC_ComboBox, pCombo, SC_ComboBoxArrow, pWidget);
    const QColor sign = pCombo->palette.color(QPalette::ButtonText);
    if (not pCombo->editable) {
        proxy()->drawPrimitive(PE_PanelButtonCommand, pOption, pPainter, pWidget);
        draw_arrow(pPainter, arrow, Qt::DownArrow, sign);
        return;
    }
    draw_box(pPainter, pCombo->rect, pCombo->palette.color(QPalette::Base), border_colour(pOption));
    pPainter->fillRect(QRect{Qt::RightToLeft == pCombo->direction ? arrow.right() : arrow.x(), arrow.y() + 1, 1, arrow.height() - 2}, border_colour(pOption));
    draw_arrow(pPainter, arrow, Qt::DownArrow, sign);
}

void CtStyle::_draw_group_box(const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    const auto pGroup = qstyleoption_cast<const QStyleOptionGroupBox*>(pOption);
    if (not pGroup) return;
    const QRect title = proxy()->subControlRect(CC_GroupBox, pGroup, SC_GroupBoxLabel, pWidget);
    pPainter->save();
    if (not (pGroup->features & QStyleOptionFrame::Flat)) {
        // the line stops at the title
        const QRect frame = proxy()->subControlRect(CC_GroupBox, pGroup, SC_GroupBoxFrame, pWidget).adjusted(0, 0, -1, -1);
        if (not pGroup->text.isEmpty()) pPainter->setClipRegion(QRegion{pGroup->rect}.subtracted(title));
        pPainter->setPen(border_colour(pOption));
        pPainter->setBrush(Qt::NoBrush);
        pPainter->drawRect(frame);
        pPainter->setClipping(false);
    }
    pPainter->setFont(bold(pWidget ? pWidget->font() : pPainter->font()));
    pPainter->setPen(pGroup->palette.color(QPalette::WindowText));
    const int mnemonic = proxy()->styleHint(SH_UnderlineShortcut, pOption, pWidget) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic;
    pPainter->drawText(title, static_cast<int>(visualAlignment(pGroup->direction, Qt::AlignLeft | Qt::AlignVCenter)) | Qt::TextSingleLine | mnemonic, pGroup->text);
    pPainter->restore();
}

void CtStyle::drawComplexControl(const ComplexControl control, const QStyleOptionComplex* pOption, QPainter* pPainter, const QWidget* pWidget) const
{
    switch (control) {
        case CC_ScrollBar: _draw_scroll_bar(pOption, pPainter, pWidget); return;
        case CC_SpinBox:   _draw_spin_box(pOption, pPainter, pWidget); return;
        case CC_ComboBox:  _draw_combo_box(pOption, pPainter, pWidget); return;
        case CC_GroupBox:  _draw_group_box(pOption, pPainter, pWidget); return;
        case CC_ToolButton:
            if (const auto pButton = qstyleoption_cast<const QStyleOptionToolButton*>(pOption);
                pButton and pButton->features & QStyleOptionToolButton::HasMenu and not (pButton->features & QStyleOptionToolButton::MenuButtonPopup)) {
                // without a small arrow over its text
                QStyleOptionToolButton option{*pButton};
                option.features &= ~QStyleOptionToolButton::ToolButtonFeatures{QStyleOptionToolButton::HasMenu};
                QProxyStyle::drawComplexControl(control, &option, pPainter, pWidget);
                return;
            }
            break;
        default: break;
    }
    QProxyStyle::drawComplexControl(control, pOption, pPainter, pWidget);
}

QPixmap CtStyle::generatedIconPixmap(const QIcon::Mode mode, const QPixmap& pixmap, const QStyleOption* pOption) const
{
    // The icon of a selected line does not change its colours
    return QIcon::Selected == mode ? pixmap : QProxyStyle::generatedIconPixmap(mode, pixmap, pOption);
}

QIcon CtStyle::standardIcon(const StandardPixmap standardIcon, const QStyleOption* pOption, const QWidget* pWidget) const
{
    switch (standardIcon) {
        case SP_DialogOkButton:
        case SP_DialogApplyButton:
        case SP_DialogYesButton:     return CtIcons::command_icon("ct_done");
        case SP_DialogCancelButton:  return CtIcons::command_icon("ct_cancel");
        case SP_DialogNoButton:
        case SP_DialogCloseButton:   return CtIcons::command_icon("ct_close");
        case SP_DialogSaveButton:    return CtIcons::command_icon("ct_save");
        case SP_DialogDiscardButton: return CtIcons::command_icon("ct_clear");
        case SP_LineEditClearButton: return CtIcons::command_icon("ct_clear");
        case SP_MessageBoxInformation:
        case SP_MessageBoxWarning:
        case SP_MessageBoxCritical:
        case SP_MessageBoxQuestion:  return QIcon{message_picture(standardIcon, QApplication::palette().color(QPalette::WindowText))};
        default: return QProxyStyle::standardIcon(standardIcon, pOption, pWidget);
    }
}

QPixmap CtStyle::standardPixmap(const StandardPixmap standardPixmap, const QStyleOption* pOption, const QWidget* pWidget) const
{
    switch (standardPixmap) {
        case SP_MessageBoxInformation:
        case SP_MessageBoxWarning:
        case SP_MessageBoxCritical:
        case SP_MessageBoxQuestion: return message_picture(standardPixmap, QApplication::palette().color(QPalette::WindowText));
        default:                    return QProxyStyle::standardPixmap(standardPixmap, pOption, pWidget);
    }
}
