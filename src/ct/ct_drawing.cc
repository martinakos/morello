/*
 * ct_drawing.cc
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

#include "ct_drawing.h"
#include "ct_cairo.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_drawing_commands.h"
#include "ct_i18n.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_style.h"
#include "ct_status_bar.h"
#include "ct_text_view.h"
#include <QAbstractButton>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QHBoxLayout>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QShortcut>
#include <QToolButton>
#include <algorithm>
#include <cmath>
#include <map>

// A line or a text of a drawing, and what is filled, as they are on the page of the theme. An export has no pConfig
static std::string shown_line(const CtConfig* pConfig, const std::string& color) { return pConfig ? pConfig->shown_ink(color) : color; }
static std::string shown_fill(const CtConfig* pConfig, const std::string& color) { return pConfig ? pConfig->shown_surface(color) : color; }

// Black when it is not a colour, as can be in a damaged document
static void parseColor(const std::string& text, double& r, double& g, double& b)
{
    CtColor color;
    if (not color.set(text)) color = CtColor{0.0, 0.0, 0.0};
    r = color.get_red();
    g = color.get_green();
    b = color.get_blue();
}

// The size of the text of a stroke
static void measureText(const CtDrawingStroke& stroke, const double fontSize, int& width, int& height)
{
    static QImage image{1, 1, QImage::Format_ARGB32_Premultiplied};
    CtCairo cairo{image};
    CtPangoLayout layout{cairo};
    layout.set_text(stroke.textContent);
    layout.set_font(stroke.fontFamily, fontSize);
    layout.get_pixel_size(width, height);
}

// Outlines of the union of rectangles, as closed loops of corners going clockwise
// on screen (holes anticlockwise): the cells of the grid made by all rectangle edges
// are marked inside or outside, and the edges between the two are linked into loops
static std::vector<std::vector<std::pair<double, double>>> unionOutlines(const std::vector<QRect>& rects)
{
    std::vector<int> xs, ys;
    for (const auto& r : rects) {
        if (r.width() <= 0 or r.height() <= 0) continue;
        xs.push_back(r.x());
        xs.push_back(r.x() + r.width());
        ys.push_back(r.y());
        ys.push_back(r.y() + r.height());
    }
    std::vector<std::vector<std::pair<double, double>>> loops;
    if (xs.empty()) return loops;
    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
    const int nx = static_cast<int>(xs.size()) - 1;
    const int ny = static_cast<int>(ys.size()) - 1;
    std::vector<char> inside(static_cast<size_t>(nx) * ny, 0);
    for (const auto& r : rects) {
        if (r.width() <= 0 or r.height() <= 0) continue;
        const int i0 = std::lower_bound(xs.begin(), xs.end(), r.x()) - xs.begin();
        const int i1 = std::lower_bound(xs.begin(), xs.end(), r.x() + r.width()) - xs.begin();
        const int j0 = std::lower_bound(ys.begin(), ys.end(), r.y()) - ys.begin();
        const int j1 = std::lower_bound(ys.begin(), ys.end(), r.y() + r.height()) - ys.begin();
        for (int j = j0; j < j1; ++j) {
            for (int i = i0; i < i1; ++i) inside[static_cast<size_t>(j) * nx + i] = 1;
        }
    }
    auto isInside = [&](int i, int j) {
        return i >= 0 and j >= 0 and i < nx and j < ny and inside[static_cast<size_t>(j) * nx + i];
    };
    // edges between grid corners, with the inside on their right on screen
    const int stride = nx + 1;
    std::multimap<int, int> edges;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            if (not isInside(i, j)) continue;
            const int tl = j * stride + i, tr = tl + 1, bl = tl + stride, br = bl + 1;
            if (not isInside(i, j - 1)) edges.emplace(tl, tr);
            if (not isInside(i + 1, j)) edges.emplace(tr, br);
            if (not isInside(i, j + 1)) edges.emplace(br, bl);
            if (not isInside(i - 1, j)) edges.emplace(bl, tl);
        }
    }
    // every corner has as many edges in as out, so following edges always comes back
    while (not edges.empty()) {
        std::vector<int> corners;
        auto it = edges.begin();
        const int first = it->first;
        int next = it->second;
        corners.push_back(first);
        edges.erase(it);
        while (next != first) {
            corners.push_back(next);
            it = edges.find(next);
            next = it->second;
            edges.erase(it);
        }
        // keep only the corners where the direction turns
        std::vector<std::pair<double, double>> loop;
        const size_t n = corners.size();
        for (size_t k = 0; k < n; ++k) {
            const int a = corners[(k + n - 1) % n], b = corners[k], c = corners[(k + 1) % n];
            const int dx1 = b % stride - a % stride, dy1 = b / stride - a / stride;
            const int dx2 = c % stride - b % stride, dy2 = c / stride - b / stride;
            if (dx1 * dy2 - dy1 * dx2 != 0) {
                loop.emplace_back(xs[b % stride], ys[b / stride]);
            }
        }
        if (loop.size() >= 4) loops.push_back(std::move(loop));
    }
    return loops;
}

// A closed outline with every corner rounded, outward or inward alike
static void roundedOutlinePath(CtCairo& cr,
                               const std::vector<std::pair<double, double>>& loop,
                               double radius, double dx, double dy)
{
    constexpr double kappa = 0.5523; // cubic curve close to a quarter circle
    const size_t n = loop.size();
    cr.begin_new_sub_path();
    for (size_t k = 0; k < n; ++k) {
        const auto& a = loop[(k + n - 1) % n];
        const auto& b = loop[k];
        const auto& c = loop[(k + 1) % n];
        const double lenIn = std::hypot(b.first - a.first, b.second - a.second);
        const double lenOut = std::hypot(c.first - b.first, c.second - b.second);
        // half of each edge at most, so that the curves of two corners do not cross
        const double r = std::min({radius, lenIn / 2.0, lenOut / 2.0});
        const double x1 = b.first - (b.first - a.first) / lenIn * r;
        const double y1 = b.second - (b.second - a.second) / lenIn * r;
        const double x2 = b.first + (c.first - b.first) / lenOut * r;
        const double y2 = b.second + (c.second - b.second) / lenOut * r;
        if (k == 0) cr.move_to(x1 - dx, y1 - dy);
        else cr.line_to(x1 - dx, y1 - dy);
        cr.curve_to(x1 + (b.first - x1) * kappa - dx, y1 + (b.second - y1) * kappa - dy,
                     x2 + (b.first - x2) * kappa - dx, y2 + (b.second - y2) * kappa - dy,
                     x2 - dx, y2 - dy);
    }
    cr.close_path();
}

static void applyLineStyle(CtCairo& cr, CtDrawingLineStyle style, double lineWidth)
{
    switch (style) {
    case CtDrawingLineStyle::Dashed: {
        std::vector<double> d{lineWidth * 3.0, lineWidth * 3.0};
        cr.set_dash(d, 0.0);
        break;
    }
    case CtDrawingLineStyle::Dotted: {
        std::vector<double> d{lineWidth, lineWidth * 3.0};
        cr.set_dash(d, 0.0);
        break;
    }
    case CtDrawingLineStyle::DashDot: {
        std::vector<double> d{lineWidth * 3.0, lineWidth * 2.5, lineWidth, lineWidth * 2.5};
        cr.set_dash(d, 0.0);
        break;
    }
    case CtDrawingLineStyle::Solid:
    default:
        cr.unset_dash();
        break;
    }
}

std::optional<CtDrawingCanvas> CtDrawingOverlay::_clipboard;
std::vector<CtDrawingStroke> CtDrawingOverlay::_strokeClipboard;

void CtDrawingOverlay::setClipboard(const CtDrawingCanvas& c)
{
    _clipboard.reset();
    if (not qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        _clipboard = c;
        return;
    }
    QClipboard* const pClipboard = QGuiApplication::clipboard();
    static bool connected{false};
    if (not connected) {
        connected = true;
        // Something else was copied
        QObject::connect(pClipboard, &QClipboard::dataChanged, pClipboard, [pClipboard]() {
            const QMimeData* const pMime = pClipboard->mimeData();
            if (not pMime or not pMime->hasFormat(CLIPBOARD_TARGET)) _clipboard.reset();
        });
    }
    auto pMime = new QMimeData;
    pMime->setData(CLIPBOARD_TARGET, "1");
    pClipboard->setMimeData(pMime);
    _clipboard = c;
}

// It lies over the page, and lets the mouse through unless the canvases are being edited.
// The parent is the text view and not its viewport, which moves its children when it scrolls
CtDrawingOverlay::CtDrawingOverlay(CtMainWin* pMainWin)
    : QWidget{&pMainWin->get_text_view()}
    , _pMainWin(pMainWin)
{
    hide();
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);

    CtTextView& textView = _pMainWin->get_text_view();
    textView.viewport()->installEventFilter(this);
    textView.signal_scrolled().connect([this]() {
        _redraw();
        if (_toolbarVisible) _updateToolbarPosition();
    });

    // Wherever the focus is in the window
    _pEscape = new QShortcut{QKeySequence{Qt::Key_Escape}, _pMainWin};
    _pEscape->setEnabled(false);
    connect(_pEscape, &QShortcut::activated, this, [this]() { _cancelAndLeave(); });

    _buildToolbar();
    theme_changed();
}

bool CtDrawingOverlay::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (pObject == _pMainWin->get_text_view().viewport() and (QEvent::Resize == pEvent->type() or QEvent::Move == pEvent->type() or QEvent::Show == pEvent->type())) {
        setGeometry(_pMainWin->get_text_view().viewport()->geometry());
        if (_toolbarVisible) _updateToolbarPosition();
    }
    return QWidget::eventFilter(pObject, pEvent);
}

double CtDrawingOverlay::_scrollX() const { return _pMainWin->get_text_view().scroll_offset().x(); }
double CtDrawingOverlay::_scrollY() const { return _pMainWin->get_text_view().scroll_offset().y(); }

const std::vector<CtDrawingCanvas>* CtDrawingOverlay::_canvases() const
{
    const CtTreeIter treeIter = _pMainWin->curr_tree_iter();
    CtCommandBridge* const pBridge = _pMainWin->get_command_bridge();
    if (not treeIter or not pBridge or not pBridge->isActive()) return nullptr;
    const auto pNode = pBridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
    return pNode ? &pNode->getDrawingCanvases() : nullptr;
}

// A widget over the page makes scrolling slower, so it is only there when it has something to show
void CtDrawingOverlay::_redraw()
{
    const std::vector<CtDrawingCanvas>* const pCanvases = _canvases();
    const bool needed = _drawingMode or not _highlightRects.empty() or (pCanvases and not pCanvases->empty());
    if (needed and isHidden()) {
        setGeometry(_pMainWin->get_text_view().viewport()->geometry());
        show();
        raise();
        if (_pToolbar) _pToolbar->raise();
    }
    else if (not needed and not isHidden()) {
        hide();
    }
    update();
}

void CtDrawingOverlay::paintEvent(QPaintEvent* pEvent)
{
    QPainter painter{this};
    const QRect area = pEvent->rect();
    const qreal ratio = devicePixelRatioF();
    QImage image{(QSizeF{area.size()} * ratio).toSize(), QImage::Format_ARGB32_Premultiplied};
    if (image.isNull()) return;
    image.fill(Qt::transparent);
    {
        CtCairo cairo{image};
        cairo.scale(ratio, ratio);
        cairo.translate(-area.x(), -area.y());
        cairo.rectangle(area.x(), area.y(), area.width(), area.height());
        cairo.clip();
        _onDraw(cairo);
    }
    image.setDevicePixelRatio(ratio);
    painter.drawImage(area.topLeft(), image);
}

void CtDrawingOverlay::keyPressEvent(QKeyEvent* pEvent)
{
    const int key = pEvent->key();
    if (CtDrawingTool::Select == _currentTool or CtDrawingTool::Rotate == _currentTool or CtDrawingTool::Scale == _currentTool) {
        if ((Qt::Key_Delete == key or Qt::Key_Backspace == key) and not _selectedStrokeIndices.empty()) {
            _deleteSelectedStrokes();
            return;
        }
        if (pEvent->matches(QKeySequence::Copy))  { _copySelectedStrokes(); return; }
        if (pEvent->matches(QKeySequence::Cut))   { _cutSelectedStrokes(); return; }
        if (pEvent->matches(QKeySequence::Paste)) { _pasteStrokes(); return; }
    }
    // The text does not get the keys while a canvas is edited
    pEvent->accept();
}

// These keys are shortcuts of the menus too, for the text
bool CtDrawingOverlay::event(QEvent* pEvent)
{
    if (QEvent::ShortcutOverride == pEvent->type() and _drawingMode) {
        auto pKey = static_cast<QKeyEvent*>(pEvent);
        const bool strokes = CtDrawingTool::Select == _currentTool or CtDrawingTool::Rotate == _currentTool or CtDrawingTool::Scale == _currentTool;
        if (strokes and (Qt::Key_Delete == pKey->key() or Qt::Key_Backspace == pKey->key() or pKey->matches(QKeySequence::Copy) or
                         pKey->matches(QKeySequence::Cut) or (pKey->matches(QKeySequence::Paste) and not hasClipboard()))) {
            pEvent->accept();
            return true;
        }
    }
    return QWidget::event(pEvent);
}

namespace {

CtDrawingOverlay::PointerEvent pointer_event(const QMouseEvent* pEvent, const bool doubleClick = false)
{
    return {pEvent->position().x(), pEvent->position().y(), pEvent->button(), pEvent->modifiers().testFlag(Qt::ControlModifier), doubleClick,
            pEvent->globalPosition().toPoint()};
}

} // namespace

void CtDrawingOverlay::mousePressEvent(QMouseEvent* pEvent)
{
    const PointerEvent event = pointer_event(pEvent);
    (void)_onButtonPress(&event);
}

void CtDrawingOverlay::mouseDoubleClickEvent(QMouseEvent* pEvent)
{
    const PointerEvent event = pointer_event(pEvent, true/*doubleClick*/);
    (void)_onButtonPress(&event);
}

void CtDrawingOverlay::mouseMoveEvent(QMouseEvent* pEvent)
{
    const PointerEvent event = pointer_event(pEvent);
    (void)_onMotionNotify(&event);
}

void CtDrawingOverlay::mouseReleaseEvent(QMouseEvent* pEvent)
{
    const PointerEvent event = pointer_event(pEvent);
    (void)_onButtonRelease(&event);
}

void CtDrawingOverlay::wheelEvent(QWheelEvent* pEvent)
{
    // The page scrolls or changes its zoom, as when no canvas is edited
    QWheelEvent toPage{pEvent->position(), pEvent->globalPosition(), pEvent->pixelDelta(), pEvent->angleDelta(), pEvent->buttons(), pEvent->modifiers(),
                       pEvent->phase(), pEvent->inverted()};
    QCoreApplication::sendEvent(_pMainWin->get_text_view().viewport(), &toPage);
    pEvent->accept();
}

void CtDrawingOverlay::setDrawingMode(bool on)
{
    // A page that cannot be changed
    if (on and not _pMainWin->page_can_change()) on = false;
    _drawingMode = on;
    if (not on) {
        (void)cancelDrag();
        _textRequest.reset();
        _hideToolbar();
        unsetCursor();
    }
    setAttribute(Qt::WA_TransparentForMouseEvents, not on);
    _pEscape->setEnabled(on);
    _redraw();
    _pMainWin->get_status_bar().set_canvas_editing(on);
    _pMainWin->update_drawing_mode_toggle(on);

    if (on and _selectedCanvasIdx >= 0) _showToolbar();
    if (on) {
        setCursor(Qt::CrossCursor);
        setFocus();
        updateScrollableExtent();
    }
    else if (hasFocus()) {
        _pMainWin->get_text_view().setFocus();
    }
}

// What is being dragged or drawn is left as it was before
bool CtDrawingOverlay::cancelDrag()
{
    if (not is_in_the_middle()) return false;
    const bool changesCanvas = CtDrawingDragType::None != _dragType and CtDrawingDragType::CreateCanvas != _dragType and CtDrawingDragType::SelectBand != _dragType;
    if (changesCanvas and _canvasBeforeDrag and _selectedCanvasIdx >= 0) {
        // The page that is shown can be another one already
        const auto pNode = _dragNode.lock();
        if (pNode and static_cast<size_t>(_selectedCanvasIdx) < pNode->getDrawingCanvases().size()) {
            pNode->getDrawingCanvasesMut()[static_cast<size_t>(_selectedCanvasIdx)] = *_canvasBeforeDrag;
        }
    }
    _previewActive = false;
    // A line of several clicks
    _polylineActive = false;
    _polylinePoints.clear();
    _bezierActive = false;
    _bezierPhase = 0;
    _bezierPoints.clear();
    _dragType = CtDrawingDragType::None;
    _canvasBeforeDrag.reset();
    _redraw();
    return true;
}

// The chosen strokes and what is half drawn belong to one canvas
void CtDrawingOverlay::_chooseCanvas(const int canvasIdx)
{
    if (canvasIdx == _selectedCanvasIdx) return;
    (void)cancelDrag();
    _clearStrokeSelection();
    _selectedCanvasIdx = canvasIdx;
}

void CtDrawingOverlay::_cancelAndLeave()
{
    (void)cancelDrag();
    resetSelection();
    setDrawingMode(false);
    updateScrollableExtent();
}

void CtDrawingOverlay::setCurrentTool(CtDrawingTool tool)
{
    bool keepSelection = (tool == CtDrawingTool::Select ||
                          tool == CtDrawingTool::Scale ||
                          tool == CtDrawingTool::Rotate) &&
                         (_currentTool == CtDrawingTool::Select ||
                          _currentTool == CtDrawingTool::Scale ||
                          _currentTool == CtDrawingTool::Rotate);
    _currentTool = tool;
    _previewActive = false;
    _polylineActive = false;
    _polylinePoints.clear();
    _bezierActive = false;
    _bezierPhase = 0;
    _bezierPoints.clear();
    _selectStrokeIdx = -1;
    _selectDragPointIdx = -1;
    _selectOrigPoints.clear();
    if (!keepSelection) {
        _selectedStrokeIndices.clear();
    }
    _moveSelOrigPoints.clear();
    _selectBandStartX = _selectBandStartY = 0.0;
    _selectBandEndX = _selectBandEndY = 0.0;
    _scaleHandleIdx = -1;
    _scaleOrigPoints.clear();
    _scaleOrigFontTransforms.clear();
    _scaleOrigTextCenters.clear();
    _scaleTextDims.clear();
    _scalePreBakePoints.clear();
    _scalePreBakeRotations.clear();
    _scalePreBakeTypes.clear();
    _updateToolButtonStates();
    _redraw();
}

void CtDrawingOverlay::resetSelection()
{
    _selectedCanvasIdx = -1;
    _dragType = CtDrawingDragType::None;
    _previewActive = false;
    _polylineActive = false;
    _polylinePoints.clear();
    _bezierActive = false;
    _bezierPhase = 0;
    _bezierPoints.clear();
    _selectStrokeIdx = -1;
    _selectDragPointIdx = -1;
    _selectOrigPoints.clear();
    _selectedStrokeIndices.clear();
    _moveSelOrigPoints.clear();
    _selectBandStartX = _selectBandStartY = 0.0;
    _selectBandEndX = _selectBandEndY = 0.0;
    _scaleHandleIdx = -1;
    _scaleOrigPoints.clear();
    _scaleOrigFontTransforms.clear();
    _scaleOrigTextCenters.clear();
    _scaleTextDims.clear();
    _scalePreBakePoints.clear();
    _scalePreBakeRotations.clear();
    _scalePreBakeTypes.clear();
    _hideToolbar();
    _redraw();
}

void CtDrawingOverlay::refresh()
{
    _redraw();
    updateScrollableExtent();
    if (_toolbarVisible) _updateToolbarPosition();
}

void CtDrawingOverlay::updateScrollableExtent()
{
    if (not _pMainWin->curr_tree_iter()) return;
    // Everything of the canvases can be reached with the scroll bars
    double right = 0.0, bottom = 0.0;
    const std::vector<CtDrawingCanvas>* const pCanvases = _canvases();
    if (pCanvases and not pCanvases->empty()) {
        const double zoom = _pMainWin->get_rt_zoom_scale_factor();
        for (const CtDrawingCanvas& c : *pCanvases) {
            right = std::max(right, (c.x + c.width) * zoom);
            bottom = std::max(bottom, (c.y + c.height) * zoom);
        }
        right += 50.0;
        bottom += 50.0;
    }
    _pMainWin->get_text_view().set_minimum_extent(static_cast<int>(right), static_cast<int>(bottom));
}

// ---- Toolbar

namespace {

// A colour that opens the colour dialog
class ColorSwatch : public QAbstractButton
{
public:
    ColorSwatch(CtMainWin* pMainWin, const std::string& color, const CtString& toolTip, std::function<void(const std::string&)> onChanged)
     : _color{QString::fromStdString(color)}
    {
        setToolTip(toolTip);
        setFocusPolicy(Qt::NoFocus);
        connect(this, &QAbstractButton::clicked, this, [this, pMainWin, onChanged = std::move(onChanged)]() {
            CtString chosen{_color.name()};
            if (CtDialogs::CtPickDlgState::SELECTED != CtDialogs::colour_pick_dialog(pMainWin, _("Pick a Color"), chosen, false/*allow_remove_colour*/)) return;
            _color = QColor{chosen};
            update();
            onChanged(_color.name().toStdString());
        });
    }
    QSize sizeHint() const override { return {16, 32}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter{this};
        painter.fillRect(rect(), _color);
        painter.setPen(QColor{128, 128, 128, 153});
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
private:
    QColor _color;
};

QPixmap line_style_picture(const CtDrawingLineStyle style, const int width, const int height, const qreal ratio, const bool isDark)
{
    QImage image{(QSizeF{QSize{width, height}} * ratio).toSize(), QImage::Format_ARGB32_Premultiplied};
    image.fill(Qt::transparent);
    {
        CtCairo cr{image};
        cr.scale(ratio, ratio);
        const double grey = isDark ? 0.85 : 0.3;
        cr.set_source_rgb(grey, grey, grey);
        cr.set_line_width(2.0);
        cr.set_line_cap(CAIRO_LINE_CAP_ROUND);
        applyLineStyle(cr, style, 2.0);
        cr.move_to(2, height / 2.0);
        cr.line_to(width - 2, height / 2.0);
        cr.stroke();
    }
    image.setDevicePixelRatio(ratio);
    return QPixmap::fromImage(image);
}

// What the icon of a button or of a menu entry of the toolbar is, to make it again for another theme
constexpr const char* PROP_ICON{"ct_icon"};
constexpr const char* PROP_LINE_STYLE{"ct_line_style"};

} // namespace

void CtDrawingOverlay::theme_changed()
{
    const CtStyleColours& colours = CtStyleColours::get(true/*isDark*/); // the light one has its own
    const bool isDark = _pMainWin->get_ct_config()->is_dark();
    const QString background = isDark ? colours.field.name() : "qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f6f5f4, stop:1 #eeecea)";
    const QString border = isDark ? colours.fieldLine.name() : "#b5b3af";
    _pToolbar->setStyleSheet(
        "#drawing_toolbar { background: " + background + "; border: 1px solid " + border + "; border-radius: 9px; }"
        "#drawing_toolbar QToolButton { min-width: 26px; min-height: 26px; padding: 2px; border: none; border-radius: 5px; background: transparent; color: " +
            (isDark ? colours.text.name() : "#3d3d3d") + "; }"
        "#drawing_toolbar QToolButton:hover { background: " + (isDark ? "rgba(255, 255, 255, 24)" : "rgba(0, 0, 0, 20)") + "; }"
        "#drawing_toolbar QToolButton:checked { background: #1c71d8; color: white; }"
        "#drawing_toolbar QToolButton::menu-indicator { image: none; }"
        "#drawing_toolbar QFrame#separator { background: " + (isDark ? border : "#c0bfbc") + "; max-width: 1px; margin: 4px 2px; }");
    const auto f_icon = [this, isDark](const QObject* pObject) -> QIcon {
        if (const QVariant icon = pObject->property(PROP_ICON); icon.isValid()) return CtIcons::icon(icon.toString().toStdString());
        if (const QVariant style = pObject->property(PROP_LINE_STYLE); style.isValid()) {
            return line_style_picture(static_cast<CtDrawingLineStyle>(style.toInt()), 24, 16, devicePixelRatioF(), isDark);
        }
        return {};
    };
    for (QToolButton* pButton : _pToolbar->findChildren<QToolButton*>()) {
        if (const QIcon icon = f_icon(pButton); not icon.isNull()) pButton->setIcon(icon);
    }
    for (QMenu* pMenu : _pToolbar->findChildren<QMenu*>()) {
        for (QAction* pAction : pMenu->actions()) {
            if (const QIcon icon = f_icon(pAction); not icon.isNull()) pAction->setIcon(icon);
        }
    }
    _redraw();
}

void CtDrawingOverlay::_buildToolbar()
{
    _pToolbar = new QFrame{&_pMainWin->get_text_view()};
    _pToolbar->hide();
    _pToolbar->setObjectName("drawing_toolbar");
    _pToolbar->setCursor(Qt::ArrowCursor);
    auto pLayout = new QHBoxLayout{_pToolbar};
    pLayout->setContentsMargins(7, 4, 7, 4);
    pLayout->setSpacing(2);

    const auto f_button = [&](const char* icon, const CtString& toolTip) {
        auto pButton = new QToolButton;
        if (icon) {
            pButton->setIcon(CtIcons::icon(icon));
            pButton->setProperty(PROP_ICON, icon);
            pButton->setIconSize(QSize{18, 18});
        }
        pButton->setToolTip(toolTip);
        pButton->setFocusPolicy(Qt::NoFocus);
        pLayout->addWidget(pButton);
        return pButton;
    };
    const auto f_menu = [](QToolButton* pButton) {
        auto pMenu = new QMenu{pButton};
        pButton->setMenu(pMenu);
        pButton->setPopupMode(QToolButton::InstantPopup);
        return pMenu;
    };
    const auto f_separator = [&]() {
        auto pSeparator = new QFrame;
        pSeparator->setObjectName("separator");
        pSeparator->setFixedWidth(5);
        pLayout->addWidget(pSeparator);
    };

    // The tools
    const auto f_tool = [&](const char* icon, const CtString& toolTip) {
        QToolButton* const pButton = f_button(icon, toolTip);
        pButton->setCheckable(true);
        _toolButtons.push_back(pButton);
        return pButton;
    };
    // A tool of a menu takes the place of the button
    const auto f_choice = [this](QMenu* pMenu, QToolButton* pButton, const char* icon, const CtString& label, const CtString& toolTip, std::function<void()> choose) {
        QAction* const pAction = pMenu->addAction(CtIcons::icon(icon), label, this, [pButton, icon, toolTip, choose = std::move(choose)]() {
            pButton->setIcon(CtIcons::icon(icon));
            pButton->setProperty(PROP_ICON, icon);
            pButton->setToolTip(toolTip);
            choose();
        });
        pAction->setProperty(PROP_ICON, icon);
    };
    const auto f_only_checked = [this](QToolButton* pButton, const CtDrawingTool tool) {
        // Another click leaves it chosen
        connect(pButton, &QToolButton::clicked, this, [this, tool]() { setCurrentTool(tool); });
    };
    f_only_checked(f_tool("ct_draw_select", _("Select")), CtDrawingTool::Select);

    QToolButton* const pLineButton = f_tool("ct_draw_pencil", _("Pencil"));
    QMenu* const pLineMenu = f_menu(pLineButton);
    f_choice(pLineMenu, pLineButton, "ct_draw_pencil", _("Pencil"), _("Pencil"), [this]() { setCurrentTool(CtDrawingTool::Pencil); });
    const auto f_line = [&](const char* icon, const CtString& label, const CtDrawingElementType type) {
        f_choice(pLineMenu, pLineButton, icon, label, label, [this, type]() {
            _currentLineType = type;
            setCurrentTool(CtDrawingTool::Line);
        });
    };
    f_line("ct_draw_line", _("Line"), CtDrawingElementType::Line);
    f_line("ct_draw_polyline", _("Polyline"), CtDrawingElementType::Polyline);
    f_line("ct_draw_bezier", _("Bezier Curve"), CtDrawingElementType::BezierCurve);

    QToolButton* const pShapeButton = f_tool("ct_draw_rectangle", _("Shape"));
    QMenu* const pShapeMenu = f_menu(pShapeButton);
    const auto f_shape = [&](const char* icon, const CtString& label, const CtString& toolTip, const CtDrawingElementType type) {
        f_choice(pShapeMenu, pShapeButton, icon, label, toolTip, [this, type]() {
            _currentShapeType = type;
            setCurrentTool(CtDrawingTool::Shape);
        });
    };
    f_shape("ct_draw_rectangle", _("Rectangle"), _("Shape (Rectangle)"), CtDrawingElementType::Rectangle);
    f_shape("ct_draw_rounded_rectangle", _("Rounded Rectangle"), _("Shape (Rounded Rectangle)"), CtDrawingElementType::RoundedRectangle);
    f_shape("ct_draw_ellipse", _("Ellipse"), _("Shape (Ellipse)"), CtDrawingElementType::Ellipse);
    f_shape("ct_draw_triangle", _("Triangle"), _("Shape (Triangle)"), CtDrawingElementType::Triangle);
    f_shape("ct_draw_diamond", _("Diamond"), _("Shape (Diamond)"), CtDrawingElementType::Diamond);
    f_shape("ct_draw_arrow", _("Arrow"), _("Shape (Arrow)"), CtDrawingElementType::Arrow);
    f_shape("ct_draw_double_arrow", _("Double Arrow"), _("Shape (Double Arrow)"), CtDrawingElementType::DoubleArrow);

    f_only_checked(f_tool("ct_draw_text", _("Text")), CtDrawingTool::Text);

    QToolButton* const pRotateButton = f_tool("ct_draw_rotate", _("Rotate"));
    QMenu* const pRotateMenu = f_menu(pRotateButton);
    f_choice(pRotateMenu, pRotateButton, "ct_draw_rotate", _("Rotate"), _("Rotate"), [this]() { setCurrentTool(CtDrawingTool::Rotate); });
    f_choice(pRotateMenu, pRotateButton, "ct_draw_scale", _("Scale"), _("Scale"), [this]() { setCurrentTool(CtDrawingTool::Scale); });

    f_separator();

    // The look of what is drawn next, and of what is selected
    QToolButton* const pWidthButton = f_button(nullptr, _("Line Width"));
    pWidthButton->setText("2px");
    QMenu* const pWidthMenu = f_menu(pWidthButton);
    for (int width = 1; width <= 10; ++width) {
        const QString label = QString::number(width) + "px";
        pWidthMenu->addAction(label, this, [this, width, label, pWidthButton]() {
            _currentLineWidth = width;
            pWidthButton->setText(label);
            _applyPropertyToSelection([width](CtDrawingStroke& s) { s.lineWidth = width; });
        });
    }

    QToolButton* const pArrowButton = f_button("ct_draw_line", _("Arrow Heads"));
    QMenu* const pArrowMenu = f_menu(pArrowButton);
    const auto f_arrow = [&](const char* icon, const CtString& label, const CtDrawingArrowHead head, const CtDrawingArrowStyle style) {
        f_choice(pArrowMenu, pArrowButton, icon, label, _("Arrow Heads"), [this, head, style]() {
            _currentArrowHead = head;
            _currentArrowStyle = style;
            _applyPropertyToSelection([head, style](CtDrawingStroke& s) {
                s.arrowHead = head;
                s.arrowStyle = style;
            });
        });
    };
    f_arrow("ct_draw_line", _("None"), CtDrawingArrowHead::None, CtDrawingArrowStyle::Solid);
    f_arrow("ct_draw_arrow_end_solid", _("End (Solid)"), CtDrawingArrowHead::End, CtDrawingArrowStyle::Solid);
    f_arrow("ct_draw_arrow_end_open", _("End (Open)"), CtDrawingArrowHead::End, CtDrawingArrowStyle::Open);
    f_arrow("ct_draw_arrow_start_solid", _("Start (Solid)"), CtDrawingArrowHead::Start, CtDrawingArrowStyle::Solid);
    f_arrow("ct_draw_arrow_start_open", _("Start (Open)"), CtDrawingArrowHead::Start, CtDrawingArrowStyle::Open);
    f_arrow("ct_draw_arrow_both_solid", _("Both (Solid)"), CtDrawingArrowHead::Both, CtDrawingArrowStyle::Solid);
    f_arrow("ct_draw_arrow_both_open", _("Both (Open)"), CtDrawingArrowHead::Both, CtDrawingArrowStyle::Open);

    QToolButton* const pStyleButton = f_button(nullptr, _("Line Style"));
    pStyleButton->setIconSize(QSize{24, 16});
    pStyleButton->setProperty(PROP_LINE_STYLE, static_cast<int>(CtDrawingLineStyle::Solid));
    QMenu* const pStyleMenu = f_menu(pStyleButton);
    const auto f_style = [&](const CtString& label, const CtDrawingLineStyle style) {
        QAction* const pAction = pStyleMenu->addAction(label, this, [this, style, pStyleButton]() {
            _currentLineStyle = style;
            pStyleButton->setProperty(PROP_LINE_STYLE, static_cast<int>(style));
            pStyleButton->setIcon(line_style_picture(style, 24, 16, devicePixelRatioF(), _pMainWin->get_ct_config()->is_dark()));
            _applyPropertyToSelection([style](CtDrawingStroke& s) { s.lineStyle = style; });
        });
        pAction->setProperty(PROP_LINE_STYLE, static_cast<int>(style));
    };
    f_style(_("Solid"), CtDrawingLineStyle::Solid);
    f_style(_("Dashed"), CtDrawingLineStyle::Dashed);
    f_style(_("Dotted"), CtDrawingLineStyle::Dotted);
    f_style(_("Dash Dot"), CtDrawingLineStyle::DashDot);

    auto pColours = new QHBoxLayout;
    pColours->setSpacing(0);
    pLayout->addLayout(pColours);
    pColours->addWidget(new ColorSwatch{_pMainWin, _currentColor, _("Stroke Color"), [this](const std::string& color) {
        _currentColor = color;
        _applyPropertyToSelection([color](CtDrawingStroke& s) { s.color = color; });
    }});
    pColours->addWidget(new ColorSwatch{_pMainWin, _currentFillColor, _("Fill Color"), [this](const std::string& color) {
        _currentFillColor = color;
        _applyPropertyToSelection([color](CtDrawingStroke& s) { s.fillColor = color; });
    }});

    QToolButton* const pOpacityButton = f_button(nullptr, _("Opacity"));
    pOpacityButton->setText("100%");
    QMenu* const pOpacityMenu = f_menu(pOpacityButton);
    for (const int percent : {100, 75, 50, 25}) {
        const QString label = QString::number(percent) + "%";
        pOpacityMenu->addAction(label, this, [this, percent, label, pOpacityButton]() {
            _currentOpacity = percent / 100.0;
            pOpacityButton->setText(label);
            _applyPropertyToSelection([percent](CtDrawingStroke& s) { s.opacity = percent / 100.0; });
        });
    }

    QToolButton* const pFillButton = f_button(nullptr, _("Fill shapes"));
    pFillButton->setText(_("Fill"));
    pFillButton->setCheckable(true);
    connect(pFillButton, &QToolButton::toggled, this, [this](const bool filled) {
        _currentFilled = filled;
        _applyPropertyToSelection([filled](CtDrawingStroke& s) { s.filled = filled; });
    });

    f_separator();

    connect(f_button("ct_preferences", _("Canvas Properties")), &QToolButton::clicked, this, [this]() { _canvasProperties(); });
    connect(f_button("ct_edit_delete", _("Delete Drawing Canvas")), &QToolButton::clicked, this, [this]() { _canvasDelete(); });

    _updateToolButtonStates();
}

void CtDrawingOverlay::_showToolbar()
{
    _toolbarVisible = true;
    _pToolbar->adjustSize();
    _updateToolbarPosition();
    _pToolbar->show();
    _pToolbar->raise();
}

void CtDrawingOverlay::_hideToolbar()
{
    _toolbarVisible = false;
    _pToolbar->hide();
}

void CtDrawingOverlay::_updateToolbarPosition()
{
    const std::vector<CtDrawingCanvas>* const pCanvases = _canvases();
    if (not pCanvases or _selectedCanvasIdx < 0 or static_cast<size_t>(_selectedCanvasIdx) >= pCanvases->size()) return;

    const double zoom = _pMainWin->get_rt_zoom_scale_factor();
    const CtDrawingCanvas& canvas = (*pCanvases)[static_cast<size_t>(_selectedCanvasIdx)];
    const double cx = canvas.x * zoom - _scrollX();
    const double cy = canvas.y * zoom - _scrollY();
    const QSize size = _pToolbar->sizeHint();

    // Below the canvas, or above it when there is no room
    double x = cx + (canvas.width * zoom - size.width()) / 2.0;
    double y = cy + canvas.height * zoom + TOOLBAR_GAP;
    if (y + size.height() > height()) y = cy - size.height() - TOOLBAR_GAP;
    x = std::max(0.0, std::min(x, static_cast<double>(width() - size.width())));
    y = std::max(0.0, std::min(y, static_cast<double>(height() - size.height())));
    _pToolbar->move(pos() + QPoint{static_cast<int>(x), static_cast<int>(y)});
}

void CtDrawingOverlay::_updateToolButtonStates()
{
    if (_toolButtons.size() < 5) return;
    _updatingToolButtons = true;
    for (size_t i = 0; i < 5; ++i) {
        if (i == 0) {
            _toolButtons[i]->setChecked(_currentTool == CtDrawingTool::Select);
        } else if (i == 1) {
            _toolButtons[i]->setChecked(_currentTool == CtDrawingTool::Pencil ||
                                        _currentTool == CtDrawingTool::Line);
        } else if (i == 2) {
            _toolButtons[i]->setChecked(_currentTool == CtDrawingTool::Shape);
        } else if (i == 3) {
            _toolButtons[i]->setChecked(_currentTool == CtDrawingTool::Text);
        } else if (i == 4) {
            _toolButtons[i]->setChecked(_currentTool == CtDrawingTool::Rotate ||
                                        _currentTool == CtDrawingTool::Scale);
        }
    }
    _updatingToolButtons = false;
}

void CtDrawingOverlay::_onDraw(CtCairo& cr)
{
    auto treeIter = _pMainWin->curr_tree_iter();
    if (!treeIter) return;

    auto* bridge = _pMainWin->get_command_bridge();
    if (!bridge || !bridge->isActive()) return;

    auto docModel = bridge->getDocumentModel();
    auto nodeModel = docModel->getNodeById(treeIter.get_node_id());
    if (!nodeModel) return;

    const auto& canvases = nodeModel->getDrawingCanvases();
    if (canvases.empty() && !_drawingMode && _highlightRects.empty()) return;

    const double hScroll = _scrollX();
    const double vScroll = _scrollY();
    double zoom = _pMainWin->get_rt_zoom_scale_factor();

    for (size_t i = 0; i < canvases.size(); ++i) {
        _drawCanvas(cr, canvases[i], static_cast<int>(i), hScroll, vScroll, zoom);
    }

    if (_flashCanvasIdx >= 0 && _flashCanvasIdx < static_cast<int>(canvases.size())) {
        const auto& fc = canvases[_flashCanvasIdx];
        double fx = fc.x * zoom - hScroll;
        double fy = fc.y * zoom - vScroll;
        double fw = fc.width * zoom;
        double fh = fc.height * zoom;
        double margin = 6.0;
        double fr, fg, fb;
        parseColor(_flashColor, fr, fg, fb);
        cr.set_source_rgba(fr, fg, fb, 0.7);
        cr.set_line_width(4.0);
        cr.rectangle(fx - margin, fy - margin, fw + 2 * margin, fh + 2 * margin);
        cr.stroke();
    }

    if (not _highlightRects.empty()) {
        // the outline of the union, so overlapping parts are not darker and the
        // corners where lines of different length meet are rounded too
        cr.save();
        cr.set_fill_rule(CAIRO_FILL_RULE_WINDING);
        for (const auto& loop : _highlightOutlines) {
            roundedOutlinePath(cr, loop, 12.0, hScroll, vScroll);
        }
        double hr, hg, hb;
        parseColor(_highlightColor, hr, hg, hb);
        cr.set_source_rgba(hr, hg, hb, 0.4);
        cr.fill();
        cr.restore();
    }

    if (_dragType == CtDrawingDragType::CreateCanvas) {
        double sx = std::min(_dragStartX, _dragStartX + _dragCanvasOrigW);
        double sy = std::min(_dragStartY, _dragStartY + _dragCanvasOrigH);
        double pw = std::abs(_dragCanvasOrigW);
        double ph = std::abs(_dragCanvasOrigH);
        cr.rectangle(sx, sy, pw, ph);
        cr.set_source_rgba(0.2, 0.5, 1.0, 0.3);
        cr.fill_preserve();
        cr.set_source_rgba(0.2, 0.5, 1.0, 0.8);
        cr.set_line_width(1.0);
        std::vector<double> dashes{6.0, 3.0};
        cr.set_dash(dashes, 0.0);
        cr.stroke();
        cr.unset_dash();
    }

    if (_dragType == CtDrawingDragType::SelectBand) {
        double sx = std::min(_selectBandStartX, _selectBandEndX);
        double sy = std::min(_selectBandStartY, _selectBandEndY);
        double sw = std::abs(_selectBandEndX - _selectBandStartX);
        double sh = std::abs(_selectBandEndY - _selectBandStartY);
        cr.rectangle(sx, sy, sw, sh);
        cr.set_source_rgba(0.2, 0.5, 1.0, 0.15);
        cr.fill_preserve();
        cr.set_source_rgba(0.2, 0.5, 1.0, 0.7);
        cr.set_line_width(1.0);
        std::vector<double> dashes{4.0, 3.0};
        cr.set_dash(dashes, 0.0);
        cr.stroke();
        cr.unset_dash();
    }

    // draw preview for line/shape tools (not polyline/bezier — those have their own blocks)
    if (_previewActive && !_polylineActive && !_bezierActive && _selectedCanvasIdx >= 0) {
        auto nodeModel2 = docModel->getNodeById(treeIter.get_node_id());
        if (nodeModel2) {
            const auto& pCanvas = nodeModel2->getDrawingCanvases();
            if (static_cast<size_t>(_selectedCanvasIdx) < pCanvas.size()) {
                const auto& canvas = pCanvas[_selectedCanvasIdx];
                double pcx = canvas.x * zoom - hScroll;
                double pcy = canvas.y * zoom - vScroll;

                cr.save();
                double pcw = canvas.width * zoom;
                double pch = canvas.height * zoom;
                _drawRoundedRect(cr, pcx, pcy, pcw, pch, canvas.cornerRadius * zoom);
                cr.clip();

                double r, g, b;
                parseColor(shown_line(_pMainWin->get_ct_config(), _currentColor), r, g, b);
                cr.set_source_rgba(r, g, b, _currentOpacity);
                cr.set_line_width(_currentLineWidth * zoom);
                cr.set_line_cap(CAIRO_LINE_CAP_ROUND);
                std::vector<double> dashes{6.0, 4.0};
                cr.set_dash(dashes, 0.0);

                double sx = pcx + _previewStart.x * zoom;
                double sy = pcy + _previewStart.y * zoom;
                double ex = pcx + _previewEnd.x * zoom;
                double ey = pcy + _previewEnd.y * zoom;

                if (_currentTool == CtDrawingTool::Line) {
                    cr.move_to(sx, sy);
                    cr.line_to(ex, ey);
                    cr.stroke();
                    if (_currentArrowHead == CtDrawingArrowHead::End || _currentArrowHead == CtDrawingArrowHead::Both) {
                        _drawArrowHead(cr, ex, ey, sx, sy, _currentLineWidth, zoom, _currentArrowStyle);
                    }
                    if (_currentArrowHead == CtDrawingArrowHead::Start || _currentArrowHead == CtDrawingArrowHead::Both) {
                        _drawArrowHead(cr, sx, sy, ex, ey, _currentLineWidth, zoom, _currentArrowStyle);
                    }
                } else if (_currentTool == CtDrawingTool::Shape) {
                    double rx = std::min(sx, ex);
                    double ry = std::min(sy, ey);
                    double rw = std::abs(ex - sx);
                    double rh = std::abs(ey - sy);
                    if (_currentShapeType == CtDrawingElementType::Ellipse) {
                        if (rw > 0 && rh > 0) {
                            cr.save();
                            cr.translate(rx + rw / 2.0, ry + rh / 2.0);
                            cr.scale(rw / 2.0, rh / 2.0);
                            cr.arc(0, 0, 1.0, 0, 2.0 * M_PI);
                            cr.restore();
                            cr.stroke();
                        }
                    } else if (_currentShapeType == CtDrawingElementType::Triangle) {
                        cr.move_to(rx + rw / 2.0, ry);
                        cr.line_to(rx, ry + rh);
                        cr.line_to(rx + rw, ry + rh);
                        cr.close_path();
                        cr.stroke();
                    } else if (_currentShapeType == CtDrawingElementType::Diamond) {
                        cr.move_to(rx + rw / 2.0, ry);
                        cr.line_to(rx + rw, ry + rh / 2.0);
                        cr.line_to(rx + rw / 2.0, ry + rh);
                        cr.line_to(rx, ry + rh / 2.0);
                        cr.close_path();
                        cr.stroke();
                    } else if (_currentShapeType == CtDrawingElementType::RoundedRectangle) {
                        double rr = std::min(std::min(rw, rh) * 0.25, 12.0 * zoom);
                        _drawRoundedRect(cr, rx, ry, rw, rh, rr);
                        cr.stroke();
                    } else if (_currentShapeType == CtDrawingElementType::Arrow) {
                        cr.move_to(rx, ry + rh * 0.3);
                        cr.line_to(rx + rw * 0.65, ry + rh * 0.3);
                        cr.line_to(rx + rw * 0.65, ry);
                        cr.line_to(rx + rw, ry + rh * 0.5);
                        cr.line_to(rx + rw * 0.65, ry + rh);
                        cr.line_to(rx + rw * 0.65, ry + rh * 0.7);
                        cr.line_to(rx, ry + rh * 0.7);
                        cr.close_path();
                        cr.stroke();
                    } else if (_currentShapeType == CtDrawingElementType::DoubleArrow) {
                        cr.move_to(rx, ry + rh * 0.5);
                        cr.line_to(rx + rw * 0.35, ry);
                        cr.line_to(rx + rw * 0.35, ry + rh * 0.3);
                        cr.line_to(rx + rw * 0.65, ry + rh * 0.3);
                        cr.line_to(rx + rw * 0.65, ry);
                        cr.line_to(rx + rw, ry + rh * 0.5);
                        cr.line_to(rx + rw * 0.65, ry + rh);
                        cr.line_to(rx + rw * 0.65, ry + rh * 0.7);
                        cr.line_to(rx + rw * 0.35, ry + rh * 0.7);
                        cr.line_to(rx + rw * 0.35, ry + rh);
                        cr.close_path();
                        cr.stroke();
                    } else {
                        cr.rectangle(rx, ry, rw, rh);
                        cr.stroke();
                    }
                }

                cr.unset_dash();
                cr.restore();
            }
        }
    }

    // draw polyline in-progress preview
    if (_polylineActive && _selectedCanvasIdx >= 0 && !_polylinePoints.empty()) {
        auto nodeModel3 = docModel->getNodeById(treeIter.get_node_id());
        if (nodeModel3) {
            const auto& pCanvas = nodeModel3->getDrawingCanvases();
            if (static_cast<size_t>(_selectedCanvasIdx) < pCanvas.size()) {
                const auto& canvas = pCanvas[_selectedCanvasIdx];
                double pcx = canvas.x * zoom - hScroll;
                double pcy = canvas.y * zoom - vScroll;

                cr.save();
                double pcw = canvas.width * zoom;
                double pch = canvas.height * zoom;
                _drawRoundedRect(cr, pcx, pcy, pcw, pch, canvas.cornerRadius * zoom);
                cr.clip();

                double r, g, b;
                parseColor(shown_line(_pMainWin->get_ct_config(), _currentColor), r, g, b);
                cr.set_source_rgba(r, g, b, _currentOpacity);
                cr.set_line_width(_currentLineWidth * zoom);
                cr.set_line_cap(CAIRO_LINE_CAP_ROUND);
                cr.set_line_join(CAIRO_LINE_JOIN_ROUND);

                // committed segments (solid)
                if (_polylinePoints.size() >= 2) {
                    cr.move_to(pcx + _polylinePoints[0].x * zoom,
                                pcy + _polylinePoints[0].y * zoom);
                    for (size_t pi = 1; pi < _polylinePoints.size(); ++pi) {
                        cr.line_to(pcx + _polylinePoints[pi].x * zoom,
                                    pcy + _polylinePoints[pi].y * zoom);
                    }
                    cr.stroke();
                }

                // dashed segment from last point to current mouse
                if (_previewActive) {
                    std::vector<double> dashes{6.0, 4.0};
                    cr.set_dash(dashes, 0.0);
                    cr.move_to(pcx + _polylinePoints.back().x * zoom,
                                pcy + _polylinePoints.back().y * zoom);
                    cr.line_to(pcx + _previewEnd.x * zoom,
                                pcy + _previewEnd.y * zoom);
                    cr.stroke();
                    cr.unset_dash();
                }

                cr.restore();
            }
        }
    }

    // draw bezier curve in-progress preview
    if (_bezierActive && _selectedCanvasIdx >= 0 && !_bezierPoints.empty()) {
        auto nodeModel4 = docModel->getNodeById(treeIter.get_node_id());
        if (nodeModel4) {
            const auto& bCanvas = nodeModel4->getDrawingCanvases();
            if (static_cast<size_t>(_selectedCanvasIdx) < bCanvas.size()) {
                const auto& canvas = bCanvas[_selectedCanvasIdx];
                double pcx = canvas.x * zoom - hScroll;
                double pcy = canvas.y * zoom - vScroll;

                cr.save();
                double pcw = canvas.width * zoom;
                double pch = canvas.height * zoom;
                _drawRoundedRect(cr, pcx, pcy, pcw, pch, canvas.cornerRadius * zoom);
                cr.clip();

                double r, g, b;
                parseColor(shown_line(_pMainWin->get_ct_config(), _currentColor), r, g, b);
                cr.set_source_rgba(r, g, b, _currentOpacity);
                cr.set_line_width(_currentLineWidth * zoom);
                cr.set_line_cap(CAIRO_LINE_CAP_ROUND);

                double p0x = pcx + _bezierPoints[0].x * zoom;
                double p0y = pcy + _bezierPoints[0].y * zoom;
                double mx = pcx + _previewEnd.x * zoom;
                double my = pcy + _previewEnd.y * zoom;

                if (_bezierPhase == 1) {
                    std::vector<double> dashes{6.0, 4.0};
                    cr.set_dash(dashes, 0.0);
                    cr.move_to(p0x, p0y);
                    cr.line_to(mx, my);
                    cr.stroke();
                    cr.unset_dash();
                } else if (_bezierPhase == 2) {
                    double p3x = pcx + _bezierPoints[1].x * zoom;
                    double p3y = pcy + _bezierPoints[1].y * zoom;
                    // default CP2: 1/3 from P3 toward P0 (straight arrival at end)
                    double c2x = p3x + (p0x - p3x) / 3.0;
                    double c2y = p3y + (p0y - p3y) / 3.0;
                    cr.move_to(p0x, p0y);
                    cr.curve_to(mx, my, c2x, c2y, p3x, p3y);
                    cr.stroke();
                    // handle line from P0 to CP1
                    std::vector<double> dashes{4.0, 3.0};
                    cr.set_dash(dashes, 0.0);
                    cr.set_line_width(1.0);
                    cr.move_to(p0x, p0y);
                    cr.line_to(mx, my);
                    cr.stroke();
                    cr.unset_dash();
                    cr.arc(mx, my, 3.0, 0, 2.0 * M_PI);
                    cr.fill();
                } else if (_bezierPhase == 3) {
                    double p3x = pcx + _bezierPoints[1].x * zoom;
                    double p3y = pcy + _bezierPoints[1].y * zoom;
                    double c1x = pcx + _bezierPoints[2].x * zoom;
                    double c1y = pcy + _bezierPoints[2].y * zoom;
                    cr.move_to(p0x, p0y);
                    cr.curve_to(c1x, c1y, mx, my, p3x, p3y);
                    cr.stroke();
                    // handle lines
                    std::vector<double> dashes{4.0, 3.0};
                    cr.set_dash(dashes, 0.0);
                    cr.set_line_width(1.0);
                    cr.move_to(p0x, p0y);
                    cr.line_to(c1x, c1y);
                    cr.stroke();
                    cr.move_to(p3x, p3y);
                    cr.line_to(mx, my);
                    cr.stroke();
                    cr.unset_dash();
                    cr.arc(c1x, c1y, 3.0, 0, 2.0 * M_PI);
                    cr.fill();
                    cr.arc(mx, my, 3.0, 0, 2.0 * M_PI);
                    cr.fill();
                }

                cr.restore();
            }
        }
    }
}

/*static*/void CtDrawingOverlay::render_for_export(CtCairo& cr,
                                                  const CtDrawingCanvas& canvas,
                                                  const double originX,
                                                  const double originY,
                                                  const double scale)
{
    const double cx = originX;
    const double cy = originY;
    const double cw = canvas.width * scale;
    const double ch = canvas.height * scale;
    const double radius = canvas.cornerRadius * scale;

    // background, the whole box: on screen the top strip is reserved for the
    // header chrome, which an export does not draw
    {
        double bgR, bgG, bgB;
        parseColor(canvas.bgColor, bgR, bgG, bgB);
        cr.save();
        _drawRoundedRect(cr, cx, cy, cw, ch, radius);
        cr.clip();
        cr.rectangle(cx, cy, cw, ch);
        cr.set_source_rgba(bgR, bgG, bgB, canvas.bgOpacity);
        cr.fill();
        cr.restore();
    }

    cr.save();
    _drawRoundedRect(cr, cx, cy, cw, ch, radius);
    cr.clip();
    for (const auto& stroke : canvas.strokes) {
        _drawStroke(cr, stroke, cx, cy, scale);
    }
    cr.restore();
}

void CtDrawingOverlay::setHighlightRegion(std::vector<QRect> pageRects, const std::string& color)
{
    _highlightRects = std::move(pageRects);
    _highlightOutlines = unionOutlines(_highlightRects);
    _highlightColor = color;
    _redraw();
}

void CtDrawingOverlay::clearHighlightRegion()
{
    if (_highlightRects.empty()) return;
    _highlightRects.clear();
    _highlightOutlines.clear();
    _redraw();
}

void CtDrawingOverlay::_drawCanvas(CtCairo& cr,
                                    const CtDrawingCanvas& canvas,
                                    int idx, double hScroll, double vScroll, double zoom)
{
    double cx = canvas.x * zoom - hScroll;
    double cy = canvas.y * zoom - vScroll;
    double cw = canvas.width * zoom;
    double ch = canvas.height * zoom;
    double cr_radius = canvas.cornerRadius * zoom;

    bool showChrome = _drawingMode || canvas.showBorderWhenInactive;

    // background fill — skip header area so header opacity stays independent
    {
        double bgR, bgG, bgB;
        parseColor(shown_fill(_pMainWin->get_ct_config(), canvas.bgColor), bgR, bgG, bgB);
        cr.save();
        _drawRoundedRect(cr, cx, cy, cw, ch, cr_radius);
        cr.clip();
        double headerH = showChrome ? std::min(HEADER_HEIGHT * zoom, ch) : 0.0;
        cr.rectangle(cx, cy + headerH, cw, ch - headerH);
        cr.set_source_rgba(bgR, bgG, bgB, canvas.bgOpacity);
        cr.fill();
        cr.restore();
    }

    if (showChrome) {
        // border
        _drawRoundedRect(cr, cx, cy, cw, ch, cr_radius);
        if (_drawingMode && idx == _selectedCanvasIdx) {
            cr.set_source_rgba(0.2, 0.5, 1.0, 0.8);
            cr.set_line_width(2.0);
        } else {
            cr.set_source_rgba(0.5, 0.5, 0.5, 0.6);
            cr.set_line_width(1.0);
            std::vector<double> dashes{4.0, 2.0};
            cr.set_dash(dashes, 0.0);
        }
        cr.stroke();
        cr.unset_dash();

        // header bar — clip to canvas shape so large corner radii don't overflow
        double headerH = std::min(HEADER_HEIGHT * zoom, ch);
        cr.save();
        _drawRoundedRect(cr, cx, cy, cw, ch, cr_radius);
        cr.clip();
        cr.rectangle(cx, cy, cw, headerH);
        const double headerGrey = _pMainWin->get_ct_config()->is_dark() ? 0.4 : 0.6;
        cr.set_source_rgba(headerGrey, headerGrey, headerGrey, 1.0);
        cr.fill();
        cr.restore();

        if (!canvas.name.empty()) {
            CtPangoLayout layout{cr};
            layout.set_text(canvas.name);
            layout.set_font("Sans", 10 * zoom);
            layout.set_ellipsize(PANGO_ELLIPSIZE_END);
            layout.set_width(static_cast<int>((cw - 12 * zoom) * PANGO_SCALE));
            layout.set_alignment(PANGO_ALIGN_CENTER);
            int textW, textH;
            layout.get_pixel_size(textW, textH);
            const double nameGrey = _pMainWin->get_ct_config()->is_dark() ? 0.95 : 0.1;
            cr.set_source_rgba(nameGrey, nameGrey, nameGrey, 0.9);
            cr.move_to(cx + 6 * zoom, cy + (headerH - textH) / 2.0);
            layout.show_in_cairo_context(cr);
        }
    }

    // clip strokes to canvas bounds
    cr.save();
    _drawRoundedRect(cr, cx, cy, cw, ch, cr_radius);
    cr.clip();

    // render strokes
    for (const auto& stroke : canvas.strokes) {
        _drawStroke(cr, stroke, cx, cy, zoom, _pMainWin->get_ct_config());
    }

    // draw selection highlights
    if ((_currentTool == CtDrawingTool::Select || _currentTool == CtDrawingTool::Scale
         || _currentTool == CtDrawingTool::Rotate)
        && idx == _selectedCanvasIdx && !_selectedStrokeIndices.empty())
    {
        bool isGroup = _selectedStrokeIndices.size() > 1;
        if (!isGroup) {
            for (int si : _selectedStrokeIndices) {
                if (static_cast<size_t>(si) < canvas.strokes.size()) {
                    _drawSelectionHighlight(cr, canvas.strokes[si], cx, cy, zoom);
                }
            }
        }

        if (isGroup || _currentTool == CtDrawingTool::Scale) {
            bool activeGroupRotation = _rotatingGroup &&
                _dragType == CtDrawingDragType::RotateStroke;

            if (isGroup && activeGroupRotation) {
                double gx = cx + _rotateGroupBBoxMinX * zoom;
                double gy = cy + _rotateGroupBBoxMinY * zoom;
                double gw = (_rotateGroupBBoxMaxX - _rotateGroupBBoxMinX) * zoom;
                double gh = (_rotateGroupBBoxMaxY - _rotateGroupBBoxMinY) * zoom;
                double pivotX = cx + _rotateGroupCenterX * zoom;
                double pivotY = cy + _rotateGroupCenterY * zoom;
                cr.set_source_rgba(0.2, 0.5, 1.0, 0.6);
                cr.set_line_width(1.5);
                std::vector<double> dashes{4.0, 3.0};
                cr.set_dash(dashes, 0.0);
                cr.save();
                cr.translate(pivotX, pivotY);
                cr.rotate(_rotateGroupDelta);
                cr.translate(-pivotX, -pivotY);
                cr.rectangle(gx, gy, gw, gh);
                cr.stroke();
                cr.restore();
                cr.unset_dash();
            } else {
                double bMinX = 1e9, bMinY = 1e9, bMaxX = -1e9, bMaxY = -1e9;
                for (int si : _selectedStrokeIndices) {
                    if (static_cast<size_t>(si) < canvas.strokes.size()) {
                        double sMinX, sMinY, sMaxX, sMaxY;
                        _strokeBoundingBox(canvas.strokes[si], sMinX, sMinY, sMaxX, sMaxY);
                        bMinX = std::min(bMinX, sMinX);
                        bMinY = std::min(bMinY, sMinY);
                        bMaxX = std::max(bMaxX, sMaxX);
                        bMaxY = std::max(bMaxY, sMaxY);
                    }
                }

                if (isGroup) {
                    double gx = cx + bMinX * zoom;
                    double gy = cy + bMinY * zoom;
                    double gw = (bMaxX - bMinX) * zoom;
                    double gh = (bMaxY - bMinY) * zoom;
                    cr.set_source_rgba(0.2, 0.5, 1.0, 0.6);
                    cr.set_line_width(1.5);
                    std::vector<double> dashes{4.0, 3.0};
                    cr.set_dash(dashes, 0.0);
                    cr.rectangle(gx, gy, gw, gh);
                    cr.stroke();
                    cr.unset_dash();
                }

                if (_currentTool == CtDrawingTool::Scale) {
                    constexpr double hs = 5.0;
                    double corners[][2] = {
                        {cx + bMinX * zoom, cy + bMinY * zoom},
                        {cx + bMaxX * zoom, cy + bMinY * zoom},
                        {cx + bMinX * zoom, cy + bMaxY * zoom},
                        {cx + bMaxX * zoom, cy + bMaxY * zoom}
                    };
                    cr.set_source_rgba(0.2, 0.5, 1.0, 0.9);
                    cr.set_line_width(1.5);
                    for (int h = 0; h < 4; ++h) {
                        cr.rectangle(corners[h][0] - hs, corners[h][1] - hs, hs * 2, hs * 2);
                        cr.fill_preserve();
                        cr.set_source_rgba(1.0, 1.0, 1.0, 0.9);
                        cr.stroke();
                        cr.set_source_rgba(0.2, 0.5, 1.0, 0.9);
                    }
                }
            }
        }
    }

    // draw handles for selected Bezier stroke
    if (_currentTool == CtDrawingTool::Select &&
        _selectStrokeIdx >= 0 &&
        idx == _selectedCanvasIdx &&
        static_cast<size_t>(_selectStrokeIdx) < canvas.strokes.size())
    {
        const auto& sel = canvas.strokes[_selectStrokeIdx];
        if (sel.type == CtDrawingElementType::BezierCurve && sel.points.size() >= 4) {
            double p0x = cx + sel.points[0].x * zoom;
            double p0y = cy + sel.points[0].y * zoom;
            double c1x = cx + sel.points[1].x * zoom;
            double c1y = cy + sel.points[1].y * zoom;
            double c2x = cx + sel.points[2].x * zoom;
            double c2y = cy + sel.points[2].y * zoom;
            double p3x = cx + sel.points[3].x * zoom;
            double p3y = cy + sel.points[3].y * zoom;

            // tangent lines (dashed)
            cr.set_source_rgba(0.3, 0.3, 0.8, 0.7);
            cr.set_line_width(1.0);
            std::vector<double> handleDashes{4.0, 3.0};
            cr.set_dash(handleDashes, 0.0);
            cr.move_to(p0x, p0y);
            cr.line_to(c1x, c1y);
            cr.stroke();
            cr.move_to(p3x, p3y);
            cr.line_to(c2x, c2y);
            cr.stroke();
            cr.unset_dash();

            constexpr double handleR = 5.0;

            // control points CP1, CP2 — filled circles
            cr.set_source_rgba(0.2, 0.4, 0.9, 0.85);
            cr.arc(c1x, c1y, handleR, 0, 2 * M_PI);
            cr.fill();
            cr.arc(c2x, c2y, handleR, 0, 2 * M_PI);
            cr.fill();

            // endpoints P0, P3 — hollow circles
            cr.set_source_rgba(0.2, 0.4, 0.9, 0.85);
            cr.set_line_width(1.5);
            cr.arc(p0x, p0y, handleR, 0, 2 * M_PI);
            cr.stroke();
            cr.arc(p3x, p3y, handleR, 0, 2 * M_PI);
            cr.stroke();
        }
    }

    cr.restore();
}

/*static*/void CtDrawingOverlay::_strokeCenter(const CtDrawingStroke& stroke, double& centerX, double& centerY)
{
    if (stroke.points.empty()) { centerX = centerY = 0.0; return; }
    if (stroke.type == CtDrawingElementType::Text && !stroke.textContent.empty()) {
        int pw, ph;
        measureText(stroke, stroke.fontSize, pw, ph);
        const auto& ft = stroke.fontTransform;
        centerX = stroke.points[0].x + (ft.a * pw + ft.b * ph) / 2.0;
        centerY = stroke.points[0].y + (ft.c * pw + ft.d * ph) / 2.0;
        return;
    }
    if (stroke.points.size() == 1) {
        centerX = stroke.points[0].x;
        centerY = stroke.points[0].y;
        return;
    }
    if (stroke.type == CtDrawingElementType::Freehand || stroke.type == CtDrawingElementType::Polyline || stroke.type == CtDrawingElementType::BezierCurve) {
        centerX = centerY = 0.0;
        for (const auto& p : stroke.points) {
            centerX += p.x;
            centerY += p.y;
        }
        centerX /= stroke.points.size();
        centerY /= stroke.points.size();
    } else {
        centerX = (stroke.points[0].x + stroke.points[1].x) / 2.0;
        centerY = (stroke.points[0].y + stroke.points[1].y) / 2.0;
    }
}

/*static*/void CtDrawingOverlay::_drawStroke(CtCairo& cr,
                                    const CtDrawingStroke& stroke,
                                    double cx, double cy, double zoom,
                                    const CtConfig* pShownIn/*= nullptr*/)
{
    double r, g, b;
    parseColor(shown_line(pShownIn, stroke.color), r, g, b);
    cr.set_source_rgba(r, g, b, stroke.opacity);
    cr.set_line_width(stroke.lineWidth * zoom);
    cr.set_line_cap(CAIRO_LINE_CAP_ROUND);
    cr.set_line_join(CAIRO_LINE_JOIN_ROUND);

    double fr, fg, fb;
    parseColor(shown_fill(pShownIn, stroke.fillColor), fr, fg, fb);
    auto fillAndStroke = [&]() {
        if (stroke.filled) {
            cr.set_source_rgba(fr, fg, fb, stroke.opacity);
            cr.fill_preserve();
            cr.set_source_rgba(r, g, b, stroke.opacity);
        }
        cr.stroke();
    };

    applyLineStyle(cr, stroke.lineStyle, stroke.lineWidth * zoom);

    if (std::abs(stroke.rotation) > 1e-6) {
        double scx, scy;
        _strokeCenter(stroke, scx, scy);
        double pivotX = cx + scx * zoom;
        double pivotY = cy + scy * zoom;
        cr.save();
        cr.translate(pivotX, pivotY);
        cr.rotate(stroke.rotation);
        cr.translate(-pivotX, -pivotY);
    }

    switch (stroke.type) {
    case CtDrawingElementType::Text: {
        cr.unset_dash();
        if (stroke.points.empty() || stroke.textContent.empty()) break;
        CtPangoLayout layout{cr};
        layout.set_text(stroke.textContent);
        layout.set_font(stroke.fontFamily, stroke.fontSize * zoom);
        double tx = cx + stroke.points[0].x * zoom;
        double ty = cy + stroke.points[0].y * zoom;
        const auto& ft = stroke.fontTransform;
        if (!ft.isIdentity()) {
            cr.save();
            cr.translate(tx, ty);
            cairo_matrix_t m;
            cairo_matrix_init(&m, ft.a, ft.c, ft.b, ft.d, 0, 0);
            cr.transform(m);
            cr.translate(-tx, -ty);
        }
        cr.move_to(tx, ty);
        layout.show_in_cairo_context(cr);
        // drop the current point the text leaves, or an ellipse drawn next starts with a line from it
        cr.begin_new_path();
        if (!ft.isIdentity()) {
            cr.restore();
        }
        break;
    }
    case CtDrawingElementType::Line: {
        if (stroke.points.size() < 2) break;
        double x0 = cx + stroke.points[0].x * zoom;
        double y0 = cy + stroke.points[0].y * zoom;
        double x1 = cx + stroke.points[1].x * zoom;
        double y1 = cy + stroke.points[1].y * zoom;
        cr.move_to(x0, y0);
        cr.line_to(x1, y1);
        cr.stroke();
        if (stroke.arrowHead == CtDrawingArrowHead::End || stroke.arrowHead == CtDrawingArrowHead::Both) {
            _drawArrowHead(cr, x1, y1, x0, y0, stroke.lineWidth, zoom, stroke.arrowStyle);
        }
        if (stroke.arrowHead == CtDrawingArrowHead::Start || stroke.arrowHead == CtDrawingArrowHead::Both) {
            _drawArrowHead(cr, x0, y0, x1, y1, stroke.lineWidth, zoom, stroke.arrowStyle);
        }
        break;
    }
    case CtDrawingElementType::Polyline: {
        if (stroke.points.size() < 2) break;
        cr.move_to(cx + stroke.points[0].x * zoom, cy + stroke.points[0].y * zoom);
        for (size_t j = 1; j < stroke.points.size(); ++j) {
            cr.line_to(cx + stroke.points[j].x * zoom, cy + stroke.points[j].y * zoom);
        }
        cr.stroke();
        if (stroke.arrowHead == CtDrawingArrowHead::End || stroke.arrowHead == CtDrawingArrowHead::Both) {
            size_t last = stroke.points.size() - 1;
            _drawArrowHead(cr, cx + stroke.points[last].x * zoom, cy + stroke.points[last].y * zoom,
                           cx + stroke.points[last - 1].x * zoom, cy + stroke.points[last - 1].y * zoom,
                           stroke.lineWidth, zoom, stroke.arrowStyle);
        }
        if (stroke.arrowHead == CtDrawingArrowHead::Start || stroke.arrowHead == CtDrawingArrowHead::Both) {
            _drawArrowHead(cr, cx + stroke.points[0].x * zoom, cy + stroke.points[0].y * zoom,
                           cx + stroke.points[1].x * zoom, cy + stroke.points[1].y * zoom,
                           stroke.lineWidth, zoom, stroke.arrowStyle);
        }
        break;
    }
    case CtDrawingElementType::BezierCurve: {
        if (stroke.points.size() < 4) break;
        double x0 = cx + stroke.points[0].x * zoom;
        double y0 = cy + stroke.points[0].y * zoom;
        double c1x = cx + stroke.points[1].x * zoom;
        double c1y = cy + stroke.points[1].y * zoom;
        double c2x = cx + stroke.points[2].x * zoom;
        double c2y = cy + stroke.points[2].y * zoom;
        double x3 = cx + stroke.points[3].x * zoom;
        double y3 = cy + stroke.points[3].y * zoom;
        cr.move_to(x0, y0);
        cr.curve_to(c1x, c1y, c2x, c2y, x3, y3);
        cr.stroke();
        if (stroke.arrowHead == CtDrawingArrowHead::End || stroke.arrowHead == CtDrawingArrowHead::Both) {
            _drawArrowHead(cr, x3, y3, c2x, c2y, stroke.lineWidth, zoom, stroke.arrowStyle);
        }
        if (stroke.arrowHead == CtDrawingArrowHead::Start || stroke.arrowHead == CtDrawingArrowHead::Both) {
            _drawArrowHead(cr, x0, y0, c1x, c1y, stroke.lineWidth, zoom, stroke.arrowStyle);
        }
        break;
    }
    case CtDrawingElementType::Rectangle: {
        if (stroke.points.size() < 2) break;
        double x0 = cx + stroke.points[0].x * zoom;
        double y0 = cy + stroke.points[0].y * zoom;
        double x1 = cx + stroke.points[1].x * zoom;
        double y1 = cy + stroke.points[1].y * zoom;
        double rx = std::min(x0, x1), ry = std::min(y0, y1);
        double rw = std::abs(x1 - x0), rh = std::abs(y1 - y0);
        cr.rectangle(rx, ry, rw, rh);
        fillAndStroke();
        break;
    }
    case CtDrawingElementType::RoundedRectangle: {
        if (stroke.points.size() < 2) break;
        double x0 = cx + stroke.points[0].x * zoom;
        double y0 = cy + stroke.points[0].y * zoom;
        double x1 = cx + stroke.points[1].x * zoom;
        double y1 = cy + stroke.points[1].y * zoom;
        double rx = std::min(x0, x1), ry = std::min(y0, y1);
        double rw = std::abs(x1 - x0), rh = std::abs(y1 - y0);
        double rr = std::min(std::min(rw, rh) * 0.25, 12.0 * zoom);
        _drawRoundedRect(cr, rx, ry, rw, rh, rr);
        fillAndStroke();
        break;
    }
    case CtDrawingElementType::Ellipse: {
        if (stroke.points.size() < 2) break;
        double x0 = cx + stroke.points[0].x * zoom;
        double y0 = cy + stroke.points[0].y * zoom;
        double x1 = cx + stroke.points[1].x * zoom;
        double y1 = cy + stroke.points[1].y * zoom;
        double ex = std::min(x0, x1), ey = std::min(y0, y1);
        double ew = std::abs(x1 - x0), eh = std::abs(y1 - y0);
        if (ew > 0 && eh > 0) {
            cr.save();
            cr.translate(ex + ew / 2.0, ey + eh / 2.0);
            cr.scale(ew / 2.0, eh / 2.0);
            cr.arc(0, 0, 1.0, 0, 2.0 * M_PI);
            cr.restore();
            fillAndStroke();
        }
        break;
    }
    case CtDrawingElementType::Triangle: {
        if (stroke.points.size() < 2) break;
        double x0 = cx + stroke.points[0].x * zoom;
        double y0 = cy + stroke.points[0].y * zoom;
        double x1 = cx + stroke.points[1].x * zoom;
        double y1 = cy + stroke.points[1].y * zoom;
        double rx = std::min(x0, x1), ry = std::min(y0, y1);
        double rw = std::abs(x1 - x0), rh = std::abs(y1 - y0);
        cr.move_to(rx + rw / 2.0, ry);
        cr.line_to(rx, ry + rh);
        cr.line_to(rx + rw, ry + rh);
        cr.close_path();
        fillAndStroke();
        break;
    }
    case CtDrawingElementType::Diamond: {
        if (stroke.points.size() < 2) break;
        double x0 = cx + stroke.points[0].x * zoom;
        double y0 = cy + stroke.points[0].y * zoom;
        double x1 = cx + stroke.points[1].x * zoom;
        double y1 = cy + stroke.points[1].y * zoom;
        double rx = std::min(x0, x1), ry = std::min(y0, y1);
        double rw = std::abs(x1 - x0), rh = std::abs(y1 - y0);
        cr.move_to(rx + rw / 2.0, ry);
        cr.line_to(rx + rw, ry + rh / 2.0);
        cr.line_to(rx + rw / 2.0, ry + rh);
        cr.line_to(rx, ry + rh / 2.0);
        cr.close_path();
        fillAndStroke();
        break;
    }
    case CtDrawingElementType::Arrow: {
        if (stroke.points.size() < 2) break;
        double rx = cx + std::min(stroke.points[0].x, stroke.points[1].x) * zoom;
        double ry = cy + std::min(stroke.points[0].y, stroke.points[1].y) * zoom;
        double rw = std::abs(stroke.points[1].x - stroke.points[0].x) * zoom;
        double rh = std::abs(stroke.points[1].y - stroke.points[0].y) * zoom;
        cr.move_to(rx, ry + rh * 0.3);
        cr.line_to(rx + rw * 0.65, ry + rh * 0.3);
        cr.line_to(rx + rw * 0.65, ry);
        cr.line_to(rx + rw, ry + rh * 0.5);
        cr.line_to(rx + rw * 0.65, ry + rh);
        cr.line_to(rx + rw * 0.65, ry + rh * 0.7);
        cr.line_to(rx, ry + rh * 0.7);
        cr.close_path();
        fillAndStroke();
        break;
    }
    case CtDrawingElementType::DoubleArrow: {
        if (stroke.points.size() < 2) break;
        double rx = cx + std::min(stroke.points[0].x, stroke.points[1].x) * zoom;
        double ry = cy + std::min(stroke.points[0].y, stroke.points[1].y) * zoom;
        double rw = std::abs(stroke.points[1].x - stroke.points[0].x) * zoom;
        double rh = std::abs(stroke.points[1].y - stroke.points[0].y) * zoom;
        cr.move_to(rx, ry + rh * 0.5);
        cr.line_to(rx + rw * 0.35, ry);
        cr.line_to(rx + rw * 0.35, ry + rh * 0.3);
        cr.line_to(rx + rw * 0.65, ry + rh * 0.3);
        cr.line_to(rx + rw * 0.65, ry);
        cr.line_to(rx + rw, ry + rh * 0.5);
        cr.line_to(rx + rw * 0.65, ry + rh);
        cr.line_to(rx + rw * 0.65, ry + rh * 0.7);
        cr.line_to(rx + rw * 0.35, ry + rh * 0.7);
        cr.line_to(rx + rw * 0.35, ry + rh);
        cr.close_path();
        fillAndStroke();
        break;
    }
    case CtDrawingElementType::Freehand:
    default: {
        if (stroke.points.size() < 2) break;
        cr.move_to(cx + stroke.points[0].x * zoom, cy + stroke.points[0].y * zoom);
        for (size_t j = 1; j < stroke.points.size(); ++j) {
            cr.line_to(cx + stroke.points[j].x * zoom, cy + stroke.points[j].y * zoom);
        }
        bool closed = (stroke.points.size() >= 3 &&
            stroke.points.front() == stroke.points.back());
        if (closed) {
            cr.close_path();
            fillAndStroke();
        } else {
            cr.stroke();
        }
        break;
    }
    }
    cr.unset_dash();

    if (std::abs(stroke.rotation) > 1e-6) {
        cr.restore();
    }
}

/*static*/void CtDrawingOverlay::_drawArrowHead(CtCairo& cr,
                                       double tipX, double tipY,
                                       double fromX, double fromY,
                                       double lineWidth, double zoom,
                                       CtDrawingArrowStyle style)
{
    double dx = tipX - fromX;
    double dy = tipY - fromY;
    double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-6) return;
    dx /= len;
    dy /= len;

    double arrowLen = std::max(10.0, lineWidth * zoom * 4.0);
    double arrowHalfW = arrowLen * 0.4;
    double bx = tipX - dx * arrowLen;
    double by = tipY - dy * arrowLen;
    double px = -dy, py = dx;
    double lx = bx + px * arrowHalfW, ly = by + py * arrowHalfW;
    double rx = bx - px * arrowHalfW, ry = by - py * arrowHalfW;

    cr.unset_dash();
    if (style == CtDrawingArrowStyle::Solid) {
        cr.move_to(tipX, tipY);
        cr.line_to(lx, ly);
        cr.line_to(rx, ry);
        cr.close_path();
        cr.fill();
    } else {
        cr.set_line_cap(CAIRO_LINE_CAP_ROUND);
        cr.set_line_join(CAIRO_LINE_JOIN_ROUND);
        cr.move_to(lx, ly);
        cr.line_to(tipX, tipY);
        cr.line_to(rx, ry);
        cr.stroke();
    }
}

/*static*/void CtDrawingOverlay::_drawRoundedRect(CtCairo& cr,
                                         double x, double y, double w, double h, double r)
{
    r = std::min(r, std::min(w / 2.0, h / 2.0));
    cr.begin_new_sub_path();
    cr.arc(x + w - r, y + r, r, -M_PI / 2.0, 0.0);
    cr.arc(x + w - r, y + h - r, r, 0.0, M_PI / 2.0);
    cr.arc(x + r, y + h - r, r, M_PI / 2.0, M_PI);
    cr.arc(x + r, y + r, r, M_PI, 3.0 * M_PI / 2.0);
    cr.close_path();
}

CtDrawingHitZone CtDrawingOverlay::_hitTest(double mx, double my,
                                             const CtDrawingCanvas& canvas,
                                             double hScroll, double vScroll, double zoom)
{
    double cx = canvas.x * zoom - hScroll;
    double cy = canvas.y * zoom - vScroll;
    double cw = canvas.width * zoom;
    double ch = canvas.height * zoom;
    double e = EDGE_HIT_THRESHOLD;

    if (mx < cx - e || mx > cx + cw + e || my < cy - e || my > cy + ch + e) {
        return CtDrawingHitZone::None;
    }

    bool onLeft = mx >= cx - e && mx <= cx + e;
    bool onRight = mx >= cx + cw - e && mx <= cx + cw + e;
    bool onTop = my >= cy - e && my <= cy + e;
    bool onBottom = my >= cy + ch - e && my <= cy + ch + e;

    if (onTop && onLeft) return CtDrawingHitZone::TopLeft;
    if (onTop && onRight) return CtDrawingHitZone::TopRight;
    if (onBottom && onLeft) return CtDrawingHitZone::BottomLeft;
    if (onBottom && onRight) return CtDrawingHitZone::BottomRight;
    if (onLeft) return CtDrawingHitZone::Left;
    if (onRight) return CtDrawingHitZone::Right;
    if (onTop) return CtDrawingHitZone::Top;
    if (onBottom) return CtDrawingHitZone::Bottom;

    double headerH = HEADER_HEIGHT * zoom;
    if (my >= cy && my <= cy + headerH) {
        return CtDrawingHitZone::Header;
    }

    if (mx >= cx && mx <= cx + cw && my >= cy && my <= cy + ch) {
        return CtDrawingHitZone::Interior;
    }

    return CtDrawingHitZone::None;
}

int CtDrawingOverlay::_hitTestCanvas(double mx, double my,
                                      double hScroll, double vScroll, double zoom)
{
    auto treeIter = _pMainWin->curr_tree_iter();
    if (!treeIter) return -1;

    auto* bridge = _pMainWin->get_command_bridge();
    if (!bridge || !bridge->isActive()) return -1;

    auto nodeModel = bridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
    if (!nodeModel) return -1;

    const auto& canvases = nodeModel->getDrawingCanvases();
    // iterate back-to-front so topmost canvas wins
    for (int i = static_cast<int>(canvases.size()) - 1; i >= 0; --i) {
        if (_hitTest(mx, my, canvases[i], hScroll, vScroll, zoom) != CtDrawingHitZone::None) {
            return i;
        }
    }
    return -1;
}

double CtDrawingOverlay::_distPointToSegment(double px, double py,
                                              double ax, double ay,
                                              double bx, double by)
{
    double dx = bx - ax, dy = by - ay;
    double lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-12) return std::hypot(px - ax, py - ay);
    double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0, 1.0);
    return std::hypot(px - (ax + t * dx), py - (ay + t * dy));
}

int CtDrawingOverlay::_hitTestStroke(double mx, double my,
                                      const CtDrawingCanvas& canvas,
                                      double hScroll, double vScroll, double zoom)
{
    double cx = canvas.x * zoom - hScroll;
    double cy = canvas.y * zoom - vScroll;
    double threshold = STROKE_HIT_THRESHOLD;

    double bestDist = threshold + 1.0;
    int bestIdx = -1;

    for (size_t si = 0; si < canvas.strokes.size(); ++si) {
        const auto& stroke = canvas.strokes[si];
        const auto& pts = stroke.points;
        double dist = threshold + 1.0;

        double lmx = mx, lmy = my;
        if (std::abs(stroke.rotation) > 1e-6) {
            double scx, scy;
            _strokeCenter(stroke, scx, scy);
            double pivotX = cx + scx * zoom;
            double pivotY = cy + scy * zoom;
            double cosA = std::cos(-stroke.rotation);
            double sinA = std::sin(-stroke.rotation);
            double rdx = mx - pivotX, rdy = my - pivotY;
            lmx = pivotX + rdx * cosA - rdy * sinA;
            lmy = pivotY + rdx * sinA + rdy * cosA;
        }
        // use lmx/lmy (inverse-rotated mouse) for all hit tests below
        #define mx lmx
        #define my lmy

        switch (stroke.type) {
        case CtDrawingElementType::Text: {
            if (pts.empty() || stroke.textContent.empty()) continue;
            int tw, th;
            measureText(stroke, stroke.fontSize * zoom, tw, th);
            double tx = cx + pts[0].x * zoom;
            double ty = cy + pts[0].y * zoom;
            const auto& ft = stroke.fontTransform;
            double det = ft.a * ft.d - ft.b * ft.c;
            if (std::abs(det) < 1e-12) continue;
            double dx = mx - tx, dy = my - ty;
            double ux = ( ft.d * dx - ft.b * dy) / det;
            double uy = (-ft.c * dx + ft.a * dy) / det;
            if (ux >= 0 && ux <= tw && uy >= 0 && uy <= th) {
                dist = 0.0;
            }
            break;
        }
        case CtDrawingElementType::Line: {
            if (pts.size() < 2) continue;
            dist = _distPointToSegment(mx, my,
                cx + pts[0].x * zoom, cy + pts[0].y * zoom,
                cx + pts[1].x * zoom, cy + pts[1].y * zoom);
            break;
        }
        case CtDrawingElementType::RoundedRectangle:
        case CtDrawingElementType::Rectangle: {
            if (pts.size() < 2) continue;
            double x0 = cx + pts[0].x * zoom, y0 = cy + pts[0].y * zoom;
            double x1 = cx + pts[1].x * zoom, y1 = cy + pts[1].y * zoom;
            double rx = std::min(x0, x1), ry = std::min(y0, y1);
            double rw = std::abs(x1 - x0), rh = std::abs(y1 - y0);
            if (stroke.filled && mx >= rx && mx <= rx + rw && my >= ry && my <= ry + rh) {
                dist = 0.0;
            } else {
                double d1 = _distPointToSegment(mx, my, rx, ry, rx + rw, ry);
                double d2 = _distPointToSegment(mx, my, rx + rw, ry, rx + rw, ry + rh);
                double d3 = _distPointToSegment(mx, my, rx + rw, ry + rh, rx, ry + rh);
                double d4 = _distPointToSegment(mx, my, rx, ry + rh, rx, ry);
                dist = std::min({d1, d2, d3, d4});
            }
            break;
        }
        case CtDrawingElementType::Ellipse: {
            if (pts.size() < 2) continue;
            double x0 = cx + pts[0].x * zoom, y0 = cy + pts[0].y * zoom;
            double x1 = cx + pts[1].x * zoom, y1 = cy + pts[1].y * zoom;
            double ecx = (x0 + x1) / 2.0, ecy = (y0 + y1) / 2.0;
            double a = std::abs(x1 - x0) / 2.0, b = std::abs(y1 - y0) / 2.0;
            if (a > 0 && b > 0) {
                double nx = (mx - ecx) / a, ny = (my - ecy) / b;
                double ellipseR = nx * nx + ny * ny;
                if (stroke.filled && ellipseR <= 1.0) {
                    dist = 0.0;
                } else {
                    double boundaryDist = std::abs(std::sqrt(ellipseR) - 1.0) * std::min(a, b);
                    dist = boundaryDist;
                }
            }
            break;
        }
        case CtDrawingElementType::Polyline: {
            for (size_t j = 1; j < pts.size(); ++j) {
                double d = _distPointToSegment(mx, my,
                    cx + pts[j-1].x * zoom, cy + pts[j-1].y * zoom,
                    cx + pts[j].x * zoom, cy + pts[j].y * zoom);
                if (d < dist) dist = d;
            }
            break;
        }
        case CtDrawingElementType::BezierCurve: {
            if (pts.size() < 4) continue;
            double bx0 = cx + pts[0].x * zoom, by0 = cy + pts[0].y * zoom;
            double bc1x = cx + pts[1].x * zoom, bc1y = cy + pts[1].y * zoom;
            double bc2x = cx + pts[2].x * zoom, bc2y = cy + pts[2].y * zoom;
            double bx3 = cx + pts[3].x * zoom, by3 = cy + pts[3].y * zoom;
            constexpr int N = 20;
            double prevX = bx0, prevY = by0;
            for (int k = 1; k <= N; ++k) {
                double t = static_cast<double>(k) / N;
                double u = 1.0 - t;
                double sx = u*u*u*bx0 + 3*u*u*t*bc1x + 3*u*t*t*bc2x + t*t*t*bx3;
                double sy = u*u*u*by0 + 3*u*u*t*bc1y + 3*u*t*t*bc2y + t*t*t*by3;
                double d = _distPointToSegment(mx, my, prevX, prevY, sx, sy);
                if (d < dist) dist = d;
                prevX = sx;
                prevY = sy;
            }
            break;
        }
        case CtDrawingElementType::Triangle: {
            if (pts.size() < 2) continue;
            double x0 = cx + pts[0].x * zoom, y0 = cy + pts[0].y * zoom;
            double x1 = cx + pts[1].x * zoom, y1 = cy + pts[1].y * zoom;
            double rx = std::min(x0, x1), ry = std::min(y0, y1);
            double rw = std::abs(x1 - x0), rh = std::abs(y1 - y0);
            double tx = rx + rw / 2.0, ty = ry;
            double bx1 = rx, by1 = ry + rh;
            double bx2 = rx + rw, by2 = ry + rh;
            if (stroke.filled) {
                double d1 = (mx - bx1) * (ty - by1) - (tx - bx1) * (my - by1);
                double d2 = (mx - bx2) * (by1 - by2) - (bx1 - bx2) * (my - by2);
                double d3 = (mx - tx) * (by2 - ty) - (bx2 - tx) * (my - ty);
                bool hasNeg = (d1 < 0) || (d2 < 0) || (d3 < 0);
                bool hasPos = (d1 > 0) || (d2 > 0) || (d3 > 0);
                if (!(hasNeg && hasPos)) dist = 0.0;
            }
            if (dist > 0.0) {
                double da = _distPointToSegment(mx, my, tx, ty, bx1, by1);
                double db = _distPointToSegment(mx, my, bx1, by1, bx2, by2);
                double dc = _distPointToSegment(mx, my, bx2, by2, tx, ty);
                dist = std::min({da, db, dc});
            }
            break;
        }
        case CtDrawingElementType::Diamond: {
            if (pts.size() < 2) continue;
            double x0 = cx + pts[0].x * zoom, y0 = cy + pts[0].y * zoom;
            double x1 = cx + pts[1].x * zoom, y1 = cy + pts[1].y * zoom;
            double rx = std::min(x0, x1), ry = std::min(y0, y1);
            double rw = std::abs(x1 - x0), rh = std::abs(y1 - y0);
            double dtop_x = rx + rw / 2.0, dtop_y = ry;
            double dright_x = rx + rw, dright_y = ry + rh / 2.0;
            double dbottom_x = rx + rw / 2.0, dbottom_y = ry + rh;
            double dleft_x = rx, dleft_y = ry + rh / 2.0;
            if (stroke.filled) {
                double hw = rw / 2.0, hh = rh / 2.0;
                double dcx = rx + hw, dcy = ry + hh;
                if (hw > 0 && hh > 0) {
                    double nx = std::abs(mx - dcx) / hw;
                    double ny = std::abs(my - dcy) / hh;
                    if (nx + ny <= 1.0) dist = 0.0;
                }
            }
            if (dist > 0.0) {
                double da = _distPointToSegment(mx, my, dtop_x, dtop_y, dright_x, dright_y);
                double db = _distPointToSegment(mx, my, dright_x, dright_y, dbottom_x, dbottom_y);
                double dc = _distPointToSegment(mx, my, dbottom_x, dbottom_y, dleft_x, dleft_y);
                double dd = _distPointToSegment(mx, my, dleft_x, dleft_y, dtop_x, dtop_y);
                dist = std::min({da, db, dc, dd});
            }
            break;
        }
        case CtDrawingElementType::Arrow: {
            if (pts.size() < 2) continue;
            double x0 = cx + std::min(pts[0].x, pts[1].x) * zoom;
            double y0 = cy + std::min(pts[0].y, pts[1].y) * zoom;
            double aw = std::abs(pts[1].x - pts[0].x) * zoom;
            double ah = std::abs(pts[1].y - pts[0].y) * zoom;
            std::vector<std::pair<double,double>> averts = {
                {x0, y0+ah*0.3}, {x0+aw*0.65, y0+ah*0.3}, {x0+aw*0.65, y0},
                {x0+aw, y0+ah*0.5}, {x0+aw*0.65, y0+ah}, {x0+aw*0.65, y0+ah*0.7},
                {x0, y0+ah*0.7}
            };
            if (stroke.filled) {
                bool inside = false;
                for (size_t vi = 0, vj = averts.size()-1; vi < averts.size(); vj = vi++) {
                    if (((averts[vi].second > my) != (averts[vj].second > my)) &&
                        (mx < (averts[vj].first-averts[vi].first)*(my-averts[vi].second)/(averts[vj].second-averts[vi].second)+averts[vi].first))
                        inside = !inside;
                }
                if (inside) { dist = 0.0; break; }
            }
            for (size_t vi = 0; vi < averts.size(); ++vi) {
                size_t vj = (vi + 1) % averts.size();
                double d = _distPointToSegment(mx, my, averts[vi].first, averts[vi].second, averts[vj].first, averts[vj].second);
                if (d < dist) dist = d;
            }
            break;
        }
        case CtDrawingElementType::DoubleArrow: {
            if (pts.size() < 2) continue;
            double x0 = cx + std::min(pts[0].x, pts[1].x) * zoom;
            double y0 = cy + std::min(pts[0].y, pts[1].y) * zoom;
            double aw = std::abs(pts[1].x - pts[0].x) * zoom;
            double ah = std::abs(pts[1].y - pts[0].y) * zoom;
            std::vector<std::pair<double,double>> averts = {
                {x0, y0+ah*0.5}, {x0+aw*0.35, y0}, {x0+aw*0.35, y0+ah*0.3},
                {x0+aw*0.65, y0+ah*0.3}, {x0+aw*0.65, y0},
                {x0+aw, y0+ah*0.5}, {x0+aw*0.65, y0+ah}, {x0+aw*0.65, y0+ah*0.7},
                {x0+aw*0.35, y0+ah*0.7}, {x0+aw*0.35, y0+ah}
            };
            if (stroke.filled) {
                bool inside = false;
                for (size_t vi = 0, vj = averts.size()-1; vi < averts.size(); vj = vi++) {
                    if (((averts[vi].second > my) != (averts[vj].second > my)) &&
                        (mx < (averts[vj].first-averts[vi].first)*(my-averts[vi].second)/(averts[vj].second-averts[vi].second)+averts[vi].first))
                        inside = !inside;
                }
                if (inside) { dist = 0.0; break; }
            }
            for (size_t vi = 0; vi < averts.size(); ++vi) {
                size_t vj = (vi + 1) % averts.size();
                double d = _distPointToSegment(mx, my, averts[vi].first, averts[vi].second, averts[vj].first, averts[vj].second);
                if (d < dist) dist = d;
            }
            break;
        }
        case CtDrawingElementType::Freehand:
        default: {
            for (size_t j = 1; j < pts.size(); ++j) {
                double d = _distPointToSegment(mx, my,
                    cx + pts[j-1].x * zoom, cy + pts[j-1].y * zoom,
                    cx + pts[j].x * zoom, cy + pts[j].y * zoom);
                if (d < dist) dist = d;
            }
            break;
        }
        }

        #undef mx
        #undef my

        if (dist < bestDist) {
            bestDist = dist;
            bestIdx = static_cast<int>(si);
        }
    }

    return bestDist <= threshold ? bestIdx : -1;
}

bool CtDrawingOverlay::_onButtonPress(const PointerEvent* event)
{
    if (!_drawingMode) return false;

    const double hScroll = _scrollX();
    const double vScroll = _scrollY();
    double zoom = _pMainWin->get_rt_zoom_scale_factor();

    if (event->button == Qt::RightButton) {
        // The menu takes the release of the left button
        (void)cancelDrag();
        int ci = _hitTestCanvas(event->x, event->y, hScroll, vScroll, zoom);
        _chooseCanvas(ci);
        if (ci >= 0) {
            auto* bridge2 = _pMainWin->get_command_bridge();
            if (bridge2 && bridge2->isActive()) {
                auto nm = bridge2->getDocumentModel()->getNodeById(_pMainWin->curr_tree_iter().get_node_id());
                if (nm && static_cast<size_t>(ci) < nm->getDrawingCanvases().size()) {
                    double csx = nm->getDrawingCanvases()[ci].x * zoom - hScroll;
                    double csy = nm->getDrawingCanvases()[ci].y * zoom - vScroll;
                    _lastClickCanvasX = (event->x - csx) / zoom;
                    _lastClickCanvasY = (event->y - csy) / zoom;
                }
            }
            _redraw();
        }
        _showContextMenu(event);
        return true;
    }

    if (event->button != Qt::LeftButton) return false;

    // The release of the button before did not come here. A line of several clicks goes on
    if (CtDrawingDragType::None != _dragType) (void)cancelDrag();

    int ci = _hitTestCanvas(event->x, event->y, hScroll, vScroll, zoom);
    // Outside the canvases a drag makes a canvas, and a click leaves the mode when the button is released
    if (ci < 0 && !_polylineActive && !_bezierActive) {
        _dragStartX = event->x;
        _dragStartY = event->y;
        _dragType = CtDrawingDragType::CreateCanvas;
        _dragCanvasOrigW = 0.0;
        _dragCanvasOrigH = 0.0;
        return true;
    }

    if (ci < 0) {
        setDrawingMode(false);
        _selectedCanvasIdx = -1;
        _hideToolbar();
        return true;
    }

    if (_selectedCanvasIdx != ci) {
        _chooseCanvas(ci);
        _showToolbar();
    }
    setFocus();

    auto* bridge = _pMainWin->get_command_bridge();
    auto nodeModel = bridge->getDocumentModel()->getNodeById(_pMainWin->curr_tree_iter().get_node_id());
    if (!nodeModel) return false;

    const auto& canvas = nodeModel->getDrawingCanvases()[ci];
    auto zone = _hitTest(event->x, event->y, canvas, hScroll, vScroll, zoom);

    _canvasBeforeDrag = canvas;
    _dragNode = nodeModel;
    _dragStartX = event->x;
    _dragStartY = event->y;
    _dragCanvasOrigX = canvas.x;
    _dragCanvasOrigY = canvas.y;
    _dragCanvasOrigW = canvas.width;
    _dragCanvasOrigH = canvas.height;

    if (zone == CtDrawingHitZone::Header) {
        _dragType = CtDrawingDragType::Move;
    }
    else if (zone >= CtDrawingHitZone::TopLeft && zone <= CtDrawingHitZone::Bottom) {
        _dragType = CtDrawingDragType::Resize;
        _resizeZone = zone;
    }
    else if (zone == CtDrawingHitZone::Interior) {
        if (_currentTool == CtDrawingTool::Rotate) {
            int si = _hitTestStroke(event->x, event->y, canvas, hScroll, vScroll, zoom);
            if (si >= 0) {
                double canvasScreenX = canvas.x * zoom - hScroll;
                double canvasScreenY = canvas.y * zoom - vScroll;
                double emx = (event->x - canvasScreenX) / zoom;
                double emy = (event->y - canvasScreenY) / zoom;

                if (_selectedStrokeIndices.size() > 1 && _selectedStrokeIndices.count(si)) {
                    _rotatingGroup = true;
                    _rotateSelOrigPoints.clear();
                    _rotateSelOrigRotations.clear();
                    _rotateSelOrigCenters.clear();
                    _rotateGroupCenterX = 0.0;
                    _rotateGroupCenterY = 0.0;
                    int count = 0;
                    for (int idx : _selectedStrokeIndices) {
                        if (static_cast<size_t>(idx) < canvas.strokes.size()) {
                            _rotateSelOrigPoints[idx] = canvas.strokes[idx].points;
                            _rotateSelOrigRotations[idx] = canvas.strokes[idx].rotation;
                            double scx, scy;
                            _strokeCenter(canvas.strokes[idx], scx, scy);
                            _rotateSelOrigCenters[idx] = {scx, scy};
                            _rotateGroupCenterX += scx;
                            _rotateGroupCenterY += scy;
                            ++count;
                        }
                    }
                    if (count > 0) {
                        _rotateGroupCenterX /= count;
                        _rotateGroupCenterY /= count;
                    }
                    _rotateGroupDelta = 0.0;
                    _rotateGroupBBoxMinX = 1e9; _rotateGroupBBoxMinY = 1e9;
                    _rotateGroupBBoxMaxX = -1e9; _rotateGroupBBoxMaxY = -1e9;
                    for (int idx2 : _selectedStrokeIndices) {
                        if (static_cast<size_t>(idx2) < canvas.strokes.size()) {
                            double sMinX, sMinY, sMaxX, sMaxY;
                            _strokeBoundingBox(canvas.strokes[idx2], sMinX, sMinY, sMaxX, sMaxY);
                            _rotateGroupBBoxMinX = std::min(_rotateGroupBBoxMinX, sMinX);
                            _rotateGroupBBoxMinY = std::min(_rotateGroupBBoxMinY, sMinY);
                            _rotateGroupBBoxMaxX = std::max(_rotateGroupBBoxMaxX, sMaxX);
                            _rotateGroupBBoxMaxY = std::max(_rotateGroupBBoxMaxY, sMaxY);
                        }
                    }
                    _rotateStartAngle = std::atan2(emy - _rotateGroupCenterY, emx - _rotateGroupCenterX);
                } else {
                    _rotatingGroup = false;
                    _rotateStrokeIdx = si;
                    _rotateOrigRotation = canvas.strokes[si].rotation;
                    double scx, scy;
                    _strokeCenter(canvas.strokes[si], scx, scy);
                    _rotateStartAngle = std::atan2(emy - scy, emx - scx);
                    if (!_selectedStrokeIndices.count(si)) {
                        _selectedStrokeIndices.clear();
                        _selectedStrokeIndices.insert(si);
                    }
                }
                _dragType = CtDrawingDragType::RotateStroke;
            }
            return true;
        }

        if (_currentTool == CtDrawingTool::Select) {
            double canvasScreenX = canvas.x * zoom - hScroll;
            double canvasScreenY = canvas.y * zoom - vScroll;
            double mx = (event->x - canvasScreenX) / zoom;
            double my = (event->y - canvasScreenY) / zoom;
            _lastClickCanvasX = mx;
            _lastClickCanvasY = my;
            bool ctrlHeld = event->ctrl;

            // check Bezier handle hit first (when exactly one BezierCurve selected)
            if (_selectStrokeIdx >= 0 &&
                static_cast<size_t>(_selectStrokeIdx) < canvas.strokes.size())
            {
                const auto& sel = canvas.strokes[_selectStrokeIdx];
                if (sel.type == CtDrawingElementType::BezierCurve && sel.points.size() >= 4) {
                    constexpr double hitR = 8.0;
                    for (int pi = 0; pi < 4; ++pi) {
                        double ddx = mx - sel.points[pi].x;
                        double ddy = my - sel.points[pi].y;
                        if (ddx * ddx + ddy * ddy <= hitR * hitR) {
                            _selectOrigPoints = sel.points;
                            _selectDragPointIdx = pi;
                            _dragType = CtDrawingDragType::EditPoint;
                            return true;
                        }
                    }
                }
            }

            // hit-test strokes
            int si = _hitTestStroke(event->x, event->y, canvas, hScroll, vScroll, zoom);

            if (si >= 0) {
                if (ctrlHeld) {
                    // toggle stroke in/out of selection
                    if (_selectedStrokeIndices.count(si)) {
                        _selectedStrokeIndices.erase(si);
                    } else {
                        _selectedStrokeIndices.insert(si);
                    }
                } else if (_selectedStrokeIndices.count(si)) {
                    // clicked on already-selected stroke: start MoveSelection
                    _moveSelOrigPoints.clear();
                    for (int idx : _selectedStrokeIndices) {
                        if (static_cast<size_t>(idx) < canvas.strokes.size()) {
                            _moveSelOrigPoints[idx] = canvas.strokes[idx].points;
                        }
                    }
                    _dragType = CtDrawingDragType::MoveSelection;
                } else {
                    // plain click on stroke: select just this one
                    _selectedStrokeIndices.clear();
                    _selectedStrokeIndices.insert(si);
                }
            } else {
                // clicked empty space
                if (!ctrlHeld) {
                    _selectedStrokeIndices.clear();
                }
                // start rubber-band selection
                _selectBandStartX = event->x;
                _selectBandStartY = event->y;
                _selectBandEndX = event->x;
                _selectBandEndY = event->y;
                _dragType = CtDrawingDragType::SelectBand;
            }

            // show Bezier handles only when exactly one BezierCurve is selected
            if (_selectedStrokeIndices.size() == 1) {
                int onlyIdx = *_selectedStrokeIndices.begin();
                if (static_cast<size_t>(onlyIdx) < canvas.strokes.size() &&
                    canvas.strokes[onlyIdx].type == CtDrawingElementType::BezierCurve) {
                    _selectStrokeIdx = onlyIdx;
                } else {
                    _selectStrokeIdx = -1;
                }
            } else {
                _selectStrokeIdx = -1;
            }
            _selectDragPointIdx = -1;
            _selectOrigPoints.clear();
            _redraw();
            return true;
        }

        if (_currentTool == CtDrawingTool::Scale) {
            double canvasScreenX = canvas.x * zoom - hScroll;
            double canvasScreenY = canvas.y * zoom - vScroll;

            // if we have a selected stroke, check handle hit first
            if (!_selectedStrokeIndices.empty()) {
                // compute combined bounding box (rotation-aware for handle positions)
                double bMinX = 1e9, bMinY = 1e9, bMaxX = -1e9, bMaxY = -1e9;
                for (int idx : _selectedStrokeIndices) {
                    if (static_cast<size_t>(idx) < canvas.strokes.size()) {
                        double sMinX, sMinY, sMaxX, sMaxY;
                        _strokeBoundingBox(canvas.strokes[idx], sMinX, sMinY, sMaxX, sMaxY);
                        bMinX = std::min(bMinX, sMinX);
                        bMinY = std::min(bMinY, sMinY);
                        bMaxX = std::max(bMaxX, sMaxX);
                        bMaxY = std::max(bMaxY, sMaxY);
                    }
                }
                constexpr double handleScreenR = 12.0;
                double corners[][2] = {
                    {bMinX, bMinY}, {bMaxX, bMinY},
                    {bMinX, bMaxY}, {bMaxX, bMaxY}
                };
                for (int h = 0; h < 4; ++h) {
                    double sx = canvasScreenX + corners[h][0] * zoom;
                    double sy = canvasScreenY + corners[h][1] * zoom;
                    double ddx = event->x - sx;
                    double ddy = event->y - sy;
                    if (ddx * ddx + ddy * ddy <= handleScreenR * handleScreenR) {
                        _scaleHandleIdx = h;

                        // bake rotation into points so scaling works in visual space
                        auto& canvasMut = nodeModel->getDrawingCanvasesMut()[ci];
                        _scalePreBakePoints.clear();
                        _scalePreBakeRotations.clear();
                        _scalePreBakeTypes.clear();
                        for (int idx : _selectedStrokeIndices) {
                            if (static_cast<size_t>(idx) >= canvasMut.strokes.size()) continue;
                            auto& stroke = canvasMut.strokes[idx];
                            if (std::abs(stroke.rotation) < 1e-6) continue;
                            if (stroke.type == CtDrawingElementType::Text) continue;
                            _scalePreBakePoints[idx] = stroke.points;
                            _scalePreBakeRotations[idx] = stroke.rotation;
                            double scx, scy;
                            _strokeCenter(stroke, scx, scy);
                            double cosA = std::cos(stroke.rotation);
                            double sinA = std::sin(stroke.rotation);

                            bool is2PointShape = (stroke.points.size() == 2 &&
                                stroke.type != CtDrawingElementType::Line &&
                                stroke.type != CtDrawingElementType::Freehand &&
                                stroke.type != CtDrawingElementType::Polyline &&
                                stroke.type != CtDrawingElementType::BezierCurve &&
                                stroke.type != CtDrawingElementType::Text);
                            if (is2PointShape) {
                                _scalePreBakeTypes[idx] = stroke.type;
                                double x0 = std::min(stroke.points[0].x, stroke.points[1].x);
                                double y0 = std::min(stroke.points[0].y, stroke.points[1].y);
                                double x1 = std::max(stroke.points[0].x, stroke.points[1].x);
                                double y1 = std::max(stroke.points[0].y, stroke.points[1].y);
                                double bw = x1 - x0, bh = y1 - y0;
                                double midX = (x0 + x1) / 2.0;
                                double midY = (y0 + y1) / 2.0;
                                std::vector<CtDrawingPoint> visualPts;
                                if (stroke.type == CtDrawingElementType::Triangle) {
                                    visualPts = {{midX,y0}, {x0,y1}, {x1,y1}};
                                } else if (stroke.type == CtDrawingElementType::Diamond) {
                                    visualPts = {{midX,y0}, {x1,midY}, {midX,y1}, {x0,midY}};
                                } else if (stroke.type == CtDrawingElementType::Ellipse) {
                                    double rx = (x1 - x0) / 2.0, ry = (y1 - y0) / 2.0;
                                    constexpr int segs = 32;
                                    for (int s = 0; s < segs; ++s) {
                                        double a = 2.0 * M_PI * s / segs;
                                        visualPts.push_back({midX + rx * std::cos(a),
                                                             midY + ry * std::sin(a)});
                                    }
                                } else if (stroke.type == CtDrawingElementType::Arrow) {
                                    visualPts = {
                                        {x0, y0+bh*0.3}, {x0+bw*0.65, y0+bh*0.3}, {x0+bw*0.65, y0},
                                        {x1, midY}, {x0+bw*0.65, y1}, {x0+bw*0.65, y0+bh*0.7},
                                        {x0, y0+bh*0.7}
                                    };
                                } else if (stroke.type == CtDrawingElementType::DoubleArrow) {
                                    visualPts = {
                                        {x0, midY}, {x0+bw*0.35, y0}, {x0+bw*0.35, y0+bh*0.3},
                                        {x0+bw*0.65, y0+bh*0.3}, {x0+bw*0.65, y0},
                                        {x1, midY}, {x0+bw*0.65, y1}, {x0+bw*0.65, y0+bh*0.7},
                                        {x0+bw*0.35, y0+bh*0.7}, {x0+bw*0.35, y1}
                                    };
                                } else {
                                    visualPts = {{x0,y0}, {x1,y0}, {x1,y1}, {x0,y1}};
                                }
                                stroke.points.resize(visualPts.size() + 1);
                                for (size_t v = 0; v < visualPts.size(); ++v) {
                                    double dx = visualPts[v].x - scx;
                                    double dy = visualPts[v].y - scy;
                                    stroke.points[v].x = scx + dx * cosA - dy * sinA;
                                    stroke.points[v].y = scy + dx * sinA + dy * cosA;
                                }
                                stroke.points[visualPts.size()] = stroke.points[0];
                                stroke.type = CtDrawingElementType::Freehand;
                            } else {
                                for (auto& p : stroke.points) {
                                    double dx = p.x - scx, dy = p.y - scy;
                                    p.x = scx + dx * cosA - dy * sinA;
                                    p.y = scy + dx * sinA + dy * cosA;
                                }
                            }
                            stroke.rotation = 0.0;
                        }

                        // recompute bbox from baked (rotation-free) points
                        bMinX = 1e9; bMinY = 1e9; bMaxX = -1e9; bMaxY = -1e9;
                        for (int idx : _selectedStrokeIndices) {
                            if (static_cast<size_t>(idx) < canvasMut.strokes.size()) {
                                double sMinX, sMinY, sMaxX, sMaxY;
                                _strokeBoundingBox(canvasMut.strokes[idx], sMinX, sMinY, sMaxX, sMaxY);
                                bMinX = std::min(bMinX, sMinX);
                                bMinY = std::min(bMinY, sMinY);
                                bMaxX = std::max(bMaxX, sMaxX);
                                bMaxY = std::max(bMaxY, sMaxY);
                            }
                        }
                        // anchor and bbox from post-bake coordinates
                        double bakedCorners[][2] = {
                            {bMinX, bMinY}, {bMaxX, bMinY},
                            {bMinX, bMaxY}, {bMaxX, bMaxY}
                        };
                        _scaleAnchorX = bakedCorners[3 - h][0];
                        _scaleAnchorY = bakedCorners[3 - h][1];
                        _scaleBBoxMinX = bMinX;
                        _scaleBBoxMinY = bMinY;
                        _scaleBBoxMaxX = bMaxX;
                        _scaleBBoxMaxY = bMaxY;
                        _scaleOrigPoints.clear();
                        _scaleOrigFontTransforms.clear();
                        _scaleOrigTextCenters.clear();
                        _scaleTextDims.clear();
                        for (int idx : _selectedStrokeIndices) {
                            if (static_cast<size_t>(idx) < canvasMut.strokes.size()) {
                                _scaleOrigPoints[idx] = canvasMut.strokes[idx].points;
                                if (canvasMut.strokes[idx].type == CtDrawingElementType::Text) {
                                    _scaleOrigFontTransforms[idx] = canvasMut.strokes[idx].fontTransform;
                                    double cx, cy;
                                    _strokeCenter(canvasMut.strokes[idx], cx, cy);
                                    _scaleOrigTextCenters[idx] = {cx, cy};
                                    int tw, th;
                                    measureText(canvasMut.strokes[idx], canvasMut.strokes[idx].fontSize, tw, th);
                                    _scaleTextDims[idx] = {tw, th};
                                }
                            }
                        }
                        _dragType = CtDrawingDragType::ScaleSelection;
                        return true;
                    }
                }
            }

            // hit-test strokes for selection or group move
            int si = _hitTestStroke(event->x, event->y, canvas, hScroll, vScroll, zoom);
            if (si >= 0 && _selectedStrokeIndices.count(si)) {
                _moveSelOrigPoints.clear();
                for (int idx : _selectedStrokeIndices) {
                    if (static_cast<size_t>(idx) < canvas.strokes.size()) {
                        _moveSelOrigPoints[idx] = canvas.strokes[idx].points;
                    }
                }
                _dragType = CtDrawingDragType::MoveSelection;
            } else if (si >= 0) {
                _selectedStrokeIndices.clear();
                _selectedStrokeIndices.insert(si);
            } else {
                _selectedStrokeIndices.clear();
            }
            _scaleHandleIdx = -1;
            _scaleOrigPoints.clear();
            _scaleOrigFontTransforms.clear();
            _scaleOrigTextCenters.clear();
            _scaleTextDims.clear();
            _scalePreBakePoints.clear();
            _scalePreBakeRotations.clear();

            _scalePreBakeTypes.clear();
            _redraw();
            return true;
        }

        if (_currentTool == CtDrawingTool::Rubber) {
            int si = _hitTestStroke(event->x, event->y, canvas, hScroll, vScroll, zoom);
            if (si >= 0) {
                auto treeIter = _pMainWin->curr_tree_iter();
                auto cmd = std::make_unique<EraseStrokeCommand>(
                    bridge->getDocumentModel(), treeIter.get_node_id(),
                    static_cast<size_t>(ci), canvas.strokes[si], static_cast<size_t>(si));
                bridge->executeCommand(std::move(cmd));
                _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
            }
            return true;
        }

        double canvasScreenX = canvas.x * zoom - hScroll;
        double canvasScreenY = canvas.y * zoom - vScroll;
        double px = (event->x - canvasScreenX) / zoom;
        double py = (event->y - canvasScreenY) / zoom;

        if (_currentTool == CtDrawingTool::Line && _currentLineType == CtDrawingElementType::BezierCurve) {
            if (!_bezierActive) {
                _bezierActive = true;
                _bezierPhase = 1;
                _bezierPoints.clear();
                _bezierPoints.push_back({px, py});
                _previewActive = true;
                _previewEnd = {px, py};
            } else if (_bezierPhase == 1) {
                _bezierPoints.push_back({px, py});
                _bezierPhase = 2;
            } else if (_bezierPhase == 2) {
                _bezierPoints.push_back({px, py});
                _bezierPhase = 3;
            } else if (_bezierPhase == 3) {
                _previewActive = false;
                _bezierActive = false;
                CtDrawingPoint cp2 = {px, py};
                CtDrawingStroke newStroke;
                newStroke.color = _currentColor;
                newStroke.fillColor = _currentFillColor;
                newStroke.lineWidth = _currentLineWidth;
                newStroke.opacity = _currentOpacity;
                newStroke.lineStyle = _currentLineStyle;
                newStroke.type = CtDrawingElementType::BezierCurve;
                newStroke.arrowHead = _currentArrowHead;
                newStroke.arrowStyle = _currentArrowStyle;
                newStroke.points.push_back(_bezierPoints[0]);
                newStroke.points.push_back(_bezierPoints[2]);
                newStroke.points.push_back(cp2);
                newStroke.points.push_back(_bezierPoints[1]);
                auto cmd = std::make_unique<DrawStrokeCommand>(
                    bridge->getDocumentModel(), _pMainWin->curr_tree_iter().get_node_id(), ci,
                    std::move(newStroke));
                bridge->executeCommand(std::move(cmd));
                _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
                _selectedStrokeIndices.clear();
                _selectedStrokeIndices.insert(static_cast<int>(canvas.strokes.size()) - 1);
                _bezierPhase = 0;
                _bezierPoints.clear();
            }
            _redraw();
            return true;
        } else if (_currentTool == CtDrawingTool::Line && _currentLineType == CtDrawingElementType::Polyline) {
            if (!_polylineActive) {
                _polylineActive = true;
                _polylinePoints.clear();
                _polylinePoints.push_back({px, py});
                _previewActive = true;
                _previewEnd = {px, py};
            } else {
                if (event->doubleClick) {
                    _previewActive = false;
                    _polylineActive = false;
                    while (_polylinePoints.size() >= 2) {
                        auto& a = _polylinePoints[_polylinePoints.size() - 2];
                        auto& b = _polylinePoints[_polylinePoints.size() - 1];
                        if (std::abs(a.x - b.x) < 1.0 && std::abs(a.y - b.y) < 1.0)
                            _polylinePoints.pop_back();
                        else break;
                    }
                    if (_polylinePoints.size() >= 2) {
                        CtDrawingStroke newStroke;
                        newStroke.color = _currentColor;
                        newStroke.fillColor = _currentFillColor;
                        newStroke.lineWidth = _currentLineWidth;
                        newStroke.opacity = _currentOpacity;
                        newStroke.lineStyle = _currentLineStyle;
                        newStroke.type = CtDrawingElementType::Polyline;
                        newStroke.arrowHead = _currentArrowHead;
                        newStroke.arrowStyle = _currentArrowStyle;
                        newStroke.points = _polylinePoints;
                        auto cmd = std::make_unique<DrawStrokeCommand>(
                            bridge->getDocumentModel(), _pMainWin->curr_tree_iter().get_node_id(), ci,
                            std::move(newStroke));
                        bridge->executeCommand(std::move(cmd));
                        _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
                        _selectedStrokeIndices.clear();
                        _selectedStrokeIndices.insert(static_cast<int>(canvas.strokes.size()) - 1);
                    }
                    _polylinePoints.clear();
                } else {
                    _polylinePoints.push_back({px, py});
                }
            }
            _redraw();
            return true;
        } else if (_currentTool == CtDrawingTool::Line || _currentTool == CtDrawingTool::Shape) {
            _selectedStrokeIndices.clear();
            _previewActive = true;
            _previewStart = {px, py};
            _previewEnd = {px, py};
            _dragType = CtDrawingDragType::Draw;
        } else if (_currentTool == CtDrawingTool::Text) {
            // The dialog opens when the button is released. A text that is there already is edited
            const int si = _hitTestStroke(event->x, event->y, canvas, hScroll, vScroll, zoom);
            const bool onText = si >= 0 && canvas.strokes[si].type == CtDrawingElementType::Text;
            _textRequest = TextRequest{px, py, static_cast<size_t>(ci), onText ? si : -1};
            return true;
        } else {
            // Pencil — freehand drawing
            _selectedStrokeIndices.clear();
            _dragType = CtDrawingDragType::Draw;
            auto& canvasMut = nodeModel->getDrawingCanvasesMut()[ci];
            CtDrawingStroke newStroke;
            newStroke.color = _currentColor;
            newStroke.fillColor = _currentFillColor;
            newStroke.lineWidth = _currentLineWidth;
            newStroke.opacity = _currentOpacity;
            newStroke.lineStyle = _currentLineStyle;
            newStroke.type = CtDrawingElementType::Freehand;
            newStroke.points.push_back({px, py});
            canvasMut.strokes.push_back(std::move(newStroke));
            _redraw();
        }
    }

    return true;
}

bool CtDrawingOverlay::_onMotionNotify(const PointerEvent* event)
{
    if (!_drawingMode) return false;

    if (_dragType == CtDrawingDragType::CreateCanvas) {
        _dragCanvasOrigW = event->x - _dragStartX;
        _dragCanvasOrigH = event->y - _dragStartY;
        _redraw();
        return true;
    }

    if ((_polylineActive || _bezierActive) && _previewActive && _selectedCanvasIdx >= 0) {
        auto* bridge2 = _pMainWin->get_command_bridge();
        if (bridge2 && bridge2->isActive()) {
            auto nm = bridge2->getDocumentModel()->getNodeById(_pMainWin->curr_tree_iter().get_node_id());
            if (nm) {
                const auto& canvases2 = nm->getDrawingCanvases();
                if (static_cast<size_t>(_selectedCanvasIdx) < canvases2.size()) {
                    double zoom2 = _pMainWin->get_rt_zoom_scale_factor();
                    const double hS = _scrollX();
                    const double vS = _scrollY();
                    double ccx = canvases2[_selectedCanvasIdx].x * zoom2 - hS;
                    double ccy = canvases2[_selectedCanvasIdx].y * zoom2 - vS;
                    _previewEnd.x = (event->x - ccx) / zoom2;
                    _previewEnd.y = (event->y - ccy) / zoom2;
                    _redraw();
                }
            }
        }
        return true;
    }

    if (_dragType == CtDrawingDragType::None) {
        const double hScroll = _scrollX();
        const double vScroll = _scrollY();
        double zoom = _pMainWin->get_rt_zoom_scale_factor();

        int ci = _hitTestCanvas(event->x, event->y, hScroll, vScroll, zoom);
        Qt::CursorShape cursorType = ci < 0 ? Qt::CrossCursor : Qt::ArrowCursor;
        if (ci >= 0) {
            auto* bridge = _pMainWin->get_command_bridge();
            if (bridge && bridge->isActive()) {
                auto nodeModel = bridge->getDocumentModel()->getNodeById(_pMainWin->curr_tree_iter().get_node_id());
                if (nodeModel) {
                    auto zone = _hitTest(event->x, event->y, nodeModel->getDrawingCanvases()[ci], hScroll, vScroll, zoom);
                    switch (zone) {
                        case CtDrawingHitZone::TopLeft:     cursorType = Qt::SizeFDiagCursor; break;
                        case CtDrawingHitZone::TopRight:    cursorType = Qt::SizeBDiagCursor; break;
                        case CtDrawingHitZone::BottomLeft:  cursorType = Qt::SizeBDiagCursor; break;
                        case CtDrawingHitZone::BottomRight: cursorType = Qt::SizeFDiagCursor; break;
                        case CtDrawingHitZone::Left:        cursorType = Qt::SizeHorCursor; break;
                        case CtDrawingHitZone::Right:       cursorType = Qt::SizeHorCursor; break;
                        case CtDrawingHitZone::Top:         cursorType = Qt::SizeVerCursor; break;
                        case CtDrawingHitZone::Bottom:      cursorType = Qt::SizeVerCursor; break;
                        case CtDrawingHitZone::Header:      cursorType = Qt::SizeAllCursor; break;
                        case CtDrawingHitZone::Interior:
                            if (_currentTool == CtDrawingTool::Rotate) {
                                const auto& canvases2 = nodeModel->getDrawingCanvases();
                                int si = _hitTestStroke(event->x, event->y, canvases2[ci], hScroll, vScroll, zoom);
                                if (si >= 0) cursorType = Qt::CrossCursor;
                            }
                            else if (_currentTool == CtDrawingTool::Select) {
                                const auto& canvases2 = nodeModel->getDrawingCanvases();
                                // check Bezier handle hover
                                if (_selectStrokeIdx >= 0 &&
                                    static_cast<size_t>(_selectStrokeIdx) < canvases2[ci].strokes.size())
                                {
                                    const auto& sel = canvases2[ci].strokes[_selectStrokeIdx];
                                    if (sel.type == CtDrawingElementType::BezierCurve && sel.points.size() >= 4) {
                                        double csx = canvases2[ci].x * zoom - hScroll;
                                        double csy = canvases2[ci].y * zoom - vScroll;
                                        double smx = (event->x - csx) / zoom;
                                        double smy = (event->y - csy) / zoom;
                                        constexpr double hitR = 8.0;
                                        for (int pi = 0; pi < 4; ++pi) {
                                            double ddx = smx - sel.points[pi].x;
                                            double ddy = smy - sel.points[pi].y;
                                            if (ddx * ddx + ddy * ddy <= hitR * hitR) {
                                                cursorType = Qt::PointingHandCursor;
                                                break;
                                            }
                                        }
                                    }
                                }
                                if (cursorType == Qt::ArrowCursor) {
                                    int si = _hitTestStroke(event->x, event->y, canvases2[ci], hScroll, vScroll, zoom);
                                    if (si >= 0) {
                                        if (_selectedStrokeIndices.count(si)) {
                                            cursorType = Qt::SizeAllCursor;
                                        } else {
                                            cursorType = Qt::PointingHandCursor;
                                        }
                                    }
                                }
                            }
                            else if (_currentTool == CtDrawingTool::Scale) {
                                const auto& canvases2 = nodeModel->getDrawingCanvases();
                                if (!_selectedStrokeIndices.empty()) {
                                    double bMinX = 1e9, bMinY = 1e9, bMaxX = -1e9, bMaxY = -1e9;
                                    for (int si2 : _selectedStrokeIndices) {
                                        if (static_cast<size_t>(si2) < canvases2[ci].strokes.size()) {
                                            double sMinX, sMinY, sMaxX, sMaxY;
                                            _strokeBoundingBox(canvases2[ci].strokes[si2], sMinX, sMinY, sMaxX, sMaxY);
                                            bMinX = std::min(bMinX, sMinX);
                                            bMinY = std::min(bMinY, sMinY);
                                            bMaxX = std::max(bMaxX, sMaxX);
                                            bMaxY = std::max(bMaxY, sMaxY);
                                        }
                                    }
                                    double csx = canvases2[ci].x * zoom - hScroll;
                                    double csy = canvases2[ci].y * zoom - vScroll;
                                    constexpr double handleScreenR = 12.0;
                                    double corners[][2] = {
                                        {bMinX, bMinY}, {bMaxX, bMinY},
                                        {bMinX, bMaxY}, {bMaxX, bMaxY}
                                    };
                                    Qt::CursorShape cornerCursors[] = {
                                        Qt::SizeFDiagCursor, Qt::SizeBDiagCursor,
                                        Qt::SizeBDiagCursor, Qt::SizeFDiagCursor
                                    };
                                    for (int h = 0; h < 4; ++h) {
                                        double sx = csx + corners[h][0] * zoom;
                                        double sy = csy + corners[h][1] * zoom;
                                        double ddx = event->x - sx;
                                        double ddy = event->y - sy;
                                        if (ddx * ddx + ddy * ddy <= handleScreenR * handleScreenR) {
                                            cursorType = cornerCursors[h];
                                            break;
                                        }
                                    }
                                }
                                if (cursorType == Qt::ArrowCursor) {
                                    int si = _hitTestStroke(event->x, event->y, canvases2[ci], hScroll, vScroll, zoom);
                                    if (si >= 0) {
                                        if (_selectedStrokeIndices.count(si)) {
                                            cursorType = Qt::SizeAllCursor;
                                        } else {
                                            cursorType = Qt::PointingHandCursor;
                                        }
                                    }
                                }
                            }
                            break;
                        default: break;
                    }
                }
            }
        }
        setCursor(cursorType);
        return false;
    }

    if (_selectedCanvasIdx < 0) return false;

    auto* bridge = _pMainWin->get_command_bridge();
    auto nodeModel = bridge->getDocumentModel()->getNodeById(_pMainWin->curr_tree_iter().get_node_id());
    if (!nodeModel) return false;

    auto& canvases = nodeModel->getDrawingCanvasesMut();
    if (static_cast<size_t>(_selectedCanvasIdx) >= canvases.size()) return false;

    double zoom = _pMainWin->get_rt_zoom_scale_factor();
    double dx = (event->x - _dragStartX) / zoom;
    double dy = (event->y - _dragStartY) / zoom;

    auto& canvas = canvases[_selectedCanvasIdx];

    if (_dragType == CtDrawingDragType::Move) {
        canvas.x = _dragCanvasOrigX + dx;
        canvas.y = _dragCanvasOrigY + dy;
        if (_toolbarVisible) _updateToolbarPosition();
        updateScrollableExtent();
        _redraw();
        return true;
    }

    if (_dragType == CtDrawingDragType::MoveStroke) {
        if (_moveStrokeIdx >= 0 && static_cast<size_t>(_moveStrokeIdx) < canvas.strokes.size()) {
            auto& pts = canvas.strokes[_moveStrokeIdx].points;
            for (size_t i = 0; i < pts.size(); ++i) {
                pts[i].x = _moveStrokeOrigPoints[i].x + dx;
                pts[i].y = _moveStrokeOrigPoints[i].y + dy;
            }
            _redraw();
        }
        return true;
    }

    if (_dragType == CtDrawingDragType::RotateStroke) {
        const double hScrollR = _scrollX();
        const double vScrollR = _scrollY();
        double canvasScreenX = canvas.x * zoom - hScrollR;
        double canvasScreenY = canvas.y * zoom - vScrollR;
        double emx = (event->x - canvasScreenX) / zoom;
        double emy = (event->y - canvasScreenY) / zoom;

        if (_rotatingGroup) {
            double currentAngle = std::atan2(emy - _rotateGroupCenterY, emx - _rotateGroupCenterX);
            double delta = currentAngle - _rotateStartAngle;
            _rotateGroupDelta = delta;
            double cosD = std::cos(delta);
            double sinD = std::sin(delta);
            for (int idx : _selectedStrokeIndices) {
                if (static_cast<size_t>(idx) < canvas.strokes.size() &&
                    _rotateSelOrigPoints.count(idx) &&
                    _rotateSelOrigCenters.count(idx))
                {
                    auto& stroke = canvas.strokes[idx];
                    const auto& origPts = _rotateSelOrigPoints[idx];
                    auto [ocx, ocy] = _rotateSelOrigCenters[idx];
                    double dcx = ocx - _rotateGroupCenterX;
                    double dcy = ocy - _rotateGroupCenterY;
                    double newCx = _rotateGroupCenterX + dcx * cosD - dcy * sinD;
                    double newCy = _rotateGroupCenterY + dcx * sinD + dcy * cosD;
                    double tx = newCx - ocx;
                    double ty = newCy - ocy;
                    stroke.points.resize(origPts.size());
                    for (size_t p = 0; p < origPts.size(); ++p) {
                        stroke.points[p].x = origPts[p].x + tx;
                        stroke.points[p].y = origPts[p].y + ty;
                    }
                    stroke.rotation = _rotateSelOrigRotations[idx] + delta;
                }
            }
            _redraw();
        } else if (_rotateStrokeIdx >= 0 && static_cast<size_t>(_rotateStrokeIdx) < canvas.strokes.size()) {
            double scx, scy;
            _strokeCenter(canvas.strokes[_rotateStrokeIdx], scx, scy);
            double currentAngle = std::atan2(emy - scy, emx - scx);
            double delta = currentAngle - _rotateStartAngle;
            canvas.strokes[_rotateStrokeIdx].rotation = _rotateOrigRotation + delta;
            _redraw();
        }
        return true;
    }

    if (_dragType == CtDrawingDragType::EditPoint) {
        if (_selectStrokeIdx >= 0 &&
            _selectDragPointIdx >= 0 &&
            static_cast<size_t>(_selectStrokeIdx) < canvas.strokes.size())
        {
            const double hScroll = _scrollX();
            const double vScroll = _scrollY();
            double canvasScreenX = canvas.x * zoom - hScroll;
            double canvasScreenY = canvas.y * zoom - vScroll;
            double mx = (event->x - canvasScreenX) / zoom;
            double my = (event->y - canvasScreenY) / zoom;
            canvas.strokes[_selectStrokeIdx].points[_selectDragPointIdx] = {mx, my};
            _redraw();
        }
        return true;
    }

    if (_dragType == CtDrawingDragType::SelectBand) {
        _selectBandEndX = event->x;
        _selectBandEndY = event->y;
        _redraw();
        return true;
    }

    if (_dragType == CtDrawingDragType::MoveSelection) {
        for (auto& [idx, origPts] : _moveSelOrigPoints) {
            if (static_cast<size_t>(idx) < canvas.strokes.size()) {
                auto& pts = canvas.strokes[idx].points;
                for (size_t i = 0; i < pts.size() && i < origPts.size(); ++i) {
                    pts[i].x = origPts[i].x + dx;
                    pts[i].y = origPts[i].y + dy;
                }
            }
        }
        _redraw();
        return true;
    }

    if (_dragType == CtDrawingDragType::ScaleSelection) {
        double bboxW = _scaleBBoxMaxX - _scaleBBoxMinX;
        double bboxH = _scaleBBoxMaxY - _scaleBBoxMinY;
        if (bboxW < 1.0) bboxW = 1.0;
        if (bboxH < 1.0) bboxH = 1.0;
        const double hScrollS = _scrollX();
        const double vScrollS = _scrollY();
        double canvasScreenX = canvas.x * zoom - hScrollS;
        double canvasScreenY = canvas.y * zoom - vScrollS;
        double mx = (event->x - canvasScreenX) / zoom;
        double my = (event->y - canvasScreenY) / zoom;
        double newW = std::abs(mx - _scaleAnchorX);
        double newH = std::abs(my - _scaleAnchorY);
        double scaleX = newW / bboxW;
        double scaleY = newH / bboxH;
        if (scaleX < 0.05) scaleX = 0.05;
        if (scaleY < 0.05) scaleY = 0.05;

        for (auto& [idx, origPts] : _scaleOrigPoints) {
            if (static_cast<size_t>(idx) >= canvas.strokes.size()) continue;
            auto& pts = canvas.strokes[idx].points;

            if (_scaleOrigFontTransforms.count(idx)) {
                const auto& M = _scaleOrigFontTransforms[idx];
                double rot = canvas.strokes[idx].rotation;
                double cosR = std::cos(rot), sinR = std::sin(rot);
                double t11 = scaleX * cosR * cosR + scaleY * sinR * sinR;
                double t12 = (scaleY - scaleX) * cosR * sinR;
                double t21 = t12;
                double t22 = scaleX * sinR * sinR + scaleY * cosR * cosR;
                auto& ft = canvas.strokes[idx].fontTransform;
                ft.a = t11 * M.a + t12 * M.c;
                ft.b = t11 * M.b + t12 * M.d;
                ft.c = t21 * M.a + t22 * M.c;
                ft.d = t21 * M.b + t22 * M.d;

                if (_scaleOrigTextCenters.count(idx) && _scaleTextDims.count(idx)) {
                    auto [origCx, origCy] = _scaleOrigTextCenters[idx];
                    auto [tw, th] = _scaleTextDims[idx];
                    double targetCx = _scaleAnchorX + (origCx - _scaleAnchorX) * scaleX;
                    double targetCy = _scaleAnchorY + (origCy - _scaleAnchorY) * scaleY;
                    double newCrx = (ft.a * tw + ft.b * th) / 2.0;
                    double newCry = (ft.c * tw + ft.d * th) / 2.0;
                    pts[0].x = targetCx - newCrx;
                    pts[0].y = targetCy - newCry;
                }
            } else {
                for (size_t i = 0; i < pts.size() && i < origPts.size(); ++i) {
                    pts[i].x = _scaleAnchorX + (origPts[i].x - _scaleAnchorX) * scaleX;
                    pts[i].y = _scaleAnchorY + (origPts[i].y - _scaleAnchorY) * scaleY;
                }
            }
        }
        _redraw();
        return true;
    }

    if (_dragType == CtDrawingDragType::Resize) {
        double newX = _dragCanvasOrigX;
        double newY = _dragCanvasOrigY;
        double newW = _dragCanvasOrigW;
        double newH = _dragCanvasOrigH;

        switch (_resizeZone) {
            case CtDrawingHitZone::TopLeft:
                newX += dx; newY += dy; newW -= dx; newH -= dy; break;
            case CtDrawingHitZone::TopRight:
                newY += dy; newW += dx; newH -= dy; break;
            case CtDrawingHitZone::BottomLeft:
                newX += dx; newW -= dx; newH += dy; break;
            case CtDrawingHitZone::BottomRight:
                newW += dx; newH += dy; break;
            case CtDrawingHitZone::Left:
                newX += dx; newW -= dx; break;
            case CtDrawingHitZone::Right:
                newW += dx; break;
            case CtDrawingHitZone::Top:
                newY += dy; newH -= dy; break;
            case CtDrawingHitZone::Bottom:
                newH += dy; break;
            default: break;
        }

        if (newW < MIN_CANVAS_WIDTH) { newW = MIN_CANVAS_WIDTH; newX = _dragCanvasOrigX; }
        if (newH < MIN_CANVAS_HEIGHT) { newH = MIN_CANVAS_HEIGHT; newY = _dragCanvasOrigY; }

        canvas.x = newX;
        canvas.y = newY;
        canvas.width = newW;
        canvas.height = newH;
        if (_toolbarVisible) _updateToolbarPosition();
        updateScrollableExtent();
        _redraw();
        return true;
    }

    if (_dragType == CtDrawingDragType::Draw) {
        if (_previewActive) {
            const double hScroll = _scrollX();
            const double vScroll = _scrollY();

            double cx = canvas.x * zoom - hScroll;
            double cy = canvas.y * zoom - vScroll;
            _previewEnd.x = (event->x - cx) / zoom;
            _previewEnd.y = (event->y - cy) / zoom;
            _redraw();
        } else if (!canvas.strokes.empty()) {
            const double hScroll = _scrollX();
            const double vScroll = _scrollY();

            double cx = canvas.x * zoom - hScroll;
            double cy = canvas.y * zoom - vScroll;
            double px = (event->x - cx) / zoom;
            double py = (event->y - cy) / zoom;
            canvas.strokes.back().points.push_back({px, py});
            _redraw();
        }
        return true;
    }

    return false;
}

bool CtDrawingOverlay::_onButtonRelease(const PointerEvent* event)
{
    if (!_drawingMode || event->button != Qt::LeftButton) return false;
    if (_textRequest) {
        const TextRequest request = *_textRequest;
        _textRequest.reset();
        _showTextDialog(request);
        return true;
    }
    if (_dragType == CtDrawingDragType::None) return false;

    if (_dragType == CtDrawingDragType::CreateCanvas) {
        const double moved = std::max(std::abs(event->x - _dragStartX), std::abs(event->y - _dragStartY));
        if (moved < QApplication::startDragDistance()) {
            setDrawingMode(false);
            _selectedCanvasIdx = -1;
            return true;
        }
        _dragType = CtDrawingDragType::None;

        auto* bridge = _pMainWin->get_command_bridge();
        auto treeIter = _pMainWin->curr_tree_iter();
        if (!bridge || !bridge->isActive() || !treeIter) {
            _redraw();
            return true;
        }

        const double hScroll = _scrollX();
        const double vScroll = _scrollY();
        double zoom = _pMainWin->get_rt_zoom_scale_factor();

        double sx = std::min(_dragStartX, event->x);
        double sy = std::min(_dragStartY, event->y);
        double w = std::abs(event->x - _dragStartX) / zoom;
        double h = std::abs(event->y - _dragStartY) / zoom;

        if (w >= MIN_CANVAS_WIDTH && h >= MIN_CANVAS_HEIGHT) {
            CtDrawingCanvas canvas;
            canvas.x = (sx + hScroll) / zoom;
            canvas.y = (sy + vScroll) / zoom;
            canvas.width = w;
            canvas.height = h;
            canvas.tsCreation = std::time(nullptr);
            canvas.tsLastSave = canvas.tsCreation;

            auto cmd = std::make_unique<AddCanvasCommand>(
                bridge->getDocumentModel(), treeIter.get_node_id(), canvas);
            bridge->executeCommand(std::move(cmd));

            auto nodeModel = bridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
            if (nodeModel) {
                _chooseCanvas(static_cast<int>(nodeModel->getDrawingCanvases().size()) - 1);
                _showToolbar();
            }
            _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
        }

        setCursor(Qt::ArrowCursor);
        updateScrollableExtent();
        _redraw();
        return true;
    }

    if (_selectedCanvasIdx < 0) return false;

    auto* bridge = _pMainWin->get_command_bridge();
    auto treeIter = _pMainWin->curr_tree_iter();
    if (!treeIter) { _dragType = CtDrawingDragType::None; return false; }

    auto nodeModel = bridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
    if (!nodeModel) { _dragType = CtDrawingDragType::None; return false; }

    auto& canvases = nodeModel->getDrawingCanvasesMut();
    size_t ci = static_cast<size_t>(_selectedCanvasIdx);
    if (ci >= canvases.size()) { _dragType = CtDrawingDragType::None; return false; }

    auto& canvas = canvases[ci];

    if (_dragType == CtDrawingDragType::Move) {
        if (canvas.x != _dragCanvasOrigX || canvas.y != _dragCanvasOrigY) {
            double newX = canvas.x, newY = canvas.y;
            canvas.x = _dragCanvasOrigX;
            canvas.y = _dragCanvasOrigY;
            auto cmd = std::make_unique<MoveCanvasCommand>(
                bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                _dragCanvasOrigX, _dragCanvasOrigY, newX, newY);
            bridge->executeCommand(std::move(cmd));
            _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
        }
        updateScrollableExtent();
    }
    else if (_dragType == CtDrawingDragType::MoveStroke) {
        if (_moveStrokeIdx >= 0 && static_cast<size_t>(_moveStrokeIdx) < canvas.strokes.size()) {
            auto newPoints = canvas.strokes[_moveStrokeIdx].points;
            canvas.strokes[_moveStrokeIdx].points = _moveStrokeOrigPoints;
            bool moved = false;
            for (size_t i = 0; i < newPoints.size(); ++i) {
                if (newPoints[i].x != _moveStrokeOrigPoints[i].x ||
                    newPoints[i].y != _moveStrokeOrigPoints[i].y) {
                    moved = true;
                    break;
                }
            }
            if (moved) {
                auto cmd = std::make_unique<MoveStrokeCommand>(
                    bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                    static_cast<size_t>(_moveStrokeIdx),
                    _moveStrokeOrigPoints, std::move(newPoints));
                bridge->executeCommand(std::move(cmd));
                _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
            }
        }
        _moveStrokeIdx = -1;
        _moveStrokeOrigPoints.clear();
    }
    else if (_dragType == CtDrawingDragType::RotateStroke) {
        if (_rotatingGroup) {
            auto compound = std::make_unique<CompoundCommand>("Rotate group");
            compound->setNodeId(treeIter.get_node_id());
            compound->setDrawingCanvasIdx(static_cast<int>(ci));
            compound->setDocumentModel(bridge->getDocumentModel());
            for (int idx : _selectedStrokeIndices) {
                if (static_cast<size_t>(idx) >= canvas.strokes.size()) continue;
                if (!_rotateSelOrigPoints.count(idx)) continue;
                auto& stroke = canvas.strokes[idx];
                auto newPts = stroke.points;
                double newRot = stroke.rotation;
                stroke.points = _rotateSelOrigPoints[idx];
                stroke.rotation = _rotateSelOrigRotations[idx];
                bool moved = false;
                for (size_t i = 0; i < newPts.size() && i < _rotateSelOrigPoints[idx].size(); ++i) {
                    if (newPts[i].x != _rotateSelOrigPoints[idx][i].x ||
                        newPts[i].y != _rotateSelOrigPoints[idx][i].y) {
                        moved = true;
                        break;
                    }
                }
                bool rotChanged = std::abs(newRot - _rotateSelOrigRotations[idx]) > 1e-6;
                if (moved || rotChanged) {
                    if (moved) {
                        compound->addCommand(std::make_unique<MoveStrokeCommand>(
                            bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                            static_cast<size_t>(idx),
                            _rotateSelOrigPoints[idx], newPts));
                    }
                    if (rotChanged) {
                        compound->addCommand(std::make_unique<RotateStrokeCommand>(
                            bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                            static_cast<size_t>(idx),
                            _rotateSelOrigRotations[idx], newRot));
                    }
                }
            }
            if (!compound->isEmpty()) {
                bridge->executeCommand(std::move(compound));
                _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
            }
            _rotateSelOrigPoints.clear();
            _rotateSelOrigRotations.clear();
            _rotateSelOrigCenters.clear();
            _rotatingGroup = false;
        } else {
            if (_rotateStrokeIdx >= 0 && static_cast<size_t>(_rotateStrokeIdx) < canvas.strokes.size()) {
                double newRotation = canvas.strokes[_rotateStrokeIdx].rotation;
                canvas.strokes[_rotateStrokeIdx].rotation = _rotateOrigRotation;
                if (std::abs(newRotation - _rotateOrigRotation) > 1e-6) {
                    auto cmd = std::make_unique<RotateStrokeCommand>(
                        bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                        static_cast<size_t>(_rotateStrokeIdx),
                        _rotateOrigRotation, newRotation);
                    bridge->executeCommand(std::move(cmd));
                    _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
                }
            }
            _rotateStrokeIdx = -1;
        }
    }
    else if (_dragType == CtDrawingDragType::EditPoint) {
        if (_selectStrokeIdx >= 0 &&
            _selectDragPointIdx >= 0 &&
            static_cast<size_t>(_selectStrokeIdx) < canvas.strokes.size())
        {
            auto newPoints = canvas.strokes[_selectStrokeIdx].points;
            canvas.strokes[_selectStrokeIdx].points = _selectOrigPoints;
            bool changed = false;
            for (size_t i = 0; i < newPoints.size() && i < _selectOrigPoints.size(); ++i) {
                if (newPoints[i].x != _selectOrigPoints[i].x ||
                    newPoints[i].y != _selectOrigPoints[i].y) {
                    changed = true;
                    break;
                }
            }
            if (changed) {
                auto cmd = std::make_unique<MoveStrokeCommand>(
                    bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                    static_cast<size_t>(_selectStrokeIdx),
                    _selectOrigPoints, std::move(newPoints));
                bridge->executeCommand(std::move(cmd));
                _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
            }
        }
        _selectDragPointIdx = -1;
        _selectOrigPoints.clear();
    }
    else if (_dragType == CtDrawingDragType::SelectBand) {
        const double hScroll = _scrollX();
        const double vScroll = _scrollY();
        double zoom2 = _pMainWin->get_rt_zoom_scale_factor();
        double canvasScreenX = canvas.x * zoom2 - hScroll;
        double canvasScreenY = canvas.y * zoom2 - vScroll;

        double bandMinX = (std::min(_selectBandStartX, _selectBandEndX) - canvasScreenX) / zoom2;
        double bandMinY = (std::min(_selectBandStartY, _selectBandEndY) - canvasScreenY) / zoom2;
        double bandMaxX = (std::max(_selectBandStartX, _selectBandEndX) - canvasScreenX) / zoom2;
        double bandMaxY = (std::max(_selectBandStartY, _selectBandEndY) - canvasScreenY) / zoom2;

        bool ctrlHeld = event->ctrl;
        std::set<int> hits;
        for (size_t si = 0; si < canvas.strokes.size(); ++si) {
            double sMinX, sMinY, sMaxX, sMaxY;
            _strokeBoundingBox(canvas.strokes[si], sMinX, sMinY, sMaxX, sMaxY);
            if (sMaxX >= bandMinX && sMinX <= bandMaxX &&
                sMaxY >= bandMinY && sMinY <= bandMaxY) {
                hits.insert(static_cast<int>(si));
            }
        }

        if (ctrlHeld) {
            for (int h : hits) {
                if (_selectedStrokeIndices.count(h))
                    _selectedStrokeIndices.erase(h);
                else
                    _selectedStrokeIndices.insert(h);
            }
        } else {
            _selectedStrokeIndices = hits;
        }

        if (_selectedStrokeIndices.size() == 1) {
            int onlyIdx = *_selectedStrokeIndices.begin();
            if (static_cast<size_t>(onlyIdx) < canvas.strokes.size() &&
                canvas.strokes[onlyIdx].type == CtDrawingElementType::BezierCurve) {
                _selectStrokeIdx = onlyIdx;
            } else {
                _selectStrokeIdx = -1;
            }
        } else {
            _selectStrokeIdx = -1;
        }

        _selectBandStartX = _selectBandStartY = 0.0;
        _selectBandEndX = _selectBandEndY = 0.0;
    }
    else if (_dragType == CtDrawingDragType::MoveSelection) {
        auto compound = std::make_unique<CompoundCommand>("Move strokes");
        compound->setNodeId(treeIter.get_node_id());
        compound->setDrawingCanvasIdx(static_cast<int>(ci));
        compound->setDocumentModel(bridge->getDocumentModel());
        bool anyMoved = false;

        for (auto& [idx, origPts] : _moveSelOrigPoints) {
            if (static_cast<size_t>(idx) < canvas.strokes.size()) {
                auto newPoints = canvas.strokes[idx].points;
                canvas.strokes[idx].points = origPts;
                bool moved = false;
                for (size_t i = 0; i < newPoints.size() && i < origPts.size(); ++i) {
                    if (newPoints[i].x != origPts[i].x || newPoints[i].y != origPts[i].y) {
                        moved = true;
                        break;
                    }
                }
                if (moved) {
                    compound->addCommand(std::make_unique<MoveStrokeCommand>(
                        bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                        static_cast<size_t>(idx), origPts, std::move(newPoints)));
                    anyMoved = true;
                }
            }
        }

        if (anyMoved) {
            bridge->executeCommand(std::move(compound));
            _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
        }
        _moveSelOrigPoints.clear();
    }
    else if (_dragType == CtDrawingDragType::ScaleSelection) {
        auto compound = std::make_unique<CompoundCommand>("Scale strokes");
        compound->setNodeId(treeIter.get_node_id());
        compound->setDrawingCanvasIdx(static_cast<int>(ci));
        compound->setDocumentModel(bridge->getDocumentModel());
        bool anyChanged = false;

        // A click on the handle: the press has already written the rotation into the points
        if (event->x == _dragStartX && event->y == _dragStartY && _canvasBeforeDrag) {
            canvas = *_canvasBeforeDrag;
            _scaleOrigPoints.clear();
        }

        for (auto& [idx, origPts] : _scaleOrigPoints) {
            if (static_cast<size_t>(idx) >= canvas.strokes.size()) continue;
            auto& stroke = canvas.strokes[idx];
            CtDrawingStroke newStroke = stroke;

            // use pre-bake points as the "old" state for undo
            auto& oldPts = _scalePreBakePoints.count(idx)
                ? _scalePreBakePoints[idx] : origPts;
            double oldRot = _scalePreBakeRotations.count(idx)
                ? _scalePreBakeRotations[idx] : stroke.rotation;

            bool typeChanged = _scalePreBakeTypes.count(idx) > 0;
            bool fontTransformChanged = _scaleOrigFontTransforms.count(idx) > 0;

            if (typeChanged || fontTransformChanged) {
                CtDrawingStroke oldStroke = stroke;
                oldStroke.points = oldPts;
                oldStroke.rotation = oldRot;
                if (typeChanged) oldStroke.type = _scalePreBakeTypes[idx];
                if (fontTransformChanged) {
                    oldStroke.fontTransform = _scaleOrigFontTransforms[idx];
                }

                bool changed = (oldStroke.points != newStroke.points ||
                                oldStroke.rotation != newStroke.rotation ||
                                oldStroke.type != newStroke.type ||
                                oldStroke.fontTransform != newStroke.fontTransform);

                stroke = oldStroke;

                if (changed) {
                    compound->addCommand(std::make_unique<StrokePropertiesCommand>(
                        bridge->getDocumentModel(), treeIter.get_node_id(),
                        static_cast<size_t>(ci), static_cast<size_t>(idx),
                        std::move(oldStroke), std::move(newStroke)));
                    anyChanged = true;
                }
            } else {
                stroke.points = oldPts;
                if (_scalePreBakeRotations.count(idx)) {
                    stroke.rotation = oldRot;
                }

                bool pointsChanged = (oldPts.size() != newStroke.points.size());
                if (!pointsChanged) {
                    for (size_t i = 0; i < newStroke.points.size(); ++i) {
                        if (newStroke.points[i].x != oldPts[i].x || newStroke.points[i].y != oldPts[i].y) {
                            pointsChanged = true;
                            break;
                        }
                    }
                }
                bool rotChanged = _scalePreBakeRotations.count(idx) && std::abs(oldRot) > 1e-6;

                if (pointsChanged) {
                    compound->addCommand(std::make_unique<MoveStrokeCommand>(
                        bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                        static_cast<size_t>(idx), oldPts, std::move(newStroke.points)));
                    anyChanged = true;
                }
                if (rotChanged) {
                    compound->addCommand(std::make_unique<RotateStrokeCommand>(
                        bridge->getDocumentModel(), treeIter.get_node_id(),
                        static_cast<size_t>(ci), static_cast<size_t>(idx), oldRot, 0.0));
                    anyChanged = true;
                }
            }
        }

        if (anyChanged) {
            bridge->executeCommand(std::move(compound));
            _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
        }
        _scaleOrigPoints.clear();
        _scaleOrigFontTransforms.clear();
        _scaleOrigTextCenters.clear();
        _scaleTextDims.clear();
        _scalePreBakePoints.clear();
        _scalePreBakeRotations.clear();

        _scalePreBakeTypes.clear();
        _scaleHandleIdx = -1;
    }
    else if (_dragType == CtDrawingDragType::Resize) {
        double newX = canvas.x, newY = canvas.y;
        double newW = canvas.width, newH = canvas.height;
        canvas.x = _dragCanvasOrigX;
        canvas.y = _dragCanvasOrigY;
        canvas.width = _dragCanvasOrigW;
        canvas.height = _dragCanvasOrigH;
        if (newX != _dragCanvasOrigX || newY != _dragCanvasOrigY ||
            newW != _dragCanvasOrigW || newH != _dragCanvasOrigH) {
            auto cmd = std::make_unique<ResizeCanvasCommand>(
                bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                _dragCanvasOrigX, _dragCanvasOrigY, _dragCanvasOrigW, _dragCanvasOrigH,
                newX, newY, newW, newH);
            bridge->executeCommand(std::move(cmd));
            _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
        }
        updateScrollableExtent();
    }
    else if (_dragType == CtDrawingDragType::Draw) {
        if (_previewActive) {
            _previewActive = false;
            double dx = _previewEnd.x - _previewStart.x;
            double dy = _previewEnd.y - _previewStart.y;
            if (std::abs(dx) > 1.0 || std::abs(dy) > 1.0) {
                CtDrawingStroke newStroke;
                newStroke.color = _currentColor;
                newStroke.fillColor = _currentFillColor;
                newStroke.lineWidth = _currentLineWidth;
                newStroke.opacity = _currentOpacity;
                newStroke.lineStyle = _currentLineStyle;
                newStroke.filled = _currentFilled;
                newStroke.points.push_back(_previewStart);
                newStroke.points.push_back(_previewEnd);
                if (_currentTool == CtDrawingTool::Line) {
                    newStroke.type = _currentLineType;
                    newStroke.arrowHead = _currentArrowHead;
                    newStroke.arrowStyle = _currentArrowStyle;
                } else {
                    newStroke.type = _currentShapeType;
                }
                auto cmd = std::make_unique<DrawStrokeCommand>(
                    bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                    std::move(newStroke));
                bridge->executeCommand(std::move(cmd));
                _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
                _selectedStrokeIndices.clear();
                _selectedStrokeIndices.insert(static_cast<int>(canvas.strokes.size()) - 1);
            }
        } else if (!canvas.strokes.empty()) {
            CtDrawingStroke finishedStroke = canvas.strokes.back();
            canvas.strokes.pop_back();
            if (finishedStroke.points.size() >= 2) {
                auto cmd = std::make_unique<DrawStrokeCommand>(
                    bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                    std::move(finishedStroke));
                bridge->executeCommand(std::move(cmd));
                _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
                _selectedStrokeIndices.clear();
                _selectedStrokeIndices.insert(static_cast<int>(canvas.strokes.size()) - 1);
            }
        }
    }

    _dragType = CtDrawingDragType::None;
    _redraw();
    return true;
}

void CtDrawingOverlay::_showTextDialog(const TextRequest& request)
{
    CtCommandBridge* const bridge = _pMainWin->get_command_bridge();
    const CtTreeIter treeIter = _pMainWin->curr_tree_iter();
    const std::vector<CtDrawingCanvas>* const pCanvases = _canvases();
    if (not pCanvases or request.canvasIdx >= pCanvases->size()) return;
    const std::vector<CtDrawingStroke>& strokes = (*pCanvases)[request.canvasIdx].strokes;
    std::optional<CtDrawingStroke> existingStroke;
    if (request.strokeIdx >= 0 and static_cast<size_t>(request.strokeIdx) < strokes.size()) existingStroke = strokes[static_cast<size_t>(request.strokeIdx)];

    CtDialogs::CtDrawingText text;
    if (existingStroke) {
        text.text = CtString{existingStroke->textContent};
        text.fontFamily = existingStroke->fontFamily;
        text.fontSize = existingStroke->fontSize;
    }
    if (not CtDialogs::drawing_text_dialog(*_pMainWin, text) or text.text.empty()) return;

    CtDrawingStroke stroke;
    if (existingStroke) {
        stroke = *existingStroke; // with its colour, its place and its turn
    }
    else {
        stroke.type = CtDrawingElementType::Text;
        stroke.color = _currentColor;
        stroke.lineWidth = _currentLineWidth;
        stroke.opacity = _currentOpacity;
        stroke.lineStyle = _currentLineStyle;
        stroke.points.push_back({request.x, request.y});
    }
    stroke.textContent = text.text.raw();
    stroke.fontFamily = text.fontFamily;
    stroke.fontSize = text.fontSize;

    if (existingStroke) {
        auto compound = std::make_unique<CompoundCommand>("Edit text");
        compound->setNodeId(treeIter.get_node_id());
        compound->setDrawingCanvasIdx(static_cast<int>(request.canvasIdx));
        compound->setDocumentModel(bridge->getDocumentModel());
        compound->addCommand(std::make_unique<EraseStrokeCommand>(
            bridge->getDocumentModel(), treeIter.get_node_id(),
            request.canvasIdx, *existingStroke, static_cast<size_t>(request.strokeIdx)));
        compound->addCommand(std::make_unique<DrawStrokeCommand>(
            bridge->getDocumentModel(), treeIter.get_node_id(),
            request.canvasIdx, std::move(stroke)));
        bridge->executeCommand(std::move(compound));
    } else {
        bridge->executeCommand(std::make_unique<DrawStrokeCommand>(
            bridge->getDocumentModel(), treeIter.get_node_id(),
            request.canvasIdx, std::move(stroke)));
    }
    _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
    _selectedStrokeIndices.clear();
    if (const std::vector<CtDrawingCanvas>* const pNow = _canvases(); pNow and request.canvasIdx < pNow->size()) {
        _selectedStrokeIndices.insert(static_cast<int>((*pNow)[request.canvasIdx].strokes.size()) - 1);
    }
}

void CtDrawingOverlay::_strokeBoundingBox(const CtDrawingStroke& stroke,
                                          double& minX, double& minY,
                                          double& maxX, double& maxY,
                                          bool ignoreRotation)
{
    if (stroke.points.empty()) {
        minX = minY = maxX = maxY = 0.0;
        return;
    }

    double _textCornersX[4]{}, _textCornersY[4]{};
    bool _hasTextCorners = false;
    if (stroke.type == CtDrawingElementType::Text && !stroke.textContent.empty()) {
        int tw, th;
        measureText(stroke, stroke.fontSize, tw, th);
        const auto& ft = stroke.fontTransform;
        double ax = stroke.points[0].x, ay = stroke.points[0].y;
        _textCornersX[0] = ax;                               _textCornersY[0] = ay;
        _textCornersX[1] = ax + ft.a * tw;                   _textCornersY[1] = ay + ft.c * tw;
        _textCornersX[2] = ax + ft.a * tw + ft.b * th;       _textCornersY[2] = ay + ft.c * tw + ft.d * th;
        _textCornersX[3] = ax + ft.b * th;                   _textCornersY[3] = ay + ft.d * th;
        _hasTextCorners = true;
        minX = *std::min_element(_textCornersX, _textCornersX + 4);
        minY = *std::min_element(_textCornersY, _textCornersY + 4);
        maxX = *std::max_element(_textCornersX, _textCornersX + 4);
        maxY = *std::max_element(_textCornersY, _textCornersY + 4);
    } else {
        minX = maxX = stroke.points[0].x;
        minY = maxY = stroke.points[0].y;
        for (size_t i = 1; i < stroke.points.size(); ++i) {
            minX = std::min(minX, stroke.points[i].x);
            minY = std::min(minY, stroke.points[i].y);
            maxX = std::max(maxX, stroke.points[i].x);
            maxY = std::max(maxY, stroke.points[i].y);
        }
    }

    double hw = stroke.lineWidth / 2.0;

    if (!ignoreRotation && std::abs(stroke.rotation) > 1e-6) {
        double scx, scy;
        _strokeCenter(stroke, scx, scy);
        double cosA = std::cos(stroke.rotation);
        double sinA = std::sin(stroke.rotation);

        std::vector<std::pair<double,double>> visualPts;
        bool is2Point = (stroke.points.size() == 2 &&
            stroke.type != CtDrawingElementType::Line &&
            stroke.type != CtDrawingElementType::Freehand &&
            stroke.type != CtDrawingElementType::Polyline &&
            stroke.type != CtDrawingElementType::BezierCurve &&
            stroke.type != CtDrawingElementType::Text);

        if (is2Point) {
            double x0 = minX + hw, y0 = minY + hw, x1 = maxX - hw, y1 = maxY - hw;
            double bw = x1 - x0, bh = y1 - y0;
            double midX = (x0 + x1) / 2.0, midY = (y0 + y1) / 2.0;
            if (stroke.type == CtDrawingElementType::Triangle) {
                visualPts = {{midX,y0}, {x0,y1}, {x1,y1}};
            } else if (stroke.type == CtDrawingElementType::Diamond) {
                visualPts = {{midX,y0}, {x1,midY}, {midX,y1}, {x0,midY}};
            } else if (stroke.type == CtDrawingElementType::Ellipse) {
                double rx = (x1 - x0) / 2.0, ry = (y1 - y0) / 2.0;
                constexpr int segs = 16;
                for (int s = 0; s < segs; ++s) {
                    double a = 2.0 * M_PI * s / segs;
                    visualPts.push_back({midX + rx * std::cos(a), midY + ry * std::sin(a)});
                }
            } else if (stroke.type == CtDrawingElementType::Arrow) {
                visualPts = {
                    {x0, y0+bh*0.3}, {x0+bw*0.65, y0+bh*0.3}, {x0+bw*0.65, y0},
                    {x1, midY}, {x0+bw*0.65, y1}, {x0+bw*0.65, y0+bh*0.7},
                    {x0, y0+bh*0.7}
                };
            } else if (stroke.type == CtDrawingElementType::DoubleArrow) {
                visualPts = {
                    {x0, midY}, {x0+bw*0.35, y0}, {x0+bw*0.35, y0+bh*0.3},
                    {x0+bw*0.65, y0+bh*0.3}, {x0+bw*0.65, y0},
                    {x1, midY}, {x0+bw*0.65, y1}, {x0+bw*0.65, y0+bh*0.7},
                    {x0+bw*0.35, y0+bh*0.7}, {x0+bw*0.35, y1}
                };
            } else {
                visualPts = {{x0,y0}, {x1,y0}, {x1,y1}, {x0,y1}};
            }
        } else if (_hasTextCorners) {
            for (int ti = 0; ti < 4; ++ti)
                visualPts.push_back({_textCornersX[ti], _textCornersY[ti]});
        } else {
            for (const auto& p : stroke.points) {
                visualPts.push_back({p.x, p.y});
            }
        }

        double rMinX = 1e18, rMinY = 1e18, rMaxX = -1e18, rMaxY = -1e18;
        for (auto& [vx, vy] : visualPts) {
            double dx = vx - scx, dy = vy - scy;
            double rx = scx + dx * cosA - dy * sinA;
            double ry = scy + dx * sinA + dy * cosA;
            rMinX = std::min(rMinX, rx);
            rMinY = std::min(rMinY, ry);
            rMaxX = std::max(rMaxX, rx);
            rMaxY = std::max(rMaxY, ry);
        }
        minX = rMinX - hw; minY = rMinY - hw;
        maxX = rMaxX + hw; maxY = rMaxY + hw;
    } else {
        minX -= hw; minY -= hw;
        maxX += hw; maxY += hw;
    }
}

void CtDrawingOverlay::_drawSelectionHighlight(CtCairo& cr,
                                                const CtDrawingStroke& stroke,
                                                double cx, double cy, double zoom)
{
    bool axisAligned = (_currentTool == CtDrawingTool::Scale);
    double minX, minY, maxX, maxY;
    _strokeBoundingBox(stroke, minX, minY, maxX, maxY, !axisAligned);

    double sx = cx + minX * zoom;
    double sy = cy + minY * zoom;
    double sw = (maxX - minX) * zoom;
    double sh = (maxY - minY) * zoom;

    cr.set_source_rgba(0.2, 0.5, 1.0, 0.6);
    cr.set_line_width(1.5);
    std::vector<double> dashes{4.0, 3.0};
    cr.set_dash(dashes, 0.0);

    if (!axisAligned && std::abs(stroke.rotation) > 1e-6) {
        double scx, scy;
        _strokeCenter(stroke, scx, scy);
        double pivotX = cx + scx * zoom;
        double pivotY = cy + scy * zoom;
        cr.save();
        cr.translate(pivotX, pivotY);
        cr.rotate(stroke.rotation);
        cr.translate(-pivotX, -pivotY);
        cr.rectangle(sx, sy, sw, sh);
        cr.stroke();
        cr.restore();
    } else {
        cr.rectangle(sx, sy, sw, sh);
        cr.stroke();
    }
    cr.unset_dash();
}

void CtDrawingOverlay::_applyPropertyToSelection(std::function<void(CtDrawingStroke&)> mutate)
{
    if (_selectedStrokeIndices.empty() || _selectedCanvasIdx < 0) return;
    auto* bridge = _pMainWin->get_command_bridge();
    auto treeIter = _pMainWin->curr_tree_iter();
    if (!bridge || !bridge->isActive() || !treeIter) return;
    auto docModel = bridge->getDocumentModel();
    auto nodeModel = docModel->getNodeById(treeIter.get_node_id());
    if (!nodeModel) return;
    auto& canvases = nodeModel->getDrawingCanvasesMut();
    size_t ci = static_cast<size_t>(_selectedCanvasIdx);
    if (ci >= canvases.size()) return;

    auto compound = std::make_unique<CompoundCommand>("Change stroke properties");
    compound->setNodeId(treeIter.get_node_id());
    compound->setDrawingCanvasIdx(static_cast<int>(ci));
    compound->setDocumentModel(docModel);
    bool anyChanged = false;

    for (int idx : _selectedStrokeIndices) {
        if (static_cast<size_t>(idx) >= canvases[ci].strokes.size()) continue;
        CtDrawingStroke oldStroke = canvases[ci].strokes[idx];
        CtDrawingStroke newStroke = oldStroke;
        mutate(newStroke);
        if (newStroke.color != oldStroke.color ||
            newStroke.fillColor != oldStroke.fillColor ||
            newStroke.lineWidth != oldStroke.lineWidth ||
            newStroke.opacity != oldStroke.opacity ||
            newStroke.lineStyle != oldStroke.lineStyle ||
            newStroke.filled != oldStroke.filled ||
            newStroke.arrowHead != oldStroke.arrowHead ||
            newStroke.arrowStyle != oldStroke.arrowStyle)
        {
            compound->addCommand(std::make_unique<StrokePropertiesCommand>(
                docModel, treeIter.get_node_id(), ci,
                static_cast<size_t>(idx), std::move(oldStroke), std::move(newStroke)));
            anyChanged = true;
        }
    }

    if (anyChanged) {
        bridge->executeCommand(std::move(compound));
        _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
        _redraw();
    }
}

void CtDrawingOverlay::_clearStrokeSelection()
{
    _selectedStrokeIndices.clear();
    _selectStrokeIdx = -1;
    _selectDragPointIdx = -1;
    _selectOrigPoints.clear();
    _moveSelOrigPoints.clear();
}

void CtDrawingOverlay::_copySelectedStrokes()
{
    if (_selectedStrokeIndices.empty() || _selectedCanvasIdx < 0) return;
    auto* bridge = _pMainWin->get_command_bridge();
    auto treeIter = _pMainWin->curr_tree_iter();
    if (!bridge || !treeIter) return;
    auto nodeModel = bridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
    if (!nodeModel) return;
    const auto& canvases = nodeModel->getDrawingCanvases();
    size_t ci = static_cast<size_t>(_selectedCanvasIdx);
    if (ci >= canvases.size()) return;

    _strokeClipboard.clear();
    for (int idx : _selectedStrokeIndices) {
        if (static_cast<size_t>(idx) < canvases[ci].strokes.size()) {
            _strokeClipboard.push_back(canvases[ci].strokes[idx]);
        }
    }
}

void CtDrawingOverlay::_cutSelectedStrokes()
{
    (void)cancelDrag();
    _copySelectedStrokes();
    _deleteSelectedStrokes();
}

void CtDrawingOverlay::_pasteStrokes(double canvasX, double canvasY)
{
    (void)cancelDrag();
    if (_strokeClipboard.empty() || _selectedCanvasIdx < 0) return;
    auto* bridge = _pMainWin->get_command_bridge();
    auto treeIter = _pMainWin->curr_tree_iter();
    if (!bridge || !treeIter) return;
    auto nodeModel = bridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
    if (!nodeModel) return;
    const auto& canvases = nodeModel->getDrawingCanvases();
    size_t ci = static_cast<size_t>(_selectedCanvasIdx);
    if (ci >= canvases.size()) return;

    double groupMinX = 1e18, groupMinY = 1e18;
    double groupMaxX = -1e18, groupMaxY = -1e18;
    for (const auto& s : _strokeClipboard) {
        double bMinX, bMinY, bMaxX, bMaxY;
        _strokeBoundingBox(s, bMinX, bMinY, bMaxX, bMaxY);
        groupMinX = std::min(groupMinX, bMinX);
        groupMinY = std::min(groupMinY, bMinY);
        groupMaxX = std::max(groupMaxX, bMaxX);
        groupMaxY = std::max(groupMaxY, bMaxY);
    }
    double centerX = (groupMinX + groupMaxX) / 2.0;
    double centerY = (groupMinY + groupMaxY) / 2.0;

    if (canvasX < 0.0 || canvasY < 0.0) {
        canvasX = canvases[ci].width / 2.0;
        canvasY = canvases[ci].height / 2.0;
    }
    double offsetX = canvasX - centerX + 10.0;
    double offsetY = canvasY - centerY + 10.0;

    auto compound = std::make_unique<CompoundCommand>("Paste strokes");
    compound->setNodeId(treeIter.get_node_id());
    compound->setDrawingCanvasIdx(static_cast<int>(ci));
    compound->setDocumentModel(bridge->getDocumentModel());

    int baseIdx = static_cast<int>(canvases[ci].strokes.size());
    _selectedStrokeIndices.clear();

    for (size_t i = 0; i < _strokeClipboard.size(); ++i) {
        CtDrawingStroke pasted = _strokeClipboard[i];
        for (auto& p : pasted.points) {
            p.x += offsetX;
            p.y += offsetY;
        }
        compound->addCommand(std::make_unique<DrawStrokeCommand>(
            bridge->getDocumentModel(), treeIter.get_node_id(), ci,
            std::move(pasted)));
        _selectedStrokeIndices.insert(baseIdx + static_cast<int>(i));
    }

    bridge->executeCommand(std::move(compound));
    _selectStrokeIdx = -1;
    _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
    _redraw();
}

void CtDrawingOverlay::_deleteSelectedStrokes()
{
    (void)cancelDrag();
    if (_selectedStrokeIndices.empty() || _selectedCanvasIdx < 0) return;
    auto* bridge = _pMainWin->get_command_bridge();
    auto treeIter = _pMainWin->curr_tree_iter();
    if (!bridge || !treeIter) return;
    auto nodeModel = bridge->getDocumentModel()->getNodeById(treeIter.get_node_id());
    if (!nodeModel) return;
    const auto& canvases = nodeModel->getDrawingCanvases();
    size_t ci = static_cast<size_t>(_selectedCanvasIdx);
    if (ci >= canvases.size()) return;

    auto compound = std::make_unique<CompoundCommand>("Delete strokes");
    compound->setNodeId(treeIter.get_node_id());
    compound->setDrawingCanvasIdx(static_cast<int>(ci));
    compound->setDocumentModel(bridge->getDocumentModel());

    // iterate in reverse to keep indices valid during execute
    for (auto it = _selectedStrokeIndices.rbegin(); it != _selectedStrokeIndices.rend(); ++it) {
        int idx = *it;
        if (static_cast<size_t>(idx) < canvases[ci].strokes.size()) {
            compound->addCommand(std::make_unique<EraseStrokeCommand>(
                bridge->getDocumentModel(), treeIter.get_node_id(), ci,
                canvases[ci].strokes[idx], static_cast<size_t>(idx)));
        }
    }

    bridge->executeCommand(std::move(compound));
    _clearStrokeSelection();
    _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
    _redraw();
}

// ---- Commands on the whole canvas

const CtDrawingCanvas* CtDrawingOverlay::_selectedCanvas() const
{
    const std::vector<CtDrawingCanvas>* const pCanvases = _canvases();
    if (not pCanvases or _selectedCanvasIdx < 0 or static_cast<size_t>(_selectedCanvasIdx) >= pCanvases->size()) return nullptr;
    return &(*pCanvases)[static_cast<size_t>(_selectedCanvasIdx)];
}

void CtDrawingOverlay::_canvasProperties()
{
    const CtDrawingCanvas* const pCanvas = _selectedCanvas();
    if (not pCanvas) return;
    const CtDrawingCanvas canvas = *pCanvas;
    CtDialogs::CtCanvasPropsDialogData data;
    data.name = canvas.name;
    data.bgColor = canvas.bgColor;
    data.bgOpacity = canvas.bgOpacity;
    data.cornerRadius = canvas.cornerRadius;
    data.showBorderWhenInactive = canvas.showBorderWhenInactive;
    data.tsCreation = canvas.tsCreation;
    data.tsLastSave = canvas.tsLastSave;
    if (not CtDialogs::canvas_properties_dialog(*_pMainWin, data)) return;
    if (data.name == canvas.name and data.bgColor == canvas.bgColor and std::abs(data.bgOpacity - canvas.bgOpacity) <= 0.001 and
        std::abs(data.cornerRadius - canvas.cornerRadius) <= 0.001 and data.showBorderWhenInactive == canvas.showBorderWhenInactive) return;
    CtCommandBridge* const bridge = _pMainWin->get_command_bridge();
    bridge->executeCommand(std::make_unique<CanvasPropertiesCommand>(
        bridge->getDocumentModel(), _pMainWin->curr_tree_iter().get_node_id(), static_cast<size_t>(_selectedCanvasIdx),
        canvas.name, data.name,
        canvas.bgColor, data.bgColor,
        canvas.bgOpacity, data.bgOpacity,
        canvas.cornerRadius, data.cornerRadius,
        canvas.showBorderWhenInactive, data.showBorderWhenInactive));
    _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
}

void CtDrawingOverlay::_canvasRemove()
{
    (void)cancelDrag();
    const CtDrawingCanvas* const pCanvas = _selectedCanvas();
    if (not pCanvas) return;
    CtCommandBridge* const bridge = _pMainWin->get_command_bridge();
    const auto canvasIdx = static_cast<size_t>(_selectedCanvasIdx);
    _clearStrokeSelection();
    _selectedCanvasIdx = -1;
    _hideToolbar();
    bridge->executeCommand(std::make_unique<DeleteCanvasCommand>(
        bridge->getDocumentModel(), _pMainWin->curr_tree_iter().get_node_id(), *pCanvas, canvasIdx));
    _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
}

void CtDrawingOverlay::_canvasDelete()
{
    if (not _selectedCanvas()) return;
    if (CtDialogs::question_dialog(_("Are you sure you want to delete this drawing canvas?"), *_pMainWin)) _canvasRemove();
}

void CtDrawingOverlay::_canvasPasteAt(const double pageX, const double pageY)
{
    (void)cancelDrag();
    if (not _clipboard or not _canvases()) return;
    CtDrawingCanvas canvas = *_clipboard;
    canvas.x = pageX;
    canvas.y = pageY;
    CtCommandBridge* const bridge = _pMainWin->get_command_bridge();
    bridge->executeCommand(std::make_unique<AddCanvasCommand>(
        bridge->getDocumentModel(), _pMainWin->curr_tree_iter().get_node_id(), std::move(canvas)));
    _pMainWin->update_window_save_needed(CtSaveNeededUpdType::None, true);
    refresh();
}

void CtDrawingOverlay::pasteCanvasInTheMiddle()
{
    if (not _clipboard) return;
    const double zoom = _pMainWin->get_rt_zoom_scale_factor();
    const QSize size = _pMainWin->get_text_view().viewport()->size();
    _canvasPasteAt(std::max(0.0, (_scrollX() + size.width() * 0.5) / zoom - _clipboard->width * 0.5),
                   std::max(0.0, (_scrollY() + size.height() * 0.5) / zoom - _clipboard->height * 0.5));
}

// ---- Context menus

void CtDrawingOverlay::_showStrokeContextMenu(const PointerEvent* event)
{
    auto pMenu = new QMenu{this};
    pMenu->setAttribute(Qt::WA_DeleteOnClose);
    pMenu->addAction(CtIcons::command_icon("ct_edit_cut"), _("Cut Strokes"), this, [this]() { _cutSelectedStrokes(); });
    pMenu->addAction(CtIcons::command_icon("ct_edit_copy"), _("Copy Strokes"), this, [this]() { _copySelectedStrokes(); });
    pMenu->addAction(CtIcons::command_icon("ct_edit_paste"), _("Paste Strokes"), this, [this]() { _pasteStrokes(_lastClickCanvasX, _lastClickCanvasY); })->setEnabled(not _strokeClipboard.empty());
    pMenu->addSeparator();
    pMenu->addAction(CtIcons::command_icon("ct_edit_delete"), _("Delete Strokes"), this, [this]() { _deleteSelectedStrokes(); });
    pMenu->popup(event->globalPos);
}

void CtDrawingOverlay::_showContextMenu(const PointerEvent* event)
{
    const bool strokeTool = CtDrawingTool::Select == _currentTool or CtDrawingTool::Rotate == _currentTool or CtDrawingTool::Scale == _currentTool;
    if (strokeTool and _selectedCanvasIdx >= 0 and not _selectedStrokeIndices.empty()) {
        _showStrokeContextMenu(event);
        return;
    }
    const bool onCanvas = _selectedCanvasIdx >= 0;
    auto pMenu = new QMenu{this};
    pMenu->setAttribute(Qt::WA_DeleteOnClose);
    if (onCanvas) {
        pMenu->addAction(CtIcons::command_icon("ct_preferences"), _("Canvas Properties..."), this, [this]() { _canvasProperties(); });
        pMenu->addSeparator();
    }
    pMenu->addAction(CtIcons::command_icon("ct_edit_cut"), _("Cut Drawing Canvas"), this, [this]() {
        const CtDrawingCanvas* const pCanvas = _selectedCanvas();
        if (not pCanvas) return;
        setClipboard(*pCanvas);
        _canvasRemove();
    })->setEnabled(onCanvas);
    pMenu->addAction(CtIcons::command_icon("ct_edit_copy"), _("Copy Drawing Canvas"), this, [this]() {
        if (const CtDrawingCanvas* const pCanvas = _selectedCanvas()) setClipboard(*pCanvas);
    })->setEnabled(onCanvas);
    const double zoom = _pMainWin->get_rt_zoom_scale_factor();
    const double pageX = (event->x + _scrollX()) / zoom;
    const double pageY = (event->y + _scrollY()) / zoom;
    pMenu->addAction(CtIcons::command_icon("ct_edit_paste"), _("Paste Drawing Canvas"), this, [this, pageX, pageY]() { _canvasPasteAt(pageX, pageY); })->setEnabled(hasClipboard());
    if (onCanvas) {
        pMenu->addSeparator();
        if (strokeTool and hasStrokeClipboard()) {
            pMenu->addAction(CtIcons::command_icon("ct_edit_paste"), _("Paste Strokes"), this, [this]() { _pasteStrokes(_lastClickCanvasX, _lastClickCanvasY); });
        }
        pMenu->addAction(CtIcons::command_icon("ct_edit_delete"), _("Delete Drawing Canvas"), this, [this]() { _canvasDelete(); });
    }
    pMenu->popup(event->globalPos);
}
