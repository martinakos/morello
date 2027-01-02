/*
 * ct_tool_strip.cc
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

#include "ct_tool_strip.h"
#include "ct_actions.h"
#include "ct_config.h"
#include "ct_dialog_widgets.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_style.h"
#include "ct_text_view.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QStackedWidget>
#include <QStyleOptionToolButton>
#include <QTabBar>
#include <algorithm>
#include <numeric>

namespace {

constexpr int BUTTON_MARGIN{6};       // at the left and at the right of a button
constexpr int BUTTON_MARGIN_ICON{5};  // when it has no name
constexpr int BUTTON_MARGIN_TOP{6};
constexpr int LABEL_GAP{2};           // between the icon and the name
constexpr int ARROW_WIDTH{12};        // of a button with a menu
constexpr int ARROW_AREA_MIN_WIDTH{18};
constexpr int LABEL_MAX_WIDTH{120};
constexpr int GROUP_MARGIN{3};
constexpr double OTHER_PART_OPACITY{0.4}; // of a button with a menu of its own, when the mouse is over the other part
constexpr int PAGE_MARGIN{6};
constexpr int PAGE_MARGIN_TOP{4};
constexpr int TOP_ROW_HEIGHT{38};
constexpr int TOP_BUTTON_HEIGHT{30};
constexpr int TOP_ICON_SIZE{18};
constexpr int FIND_MIN_WIDTH{140};
constexpr int FIND_MAX_WIDTH{240};

const std::string STYLE_ITEM{CtConst::TOOL_STRIP_STYLE};
const char* const CODE_ITEM{"fmt_highlight_code"}; // in the list of the styles

// Of the entries of a menu and of its submenus, empty when there is none that is known
std::string first_command(CtMenu& ctMenu, const std::string& uiList)
{
    std::string ret;
    CtMenu::for_each_ui_item(uiList, [&](const std::string& item, const std::string* pSubItems) {
        if (not ret.empty() or "separator" == item) return;
        const CtMenuAction* const pCommand = ctMenu.find_action(item);
        if (pSubItems) ret = first_command(ctMenu, *pSubItems);
        else if (str::startswith(item, CtMenu::MOVE_TO_PARENT) or (pCommand and pCommand->pAction)) ret = item;
    });
    return ret;
}

QFont label_font()
{
    // Qt may have another one for the buttons
    QFont font = QApplication::font();
    if (font.pointSizeF() > 0.) font.setPointSizeF(std::max(7., font.pointSizeF() * 0.87));
    return font;
}

void draw_small_arrow(QPainter& painter, const QPointF& centre, const QColor& colour)
{
    painter.setPen(QPen{colour, 1.3, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin});
    painter.drawPolyline(QPolygonF{{centre + QPointF{-3.5, -1.75}, centre + QPointF{0., 1.75}, centre + QPointF{3.5, -1.75}}});
}

QWidget* new_group_line(const int height)
{
    auto pLine = new QWidget;
    pLine->setAutoFillBackground(true);
    pLine->setBackgroundRole(QPalette::Dark); // the other lines of the window are too light to separate the groups
    pLine->setFixedSize(1, height);
    return pLine;
}

// The button that opens the File menu, in the colour of the accent
// The icon of the program, with the Help menu
class LogoButton : public QToolButton
{
public:
    explicit LogoButton(const QPixmap& logo) : _logo{logo} {
        setObjectName("strip_logo");
        setToolTip(CtMenu::mnemonic_remove(_("_Help")));
        setPopupMode(QToolButton::InstantPopup);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(TOP_BUTTON_HEIGHT, TOP_BUTTON_HEIGHT);
        setMenu(new QMenu{this});
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter{this};
        if (isEnabled() and (underMouse() or isDown() or menu()->isVisible())) {
            const CtStyleColours& colours = CtStyleColours::get(palette());
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(isDown() or menu()->isVisible() ? colours.line : colours.hover);
            painter.drawRoundedRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5), 6., 6.);
        }
        const QSizeF size = _logo.deviceIndependentSize();
        painter.drawPixmap(QPointF{(width() - size.width()) / 2., (height() - size.height()) / 2.}, _logo);
    }
private:
    const QPixmap _logo;
};

class FileButton : public QToolButton
{
public:
    FileButton() {
        setObjectName("strip_file");
        setText(_("File"));
        setPopupMode(QToolButton::InstantPopup);
        setFocusPolicy(Qt::NoFocus);
        setFixedHeight(TOP_BUTTON_HEIGHT - 2);
        setMenu(new QMenu{this});
    }
    QSize sizeHint() const override { return QSize{_font_metrics().horizontalAdvance(text()) + 26, TOP_BUTTON_HEIGHT - 2}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void paintEvent(QPaintEvent*) override {
        const CtStyleColours& colours = CtStyleColours::get(palette());
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        QColor fill = isEnabled() ? colours.accent : colours.quiet;
        if (underMouse() or isDown()) fill = fill.lighter(112);
        painter.setBrush(fill);
        painter.drawRoundedRect(rect(), 7., 7.);
        painter.setPen(colours.onAccent);
        painter.setFont(_bold_font());
        painter.drawText(rect(), Qt::AlignCenter, text());
    }
private:
    QFont _bold_font() const { QFont ret = font(); ret.setWeight(QFont::DemiBold); return ret; }
    QFontMetrics _font_metrics() const { return QFontMetrics{_bold_font()}; }
};

} // namespace

// ---- CtStripButton

CtStripButton::CtStripButton(const QIcon& icon, const CtString& label, const int iconSize)
{
    setIcon(icon);
    setText(label);
    setIconSize(QSize{iconSize, iconSize});
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    setAutoRaise(true);
    setMouseTracking(true);
    // the text keeps the keyboard
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void CtStripButton::set_on(const bool on)
{
    if (on == _isOn) return;
    _isOn = on;
    update();
}

void CtStripButton::set_command_enabled(const bool enabled)
{
    _isCommandEnabled = enabled;
    setEnabled(_isCommandEnabled and _isAllowed);
}

void CtStripButton::set_allowed(const bool allowed)
{
    _isAllowed = allowed;
    setEnabled(_isCommandEnabled and _isAllowed);
}

void CtStripButton::set_command_tool_tip(const QString& toolTip)
{
    _commandToolTip = toolTip;
    setToolTip(_whyNotAllowed.isEmpty() ? _commandToolTip : _commandToolTip + "\n" + _whyNotAllowed);
}

void CtStripButton::set_why_not_allowed(const QString& reason)
{
    if (reason == _whyNotAllowed) return;
    _whyNotAllowed = reason;
    set_command_tool_tip(_commandToolTip);
}

void CtStripButton::set_label_visible(const bool visible)
{
    if (visible == _isLabelVisible) return;
    _isLabelVisible = visible;
    updateGeometry();
    update();
}

/*static*/ int CtStripButton::height_with_label(const int iconSize)
{
    return 2 * BUTTON_MARGIN_TOP + iconSize + LABEL_GAP + QFontMetrics{label_font()}.height();
}

QSize CtStripButton::sizeHint() const
{
    const int arrow = menu() ? ARROW_WIDTH : 0;
    int width = iconSize().width() + arrow;
    if (_isLabelVisible) width = std::max(width, std::min(LABEL_MAX_WIDTH, QFontMetrics{label_font()}.horizontalAdvance(text()) + 1));
    return QSize{width + 2 * (_isLabelVisible ? BUTTON_MARGIN : BUTTON_MARGIN_ICON), minimumHeight() > 0 ? minimumHeight() : height_with_label(iconSize().height())};
}

void CtStripButton::initStyleOption(QStyleOptionToolButton* pOption) const
{
    QToolButton::initStyleOption(pOption);
    pOption->state.setFlag(QStyle::State_On, _isOn);
}

QRect CtStripButton::_icon_rect() const
{
    const int arrow = menu() ? ARROW_WIDTH : 0;
    const int iconX = (width() - iconSize().width() - arrow) / 2 + (Qt::RightToLeft == layoutDirection() ? arrow : 0);
    const int contents = iconSize().height() + (_isLabelVisible ? LABEL_GAP + QFontMetrics{label_font()}.height() : 0);
    return QRect{QPoint{iconX, (height() - contents) / 2}, iconSize()};
}

QRect CtStripButton::arrow_area() const
{
    if (not menu() or QToolButton::MenuButtonPopup != popupMode()) return {};
    // from the icon to the border. A click on the name is one on the button
    const QRect iconRect = _icon_rect();
    const int areaHeight = _isLabelVisible ? iconRect.bottom() + 1 + LABEL_GAP : height();
    if (Qt::RightToLeft == layoutDirection()) return QRect{0, 0, std::max(ARROW_AREA_MIN_WIDTH, iconRect.left()), areaHeight};
    const int left = std::min(iconRect.right() + 1, width() - ARROW_AREA_MIN_WIDTH);
    return QRect{left, 0, width() - left, areaHeight};
}

void CtStripButton::mousePressEvent(QMouseEvent* pEvent)
{
    if (Qt::LeftButton != pEvent->button() or not menu() or QToolButton::MenuButtonPopup != popupMode()) QToolButton::mousePressEvent(pEvent);
    else if (arrow_area().contains(pEvent->position().toPoint())) showMenu();
    else QAbstractButton::mousePressEvent(pEvent); // QToolButton has the arrow at the border, wherever it is drawn
}

void CtStripButton::mouseMoveEvent(QMouseEvent* pEvent)
{
    _set_over_arrow(arrow_area().contains(pEvent->position().toPoint()));
    QToolButton::mouseMoveEvent(pEvent);
}

void CtStripButton::enterEvent(QEnterEvent* pEvent)
{
    _set_over_arrow(arrow_area().contains(pEvent->position().toPoint()));
    QToolButton::enterEvent(pEvent);
}

void CtStripButton::_set_over_arrow(const bool isOver)
{
    if (isOver == _isOverArrow) return;
    _isOverArrow = isOver;
    update();
}

void CtStripButton::_paint_background(QPainter& painter) const
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    const bool isMenuOpen = menu() and menu()->isVisible();
    if (not _isOn and not (isEnabled() and underMouse()) and not isDown() and not isMenuOpen) return;
    const auto f_fill = [&](const QColor& colour) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(colour);
        painter.drawRoundedRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5), 6., 6.);
    };
    const QColor active = isDown() or isMenuOpen ? colours.line : colours.hover;
    const QRect arrow = arrow_area();
    if (_isOn or arrow.isNull()) {
        f_fill(_isOn ? colours.selection : active);
        return;
    }
    // The part that a click uses, and the other one lighter
    QColor other = colours.hover;
    other.setAlphaF(other.alphaF() * OTHER_PART_OPACITY);
    const bool isArrowActive = isMenuOpen or (_isOverArrow and not isDown());
    painter.save();
    painter.setClipRect(arrow);
    f_fill(isArrowActive ? active : other);
    painter.setClipRegion(QRegion{rect()} - arrow);
    f_fill(isArrowActive ? other : active);
    painter.restore();
}

void CtStripButton::paintEvent(QPaintEvent*)
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);
    _paint_background(painter);
    const QColor colour = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    const QColor textColour = isEnabled() and _isOn ? colours.accent : colour;
    const bool isRtl = Qt::RightToLeft == layoutDirection();
    const int arrow = menu() ? ARROW_WIDTH : 0;
    const int textHeight = QFontMetrics{label_font()}.height();
    const QRect iconRect = _icon_rect();
    icon().paint(&painter, iconRect, Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled, _isOn ? QIcon::On : QIcon::Off);
    if (menu()) {
        draw_small_arrow(painter, QPointF{isRtl ? iconRect.left() - arrow / 2. : iconRect.right() + 1 + arrow / 2. + 1., iconRect.center().y() + 1.}, textColour);
    }
    if (not _isLabelVisible) return;
    painter.setFont(label_font());
    painter.setPen(textColour);
    const QFontMetrics metrics{painter.font()};
    const QString shown = metrics.elidedText(text(), Qt::ElideRight, width() - 2 * BUTTON_MARGIN + 2);
    const int textWidth = metrics.horizontalAdvance(shown);
    const QRect textRect{(width() - textWidth) / 2, iconRect.bottom() + 1 + LABEL_GAP, textWidth + 1, textHeight};
    painter.drawText(textRect, static_cast<int>(Qt::AlignCenter) | Qt::TextDontClip | Qt::TextSingleLine, shown);
}

// ---- CtStripGroup

CtStripGroup::CtStripGroup(const QIcon& icon, const CtString& title, const int iconSize, const int priority)
 : _priority{priority}
 , _pBody{new QWidget{this}}
 , _pBox{new QHBoxLayout{_pBody}}
 , _pButton{new CtStripButton{icon, title, iconSize}}
{
    auto pLayout = new QHBoxLayout{this};
    pLayout->setContentsMargins(GROUP_MARGIN, 0, GROUP_MARGIN, 0);
    pLayout->setSpacing(0);
    _pBox->setContentsMargins(0, 0, 0, 0);
    _pBox->setSpacing(1);
    pLayout->addWidget(_pBody);
    // it looks as a button with a menu
    _pButton->setMenu(new QMenu{_pButton});
    _pButton->setPopupMode(QToolButton::DelayedPopup);
    _pButton->setToolTip(title);
    _pButton->hide();
    pLayout->addWidget(_pButton);
    _pButton->installEventFilter(this);
}

void CtStripGroup::add_button(CtStripButton* pButton)
{
    _buttons.push_back(pButton);
    add_widget(pButton);
}

void CtStripGroup::add_widget(QWidget* pWidget)
{
    _widgets.push_back(pWidget);
    _pBox->addWidget(pWidget);
}

void CtStripGroup::_show_labels(const bool visible)
{
    for (CtStripButton* pButton : _buttons) pButton->set_label_visible(visible);
}

void CtStripGroup::measure()
{
    const State state = _state;
    for (const State measured : {State::Labels, State::Icons}) {
        _show_labels(State::Labels == measured);
        int width = 2 * GROUP_MARGIN + _pBox->spacing() * (static_cast<int>(_widgets.size()) - 1);
        for (QWidget* pWidget : _widgets) {
            if (pWidget->isHidden() and pWidget->property("strip_left_out").toBool()) {
                width -= _pBox->spacing();
                continue;
            }
            pWidget->ensurePolished();
            if (QLayout* pInside = pWidget->layout()) pInside->invalidate();
            width += std::max(pWidget->minimumWidth(), pWidget->sizeHint().width());
        }
        _widths.at(static_cast<size_t>(measured)) = width;
    }
    _pButton->set_label_visible(true);
    _widths.at(static_cast<size_t>(State::Closed)) = 2 * GROUP_MARGIN + _pButton->sizeHint().width();
    _show_labels(State::Labels == state or _pPopup);
}

void CtStripGroup::set_state(const State state)
{
    if (state != _state) close_popup();
    _state = state;
    if (_pPopup) return;
    _show_labels(State::Labels == state);
    _pBody->setVisible(State::Closed != state);
    _pButton->setVisible(State::Closed == state);
    // now, and not after the layouts have heard of the change
    _pBox->invalidate();
    setFixedWidth(width_of(state));
    layout()->invalidate();
}

void CtStripGroup::open_popup()
{
    if (_pPopup) return;
    _pPopup = new QFrame{this, Qt::Popup};
    _pPopup->setObjectName("strip_popup");
    _pPopup->setFrameShape(QFrame::StyledPanel);
    auto pLayout = new QHBoxLayout{_pPopup};
    pLayout->setContentsMargins(6, 4, 6, 4);
    _show_labels(true);
    pLayout->addWidget(_pBody);
    _pBody->show();
    _pPopup->installEventFilter(this);
    _pPopup->adjustSize();
    QPoint place = _pButton->mapToGlobal(QPoint{Qt::RightToLeft == layoutDirection() ? _pButton->width() - _pPopup->width() : 0, _pButton->height() + 2});
    if (const QScreen* pScreen = _pButton->screen()) {
        const QRect available = pScreen->availableGeometry();
        place.setX(std::clamp(place.x(), available.left(), std::max(available.left(), available.right() + 1 - _pPopup->width())));
    }
    _pPopup->move(place);
    _pPopup->show();
}

void CtStripGroup::close_popup()
{
    if (_pPopup) _pPopup->close();
}

bool CtStripGroup::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (pObject == _pButton and QEvent::MouseButtonPress == pEvent->type()) {
        if (_pButton->isEnabled() and Qt::LeftButton == static_cast<QMouseEvent*>(pEvent)->button()) open_popup();
        return true;
    }
    if (pObject == _pPopup and QEvent::Hide == pEvent->type()) {
        // the controls go back to their place
        QFrame* const pPopup = _pPopup;
        _pPopup = nullptr;
        static_cast<QHBoxLayout*>(layout())->insertWidget(0, _pBody);
        pPopup->deleteLater();
        set_state(_state);
    }
    return QWidget::eventFilter(pObject, pEvent);
}

// ---- CtStripPage

CtStripPage::CtStripPage(const int height)
 : _pLayout{new QHBoxLayout{this}}
{
    _pLayout->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN_TOP, PAGE_MARGIN, PAGE_MARGIN_TOP);
    _pLayout->setSpacing(0);
    _pLayout->addStretch(1);
    setFixedHeight(height + 2 * PAGE_MARGIN_TOP);
    // the groups give the width that the window has, they do not ask for one
    _pLayout->setSizeConstraint(QLayout::SetNoConstraint);
    setMinimumWidth(1);
}

void CtStripPage::add_group(CtStripGroup* pGroup)
{
    if (not _groups.empty()) _pLayout->insertWidget(_pLayout->count() - 1, new_group_line(height() - 2 * PAGE_MARGIN_TOP - 4));
    _groups.push_back(pGroup);
    _pLayout->insertWidget(_pLayout->count() - 1, pGroup);
}

void CtStripPage::add_information(CtStripGroup* pGroup)
{
    _pInformation = pGroup;
    _groups.push_back(pGroup);
    _pLayout->addWidget(pGroup);
}

int CtStripPage::_width_of(const std::vector<CtStripGroup::State>& states) const
{
    int width = 2 * PAGE_MARGIN + static_cast<int>(_groups.size()) - 1;
    for (size_t i = 0; i < _groups.size(); ++i) width += _groups[i]->width_of(states[i]);
    return width;
}

void CtStripPage::_fit(const int width)
{
    using State = CtStripGroup::State;
    if (_groups.empty()) return;
    if (not _isMeasured) {
        for (CtStripGroup* pGroup : _groups) pGroup->measure();
        _isMeasured = true;
    }
    std::vector<size_t> order(_groups.size());
    std::iota(order.begin(), order.end(), 0u);
    std::stable_sort(order.begin(), order.end(), [this](const size_t a, const size_t b) { return _groups[a]->get_priority() > _groups[b]->get_priority(); });
    std::vector<State> states(_groups.size(), State::Labels);
    // the names of the buttons are more important
    if (_pInformation and _width_of(states) > width) states.back() = State::Closed;
    for (const State smaller : {State::Icons, State::Closed}) {
        for (const size_t i : order) {
            if (_width_of(states) <= width) break;
            if (_groups[i]->width_of(smaller) < _groups[i]->width_of(states[i])) states[i] = smaller;
        }
    }
    for (size_t i = 0; i < _groups.size(); ++i) _groups[i]->set_state(states[i]);
    _pLayout->invalidate();
    _pLayout->activate();
}

void CtStripPage::measure_again()
{
    _isMeasured = false;
    _fit(width());
}

void CtStripPage::resizeEvent(QResizeEvent* pEvent)
{
    QWidget::resizeEvent(pEvent);
    _fit(width());
}

// ---- CtToolStrip

/*static*/ std::vector<CtToolStrip::Tab> CtToolStrip::get_tabs()
{
    return {{"home", _("Home")}, {"insert", _("Insert")}, {"nodes", _("Tree")}, {"view", _("View")}};
}

/*static*/ std::string* CtToolStrip::get_ui_list(CtConfig* pCtConfig, const std::string& tabId)
{
    if ("file" == tabId) return &pCtConfig->toolStripFileUiList;
    if ("home" == tabId) return &pCtConfig->toolStripHomeUiList;
    if ("insert" == tabId) return &pCtConfig->toolStripInsertUiList;
    if ("nodes" == tabId) return &pCtConfig->toolStripNodesUiList;
    if ("view" == tabId) return &pCtConfig->toolStripViewUiList;
    return nullptr;
}

/*static*/ const char* CtToolStrip::get_default_ui_list(const std::string& tabId)
{
    if ("file" == tabId) return CtConst::TOOL_STRIP_FILE_DEFAULT;
    if ("home" == tabId) return CtConst::TOOL_STRIP_HOME_DEFAULT;
    if ("insert" == tabId) return CtConst::TOOL_STRIP_INSERT_DEFAULT;
    if ("nodes" == tabId) return CtConst::TOOL_STRIP_NODES_DEFAULT;
    return CtConst::TOOL_STRIP_VIEW_DEFAULT;
}

/*static*/ CtString CtToolStrip::get_label(const std::string& commandId, const std::string& menuName)
{
    const std::map<std::string, CtString> labels{
        {"paste_rich", _("Paste")}, {"cut_rich", _("Cut")}, {"copy_rich", _("Copy")}, {"paste_plain", _("Paste Text")},
        {STYLE_ITEM, _("Text")}, {"fmt_bold", _("Bold")}, {"fmt_italic", _("Italic")}, {"fmt_underline", _("Underline")},
        {"fmt_strikethrough", _("Strike")}, {"fmt_monospace", _("Mono")}, {"fmt_superscript", _("Super")}, {"fmt_subscript", _("Sub")},
        {"fmt_h1", _("Heading 1")}, {"fmt_h2", _("Heading 2")}, {"fmt_h3", _("Heading 3")}, {"fmt_h4", _("Heading 4")},
        {"fmt_small", _("Small")}, {"ChangeCaseSubMenu", _("Case")},
        {"fmt_color_fg", _("Color")}, {"fmt_color_bg", _("Highlight")}, {"fmt_clone", _("Copy Format")}, {"fmt_latest", _("Apply Format")}, {"fmt_rm", _("Clear")},
        {"fmt_highlight_code", _("Code")}, {"spellcheck_toggle", _("Spelling")},
        {"handle_bull_list", _("Bullets")}, {"handle_num_list", _("Numbers")}, {"handle_todo_list", _("To-Do")}, {"fmt_indent", _("Indent")}, {"fmt_unindent", _("Outdent")},
        {"fmt_justify_left", _("Left")}, {"fmt_justify_center", _("Center")}, {"fmt_justify_right", _("Right")}, {"fmt_justify_fill", _("Justify")}, {"tree_node_toggle_wrap", _("Wrap")},
        {"handle_image", _("Image")}, {"handle_table", _("Table")}, {"handle_embfile", _("File")}, {"toggle_drawing_mode", _("Drawing")},
        {"handle_link", _("Link")}, {"handle_anchor", _("Anchor")}, {"insert_toc", _("TOC")}, {"handle_latex", _("LaTeX")}, {"insert_special_char", _("Symbol")},
        {"insert_emoji", _("Emoji")}, {"insert_timestamp", _("Timestamp")}, {"insert_horiz_line", _("Line")},
        {"go_node_prev", _("Back")}, {"go_node_next", _("Forward")}, {"tree_add_node", _("Add Node")}, {"tree_add_subnode", _("Add Subnode")}, {"tree_dup_node", _("Duplicate")},
        {"tree_node_prop", _("Properties")}, {"tree_node_toggle_ro", _("Read Only")}, {"tree_node_protect", _("Protect")}, {"tree_browse_tags", _("Tags")}, {"tree_node_del", _("Delete")},
        {"TreeMoveSubMenu", _("Move")}, {"TreeSortSubMenu", _("Sort")}, {"TreeProtectSubMenu", _("Protect")},
        {"toggle_show_tree", _("Node Tree")}, {"toggle_show_timeline_panel", _("Timeline")}, {"toggle_show_statusbar", _("Status Bar")},
        {"nodes_all_expand", _("Expand All")}, {"nodes_all_collapse", _("Collapse All")}, {"toggle_fullscreen", _("Full Screen")},
        {"zoom_in", _("Zoom In")}, {"zoom_out", _("Zoom Out")}, {"zoom_reset", CtString{"100%"}},
        {"table_row_add", _("Add Row")}, {"table_column_add", _("Add Column")},
        {"img_link_edit", _("Link")}, {"img_link_dismiss", _("Remove Link")}, {"img_ocr", _("Scan Text")},
        {"img_save", _("Save As")}, {"img_cut", _("Cut")}, {"img_copy", _("Copy")}, {"img_crop", _("Crop")}, {"img_del", _("Delete")},
        {"ct_open_file", _("Open")}, {"ct_save", _("Save")}, {"act_undo", _("Undo")}, {"act_redo", _("Redo")}, {"export_pdf", _("PDF")}, {"find_in_allnodes", _("Find")},
    };
    const auto it = labels.find(commandId);
    if (it != labels.end()) return it->second;
    QString name = CtMenu::mnemonic_remove(menuName);
    while (name.endsWith('.') or name.endsWith(QChar{0x2026})) name.chop(1);
    return name;
}

CtToolStrip::CtToolStrip(CtMainWin* pCtMainWin, const FillMenu& fUndoMenu, const FillMenu& fRedoMenu, const FillMenu& fRecentDocsMenu, const FillMenu& fZoomMenu)
 : _pCtMainWin{pCtMainWin}
 , _pCtConfig{pCtMainWin->get_ct_config()}
 , _fUndoMenu{fUndoMenu}
 , _fRedoMenu{fRedoMenu}
 , _fRecentDocsMenu{fRecentDocsMenu}
 , _fZoomMenu{fZoomMenu}
{
    setObjectName("tool_strip");
    _timerStates.setSingleShot(true);
    _timerStates.setInterval(100);
    connect(&_timerStates, &QTimer::timeout, this, [this]() { update_states(); });
    _timerValue.setSingleShot(true);
    _timerValue.setInterval(400);
    connect(&_timerValue, &QTimer::timeout, this, [this]() { save_waiting_value(); });
    _timerReadText.setInterval(200);
    connect(&_timerReadText, &QTimer::timeout, this, [this]() { _show_text_state(); });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* pNew) {
        if (pNew and pNew->window() == _pCtMainWin) update_states_later();
    });
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto pLayout = new QVBoxLayout{this};
    pLayout->setContentsMargins(0, 0, 0, 1); // the line below
    pLayout->setSpacing(0);
    rebuild();
    auto pShortcut = new QShortcut{QKeySequence{Qt::ALT | Qt::Key_F}, this};
    pShortcut->setContext(Qt::WindowShortcut);
    connect(pShortcut, &QShortcut::activated, this, [this]() {
        if (isVisible() and isEnabled()) _pFile->showMenu();
    });
}

QIcon CtToolStrip::_icon(const std::string& commandId, const std::string& image) const
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    const QIcon icon = CtIcons::line_icon(commandId, image, colours.text, colours.accent, palette().color(QPalette::Disabled, QPalette::WindowText));
    return icon.isNull() and not image.empty() ? CtIcons::icon(image) : icon;
}

// Of a group that was opened to use this control
void CtToolStrip::_close_group_of(QWidget* pWidget)
{
    for (; pWidget and pWidget != this; pWidget = pWidget->parentWidget()) {
        if (auto pGroup = qobject_cast<CtStripGroup*>(pWidget)) pGroup->close_popup();
    }
}

void CtToolStrip::_run(const std::string& commandId, QWidget* pButton)
{
    CtMenuAction* const pAction = _pCtMainWin->get_ct_menu().find_action(commandId);
    if (not pAction or not pAction->pAction) return;
    _act_on_object(pButton, [pAction]() { pAction->pAction->trigger(); });
}

CtStripButton* CtToolStrip::_new_button(const std::string& commandId, const bool withLabel/*= true*/)
{
    CtMenu& ctMenu = _pCtMainWin->get_ct_menu();
    const CtMenuAction* const pCommand = ctMenu.find_action(commandId);
    if (not pCommand or not pCommand->pAction) return nullptr;
    QAction* const pAction = pCommand->pAction;
    auto pButton = new CtStripButton{_icon(commandId, pCommand->image), get_label(commandId, pCommand->name), withLabel ? _pCtConfig->toolStripIconSize : TOP_ICON_SIZE};
    pButton->setObjectName(QString::fromStdString(commandId));
    if (not withLabel) {
        pButton->set_label_visible(false);
        pButton->setFixedHeight(TOP_BUTTON_HEIGHT);
    }
    const auto f_update = [pButton, pAction]() {
        pButton->set_command_enabled(pAction->isEnabled());
        pButton->set_command_tool_tip(pAction->toolTip());
        if (pAction->isCheckable()) pButton->set_on(pAction->isChecked());
    };
    f_update();
    connect(pAction, &QAction::changed, pButton, f_update);
    connect(pButton, &QToolButton::clicked, this, [this, pButton, commandId]() { _run(commandId, pButton); });
    pButton->setAutoRepeat("zoom_in" == commandId or "zoom_out" == commandId); // while it is held down
    if ("act_undo" == commandId) _new_menu_button(pButton, _fUndoMenu, true/*split*/);
    else if ("act_redo" == commandId) _new_menu_button(pButton, _fRedoMenu, true/*split*/);
    else if ("ct_open_file" == commandId) _new_menu_button(pButton, _fRecentDocsMenu, true/*split*/);
    else if ("zoom_reset" == commandId) _new_menu_button(pButton, _fZoomMenu, true/*split*/, new CtValuesMenu{pButton, false/*isAbove*/});
    _buttons[commandId].push_back(pButton);
    return pButton;
}

// For an item of the lists of the tabs: the button of a command, with an arrow when it has a menu too, or one
// that only opens a menu. Null when there is nothing to show
CtStripButton* CtToolStrip::_new_list_button(const std::string& id, const std::string* pMenuItems)
{
    CtMenu& ctMenu = _pCtMainWin->get_ct_menu();
    const std::string firstCommand = pMenuItems ? first_command(ctMenu, *pMenuItems) : "";
    const auto f_fill = [this, items = pMenuItems ? *pMenuItems : std::string{}](QMenu* pMenu) { _fill_command_menu(pMenu, items); };
    const CtMenuAction* const pCommand = ctMenu.find_action(id);
    if (pCommand and pCommand->pAction) {
        CtStripButton* const pButton = _new_button(id);
        if (not firstCommand.empty() and not pButton->menu()) _new_menu_button(pButton, f_fill, true/*split*/);
        return pButton;
    }
    CtStripButton* pButton{nullptr};
    if (not pMenuItems and str::startswith(id, CtMenu::MOVE_TO_PARENT)) {
        const CtString text = CtMenu::move_to_parent_text(id);
        pButton = new CtStripButton{_icon("", "ct_go-jump"), text, _pCtConfig->toolStripIconSize};
        pButton->set_command_tool_tip(text);
        connect(pButton, &QToolButton::clicked, this, [this, id, pButton]() { _act_on_object(pButton, [this, id]() { _pCtMainWin->get_ct_menu().move_to_parent(id); }); });
    }
    else if (not firstCommand.empty()) {
        // one that the user has made has the icon of its first command
        const CtMenuAction* const pFirst = ctMenu.find_action(firstCommand);
        const QIcon icon = "TreeSortSubMenu" == id ? _icon("", "strip_sort") : pCommand ? _icon(id, pCommand->image) :
                           pFirst ? _icon(firstCommand, pFirst->image) : _icon("", "ct_go-jump");
        pButton = new CtStripButton{icon, get_label(id, pCommand ? pCommand->name : str::replace(id, "_", "__")), _pCtConfig->toolStripIconSize};
        pButton->set_command_tool_tip(pCommand ? CtMenu::mnemonic_remove(pCommand->name) : CtString{id});
        _new_menu_button(pButton, f_fill, false/*split*/);
    }
    if (not pButton) return nullptr;
    pButton->setObjectName(QString::fromStdString(id));
    _buttons[id].push_back(pButton);
    return pButton;
}

// With a list to choose from. When it is split, the button does something without the list too
CtStripButton* CtToolStrip::_new_menu_button(CtStripButton* pButton, const FillMenu& fFill, const bool split, QMenu* pMenu/*= nullptr*/)
{
    if (not pMenu) pMenu = new QMenu{pButton};
    if (fFill) connect(pMenu, &QMenu::aboutToShow, pMenu, [pMenu, fFill]() {
        pMenu->clear();
        fFill(pMenu);
    });
    pButton->setMenu(pMenu);
    pButton->setPopupMode(split ? QToolButton::MenuButtonPopup : QToolButton::InstantPopup);
    return pButton;
}

void CtToolStrip::_build_top_row(QHBoxLayout* pRow)
{
    pRow->setContentsMargins(6, 0, 8, 0);
    pRow->setSpacing(2);
    const bool isDark = palette().color(QPalette::Window).lightness() < 128;
    // the dark cherry cannot be seen on a dark strip
    _pLogo = new LogoButton{CtIcons::pixmap(isDark ? "morello-tile" : CtConst::APP_BIN_NAME, 26, devicePixelRatioF())};
    pRow->addWidget(_pLogo);
    pRow->addSpacing(2);
    _pFile = new FileButton;
    pRow->addWidget(_pFile);
    pRow->addSpacing(4);
    _goButtons.clear();
    for (const char* commandId : {"go_node_prev", "go_node_next"}) {
        if (CtStripButton* pButton = _new_button(commandId, false/*withLabel*/)) _goButtons.push_back(pButton);
    }
    _goButtons.push_back(new_group_line(TOP_BUTTON_HEIGHT - 10));
    for (QWidget* pWidget : _goButtons) pRow->addWidget(pWidget);
    for (const char* commandId : {"ct_save", "act_undo", "act_redo"}) {
        if (CtStripButton* pButton = _new_button(commandId, false/*withLabel*/)) pRow->addWidget(pButton);
    }
    pRow->addSpacing(4);
    _pTabBar = new QTabBar;
    _pTabBar->setObjectName("strip_tabs");
    _pTabBar->setDrawBase(false);
    _pTabBar->setExpanding(false);
    _pTabBar->setFocusPolicy(Qt::NoFocus);
    _pTabBar->setUsesScrollButtons(true);
    _pTabBar->setElideMode(Qt::ElideNone);
    _pTabBar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    _pTabBar->installEventFilter(this);
    pRow->addWidget(_pTabBar, 1);
    _pFind = new QLineEdit;
    _pFind->setObjectName("strip_find");
    _pFind->setPlaceholderText(_("Find in all nodes"));
    _pFind->setToolTip(_("Find in all nodes"));
    _pFind->setFocusPolicy(Qt::ClickFocus);
    _pFind->setFixedHeight(28);
    _pFind->addAction(_icon("find_in_allnodes", "ct_find_all"), QLineEdit::LeadingPosition);
    _pFind->installEventFilter(this);
    connect(_pFind, &QLineEdit::returnPressed, this, [this]() {
        if (not _pFind->text().isEmpty()) _pCtMainWin->get_ct_actions()->find_text_in_all_nodes(CtString{_pFind->text()});
    });
    // The window with all the options, and with what is typed here
    QAction* const pOptions = _pFind->addAction(_icon("tree_node_prop", "ct_cherry_edit"), QLineEdit::TrailingPosition);
    pOptions->setObjectName("strip_find_options");
    connect(pOptions, &QAction::triggered, this, [this]() { _pCtMainWin->get_ct_actions()->find_in_multiple_nodes_act(CtString{_pFind->text()}); });
    if (const CtMenuAction* const pCommand = _pCtMainWin->get_ct_menu().find_action("find_in_allnodes")) {
        const auto f_update = [this, pOptions]() {
            const QString shortcut = _pCtMainWin->get_ct_menu().get_shortcut_text("find_in_allnodes");
            pOptions->setToolTip(QString{_("Search options")} + (shortcut.isEmpty() ? QString{} : " (" + shortcut + ")"));
        };
        f_update();
        connect(pCommand->pAction, &QAction::changed, pOptions, f_update);
    }
    pRow->addWidget(_pFind);
    _pFindButton = _new_button("find_in_allnodes", false/*withLabel*/);
    if (_pFindButton) {
        _pFindButton->setObjectName("strip_find_button");
        pRow->addWidget(_pFindButton);
    }
}

// The field for the search, or only its icon when the tabs need the room. In a very narrow window
// also without Back and Forward
void CtToolStrip::_place_find_field()
{
    if (not _pFindButton) return;
    int needed = 16 + 26 + 12 + _pFile->sizeHint().width() + 24;
    for (const char* commandId : {"ct_save", "act_undo", "act_redo"}) {
        if (const CtStripButton* pButton = get_button(commandId)) needed += pButton->sizeHint().width() + 2;
    }
    int tabs{0};
    for (int i = 0; i < _pTabBar->count(); ++i) tabs += _pTabBar->tabRect(i).width();
    needed += tabs;
    int goButtons{0};
    for (const QWidget* pWidget : _goButtons) goButtons += std::max(pWidget->minimumWidth(), pWidget->sizeHint().width()) + 2;
    const bool hasGoButtons = width() >= needed + goButtons + _pFindButton->sizeHint().width();
    for (QWidget* pWidget : _goButtons) pWidget->setVisible(hasGoButtons);
    if (hasGoButtons) needed += goButtons;
    needed += FIND_MIN_WIDTH;
    const bool hasRoom = width() >= needed;
    _pFind->setVisible(hasRoom);
    _pFindButton->setVisible(not hasRoom);
    if (hasRoom) _pFind->setFixedWidth(std::min(FIND_MAX_WIDTH, FIND_MIN_WIDTH + width() - needed));
}

QComboBox* CtToolStrip::_new_style_combo()
{
    auto pStyle = new QComboBox;
    pStyle->setObjectName("strip_style");
    pStyle->setFocusPolicy(Qt::NoFocus);
    pStyle->setToolTip(_("Style of the Text"));
    for (const auto& [name, scale] : std::vector<std::pair<CtString, const char*>>{
            {_("Normal"), ""}, {_("Heading 1"), CtConst::TAG_PROP_VAL_H1}, {_("Heading 2"), CtConst::TAG_PROP_VAL_H2}, {_("Heading 3"), CtConst::TAG_PROP_VAL_H3},
            {_("Heading 4"), CtConst::TAG_PROP_VAL_H4}, {_("Small"), CtConst::TAG_PROP_VAL_SMALL}}) {
        pStyle->addItem(name, QString{scale});
    }
    // This one asks for the language, and is never the style that is shown
    pStyle->insertSeparator(pStyle->count());
    pStyle->addItem(CtString{_("Code")} + "...", QString{CODE_ITEM});
    pStyle->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    connect(pStyle, &QComboBox::activated, this, [this, pStyle](const int index) {
        const CtString scale{pStyle->itemData(index).toString()};
        if (CODE_ITEM == scale.raw()) {
            update_states();
            _run(CODE_ITEM, pStyle);
            return;
        }
        _act_on_object(pStyle, [this, &scale]() { _pCtMainWin->get_ct_actions()->set_text_scale(scale); });
    });
    return pStyle;
}

CtStripPage* CtToolStrip::_new_page(const std::string& tabId)
{
    auto pPage = new CtStripPage{CtStripButton::height_with_label(_pCtConfig->toolStripIconSize)};
    pPage->setObjectName("strip_page_" + QString::fromStdString(tabId));
    _pPages->addWidget(pPage);
    _pages[tabId] = pPage;
    return pPage;
}

void CtToolStrip::_build_page(const std::string& tabId, const std::string& uiList)
{
    CtStripPage* const pPage = _new_page(tabId);
    // The groups that are more used keep their buttons longer. In Home it is the one of the text
    static const std::map<std::string, std::vector<int>> priorities{{"home", {5, 1, 2, 3, 4}}, {"insert", {1, 4, 2, 3}}, {"nodes", {1, 2, 3}}};
    const auto itPriorities = priorities.find(tabId);
    std::vector<std::pair<std::string, std::optional<std::string>>> items; // with the entries of their menus
    int index{0};
    const auto f_end_group = [&]() {
        std::vector<QWidget*> widgets;
        for (const auto& [id, menu] : items) {
            if (STYLE_ITEM == id) widgets.push_back(_pStyle = _new_style_combo());
            else if (CtStripButton* pButton = _new_list_button(id, menu ? &*menu : nullptr)) widgets.push_back(pButton);
        }
        items.clear();
        if (widgets.empty()) return;
        const auto pFirst = qobject_cast<const CtStripButton*>(widgets.front()); // null for the list of styles
        const int priority = itPriorities != priorities.end() and index < static_cast<int>(itPriorities->second.size()) ?
                             itPriorities->second[static_cast<size_t>(index)] : index + 1;
        ++index;
        auto pGroup = new CtStripGroup{pFirst ? pFirst->icon() : _icon("strip_text", ""),
                                       pFirst ? CtString{pFirst->text()} : get_label(STYLE_ITEM, ""), _pCtConfig->toolStripIconSize, priority};
        for (QWidget* pWidget : widgets) {
            if (auto pButton = qobject_cast<CtStripButton*>(pWidget)) pGroup->add_button(pButton);
            else pGroup->add_widget(pWidget);
        }
        pPage->add_group(pGroup);
    };
    CtMenu::for_each_ui_item(uiList, [&](const std::string& item, const std::string* pSubItems) {
        if ("separator" == item) f_end_group();
        else if ("toggle_show_timeline_panel" != item or _pCtConfig->timelineEnabled) {
            items.emplace_back(item, pSubItems ? std::optional<std::string>{*pSubItems} : std::nullopt);
        }
    });
    f_end_group();
    if ("nodes" == tabId) {
        _pNodeDates = _new_information_label("strip_node_dates");
        _add_information(pPage, {_pNodeDates});
    }
}

void CtToolStrip::rebuild()
{
    save_waiting_value();
    const std::string currentTab = get_current_tab();
    const QString searched = _pFind ? _pFind->text() : QString{};
    _pCtConfig->toolStripIconSize = *std::min_element(ICON_SIZES.begin(), ICON_SIZES.end(), [this](const int a, const int b) {
        return std::abs(a - _pCtConfig->toolStripIconSize) < std::abs(b - _pCtConfig->toolStripIconSize);
    });
    if (_pRoot) {
        // one of its buttons may be the one that started this
        _pRoot->hide();
        layout()->removeWidget(_pRoot);
        for (const auto& [id, buttons] : _buttons) for (CtStripButton* pButton : buttons) pButton->setObjectName({});
        for (QWidget* pWidget : _pRoot->findChildren<QWidget*>()) pWidget->removeEventFilter(this);
        _pRoot->deleteLater();
    }
    _pages.clear();
    _buttons.clear();
    _pStyle = nullptr;
    _pNodeDates = nullptr;
    _objectControls.clear();
    _table = TableControls{};
    _picture = PictureControls{};
    _pRoot = new QWidget;
    auto pColumn = new QVBoxLayout{_pRoot};
    pColumn->setContentsMargins(0, 0, 0, 0);
    pColumn->setSpacing(0);
    auto pTop = new QWidget;
    pTop->setFixedHeight(TOP_ROW_HEIGHT);
    auto pRow = new QHBoxLayout{pTop};
    _build_top_row(pRow);
    pColumn->addWidget(pTop);
    _pPages = new QStackedWidget;
    _pPages->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    pColumn->addWidget(_pPages);
    for (const Tab& tab : get_tabs()) {
        const std::string& uiList = *get_ui_list(_pCtConfig, tab.id);
        _build_page(tab.id, uiList.empty() ? get_default_ui_list(tab.id) : uiList);
        _pTabBar->setTabData(_pTabBar->addTab(tab.name), QString::fromStdString(tab.id));
    }
    _build_table_page();
    _build_picture_page();
    connect(_pTabBar, &QTabBar::currentChanged, this, [this]() {
        update_states_later();
        if (CtStripPage* pPage = get_page(get_current_tab())) _pPages->setCurrentWidget(pPage);
        _colour_tabs();
    });
    layout()->addWidget(_pRoot);
    rebuild_file_menu();
    _pFind->setText(searched);
    Q_EMIT _pTabBar->currentChanged(_pTabBar->currentIndex());
    update_context();
    set_current_tab(currentTab);
    set_page_visible(_pCtConfig->toolStripPageVisible);
    // In a window that is open the layout would show it later, and the strip would be empty until then
    _pRoot->show();
    layout()->activate();
    _place_find_field();
    update_states();
}

void CtToolStrip::_colour_tabs()
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    for (int i = 0; i < _pTabBar->count(); ++i) {
        // the ones of what the cursor is on stand out, because they come and go
        const bool isOfObject = not get_ui_list(_pCtConfig, _pTabBar->tabData(i).toString().toStdString());
        _pTabBar->setTabTextColor(i, isOfObject or i == _pTabBar->currentIndex() ? colours.accent : colours.text);
    }
}

void CtToolStrip::rebuild_file_menu()
{
    _pCtMainWin->get_ct_menu().fill_file_menu(_pFile->menu());
    _pCtMainWin->get_ct_menu().fill_help_menu(_pLogo->menu());
}

void CtToolStrip::update_states()
{
    update_context();
    const auto f_set = [this](const char* commandId, const bool on) {
        const auto it = _buttons.find(commandId);
        if (it != _buttons.end()) for (CtStripButton* pButton : it->second) pButton->set_on(on);
    };
    f_set("toggle_show_tree", _pCtConfig->treeVisible);
    f_set("toggle_show_timeline_panel", _pCtConfig->timelinePanelVisible);
    f_set("toggle_show_statusbar", _pCtConfig->statusbarVisible);
    f_set("toggle_fullscreen", _pCtMainWin->isFullScreen());
    f_set("spellcheck_toggle", _pCtConfig->enableSpellCheck);
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    f_set("tree_node_toggle_ro", currIter and currIter.get_node_read_only());
    f_set("tree_node_toggle_wrap", currIter and currIter.get_node_line_wrap());
    _show_information("nodes", _pNodeDates, currIter ? CtDialogs::dates_text(currIter.get_node_creating_time(), currIter.get_node_modification_time(),
                                                                             _pCtConfig->timestampFormat) : CtString{});
    // In the page or in the cell where the cursor is
    if (not is_page_visible() or not isVisible()) return;
    const CtActions::FormatState format = _pCtMainWin->get_ct_actions()->get_format_state();
    // Only lines that go on in the next one can be filled. The ones of the cells of a table always wrap
    const bool canFill = QTextEdit::NoWrap != _pCtMainWin->active_text_view().lineWrapMode();
    _pCtMainWin->get_ct_menu().set_sensitive("fmt_justify_fill", canFill);
    const auto itFill = _buttons.find("fmt_justify_fill");
    if (itFill != _buttons.end()) for (CtStripButton* pButton : itFill->second) {
        pButton->set_allowed(canFill);
        pButton->set_why_not_allowed(canFill ? CtString{} : _("Disabled because Wrap Lines is off in the Node Properties"));
    }
    for (const char* commandId : {"fmt_bold", "fmt_italic", "fmt_underline", "fmt_strikethrough", "fmt_monospace", "fmt_superscript", "fmt_subscript",
                                  "fmt_small", "fmt_h1", "fmt_h2", "fmt_h3", "fmt_h4", "fmt_justify_left", "fmt_justify_center",
                                  "fmt_justify_right", "fmt_justify_fill", "handle_bull_list", "handle_num_list", "handle_todo_list"}) {
        f_set(commandId, 0u != format.commands.count(commandId));
    }
    if (_pStyle) {
        // CherryTree has two more headings, that are not in the list. Without any, the text has several styles
        _pStyle->setPlaceholderText(not format.scale ? CtString{} :
                                    CtConst::TAG_PROP_VAL_H5 == *format.scale ? CtString{_("Heading 5")} :
                                    CtConst::TAG_PROP_VAL_H6 == *format.scale ? CtString{_("Heading 6")} : CtString{});
        _pStyle->setCurrentIndex(format.scale ? _pStyle->findData(QString::fromStdString(*format.scale)) : -1);
    }
}

void CtToolStrip::update_states_later()
{
    _timerStates.start();
}

std::string CtToolStrip::get_current_tab() const
{
    return _pTabBar ? _pTabBar->tabData(_pTabBar->currentIndex()).toString().toStdString() : "";
}

void CtToolStrip::set_current_tab(const std::string& tabId)
{
    for (int i = 0; i < _pTabBar->count(); ++i) {
        if (_pTabBar->tabData(i).toString().toStdString() == tabId) _pTabBar->setCurrentIndex(i);
    }
}

CtStripPage* CtToolStrip::get_page(const std::string& tabId) const
{
    const auto it = _pages.find(tabId);
    return it != _pages.end() ? it->second : nullptr;
}

CtStripButton* CtToolStrip::get_button(const std::string& commandId) const
{
    const auto it = _buttons.find(commandId);
    return it != _buttons.end() ? it->second.front() : nullptr;
}

bool CtToolStrip::is_page_visible() const
{
    return not _pPages->isHidden();
}

void CtToolStrip::set_page_visible(const bool visible)
{
    _pCtConfig->toolStripPageVisible = visible;
    _pPages->setVisible(visible);
    if (visible) update_states_later();
    int pageHeight{0};
    if (visible) for (const auto& [id, pPage] : _pages) pageHeight = pPage->height();
    setFixedHeight(TOP_ROW_HEIGHT + pageHeight + 1/*the line below*/);
    update();
}

void CtToolStrip::paintEvent(QPaintEvent*)
{
    const CtStyleColours& colours = CtStyleColours::get(palette());
    QPainter painter{this};
    painter.fillRect(rect(), colours.strip);
    painter.fillRect(QRect{0, 0, width(), TOP_ROW_HEIGHT}, colours.tabs);
    painter.fillRect(QRect{0, height() - 1, width(), 1}, colours.line);
}

void CtToolStrip::resizeEvent(QResizeEvent* pEvent)
{
    QWidget::resizeEvent(pEvent);
    _place_find_field();
}

bool CtToolStrip::event(QEvent* pEvent)
{
    const bool ret = QWidget::event(pEvent);
    const QEvent::Type type = pEvent->type();
    // the icons have the colour of the text, and the widths come from the font
    if (QEvent::PaletteChange == type or QEvent::FontChange == type or QEvent::ApplicationFontChange == type) _rebuild_later();
    return ret;
}

void CtToolStrip::_rebuild_later()
{
    if (_isRebuildWaiting) return;
    _isRebuildWaiting = true;
    QMetaObject::invokeMethod(this, [this]() {
        _isRebuildWaiting = false;
        rebuild();
    }, Qt::QueuedConnection);
}

bool CtToolStrip::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (pObject == _pTabBar and (QEvent::MouseButtonPress == pEvent->type() or QEvent::MouseButtonDblClick == pEvent->type())) {
        const auto pMouse = static_cast<QMouseEvent*>(pEvent);
        if (Qt::LeftButton == pMouse->button() and _pTabBar->tabAt(pMouse->position().toPoint()) >= 0) {
            if (QEvent::MouseButtonPress == pEvent->type()) {
                _wasPageVisible = is_page_visible();
                if (not _wasPageVisible) set_page_visible(true);
            }
            else {
                // the first click has shown it when it was hidden
                if (_wasPageVisible) set_page_visible(false);
                return true;
            }
        }
    }
    if (pObject == _pFind and QEvent::KeyPress == pEvent->type() and Qt::Key_Escape == static_cast<QKeyEvent*>(pEvent)->key()) {
        _give_focus_back();
        return true;
    }
    return QWidget::eventFilter(pObject, pEvent);
}
