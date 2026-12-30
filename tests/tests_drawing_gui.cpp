/*
 * tests_drawing_gui.cpp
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

#include "ct_actions.h"
#include "ct_command_bridge.h"
#include "ct_drawing.h"
#include "ct_drawing_commands.h"
#include "ct_node_commands.h"
#include "tests_gui_common.h"
#include <QClipboard>
#include <QFrame>
#include <QMenu>
#include <QScrollBar>
#include <QToolButton>
#include <cmath>

// Draws with the mouse
class DrawingGuiTest : public GuiTest
{
protected:
    void SetUp() override {
        GuiTest::SetUp();
        CtDrawingOverlay::clearClipboard();
        CtDrawingOverlay::clearStrokeClipboard();
        pWin = new_window();
        pWin->resize(900, 700);
        pWin->show();
        CtCommandBridge& bridge = *pWin->get_command_bridge();
        for (const int64_t id : {1, 2}) {
            CtNodeProps props;
            props.name = "page";
            bridge.pushNodeCommand(std::make_unique<AddNodeCommand>(bridge.getDocumentModel().get(), id, 0, -1, props, CtNodeContent{}));
        }
        show(1);
        pOverlay = pWin->get_drawing_overlay();
    }
    void TearDown() override {
        CtDrawingOverlay::clearClipboard();
        close_window(pWin);
        GuiTest::TearDown();
    }
    void show(const int64_t id) {
        pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_id(id));
        QApplication::processEvents();
    }
    const std::vector<CtDrawingCanvas>& canvases() {
        return pWin->get_command_bridge()->getDocumentModel()->getNodeById(pWin->curr_tree_iter().get_node_id())->getDrawingCanvases();
    }
    const std::vector<CtDrawingStroke>& strokes() { return canvases().at(0).strokes; }
    // They are saved from the tree
    size_t saved_strokes() { return pWin->curr_tree_iter().get_drawing_canvases().at(0).strokes.size(); }
    void drag(const QPoint& from, const QPoint& to, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QTest::mousePress(pOverlay, Qt::LeftButton, modifiers, from);
        for (int i = 1; i <= 4; ++i) {
            QMouseEvent move{QEvent::MouseMove, QPointF{from + (to - from) * i / 4}, QPointF{pOverlay->mapToGlobal(from + (to - from) * i / 4)}, Qt::NoButton, Qt::LeftButton, modifiers};
            QApplication::sendEvent(pOverlay, &move);
        }
        QTest::mouseRelease(pOverlay, Qt::LeftButton, modifiers, to);
        QApplication::processEvents();
    }
    void click(const QPoint& at, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) { QTest::mouseClick(pOverlay, Qt::LeftButton, modifiers, at); }
    // A command of the menus of the toolbar
    void choose(const char* text) {
        for (QToolButton* pButton : pOverlay->getToolbar()->findChildren<QToolButton*>()) {
            if (not pButton->menu()) continue;
            for (QAction* pAction : pButton->menu()->actions()) if (pAction->text() == text) { pAction->trigger(); return; }
        }
        FAIL() << text;
    }
    // From (100, 100) to (500, 400)
    void make_canvas() {
        pOverlay->setDrawingMode(true);
        ASSERT_TRUE(pOverlay->isDrawingMode());
        drag({100, 100}, {500, 400});
        ASSERT_EQ(1u, canvases().size());
    }
    void undo() { pWin->get_ct_actions()->requested_step_back(); QApplication::processEvents(); }
    void redo() { pWin->get_ct_actions()->requested_step_ahead(); QApplication::processEvents(); }
    // The colour of a place of the page as the user sees it
    QColor color_at(const QPoint& at) { return pWin->get_text_view().grab().toImage().pixelColor(pOverlay->pos() + at); }

    CtMainWin* pWin{nullptr};
    CtDrawingOverlay* pOverlay{nullptr};
};

TEST_F(DrawingGuiTest, MakeMoveAndResizeACanvas)
{
    EXPECT_TRUE(pOverlay->isHidden()); // a page without canvases
    make_canvas();
    EXPECT_TRUE(pOverlay->isDrawingMode());
    EXPECT_TRUE(pOverlay->isVisible());
    EXPECT_TRUE(pOverlay->getToolbar()->isVisible());
    EXPECT_DOUBLE_EQ(100, canvases()[0].x);
    EXPECT_DOUBLE_EQ(400, canvases()[0].width);
    EXPECT_DOUBLE_EQ(300, canvases()[0].height);
    EXPECT_TRUE(pWin->get_file_save_needed());
    EXPECT_EQ(1u, pWin->curr_tree_iter().get_drawing_canvases().size());

    drag({300, 115}, {330, 155}); // the header
    EXPECT_DOUBLE_EQ(130, canvases()[0].x);
    EXPECT_DOUBLE_EQ(140, canvases()[0].y);
    drag({530, 440}, {560, 470}); // a corner
    EXPECT_DOUBLE_EQ(430, canvases()[0].width);
    EXPECT_DOUBLE_EQ(330, canvases()[0].height);
    drag({130, 300}, {150, 300}); // the left side
    EXPECT_DOUBLE_EQ(150, canvases()[0].x);
    EXPECT_DOUBLE_EQ(410, canvases()[0].width);

    undo();
    EXPECT_DOUBLE_EQ(130, canvases()[0].x);
    EXPECT_DOUBLE_EQ(430, canvases()[0].width);
    undo();
    undo();
    EXPECT_DOUBLE_EQ(100, canvases()[0].x);
    undo();
    EXPECT_TRUE(canvases().empty());
    redo();
    EXPECT_EQ(1u, canvases().size());

    // A click outside ends it, and the mouse goes to the text again
    click({700, 600});
    EXPECT_FALSE(pOverlay->isDrawingMode());
    EXPECT_FALSE(pOverlay->getToolbar()->isVisible());
    EXPECT_TRUE(pOverlay->testAttribute(Qt::WA_TransparentForMouseEvents));
    EXPECT_TRUE(pOverlay->isVisible());
    show(2);
    EXPECT_TRUE(pOverlay->isHidden());
}

TEST_F(DrawingGuiTest, DrawEveryKind)
{
    make_canvas();
    drag({120, 150}, {200, 200}); // pencil
    ASSERT_EQ(1u, strokes().size());
    EXPECT_EQ(CtDrawingElementType::Freehand, strokes()[0].type);
    EXPECT_EQ(5u, strokes()[0].points.size());
    EXPECT_DOUBLE_EQ(20, strokes()[0].points[0].x);
    EXPECT_DOUBLE_EQ(50, strokes()[0].points[0].y);
    EXPECT_EQ(1u, saved_strokes());

    size_t count{1};
    for (const auto& [name, type] : std::vector<std::pair<const char*, CtDrawingElementType>>{
            {"Line", CtDrawingElementType::Line}, {"Rectangle", CtDrawingElementType::Rectangle}, {"Rounded Rectangle", CtDrawingElementType::RoundedRectangle},
            {"Ellipse", CtDrawingElementType::Ellipse}, {"Triangle", CtDrawingElementType::Triangle}, {"Diamond", CtDrawingElementType::Diamond},
            {"Arrow", CtDrawingElementType::Arrow}, {"Double Arrow", CtDrawingElementType::DoubleArrow}}) {
        choose(name);
        drag({220, 150}, {300, 220});
        ASSERT_EQ(++count, strokes().size()) << name;
        EXPECT_EQ(type, strokes().back().type) << name;
        ASSERT_EQ(2u, strokes().back().points.size()) << name;
        EXPECT_DOUBLE_EQ(200, strokes().back().points[1].x) << name;
    }
    choose("Polyline");
    click({320, 150});
    click({360, 200});
    QTest::mouseClick(pOverlay, Qt::LeftButton, Qt::NoModifier, {400, 150});
    QTest::mouseDClick(pOverlay, Qt::LeftButton, Qt::NoModifier, {400, 150});
    ASSERT_EQ(++count, strokes().size());
    EXPECT_EQ(CtDrawingElementType::Polyline, strokes().back().type);
    EXPECT_EQ(3u, strokes().back().points.size());

    choose("Bezier Curve");
    for (const QPoint& at : {QPoint{320, 250}, QPoint{420, 250}, QPoint{350, 200}, QPoint{390, 300}}) click(at);
    ASSERT_EQ(++count, strokes().size());
    EXPECT_EQ(CtDrawingElementType::BezierCurve, strokes().back().type);
    EXPECT_DOUBLE_EQ(220, strokes().back().points[0].x);
    EXPECT_DOUBLE_EQ(320, strokes().back().points[3].x);

    while (count > 0) {
        undo();
        ASSERT_EQ(--count, strokes().size());
    }
    for (int i = 0; i < 11; ++i) redo();
    EXPECT_EQ(11u, strokes().size());
    EXPECT_EQ(11u, saved_strokes());
}

TEST_F(DrawingGuiTest, LookOfTheStrokes)
{
    make_canvas();
    choose("Rectangle");
    choose("4px");
    choose("50%");
    drag({200, 200}, {300, 300});
    EXPECT_DOUBLE_EQ(4, strokes()[0].lineWidth);
    EXPECT_DOUBLE_EQ(0.5, strokes()[0].opacity);
    // It is still selected, and gets what is chosen now
    choose("100%");
    choose("Dashed");
    EXPECT_DOUBLE_EQ(1, strokes()[0].opacity);
    EXPECT_EQ(CtDrawingLineStyle::Dashed, strokes()[0].lineStyle);
    undo();
    EXPECT_EQ(CtDrawingLineStyle::Solid, strokes()[0].lineStyle);
    // What the user sees
    const QColor line = color_at({200, 250});
    EXPECT_LT(line.lightness(), 60);
    EXPECT_GT(color_at({250, 250}).lightness(), 200);
    EXPECT_EQ(QColor{Qt::white}, color_at({300, 500}));
}

TEST_F(DrawingGuiTest, SelectMoveScaleRotateAndDelete)
{
    make_canvas();
    choose("Rectangle");
    drag({150, 150}, {200, 200});
    drag({300, 200}, {350, 250});
    pOverlay->setCurrentTool(CtDrawingTool::Select);
    // A band around both
    drag({130, 135}, {380, 280});
    drag({150, 175}, {160, 195});
    EXPECT_DOUBLE_EQ(60, strokes()[0].points[0].x);
    EXPECT_DOUBLE_EQ(70, strokes()[0].points[0].y);
    EXPECT_DOUBLE_EQ(210, strokes()[1].points[0].x);
    undo();
    EXPECT_DOUBLE_EQ(50, strokes()[0].points[0].x);
    EXPECT_DOUBLE_EQ(200, strokes()[1].points[0].x);

    // The first one alone, twice as large, from its last corner
    pOverlay->setCurrentTool(CtDrawingTool::Scale);
    click({450, 350});
    click({150, 175});
    drag({201, 201}, {251, 251});
    EXPECT_NEAR(50, strokes()[0].points[0].x, 1);
    EXPECT_NEAR(150, strokes()[0].points[1].x, 3);
    EXPECT_DOUBLE_EQ(200, strokes()[1].points[0].x);
    undo();
    EXPECT_DOUBLE_EQ(100, strokes()[0].points[1].x);

    pOverlay->setCurrentTool(CtDrawingTool::Rotate);
    drag({200, 175}, {175, 200}); // a quarter of a turn
    EXPECT_NEAR(M_PI / 2, strokes()[0].rotation, 0.01);
    undo();
    EXPECT_DOUBLE_EQ(0, strokes()[0].rotation);

    pOverlay->setCurrentTool(CtDrawingTool::Select);
    click({150, 175});
    QTest::keyClick(pOverlay, Qt::Key_C, Qt::ControlModifier);
    QTest::keyClick(pOverlay, Qt::Key_V, Qt::ControlModifier);
    EXPECT_EQ(3u, strokes().size());
    QTest::keyClick(pOverlay, Qt::Key_Delete);
    EXPECT_EQ(2u, strokes().size());
    undo();
    undo();
    EXPECT_EQ(2u, strokes().size());
    click({150, 175});
    click({300, 225}, Qt::ControlModifier);
    QTest::keyClick(pOverlay, Qt::Key_X, Qt::ControlModifier);
    EXPECT_EQ(0u, strokes().size());
    undo();
    EXPECT_EQ(2u, strokes().size());

    pOverlay->setCurrentTool(CtDrawingTool::Rubber);
    click({150, 175});
    EXPECT_EQ(1u, strokes().size());
    // The keys do not write on the page
    QTest::keyClicks(pOverlay, "abc");
    EXPECT_EQ(0, pWin->curr_buffer()->get_char_count());
}

TEST_F(DrawingGuiTest, CopyACanvasToAnotherPage)
{
    make_canvas();
    choose("Ellipse");
    drag({200, 200}, {300, 300});
    CtDrawingOverlay::setClipboard(canvases()[0]);
    show(2);
    EXPECT_FALSE(pOverlay->isDrawingMode());
    pWin->get_text_view().setFocus();
    pWin->get_ct_actions()->paste_rich_text();
    ASSERT_EQ(1u, canvases().size());
    EXPECT_EQ(1u, strokes().size());
    const double middle = pOverlay->width() / 2.0;
    EXPECT_NEAR(middle, canvases()[0].x + canvases()[0].width / 2, 1);
    undo();
    EXPECT_TRUE(canvases().empty());
    // A text is copied later: that is pasted
    QGuiApplication::clipboard()->setText("text");
    QApplication::processEvents();
    pWin->get_ct_actions()->paste_rich_text();
    EXPECT_TRUE(canvases().empty());
    EXPECT_STREQ("text", pWin->curr_buffer()->get_text().c_str());
}

TEST_F(DrawingGuiTest, ContextMenus)
{
    make_canvas();
    const auto f_menu = [&](const QPoint& at, const char* text) {
        QTest::mouseClick(pOverlay, Qt::RightButton, Qt::NoModifier, at);
        auto pMenu = dynamic_cast<QMenu*>(QApplication::activePopupWidget());
        ASSERT_TRUE(pMenu);
        for (QAction* pAction : pMenu->actions()) {
            if (pAction->text() != text) continue;
            EXPECT_TRUE(pAction->isEnabled()) << text;
            pMenu->close();
            pAction->trigger();
            QApplication::processEvents();
            return;
        }
        FAIL() << text;
    };
    drag({200, 200}, {250, 230});
    pOverlay->setCurrentTool(CtDrawingTool::Select);
    click({200, 200});
    f_menu({225, 215}, "Copy Strokes");
    f_menu({400, 300}, "Paste Strokes");
    ASSERT_EQ(2u, strokes().size());
    EXPECT_NEAR(300 + 10, (strokes()[1].points.front().x + strokes()[1].points.back().x) / 2, 1);
    click({400, 350}); // nothing is selected
    f_menu({400, 350}, "Cut Drawing Canvas");
    EXPECT_TRUE(canvases().empty());
    f_menu({150, 200}, "Paste Drawing Canvas");
    ASSERT_EQ(1u, canvases().size());
    EXPECT_DOUBLE_EQ(150, canvases()[0].x);
    EXPECT_DOUBLE_EQ(200, canvases()[0].y);
    EXPECT_EQ(2u, strokes().size());
}

TEST_F(DrawingGuiTest, ScrollAndZoom)
{
    CtDrawingCanvas canvas;
    canvas.x = 1500;
    canvas.y = 3000;
    canvas.width = 200;
    canvas.height = 100;
    CtCommandBridge& bridge = *pWin->get_command_bridge();
    bridge.executeCommand(std::make_unique<AddCanvasCommand>(bridge.getDocumentModel(), 1, canvas));
    QApplication::processEvents();
    CtTextView& view = pWin->get_text_view();
    const auto f_reach = [&]() {
        EXPECT_EQ(static_cast<int>(1700 * pWin->get_rt_zoom_scale_factor()) + 50, view.horizontalScrollBar()->maximum() + view.viewport()->width());
        EXPECT_EQ(static_cast<int>(3100 * pWin->get_rt_zoom_scale_factor()) + 50, view.verticalScrollBar()->maximum() + view.viewport()->height());
    };
    f_reach();
    // The place stays when the text changes
    view.verticalScrollBar()->setValue(2300);
    view.horizontalScrollBar()->setValue(900);
    pWin->curr_buffer()->insert(pWin->curr_buffer()->begin(), "some\ntext\n");
    QApplication::processEvents();
    EXPECT_EQ(2300, view.verticalScrollBar()->value());
    EXPECT_EQ(900, view.horizontalScrollBar()->value());
    f_reach();
    pWin->resize(800, 500);
    QApplication::processEvents();
    f_reach();
    pWin->resize(900, 700);
    QApplication::processEvents();

    // The mouse finds it there
    pWin->get_ct_actions()->toggle_drawing_mode();
    view.horizontalScrollBar()->setValue(view.horizontalScrollBar()->maximum());
    view.verticalScrollBar()->setValue(2400);
    QApplication::processEvents();
    const int x = 1500 - view.horizontalScrollBar()->value(), y = 3000 - view.verticalScrollBar()->value();
    drag({x + 50, y + 50}, {x + 90, y + 80});
    ASSERT_EQ(1u, strokes().size());
    EXPECT_DOUBLE_EQ(50, strokes()[0].points[0].x);
    EXPECT_DOUBLE_EQ(50, strokes()[0].points[0].y);
    // The wheel scrolls the page
    QWheelEvent wheel{QPointF{20, 20}, QPointF{20, 20}, QPoint{}, QPoint{0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
    QApplication::sendEvent(pOverlay, &wheel);
    EXPECT_LT(view.verticalScrollBar()->value(), 2400);

    pWin->zoom_text(true);
    QApplication::processEvents();
    f_reach();
    pWin->zoom_text(std::nullopt);
    undo(); // the stroke
    undo(); // the text
    undo(); // the canvas
    EXPECT_TRUE(canvases().empty());
    EXPECT_LT(view.horizontalScrollBar()->maximum(), 200);
}

TEST_F(DrawingGuiTest, ReadOnlyPageIsNotDrawnOn)
{
    make_canvas();
    pOverlay->setDrawingMode(false);
    pWin->get_ct_actions()->node_toggle_read_only();
    pWin->get_ct_actions()->toggle_drawing_mode();
    EXPECT_FALSE(pOverlay->isDrawingMode());
}

// One button is enough: outside the canvases a drag makes a canvas and a click leaves the mode
TEST_F(DrawingGuiTest, OneButtonMakesEditsAndLeaves)
{
    pWin->get_ct_actions()->toggle_drawing_mode();
    ASSERT_TRUE(pOverlay->isDrawingMode());
    EXPECT_EQ(Qt::CrossCursor, pOverlay->cursor().shape());
    drag({100, 100}, {300, 300});
    ASSERT_EQ(1u, canvases().size());
    EXPECT_DOUBLE_EQ(200, canvases()[0].width);
    EXPECT_TRUE(pOverlay->isDrawingMode());
    EXPECT_TRUE(pOverlay->getToolbar()->isVisible());

    drag({150, 180}, {250, 250}); // on the canvas it draws
    EXPECT_EQ(1u, canvases().size());
    EXPECT_EQ(1u, strokes().size());

    drag({400, 100}, {420, 120}); // too small for a canvas
    EXPECT_EQ(1u, canvases().size());
    EXPECT_TRUE(pOverlay->isDrawingMode());
    drag({400, 100}, {600, 300});
    EXPECT_EQ(2u, canvases().size());

    click({350, 400});
    EXPECT_FALSE(pOverlay->isDrawingMode());
    EXPECT_FALSE(pOverlay->getToolbar()->isVisible());
    EXPECT_EQ(2u, canvases().size());

    // Later the same button edits the first one
    pWin->get_ct_actions()->toggle_drawing_mode();
    drag({150, 200}, {250, 270});
    EXPECT_EQ(2u, canvases().size());
    EXPECT_EQ(2u, strokes().size());
    undo(); // the stroke
    undo(); // the second canvas
    EXPECT_EQ(1u, canvases().size());
}

// At any moment, and what is half done is as it was before
TEST_F(DrawingGuiTest, EscapeLeaves)
{
    const auto f_press = [this](const QPoint& from, const QPoint& to) {
        QTest::mousePress(pOverlay, Qt::LeftButton, Qt::NoModifier, from);
        QMouseEvent move{QEvent::MouseMove, QPointF{to}, QPointF{pOverlay->mapToGlobal(to)}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(pOverlay, &move);
    };
    const auto f_escape = [this](const QPoint& at) {
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        EXPECT_FALSE(pOverlay->isDrawingMode());
        EXPECT_FALSE(pOverlay->getToolbar()->isVisible());
        EXPECT_EQ(&pWin->get_text_view(), QApplication::focusWidget());
        QTest::mouseRelease(pOverlay, Qt::LeftButton, Qt::NoModifier, at); // of the drag that has ended
        QApplication::processEvents();
        EXPECT_FALSE(pOverlay->isDrawingMode());
    };
    const auto f_on = [this]() {
        pWin->get_ct_actions()->toggle_drawing_mode();
        ASSERT_TRUE(pOverlay->isDrawingMode());
    };
    pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(pWin));
    f_on();
    f_escape({50, 50});
    f_on();
    f_press({100, 100}, {400, 400}); // a new canvas
    f_escape({400, 400});
    EXPECT_TRUE(canvases().empty());

    make_canvas();
    drag({200, 200}, {250, 230}); // with the pencil
    ASSERT_EQ(1u, strokes().size());
    const std::vector<CtDrawingPoint> points = strokes()[0].points;
    f_escape({250, 230});
    ASSERT_EQ(1u, canvases().size());

    f_on();
    f_press({300, 115}, {360, 175}); // move
    EXPECT_DOUBLE_EQ(160, canvases()[0].x);
    f_escape({360, 175});
    EXPECT_DOUBLE_EQ(100, canvases()[0].x);
    EXPECT_DOUBLE_EQ(100, canvases()[0].y);
    f_on();
    f_press({500, 400}, {560, 460}); // resize
    EXPECT_DOUBLE_EQ(460, canvases()[0].width);
    f_escape({560, 460});
    EXPECT_DOUBLE_EQ(400, canvases()[0].width);
    f_on();
    f_press({300, 300}, {350, 330}); // a second stroke
    EXPECT_EQ(2u, strokes().size());
    f_escape({350, 330});
    EXPECT_EQ(1u, strokes().size());
    for (const CtDrawingTool tool : {CtDrawingTool::Select, CtDrawingTool::Rotate}) {
        f_on();
        pOverlay->setCurrentTool(tool);
        click({200, 200});
        f_press({225, 215}, {285, 255});
        f_escape({285, 255});
        EXPECT_TRUE(points == strokes()[0].points);
        EXPECT_DOUBLE_EQ(0, strokes()[0].rotation);
    }
    // the steps are the ones of before
    undo();
    EXPECT_TRUE(strokes().empty());
    undo();
    EXPECT_TRUE(canvases().empty());
    // outside the mode the key does what it did
    QTest::keyClick(&pWin->get_text_view(), Qt::Key_Escape);
    EXPECT_FALSE(pOverlay->isDrawingMode());
}
