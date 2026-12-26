/*
 * ct_drawing.h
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

#include <vector>
#include <string>
#include <optional>
#include <set>
#include <map>
#include <functional>
#include "ct_drawing_types.h"
#include <QPixmap>
#include <QTimer>
#include <QWidget>

class CtCairo;
class CtMainWin;
class QFrame;
class QToolButton;

enum class CtDrawingHitZone {
    None,
    Header,
    Interior,
    TopLeft,
    TopRight,
    BottomLeft,
    BottomRight,
    Left,
    Right,
    Top,
    Bottom
};

enum class CtDrawingDragType {
    None,
    Move,
    Draw,
    Resize,
    CreateCanvas,
    MoveStroke,
    RotateStroke,
    EditPoint,
    SelectBand,
    MoveSelection,
    ScaleSelection
};

// Shows the canvases of the page, and draws on them. It covers the text view
class CtDrawingOverlay : public QWidget
{
public:
    explicit CtDrawingOverlay(CtMainWin* pMainWin);

    // The mouse, in the coordinates of this widget
    struct PointerEvent {
        double x, y;
        Qt::MouseButton button;
        bool ctrl;
        bool doubleClick;
        QPoint globalPos;
    };

    void setDrawingMode(bool on);
    bool isDrawingMode() const { return _drawingMode; }

    void setDeleteStrokeMode(bool on) { _deleteStrokeMode = on; }
    bool isDeleteStrokeMode() const { return _deleteStrokeMode; }

    void resetSelection();
    void refresh();
    void updateScrollableExtent();

    void showTargetSign(int bufferX, int bufferY);
    void cancelTargetSign();

    void beginCreateCanvas();
    bool isCreateCanvasMode() const { return _createCanvasMode; }

    static void setClipboard(const CtDrawingCanvas& c);
    static const CtDrawingCanvas& getClipboard() { return _clipboard.value(); }
    static bool hasClipboard() { return _clipboard.has_value(); }
    static void clearClipboard() { _clipboard.reset(); }
    void pasteCanvasInTheMiddle();
    static constexpr const char* CLIPBOARD_TARGET = "application/x-morello-canvas";

    static void setStrokeClipboard(const std::vector<CtDrawingStroke>& s) { _strokeClipboard = s; }
    static const std::vector<CtDrawingStroke>& getStrokeClipboard() { return _strokeClipboard; }
    static bool hasStrokeClipboard() { return !_strokeClipboard.empty(); }
    static void clearStrokeClipboard() { _strokeClipboard.clear(); }

    double getCurrentLineWidth() const { return _currentLineWidth; }
    void setCurrentLineWidth(double w) { _currentLineWidth = w; }

    std::string getCurrentColor() const { return _currentColor; }
    void setCurrentColor(const std::string& c) { _currentColor = c; }

    double getCurrentOpacity() const { return _currentOpacity; }
    void setCurrentOpacity(double o) { _currentOpacity = o; }

    CtDrawingTool getCurrentTool() const { return _currentTool; }
    void setCurrentTool(CtDrawingTool tool);

    int getSelectedCanvasIdx() const { return _selectedCanvasIdx; }

    void setFlashCanvasIdx(int idx) { _flashCanvasIdx = idx; _redraw(); }
    int getFlashCanvasIdx() const { return _flashCanvasIdx; }
    void setFlashColor(const std::string& color) { _flashColor = color; }

    // Highlight of a timeline replay: rectangles in page coordinates (overlay
    // coordinates plus the scroll offsets), filled as one translucent area
    void setHighlightRegion(std::vector<QRect> pageRects, const std::string& color);
    void clearHighlightRegion();
    const std::vector<QRect>& getHighlightRegion() const { return _highlightRects; }
    // the outlines it is drawn along, corners in page coordinates
    const std::vector<std::vector<std::pair<double, double>>>& getHighlightOutlines() const { return _highlightOutlines; }

    const std::string& getHighlightColor() const { return _highlightColor; }

    QFrame* getToolbar() const { return _pToolbar; }

    // Paint a canvas with no editing chrome: background then strokes. Shared
    // with the on-screen painter below so the exported picture cannot drift
    // away from what the editor shows.
    static void render_for_export(CtCairo& cr,
                                  const CtDrawingCanvas& canvas,
                                  const double originX,
                                  const double originY,
                                  const double scale);

protected:
    bool event(QEvent* pEvent) override;
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;
    void paintEvent(QPaintEvent* pEvent) override;
    void keyPressEvent(QKeyEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void wheelEvent(QWheelEvent* pEvent) override;

private:
    void _onDraw(CtCairo& cr);
    bool _onButtonPress(const PointerEvent* event);
    bool _onButtonRelease(const PointerEvent* event);
    bool _onMotionNotify(const PointerEvent* event);

    double _scrollX() const;
    double _scrollY() const;
    // The ones of the page that is shown
    const std::vector<CtDrawingCanvas>* _canvases() const;
    const CtDrawingCanvas* _selectedCanvas() const;
    void _redraw();
    void _drawCanvas(CtCairo& cr,
                     const CtDrawingCanvas& canvas,
                     int idx, double hScroll, double vScroll, double zoom);
    static void _drawRoundedRect(CtCairo& cr,
                                 double x, double y, double w, double h, double r);

    CtDrawingHitZone _hitTest(double mx, double my, const CtDrawingCanvas& canvas,
                              double hScroll, double vScroll, double zoom);
    int _hitTestCanvas(double mx, double my, double hScroll, double vScroll, double zoom);
    int _hitTestStroke(double mx, double my, const CtDrawingCanvas& canvas,
                       double hScroll, double vScroll, double zoom);

    double _distPointToSegment(double px, double py,
                               double ax, double ay, double bx, double by);

    void _canvasProperties();
    void _canvasRemove();
    void _canvasDelete();
    void _canvasPasteAt(double pageX, double pageY);
    void _showContextMenu(const PointerEvent* event);
    void _showStrokeContextMenu(const PointerEvent* event);

    void _strokeBoundingBox(const CtDrawingStroke& stroke,
                            double& minX, double& minY, double& maxX, double& maxY,
                            bool ignoreRotation = false);
    void _drawSelectionHighlight(CtCairo& cr,
                                 const CtDrawingStroke& stroke,
                                 double cx, double cy, double zoom);
    void _copySelectedStrokes();
    void _cutSelectedStrokes();
    void _pasteStrokes(double canvasX = -1.0, double canvasY = -1.0);
    void _deleteSelectedStrokes();
    void _clearStrokeSelection();
    void _applyPropertyToSelection(std::function<void(CtDrawingStroke&)> mutate);
    void _recordCanvasEditPos(double widgetX, double widgetY);

    void _buildToolbar();
    void _showToolbar();
    void _hideToolbar();
    void _updateToolbarPosition();
    void _updateToolButtonStates();
    // A text to be written, or to be changed when it has a stroke
    struct TextRequest { double x, y; size_t canvasIdx; int strokeIdx; };
    void _showTextDialog(const TextRequest& request);

    static void _drawStroke(CtCairo& cr,
                            const CtDrawingStroke& stroke,
                            double cx, double cy, double zoom);
    static void _drawArrowHead(CtCairo& cr,
                        double tipX, double tipY,
                        double fromX, double fromY,
                        double lineWidth, double zoom,
                        CtDrawingArrowStyle style);

    static void _strokeCenter(const CtDrawingStroke& stroke, double& centerX, double& centerY);

    static std::optional<CtDrawingCanvas> _clipboard;
    static std::vector<CtDrawingStroke> _strokeClipboard;

    CtMainWin* _pMainWin;

    bool _drawingMode{false};
    int _selectedCanvasIdx{-1};
    bool _deleteStrokeMode{false};
    bool _createCanvasMode{false};

    CtDrawingTool _currentTool{CtDrawingTool::Pencil};
    CtDrawingElementType _currentShapeType{CtDrawingElementType::Rectangle};
    CtDrawingElementType _currentLineType{CtDrawingElementType::Line};
    CtDrawingLineStyle _currentLineStyle{CtDrawingLineStyle::Solid};
    CtDrawingArrowHead _currentArrowHead{CtDrawingArrowHead::None};
    CtDrawingArrowStyle _currentArrowStyle{CtDrawingArrowStyle::Solid};
    double _currentLineWidth{2.0};
    std::string _currentColor{"#000000"};
    std::string _currentFillColor{"#ffffff"};
    double _currentOpacity{1.0};
    bool _currentFilled{false};

    int _flashCanvasIdx{-1};
    std::string _flashColor{"#FFFF00"};
    std::vector<QRect> _highlightRects;
    // outlines of the union of _highlightRects, in page coordinates
    std::vector<std::vector<std::pair<double, double>>> _highlightOutlines;
    std::string _highlightColor;

    QFrame* _pToolbar{nullptr};
    bool _toolbarVisible{false};
    std::vector<QToolButton*> _toolButtons;
    std::optional<TextRequest> _textRequest;

    bool _previewActive{false};
    CtDrawingPoint _previewStart{0.0, 0.0};
    CtDrawingPoint _previewEnd{0.0, 0.0};

    bool _polylineActive{false};
    std::vector<CtDrawingPoint> _polylinePoints;

    bool _bezierActive{false};
    int _bezierPhase{0};
    std::vector<CtDrawingPoint> _bezierPoints;

    CtDrawingDragType _dragType{CtDrawingDragType::None};
    CtDrawingHitZone _resizeZone{CtDrawingHitZone::None};
    double _dragStartX{0.0};
    double _dragStartY{0.0};
    double _dragCanvasOrigX{0.0};
    double _dragCanvasOrigY{0.0};
    double _dragCanvasOrigW{0.0};
    double _dragCanvasOrigH{0.0};

    int _moveStrokeIdx{-1};
    std::vector<CtDrawingPoint> _moveStrokeOrigPoints;

    int _rotateStrokeIdx{-1};
    double _rotateOrigRotation{0.0};
    double _rotateStartAngle{0.0};
    bool _rotatingGroup{false};
    double _rotateGroupCenterX{0.0}, _rotateGroupCenterY{0.0};
    double _rotateGroupDelta{0.0};
    double _rotateGroupBBoxMinX{0.0}, _rotateGroupBBoxMinY{0.0};
    double _rotateGroupBBoxMaxX{0.0}, _rotateGroupBBoxMaxY{0.0};
    std::map<int, std::vector<CtDrawingPoint>> _rotateSelOrigPoints;
    std::map<int, double> _rotateSelOrigRotations;
    std::map<int, std::pair<double,double>> _rotateSelOrigCenters;

    int _selectStrokeIdx{-1};
    int _selectDragPointIdx{-1};
    std::vector<CtDrawingPoint> _selectOrigPoints;

    std::set<int> _selectedStrokeIndices;
    std::map<int, std::vector<CtDrawingPoint>> _moveSelOrigPoints;
    double _selectBandStartX{0.0}, _selectBandStartY{0.0};
    double _selectBandEndX{0.0}, _selectBandEndY{0.0};
    double _lastClickCanvasX{0.0}, _lastClickCanvasY{0.0};

    int _scaleHandleIdx{-1};
    double _scaleAnchorX{0.0}, _scaleAnchorY{0.0};
    double _scaleBBoxMinX{0.0}, _scaleBBoxMinY{0.0};
    double _scaleBBoxMaxX{0.0}, _scaleBBoxMaxY{0.0};
    std::map<int, std::vector<CtDrawingPoint>> _scaleOrigPoints;
    std::map<int, CtFontTransform> _scaleOrigFontTransforms;
    std::map<int, std::pair<double,double>> _scaleOrigTextCenters;
    std::map<int, std::pair<int,int>> _scaleTextDims;
    std::map<int, std::vector<CtDrawingPoint>> _scalePreBakePoints;
    std::map<int, double> _scalePreBakeRotations;
    std::map<int, CtDrawingElementType> _scalePreBakeTypes;

    bool _updatingToolButtons{false};

    bool _targetSignActive{false};
    bool _targetSignFlashOn{false};
    int _targetSignFlashCount{0};
    int _targetSignBufX{0};
    int _targetSignBufY{0};
    QTimer _targetSignTimer;

    static constexpr double EDGE_HIT_THRESHOLD = 8.0;
    static constexpr double HEADER_HEIGHT = 28.0;
    static constexpr double MIN_CANVAS_WIDTH = 80.0;
    static constexpr double MIN_CANVAS_HEIGHT = 60.0;
    static constexpr double STROKE_HIT_THRESHOLD = 5.0;
    static constexpr double TOOLBAR_GAP = 6.0;
};
