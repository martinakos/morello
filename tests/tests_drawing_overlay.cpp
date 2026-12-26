/*
 * tests_drawing_overlay.cpp
 *
 * Tests for drawing canvas persistence and commands.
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

#include "ct_document_model.h"
#include "ct_drawing.h"
#include "ct_drawing_commands.h"
#include "ct_xml_helper.h"
#include "ct_types.h"
#include "gtest/gtest.h"
#include <cmath>
#include <memory>

static CtDrawingStroke makeStroke(const std::string& color, double lineWidth,
                                 std::vector<std::pair<double,double>> pts)
{
    CtDrawingStroke s;
    s.color = color;
    s.lineWidth = lineWidth;
    s.opacity = 1.0;
    for (auto& [x, y] : pts) {
        s.points.push_back({x, y});
    }
    return s;
}

static CtDrawingCanvas makeCanvas(double x, double y, double w, double h)
{
    CtDrawingCanvas c;
    c.x = x;
    c.y = y;
    c.width = w;
    c.height = h;
    c.cornerRadius = 8.0;
    return c;
}

// ── Observer that tracks drawing notifications ──────────────────────────────

struct DrawingObserverLog : public CtDocumentObserver {
    int drawingChangedCount{0};
    int64_t lastDrawingNodeId{0};

    void onNodeChanged(int64_t) override {}
    void onNodeAdded(int64_t, int64_t) override {}
    void onNodeDeleted(int64_t) override {}
    void onNodeMoved(int64_t, int64_t, int) override {}
    void onTreeStructureChanged() override {}

    void onNodeDrawingChanged(int64_t nodeId) override {
        ++drawingChangedCount;
        lastDrawingNodeId = nodeId;
    }

    void clear() { drawingChangedCount = 0; lastDrawingNodeId = 0; }
};

// ── Drawing command tests ───────────────────────────────────────────────────

class DrawingCommandTest : public ::testing::Test {
protected:
    void SetUp() override {
        model = std::make_shared<CtDocumentModel>();
        auto node = model->createNode(1);
        node->setName("TestNode");
        model->addNode(node, 0, -1);
    }

    std::shared_ptr<CtDocumentModel> model;
};

TEST_F(DrawingCommandTest, CopyCanvas_PopulatesClipboard)
{
    auto node = model->getNodeById(1);
    auto& canvases = node->getDrawingCanvasesMut();
    auto c = makeCanvas(10, 20, 300, 250);
    c.name = "MyCanvas";
    c.bgColor = "#aabbcc";
    c.strokes.push_back(makeStroke("#ff0000", 2.0, {{5,5},{10,10},{15,8}}));
    canvases.push_back(std::move(c));

    CtDrawingOverlay::clearClipboard();
    ASSERT_FALSE(CtDrawingOverlay::hasClipboard());

    CtDrawingOverlay::setClipboard(canvases[0]);
    ASSERT_TRUE(CtDrawingOverlay::hasClipboard());

    const auto& clip = CtDrawingOverlay::getClipboard();
    EXPECT_EQ("MyCanvas", clip.name);
    EXPECT_EQ("#aabbcc", clip.bgColor);
    EXPECT_DOUBLE_EQ(10.0, clip.x);
    EXPECT_DOUBLE_EQ(20.0, clip.y);
    EXPECT_DOUBLE_EQ(300.0, clip.width);
    EXPECT_DOUBLE_EQ(250.0, clip.height);
    ASSERT_EQ(1u, clip.strokes.size());
    EXPECT_EQ("#ff0000", clip.strokes[0].color);
    EXPECT_EQ(3u, clip.strokes[0].points.size());
}

TEST_F(DrawingCommandTest, CutCanvas_RemovesAndPopulatesClipboard)
{
    auto node = model->getNodeById(1);
    auto& canvases = node->getDrawingCanvasesMut();
    auto c = makeCanvas(50, 60, 200, 150);
    c.strokes.push_back(makeStroke("#0000ff", 3.0, {{1,1},{2,2}}));
    canvases.push_back(std::move(c));

    CtDrawingOverlay::setClipboard(canvases[0]);

    DeleteCanvasCommand cmd(model, 1, canvases[0], 0);
    cmd.execute();

    EXPECT_EQ(0u, node->getDrawingCanvases().size());
    ASSERT_TRUE(CtDrawingOverlay::hasClipboard());
    EXPECT_DOUBLE_EQ(50.0, CtDrawingOverlay::getClipboard().x);

    cmd.undo();
    ASSERT_EQ(1u, node->getDrawingCanvases().size());
    EXPECT_DOUBLE_EQ(50.0, node->getDrawingCanvases()[0].x);
}

TEST_F(DrawingCommandTest, PasteCanvas_AddsToTargetNode)
{
    auto node = model->getNodeById(1);
    auto& canvases = node->getDrawingCanvasesMut();
    auto c = makeCanvas(10, 20, 300, 250);
    c.bgColor = "#112233";
    c.strokes.push_back(makeStroke("#ff0000", 2.0, {{5,5},{10,10}}));
    canvases.push_back(std::move(c));

    CtDrawingOverlay::setClipboard(canvases[0]);

    auto node2 = model->createNode(2);
    node2->setName("TargetNode");
    model->addNode(node2, 0, -1);

    CtDrawingCanvas pasted = CtDrawingOverlay::getClipboard();
    pasted.x = 100.0;
    pasted.y = 200.0;

    AddCanvasCommand cmd(model, 2, std::move(pasted));
    cmd.execute();

    auto targetNode = model->getNodeById(2);
    ASSERT_EQ(1u, targetNode->getDrawingCanvases().size());
    EXPECT_DOUBLE_EQ(100.0, targetNode->getDrawingCanvases()[0].x);
    EXPECT_DOUBLE_EQ(200.0, targetNode->getDrawingCanvases()[0].y);
    EXPECT_DOUBLE_EQ(300.0, targetNode->getDrawingCanvases()[0].width);
    EXPECT_EQ("#112233", targetNode->getDrawingCanvases()[0].bgColor);
    ASSERT_EQ(1u, targetNode->getDrawingCanvases()[0].strokes.size());
    EXPECT_EQ("#ff0000", targetNode->getDrawingCanvases()[0].strokes[0].color);

    ASSERT_EQ(1u, node->getDrawingCanvases().size());
}

TEST_F(DrawingCommandTest, PasteCanvas_PreservesAllProperties)
{
    CtDrawingCanvas c;
    c.x = 10; c.y = 20; c.width = 300; c.height = 250;
    c.cornerRadius = 12.5;
    c.name = "TestCanvas";
    c.bgColor = "#aabbcc";
    c.bgOpacity = 0.75;
    c.showBorderWhenInactive = true;
    c.strokes.push_back(makeStroke("#ff0000", 2.0, {{5,5},{10,10}}));
    auto s2 = makeStroke("#0000ff", 4.0, {{20,20},{30,30},{40,40}});
    s2.opacity = 0.5;
    c.strokes.push_back(std::move(s2));

    CtDrawingOverlay::setClipboard(c);
    CtDrawingCanvas pasted = CtDrawingOverlay::getClipboard();
    pasted.x = 100.0;
    pasted.y = 200.0;

    AddCanvasCommand cmd(model, 1, std::move(pasted));
    cmd.execute();

    const auto& result = model->getNodeById(1)->getDrawingCanvases()[0];
    EXPECT_DOUBLE_EQ(100.0, result.x);
    EXPECT_DOUBLE_EQ(200.0, result.y);
    EXPECT_DOUBLE_EQ(300.0, result.width);
    EXPECT_DOUBLE_EQ(250.0, result.height);
    EXPECT_DOUBLE_EQ(12.5, result.cornerRadius);
    EXPECT_EQ("TestCanvas", result.name);
    EXPECT_EQ("#aabbcc", result.bgColor);
    EXPECT_DOUBLE_EQ(0.75, result.bgOpacity);
    EXPECT_TRUE(result.showBorderWhenInactive);
    ASSERT_EQ(2u, result.strokes.size());
    EXPECT_EQ("#ff0000", result.strokes[0].color);
    EXPECT_DOUBLE_EQ(2.0, result.strokes[0].lineWidth);
    EXPECT_EQ(2u, result.strokes[0].points.size());
    EXPECT_EQ("#0000ff", result.strokes[1].color);
    EXPECT_DOUBLE_EQ(0.5, result.strokes[1].opacity);
    EXPECT_EQ(3u, result.strokes[1].points.size());
}

TEST_F(DrawingCommandTest, ClearClipboard_RemovesStoredCanvas)
{
    CtDrawingOverlay::setClipboard(makeCanvas(10, 20, 300, 250));
    ASSERT_TRUE(CtDrawingOverlay::hasClipboard());

    CtDrawingOverlay::clearClipboard();
    EXPECT_FALSE(CtDrawingOverlay::hasClipboard());
}

TEST_F(DrawingCommandTest, ClipboardClearResetsState)
{
    CtDrawingOverlay::setClipboard(makeCanvas(10, 20, 300, 250));
    EXPECT_TRUE(CtDrawingOverlay::hasClipboard());
    CtDrawingOverlay::clearClipboard();
    EXPECT_FALSE(CtDrawingOverlay::hasClipboard());
}

TEST_F(DrawingCommandTest, StrokeClipboard_SetGetClear)
{
    CtDrawingOverlay::clearStrokeClipboard();
    EXPECT_FALSE(CtDrawingOverlay::hasStrokeClipboard());

    std::vector<CtDrawingStroke> clipboard;
    clipboard.push_back(makeStroke("#ff0000", 2.0, {{1,1},{2,2}}));
    clipboard.push_back(makeStroke("#00ff00", 3.0, {{3,3},{4,4}}));
    CtDrawingOverlay::setStrokeClipboard(clipboard);

    ASSERT_TRUE(CtDrawingOverlay::hasStrokeClipboard());
    ASSERT_EQ(2u, CtDrawingOverlay::getStrokeClipboard().size());
    EXPECT_EQ("#ff0000", CtDrawingOverlay::getStrokeClipboard()[0].color);
    EXPECT_EQ("#00ff00", CtDrawingOverlay::getStrokeClipboard()[1].color);

    CtDrawingOverlay::clearStrokeClipboard();
    EXPECT_FALSE(CtDrawingOverlay::hasStrokeClipboard());
}

TEST_F(DrawingCommandTest, ClipboardClear_OnNewCopy_ResetsHasClipboard)
{
    CtDrawingOverlay::setClipboard(makeCanvas(10, 20, 300, 250));
    EXPECT_TRUE(CtDrawingOverlay::hasClipboard());
    // Simulates what the GTK clear callback does when another operation
    // claims the clipboard — _clipboard.reset() is now called.
    CtDrawingOverlay::clearClipboard();
    EXPECT_FALSE(CtDrawingOverlay::hasClipboard());
}

TEST(DrawingRender, EllipseAfterTextHasNoLineToTheText)
{
    Gtk::Main::init_gtkmm_internals(); // no application here to do it; Pango::init() is not exported on Windows
    CtDrawingCanvas canvas;
    canvas.width = 300;
    canvas.height = 100;
    canvas.cornerRadius = 0;
    canvas.bgOpacity = 1.0;

    CtDrawingStroke text;
    text.type = CtDrawingElementType::Text;
    text.textContent = "a";
    text.points = {{10, 40}};
    CtDrawingStroke ellipse;
    ellipse.type = CtDrawingElementType::Ellipse;
    ellipse.points = {{200, 30}, {280, 80}};
    canvas.strokes = {text, ellipse};

    auto rSurface = Cairo::ImageSurface::create(Cairo::FORMAT_RGB24, 300, 100);
    auto rContext = Cairo::Context::create(rSurface);
    CtDrawingOverlay::render_for_export(rContext, canvas, 0/*originX*/, 0/*originY*/, 1.0/*scale*/);
    rSurface->flush();

    // the area between the two is blank
    int numDrawn{0};
    for (int y = 0; y < 100; ++y) {
        const auto pRow = reinterpret_cast<const uint32_t*>(rSurface->get_data() + y * rSurface->get_stride());
        for (int x = 60; x < 190; ++x) {
            if ((pRow[x] & 0xffffffu) != 0xffffffu) ++numDrawn;
        }
    }
    EXPECT_EQ(0, numDrawn);
}
