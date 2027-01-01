/*
 * tests_delta_engine.cpp
 *
 * GTK-free unit tests for CtDeltaEngine: round-trip verification for every
 * delta type and multi-operation chain reversal.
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

#include "tests_decimals.h"
#include "ct_delta_engine.h"
#include "ct_document_model.h"
#include "ct_drawing_commands.h"
#include "ct_node_content.h"
#include "ct_text_commands.h"
#include "ct_timeline_grouping.h"
#include "ct_types.h"
#include "ct_widget_commands.h"
#include <gtest/gtest.h>
#include "ct_base.h"

namespace {

// Helpers to build delta strings matching the command serialization format

std::string serializeAttrs(const std::map<std::string, std::string>& attrs)
{
    std::string result;
    for (const auto& [k, v] : attrs) {
        if (!result.empty()) result += ';';
        result += k + '=' + v;
    }
    return result;
}

std::string makeINS(int offset, const CtString& text,
                     const std::map<std::string, std::string>& attrs = {})
{
    return "INS|" + std::to_string(offset) + "|" + CtBase64::encode(text)
         + "|" + serializeAttrs(attrs);
}

std::string makeDEL(int start, const std::vector<std::pair<CtString, std::map<std::string, std::string>>>& textSpans,
                     const std::vector<CtWidgetDesc>& widgets = {})
{
    std::string result = "DEL|" + std::to_string(start);
    for (const auto& [text, attrs] : textSpans) {
        result += "|T" + CtBase64::encode(text) + "|" + serializeAttrs(attrs);
    }
    for (const auto& wd : widgets) {
        std::string xml = wd.toXml().raw();
        result += "|W" + CtBase64::encode(xml);
    }
    return result;
}

std::string makeFMT(int start, int length, const std::string& attr, const std::string& value,
                     const std::vector<std::tuple<int,int,std::string>>& spanChanges)
{
    std::string result = "FMT|" + std::to_string(start) + "|" + std::to_string(length)
                       + "|" + attr + "|" + value;
    for (const auto& [off, len, oldVal] : spanChanges) {
        result += "|" + std::to_string(off) + "," + std::to_string(len) + "," + oldVal;
    }
    return result;
}

std::string makeRFM(int start, int length, const std::string& attr,
                     const std::vector<std::tuple<int,int,std::string>>& spanChanges)
{
    std::string result = "RFM|" + std::to_string(start) + "|" + std::to_string(length)
                       + "|" + attr + "|";
    for (const auto& [off, len, oldVal] : spanChanges) {
        result += "|" + std::to_string(off) + "," + std::to_string(len) + "," + oldVal;
    }
    return result;
}

std::string makeTED(const CtNodeContent& oldContent, const CtNodeContent& newContent)
{
    return "TED|" + CtBase64::encode(oldContent.toXml().raw())
         + "|" + CtBase64::encode(newContent.toXml().raw());
}

std::string makeWIns(int offset, const CtWidgetDesc& wd)
{
    return "WIns|" + std::to_string(offset) + "|" + CtBase64::encode(wd.toXml(offset).raw());
}

std::string makeWMod(int offset, const CtWidgetDesc& oldDesc, const CtWidgetDesc& newDesc)
{
    return "WMod|" + std::to_string(offset) + "|"
         + CtBase64::encode(oldDesc.toXml(offset).raw()) + "|"
         + CtBase64::encode(newDesc.toXml(offset).raw());
}

std::string makeTCel(int offset, int row, int col,
                      const CtString& oldText, const CtString& newText)
{
    return "TCel|" + std::to_string(offset) + "|" + std::to_string(row)
         + "|" + std::to_string(col) + "|" + CtBase64::encode(oldText)
         + "|" + CtBase64::encode(newText);
}

std::string makeCBed(int offset, const std::string& oldContent, const std::string& newContent)
{
    return "CBed|" + std::to_string(offset) + "|"
         + CtBase64::encode(oldContent) + "|" + CtBase64::encode(newContent);
}

std::string makeRCel(int offset, int row, int col,
                      const CtCellContent& oldCell, const CtCellContent& newCell)
{
    return "RCel|" + std::to_string(offset) + "|" + std::to_string(row)
         + "|" + std::to_string(col) + "|"
         + CtBase64::encode(oldCell.toXml().raw()) + "|"
         + CtBase64::encode(newCell.toXml().raw());
}

CtWidgetDesc makeCodeboxDesc(const std::string& code = "print(1)",
                              const std::string& syntax = "python3",
                              int width = 300, int height = 150)
{
    CtWidgetDesc wd(CtAnchWidgType::CodeBox);
    wd.setProperty("syntax_highlighting", syntax);
    wd.setProperty("frame_width", std::to_string(width));
    wd.setProperty("frame_height", std::to_string(height));
    wd.setProperty("width_in_pixels", "1");
    wd.setProperty("highlight_brackets", "0");
    wd.setProperty("show_line_numbers", "0");
    wd.setProperty("justification", "left");
    wd.contentData = code;
    return wd;
}

CtWidgetDesc makeTableDesc(const std::vector<std::vector<CtString>>& data,
                            int colMax = 60)
{
    CtWidgetDesc wd(CtAnchWidgType::TableLight);
    wd.setProperty("col_max", std::to_string(colMax));
    wd.setProperty("justification", "left");
    wd.tableData = data;
    return wd;
}

} // anonymous namespace

// ═════════════════════════════════════════════════════════════════════════════
// B. Round-trip tests: applyForward then applyReverse restores original
// ═════════════════════════════════════════════════════════════════════════════

TEST(DeltaEngineRoundTrip, INS)
{
    CtNodeContent content;
    content.insertText(0, "hello", {});
    CtNodeContent original = content;

    std::string delta = makeINS(2, "XX");
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    EXPECT_EQ(content.getText(), "heXXllo");

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content.getText(), "hello");
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, INS_WithAttributes)
{
    CtNodeContent content;
    content.insertText(0, "hello", {});
    CtNodeContent original = content;

    std::map<std::string, std::string> attrs = {{"weight", "heavy"}};
    std::string delta = makeINS(2, "XX", attrs);

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, DEL_TextOnly)
{
    CtNodeContent content;
    content.insertText(0, "hello world", {});
    CtNodeContent original = content;

    std::string delta = makeDEL(5, {{{" world"}, {}}});

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    EXPECT_EQ(content.getText(), "hello");

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content.getText(), "hello world");
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, DEL_WithWidget)
{
    CtNodeContent content;
    content.insertText(0, "abc", {});
    CtWidgetDesc cb = makeCodeboxDesc("x = 1");
    content.insertWidget(2, cb);
    content.insertText(4, "def", {});
    CtNodeContent original = content;

    // Delete range [1, 4) which includes text "b", the widget, and "d"
    // To construct the DEL delta, we need the deleted elements
    auto deleted = content.extractRange(1, 3);
    std::string result = "DEL|1";
    for (const auto& elem : deleted.elements) {
        if (elem.isTextSpan()) {
            result += "|T" + CtBase64::encode(elem.textSpan.text)
                    + "|" + serializeAttrs(elem.textSpan.attributes);
        } else if (elem.isWidget()) {
            std::string xml = elem.widget.toXml().raw();
            result += "|W" + CtBase64::encode(xml);
        }
    }

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, result));
    EXPECT_EQ(content.length(), original.length() - 3);

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, result));
    EXPECT_EQ(content.length(), original.length());
    EXPECT_EQ(content.getText(), original.getText());
}

TEST(DeltaEngineRoundTrip, FMT)
{
    CtNodeContent content;
    content.insertText(0, "hello", {});
    CtNodeContent original = content;

    // Apply bold — no existing weight, so oldValue is ""
    std::string delta = makeFMT(0, 5, "weight", "heavy", {{0, 5, ""}});

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    EXPECT_TRUE(content.hasAttributeInRange(0, 5, "weight"));

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_FALSE(content.hasAttributeInRange(0, 5, "weight"));
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, FMT_Overwrite)
{
    CtNodeContent content;
    content.insertText(0, "hello", {{"weight", "heavy"}});
    CtNodeContent original = content;

    // Change weight from "heavy" to "ultrabold" on substring [1,4)
    std::string delta = makeFMT(1, 3, "weight", "ultrabold", {{1, 3, "heavy"}});

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, RFM)
{
    CtNodeContent content;
    content.insertText(0, "hello", {{"weight", "heavy"}});
    CtNodeContent original = content;

    std::string delta = makeRFM(0, 5, "weight", {{0, 5, "heavy"}});

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    EXPECT_FALSE(content.hasAttributeInRange(0, 5, "weight"));

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_TRUE(content.hasAttributeInRange(0, 5, "weight"));
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, TED)
{
    CtNodeContent oldContent;
    oldContent.insertText(0, "before text", {});

    CtNodeContent newContent;
    newContent.insertText(0, "after paste", {{"weight", "heavy"}});

    CtNodeContent content = oldContent;
    std::string delta = makeTED(oldContent, newContent);

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    EXPECT_EQ(content.getText(), "after paste");

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content.getText(), "before text");
    EXPECT_EQ(content, oldContent);
}

TEST(DeltaEngineRoundTrip, WIns)
{
    CtNodeContent content;
    content.insertText(0, "hello", {});
    CtNodeContent original = content;

    CtWidgetDesc cb = makeCodeboxDesc("print('hi')");
    std::string delta = makeWIns(3, cb);

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    EXPECT_EQ(content.length(), 6u);

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content.length(), 5u);
    EXPECT_EQ(content.getText(), "hello");
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, WMod)
{
    CtNodeContent content;
    content.insertText(0, "abc", {});
    CtWidgetDesc cbOld = makeCodeboxDesc("old code", "python3");
    cbOld.setProperty("char_offset", "3");
    content.insertWidget(3, cbOld);

    CtWidgetDesc cbNew = makeCodeboxDesc("new code", "javascript");
    cbNew.setProperty("char_offset", "3");
    std::string delta = makeWMod(3, cbOld, cbNew);

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    auto wdAfter = content.getWidgetDescAt(3);
    EXPECT_EQ(wdAfter.contentData, "new code");
    EXPECT_EQ(wdAfter.getSyntaxHighlighting(), "javascript");

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    auto wdRestored = content.getWidgetDescAt(3);
    EXPECT_EQ(wdRestored.contentData, "old code");
    EXPECT_EQ(wdRestored.getSyntaxHighlighting(), "python3");
    EXPECT_EQ(wdRestored.type, CtAnchWidgType::CodeBox);
    EXPECT_EQ(content.length(), 4u);
}

TEST(DeltaEngineRoundTrip, WMod_ImageWithSpecialCharsInAttributes)
{
    // OCR text and links commonly contain XML special characters
    CtWidgetDesc imgOld(CtAnchWidgType::ImagePng);
    imgOld.setProperty("justification", "left");
    imgOld.setProperty("link", "webs https://example.com/?a=1&b=2");
    imgOld.setProperty("ocr_text", "Ankle & Core <pelvis> \"program\" it's");
    imgOld.contentData = "iVBORw0KGgo=";
    CtWidgetDesc imgNew = imgOld;
    imgNew.setProperty("display_width", "832");
    imgNew.setProperty("display_height", "575");

    CtNodeContent content;
    content.insertText(0, "abc", {});
    content.insertWidget(3, imgNew);
    const std::string delta = makeWMod(3, imgOld, imgNew);

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    auto wdBefore = content.getWidgetDescAt(3);
    EXPECT_EQ(wdBefore.type, CtAnchWidgType::ImagePng);
    EXPECT_EQ(wdBefore.contentData, "iVBORw0KGgo=");
    EXPECT_EQ(wdBefore.getProperty("ocr_text"), "Ankle & Core <pelvis> \"program\" it's");
    EXPECT_EQ(wdBefore.getProperty("link"), "webs https://example.com/?a=1&b=2");
    EXPECT_EQ(wdBefore.getProperty("display_width"), "");

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    auto wdAfter = content.getWidgetDescAt(3);
    EXPECT_EQ(wdAfter.contentData, "iVBORw0KGgo=");
    EXPECT_EQ(wdAfter.getProperty("display_width"), "832");
}

TEST(DeltaEngineRoundTrip, WMod_LegacyUnescapedAttributes)
{
    // entries written before attributes were escaped hold bare '&' and '<'
    CtWidgetDesc img(CtAnchWidgType::ImagePng);
    img.contentData = "iVBORw0KGgo=";
    img.setProperty("display_width", "832");
    CtNodeContent content;
    content.insertWidget(0, img);

    const std::string delta = "WMod|0|"
        + CtBase64::encode("<encoded_png char_offset=\"0\" ocr_text=\"Ankle & Core <pelvis> &amp; &#38;\">iVBORw0KGgo=</encoded_png>") + "|"
        + CtBase64::encode(img.toXml(0).raw());
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    auto wdBefore = content.getWidgetDescAt(0);
    EXPECT_EQ(wdBefore.type, CtAnchWidgType::ImagePng);
    EXPECT_EQ(wdBefore.contentData, "iVBORw0KGgo=");
    EXPECT_EQ(wdBefore.getProperty("ocr_text"), "Ankle & Core <pelvis> & &");
    EXPECT_EQ(wdBefore.getProperty("display_width"), "");
}

TEST(DeltaEngineRoundTrip, WMod_UnparsableXmlKeepsWidget)
{
    // a stray quote cannot be repaired
    CtWidgetDesc img(CtAnchWidgType::ImagePng);
    img.contentData = "iVBORw0KGgo=";
    CtNodeContent content;
    content.insertWidget(0, img);

    const std::string delta = "WMod|0|"
        + CtBase64::encode("<encoded_png ocr_text=\"a \"quoted\" b\">iVBORw0KGgo=</encoded_png>") + "|"
        + CtBase64::encode(img.toXml(0).raw());
    EXPECT_FALSE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content.getWidgetDescAt(0).type, CtAnchWidgType::ImagePng);
    EXPECT_EQ(content.getWidgetDescAt(0).contentData, "iVBORw0KGgo=");
}

TEST(DeltaEngineRoundTrip, TED_LinkWithAmpersand)
{
    CtNodeContent oldContent;
    oldContent.insertText(0, "link", {{"link", "webs https://example.com/?a=1&b=2"}});
    CtNodeContent newContent;
    newContent.insertText(0, "text", {});

    CtNodeContent content = newContent;
    const std::string delta = "TED|" + CtBase64::encode(oldContent.toXml().raw()) + "|"
                            + CtBase64::encode(newContent.toXml().raw());
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content.getText(), "link");
    EXPECT_EQ(content, oldContent);
}

TEST(DeltaEngineRoundTrip, TCel)
{
    CtNodeContent content;
    content.insertText(0, "abc", {});
    CtWidgetDesc tbl = makeTableDesc({{"cell00", "cell01"}, {"cell10", "cell11"}});
    tbl.setProperty("char_offset", "3");
    content.insertWidget(3, tbl);
    CtNodeContent original = content;

    std::string delta = makeTCel(3, 0, 0, "cell00", "edited");

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    auto wdAfter = content.getWidgetDescAt(3);
    EXPECT_EQ(wdAfter.tableData[0][0], "edited");

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    auto wdRestored = content.getWidgetDescAt(3);
    EXPECT_EQ(wdRestored.tableData[0][0], "cell00");
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, CBed)
{
    CtNodeContent content;
    content.insertText(0, "abc", {});
    CtWidgetDesc cb = makeCodeboxDesc("original");
    cb.setProperty("char_offset", "3");
    content.insertWidget(3, cb);
    CtNodeContent original = content;

    std::string delta = makeCBed(3, "original", "modified");

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    auto wdAfter = content.getWidgetDescAt(3);
    EXPECT_EQ(wdAfter.contentData, "modified");

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    auto wdRestored = content.getWidgetDescAt(3);
    EXPECT_EQ(wdRestored.contentData, "original");
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, RCel)
{
    CtNodeContent content;
    content.insertText(0, "abc", {});

    CtWidgetDesc rtbl(CtAnchWidgType::TableRich);
    rtbl.setProperty("col_max", "60");
    rtbl.setProperty("justification", "left");
    rtbl.setProperty("char_offset", "3");
    CtCellContent oldCell;
    oldCell.textSpans.push_back(CtTextSpan("old text"));
    CtCellContent emptyCell;
    emptyCell.textSpans.push_back(CtTextSpan(""));
    rtbl.richTableData = {{oldCell, emptyCell}};
    content.insertWidget(3, rtbl);
    CtNodeContent original = content;

    CtCellContent newCell;
    newCell.textSpans.push_back(CtTextSpan("new text", {{"weight", "heavy"}}));

    std::string delta = makeRCel(3, 0, 0, oldCell, newCell);

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineRoundTrip, Compound)
{
    CtNodeContent content;
    content.insertText(0, "hello", {});
    CtNodeContent original = content;

    // Compound: INS then DEL (two sub-deltas separated by newline)
    std::string ins = makeINS(5, " world");
    std::string del = makeDEL(0, {{{"h"}, {}}});
    std::string compound = ins + "\n" + del;

    ASSERT_TRUE(CtDeltaEngine::applyForward(content, compound));
    EXPECT_EQ(content.getText(), "ello world");

    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, compound));
    EXPECT_EQ(content.getText(), "hello");
    EXPECT_EQ(content, original);
}

// ═════════════════════════════════════════════════════════════════════════════
// C. Chain reversal tests
// ═════════════════════════════════════════════════════════════════════════════

TEST(DeltaEngineChain, ThreeOps)
{
    CtNodeContent content;
    content.insertText(0, "hello", {});
    CtNodeContent original = content;

    // Op 1: INS "XX" at offset 2 → "heXXllo"
    std::string delta1 = makeINS(2, "XX");
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta1));
    EXPECT_EQ(content.getText(), "heXXllo");

    // Op 2: DEL char at offset 0 → "eXXllo"
    std::string delta2 = makeDEL(0, {{{"h"}, {}}});
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta2));
    EXPECT_EQ(content.getText(), "eXXllo");

    // Op 3: FMT bold on [1,4) → "eXXllo" with bold on "XXl"
    std::string delta3 = makeFMT(1, 3, "weight", "heavy", {{1, 3, ""}});
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta3));

    // Reverse the chain: delta3, delta2, delta1
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta3));
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta2));
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta1));

    EXPECT_EQ(content.getText(), "hello");
    EXPECT_EQ(content, original);
}

TEST(DeltaEngineChain, MixedTypes)
{
    CtNodeContent content;
    content.insertText(0, "abc", {});
    CtWidgetDesc cb = makeCodeboxDesc("code");
    cb.setProperty("char_offset", "3");
    content.insertWidget(3, cb);
    CtNodeContent original = content;

    // Op 1: Modify widget
    CtWidgetDesc cbNew = makeCodeboxDesc("new code");
    cbNew.setProperty("char_offset", "3");
    std::string delta1 = makeWMod(3, cb, cbNew);
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta1));

    // Op 2: Insert text
    std::string delta2 = makeINS(0, "XY");
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta2));

    // Reverse all
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta2));
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta1));

    EXPECT_EQ(content.length(), 4u);
    auto restoredWidget = content.getWidgetDescAt(3);
    EXPECT_EQ(restoredWidget.contentData, "code");
    EXPECT_EQ(restoredWidget.type, CtAnchWidgType::CodeBox);
}

TEST(DeltaEngineChain, BrokenChain)
{
    EXPECT_FALSE(CtDeltaEngine::isReplayable(""));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("INS|0|dGVzdA==|"));
    EXPECT_FALSE(CtDeltaEngine::isReplayable("UNKNOWN|foo"));
}

TEST(DeltaEngineChain, MultiStepRewind)
{
    CtNodeContent content;
    content.insertText(0, "start", {});
    CtNodeContent original = content;

    // Build a chain of 5 insertions
    std::vector<std::string> deltas;
    CtString text = "start";
    for (int i = 0; i < 5; ++i) {
        CtString ch(1, static_cast<char32_t>('A' + i));
        std::string d = makeINS(static_cast<int>(text.size()), ch);
        ASSERT_TRUE(CtDeltaEngine::applyForward(content, d));
        text += ch;
        deltas.push_back(d);
    }
    EXPECT_EQ(content.getText(), "startABCDE");

    // Rewind newest-first back to original
    for (auto it = deltas.rbegin(); it != deltas.rend(); ++it) {
        ASSERT_TRUE(CtDeltaEngine::applyReverse(content, *it));
    }
    EXPECT_EQ(content, original);
}

// ═════════════════════════════════════════════════════════════════════════════
// Edge cases
// ═════════════════════════════════════════════════════════════════════════════

TEST(DeltaEngineEdge, EmptyDelta)
{
    CtNodeContent content;
    content.insertText(0, "test", {});
    EXPECT_FALSE(CtDeltaEngine::applyForward(content, ""));
    EXPECT_FALSE(CtDeltaEngine::applyReverse(content, ""));
}

TEST(DeltaEngineEdge, MalformedDelta)
{
    CtNodeContent content;
    content.insertText(0, "test", {});
    EXPECT_FALSE(CtDeltaEngine::applyForward(content, "GARBAGE"));
    EXPECT_FALSE(CtDeltaEngine::applyReverse(content, "GARBAGE"));
}

TEST(DeltaEngineEdge, IsReplayable_AllTypes)
{
    EXPECT_TRUE(CtDeltaEngine::isReplayable("INS|0|dGVzdA==|"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("DEL|0|Tdata|"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("FMT|0|5|weight|heavy|0,5,"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("RFM|0|5|weight||0,5,heavy"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("TED|b2xk|bmV3"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("WIns|0|eG1s"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("WMod|0|b2xk|bmV3"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("TCel|0|0|0|b2xk|bmV3"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("CBed|0|b2xk|bmV3"));
    EXPECT_TRUE(CtDeltaEngine::isReplayable("RCel|0|0|0|b2xk|bmV3"));
}

TEST(DeltaEngineEdge, CompoundIsReplayable)
{
    std::string compound = "INS|0|dGVzdA==|\nDEL|0|Tdata|";
    EXPECT_TRUE(CtDeltaEngine::isReplayable(compound));

    std::string broken = "INS|0|dGVzdA==|\nGARBAGE";
    EXPECT_FALSE(CtDeltaEngine::isReplayable(broken));
}

// ─── Drawing ─────────────────────────────────────────────────────────

TEST(DeltaEngineDrawing, StrokeRoundTripKeepsFillAndFontTransform)
{
    CtDrawingStroke s;
    s.type = CtDrawingElementType::Text;
    s.color = "#112233";
    s.fillColor = "#aabbcc";
    s.textContent = "hello";
    s.fontTransform = CtFontTransform{1.5, 0.25, -0.125, 0.75};
    s.points = {{1.0, 2.0}, {3.0, 4.0}};

    CtDrawingStroke r = CtDeltaEngine::deserializeStroke(CtDeltaEngine::serializeStroke(s));
    EXPECT_EQ(r.color, s.color);
    EXPECT_EQ(r.fillColor, s.fillColor);
    EXPECT_EQ(r.textContent, s.textContent);
    EXPECT_EQ(r.fontTransform, s.fontTransform);
    EXPECT_EQ(r.points, s.points);
}

TEST(DeltaEngineDrawing, StrokeWithoutFillAndFontTransformFields)
{
    // entries written before fill colour and font transform were serialized
    const std::string legacy = "#112233\t2.0\t1.0\t0\t0\t0\t0.0\t0\t0\tSans\t14.0\t\t1.0,2.0";
    CtDrawingStroke r = CtDeltaEngine::deserializeStroke(legacy);
    EXPECT_EQ(r.color, "#112233");
    EXPECT_EQ(r.fillColor, CtDrawingStroke{}.fillColor);
    EXPECT_TRUE(r.fontTransform.isIdentity());
    ASSERT_EQ(r.points.size(), 1u);
}

TEST(DeltaEngineDrawing, SPr)
{
    CtDrawingStroke oldStroke;
    oldStroke.color = "#000000";
    oldStroke.fillColor = "#ffffff";
    oldStroke.points = {{0.0, 0.0}, {10.0, 10.0}};
    CtDrawingStroke newStroke = oldStroke;
    newStroke.color = "#ff0000";
    newStroke.fillColor = "#00ff00";
    newStroke.lineWidth = 5.0;

    std::vector<CtDrawingCanvas> canvases(1);
    canvases[0].strokes = {newStroke};

    const std::string delta = "SPr|0|0|"
        + CtBase64::encode(CtDeltaEngine::serializeStroke(oldStroke)) + "|"
        + CtBase64::encode(CtDeltaEngine::serializeStroke(newStroke));
    EXPECT_TRUE(CtDeltaEngine::isDrawingDelta(delta));

    ASSERT_TRUE(CtDeltaEngine::applyReverseDrawing(canvases, delta));
    EXPECT_EQ(canvases[0].strokes[0].color, "#000000");
    EXPECT_EQ(canvases[0].strokes[0].fillColor, "#ffffff");
    EXPECT_DOUBLE_EQ(canvases[0].strokes[0].lineWidth, oldStroke.lineWidth);

    ASSERT_TRUE(CtDeltaEngine::applyForwardDrawing(canvases, delta));
    EXPECT_EQ(canvases[0].strokes[0].color, "#ff0000");
    EXPECT_EQ(canvases[0].strokes[0].fillColor, "#00ff00");
    EXPECT_DOUBLE_EQ(canvases[0].strokes[0].lineWidth, 5.0);
}

// ─── Changed range ───────────────────────────────────────────────────

TEST(DeltaEngineChangedRange, Format)
{
    CtNodeContent before;
    before.insertText(0, "hello world", {});
    CtNodeContent after = before;
    after.applyFormat(6, 5, "weight", "heavy");
    const CtContentChange change = CtDeltaEngine::changedRange(before, after);
    EXPECT_EQ(change.start, 6);
    EXPECT_EQ(change.endBefore, 11);
    EXPECT_EQ(change.endAfter, 11);
}

TEST(DeltaEngineChangedRange, InsertBeforeWidget)
{
    CtWidgetDesc img(CtAnchWidgType::ImagePng);
    img.contentData = "iVBORw0KGgo=";
    CtNodeContent before;
    before.insertText(0, "ab", {});
    before.insertWidget(2, img);
    CtNodeContent after = before;
    after.insertText(1, "XYZ", {});
    // the widget moves from offset 2 to 5 but is unchanged
    const CtContentChange change = CtDeltaEngine::changedRange(before, after);
    EXPECT_EQ(change.start, 1);
    EXPECT_EQ(change.endBefore, 1);
    EXPECT_EQ(change.endAfter, 4);
}

TEST(DeltaEngineChangedRange, DeleteAndEqual)
{
    CtNodeContent before;
    before.insertText(0, "abcXYZdef", {});
    CtNodeContent after = before;
    after.deleteRange(3, 3);
    const CtContentChange change = CtDeltaEngine::changedRange(before, after);
    EXPECT_EQ(change.start, 3);
    EXPECT_EQ(change.endBefore, 6);
    EXPECT_EQ(change.endAfter, 3);
    EXPECT_EQ(CtDeltaEngine::changedRange(before, before).start, -1);
}

TEST(DeltaEngineChangedRange, RichCell)
{
    CtCellContent before;
    before.textSpans.emplace_back(CtString{"the first Sunday of the month"});
    CtCellContent after;
    after.textSpans.emplace_back(CtString{"the first "});
    after.textSpans.emplace_back(CtString{"Sunday"}, std::map<std::string, std::string>{{"weight", "heavy"}});
    after.textSpans.emplace_back(CtString{" of the month"});
    const CtContentChange change = CtDeltaEngine::changedCellRange(before, after);
    EXPECT_EQ(change.start, 10);
    EXPECT_EQ(change.endBefore, 16);
    EXPECT_EQ(change.endAfter, 16);
}

// ─── Undo entries ────────────────────────────────────────────────────

TEST(DeltaEngineUndo, UndoneDeltaAppliesTheOtherWay)
{
    // "Does BACOPA": the B deleted, then the deletion undone
    CtNodeContent content;
    content.insertText(0, "Does BACOPA", {});
    const std::string delB = makeDEL(5, {{"B", {}}});
    const std::string undoDelB = CtDeltaEngine::markUndone(delB);
    EXPECT_TRUE(CtDeltaEngine::isReplayable(undoDelB));

    // stepping back through the undo deletes the B again
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, undoDelB));
    EXPECT_EQ(content.getText(), "Does ACOPA");
    // stepping back through the deletion puts it back
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delB));
    EXPECT_EQ(content.getText(), "Does BACOPA");
    // and forward again
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delB));
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, undoDelB));
    EXPECT_EQ(content.getText(), "Does BACOPA");
}

TEST(DeltaEngineUndo, UndoneDrawingDelta)
{
    CtDrawingStroke stroke;
    stroke.points = {{0.0, 0.0}, {10.0, 10.0}};
    std::vector<CtDrawingCanvas> canvases(1);
    canvases[0].strokes = {stroke};
    const std::string draw = "DSt|0|" + CtBase64::encode(CtDeltaEngine::serializeStroke(stroke));
    const std::string undoDraw = CtDeltaEngine::markUndone(draw);
    EXPECT_TRUE(CtDeltaEngine::isDrawingDelta(undoDraw));

    // the stroke is there now: stepping back through the undo of drawing it draws it again
    canvases[0].strokes.clear();
    ASSERT_TRUE(CtDeltaEngine::applyReverseDrawing(canvases, undoDraw));
    EXPECT_EQ(canvases[0].strokes.size(), 1u);
    ASSERT_TRUE(CtDeltaEngine::applyForwardDrawing(canvases, undoDraw));
    EXPECT_TRUE(canvases[0].strokes.empty());
}

TEST(DeltaEngineUndo, EmptyDeltaStaysEmpty)
{
    EXPECT_EQ(CtDeltaEngine::markUndone(""), "");
}

// ---- Only the properties that changed

namespace {

CtWidgetDesc picture_of_one_mb()
{
    CtWidgetDesc desc{CtAnchWidgType::ImagePng};
    desc.contentData = std::string(1360000, 'A');
    desc.setProperty("char_offset", "3");
    desc.setProperty("link", "webs a|b\nc");
    return desc;
}

void check_props_change(const CtWidgetDesc& before, const CtWidgetDesc& after, const size_t maxSize)
{
    const std::string delta = CtDeltaEngine::serializePropsChange("3", before, after);
    ASSERT_EQ(0u, delta.find("WPrp|3|")) << delta.substr(0, 100);
    EXPECT_LT(delta.size(), maxSize);
    EXPECT_TRUE(CtDeltaEngine::isReplayable(delta));
    CtNodeContent content;
    content.insertText(0, "abcdef", {});
    content.insertWidget(3, before);
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
    EXPECT_TRUE(after == content.getWidgetDescAt(3));
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, delta));
    EXPECT_TRUE(before == content.getWidgetDescAt(3));
    // undone: the other way round
    const std::string undone = CtDeltaEngine::markUndone(delta);
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, undone));
    EXPECT_TRUE(after == content.getWidgetDescAt(3));
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, undone));
    EXPECT_TRUE(before == content.getWidgetDescAt(3));
}

} // namespace

TEST(DeltaEngineProps, SizeOfAPicture)
{
    const CtWidgetDesc before = picture_of_one_mb();
    CtWidgetDesc after = before;
    after.setProperty("display_width", "400");
    after.setProperty("display_height", "300");
    after.properties.erase("link");
    check_props_change(before, after, 200u);
}

TEST(DeltaEngineProps, TableWithAPictureInACell)
{
    CtWidgetDesc before{CtAnchWidgType::TableRich};
    before.setProperty("char_offset", "3");
    before.setProperty("col_widths", "100,100");
    before.richTableData = {{CtCellContent{}, CtCellContent{}}};
    before.richTableData[0][1].embeddedWidgets.push_back(picture_of_one_mb());
    CtWidgetDesc after = before;
    after.setProperty("col_widths", "250,100");
    check_props_change(before, after, 100u);
}

TEST(DeltaEngineProps, NotWhenTheContentChanged)
{
    const CtWidgetDesc before = picture_of_one_mb();
    CtWidgetDesc after = before;
    after.contentData = before.contentData.str() + "B";
    EXPECT_EQ("", CtDeltaEngine::serializePropsChange("3", before, after));
    // an object that is not there, or data that is cut
    CtNodeContent content;
    content.insertText(0, "abc", {});
    EXPECT_FALSE(CtDeltaEngine::applyForward(content, "WPrp|1|display_width|-|+MQ=="));
    EXPECT_FALSE(CtDeltaEngine::applyForward(content, "WPrp|1|display_width|-"));
}

// ---- Steps put together

namespace {

CtTimelineEntry step(const std::string& description, const std::string& type, const std::string& delta, const int64_t time = 0)
{
    CtTimelineEntry entry;
    entry.nodeId = 1;
    entry.timestamp = time;
    entry.actionDescription = description;
    entry.actionType = type;
    entry.deltaData = delta;
    entry.kind = CtTimelineGrouping::kind_of(entry);
    return entry;
}

// The entries of a panel, the newest first
void add_step(std::vector<CtTimelineEntry>& entries, const CtTimelineEntry& entry)
{
    size_t numReplaced{0};
    CtTimelineEntry added = entry;
    if (const auto joined = CtTimelineGrouping::join(entries, entry)) {
        added = joined->entry;
        numReplaced = joined->numReplaced;
    }
    entries.erase(entries.begin(), entries.begin() + static_cast<std::ptrdiff_t>(numReplaced));
    entries.insert(entries.begin(), added);
}

std::string shown(const std::vector<CtTimelineEntry>& entries)
{
    std::string ret;
    for (auto it = entries.rbegin(); it != entries.rend(); ++it) ret += (ret.empty() ? "" : ", ") + it->actionDescription;
    return ret;
}

CtTimelineEntry newline(const int offset, const int64_t time = 0) { return step("Newline", "INS", "INS|" + std::to_string(offset) + "|" + CtBase64::encode("\n") + "|", time); }

} // namespace

TEST(TimelineGrouping, FromTheFifthStep)
{
    std::vector<CtTimelineEntry> entries;
    for (int i = 0; i < 4; ++i) add_step(entries, newline(i));
    EXPECT_EQ("Newline, Newline, Newline, Newline", shown(entries));
    add_step(entries, newline(4));
    EXPECT_EQ("Newline × 5", shown(entries));
    for (int i = 5; i < 20; ++i) add_step(entries, newline(i));
    EXPECT_EQ("Newline × 20", shown(entries));
    CtNodeContent content;
    content.insertText(0, "abc", {});
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, entries.front().deltaData));
    EXPECT_EQ(23u, content.length());
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, entries.front().deltaData));
    EXPECT_EQ("abc", content.getText().raw());
}

TEST(TimelineGrouping, WordsAreLeftAlone)
{
    std::vector<CtTimelineEntry> entries;
    for (int i = 0; i < 30; ++i) add_step(entries, step("Type \"word\" + Space", "INS", "INS|" + std::to_string(5 * i) + "|" + CtBase64::encode("word ") + "|"));
    EXPECT_EQ(30u, entries.size());
    for (int i = 30; i-- > 0;) add_step(entries, step("Undo: Type \"word\" + Space", "INS", CtDeltaEngine::markUndone("INS|" + std::to_string(5 * i) + "|" + CtBase64::encode("word ") + "|")));
    EXPECT_EQ(60u, entries.size());
}

TEST(TimelineGrouping, WhatEndsAGroup)
{
    std::vector<CtTimelineEntry> entries;
    int at{0};
    for (int i = 0; i < 6; ++i) add_step(entries, newline(at++));
    add_step(entries, step("Type \"a\"", "INS", "INS|6|" + CtBase64::encode("a") + "|"));
    ++at;
    for (int i = 0; i < 3; ++i) add_step(entries, newline(at++));
    EXPECT_EQ("Newline × 6, Type \"a\", Newline, Newline, Newline", shown(entries));

    entries.clear(); // another place
    for (int i = 0; i < 5; ++i) add_step(entries, newline(i));
    for (int i = 0; i < 5; ++i) add_step(entries, newline(100 + i));
    EXPECT_EQ("Newline × 5, Newline × 5", shown(entries));

    entries.clear(); // a pause
    for (int i = 0; i < 6; ++i) add_step(entries, newline(i, 301 * i));
    EXPECT_EQ(6u, entries.size());

    entries.clear(); // the entries of a file
    CtTimelineEntry loaded = newline(0);
    loaded.kind.clear();
    for (int i = 0; i < 9; ++i) add_step(entries, loaded);
    for (int i = 0; i < 4; ++i) add_step(entries, newline(i));
    EXPECT_EQ(13u, entries.size());

    entries.clear(); // another object
    for (int i = 0; i < 8; ++i) add_step(entries, step("Image size", "WMod", "WPrp|" + std::to_string(i % 2) + "|display_width|-|+MQ=="));
    EXPECT_EQ(8u, entries.size());
}

TEST(TimelineGrouping, DeletedCharactersAndUndo)
{
    // Backspace from the end, and then undone
    std::vector<CtTimelineEntry> entries;
    CtNodeContent content;
    content.insertText(0, "ab\xC3\xA9\xF0\x9F\x98\x80" "fgh", {}); // offsets are characters
    const CtNodeContent before = content;
    std::vector<std::string> deltas;
    const std::vector<std::string> chars{"h", "g", "f", "\xF0\x9F\x98\x80", "\xC3\xA9"};
    for (size_t i = 0; i < chars.size(); ++i) {
        deltas.push_back("DEL|" + std::to_string(6 - i) + "|T" + CtBase64::encode(chars[i]) + "|");
        ASSERT_TRUE(CtDeltaEngine::applyForward(content, deltas.back()));
        add_step(entries, step("Delete 1 chars", "DEL", deltas.back()));
    }
    EXPECT_EQ("Delete 5 chars", shown(entries));
    EXPECT_EQ("ab", content.getText().raw());
    CtNodeContent back = content;
    ASSERT_TRUE(CtDeltaEngine::applyReverse(back, entries.front().deltaData));
    EXPECT_TRUE(before == back);

    entries.clear();
    for (auto it = deltas.rbegin(); it != deltas.rend(); ++it) add_step(entries, step("Undo: Delete 1 chars", "DEL", CtDeltaEngine::markUndone(*it)));
    EXPECT_EQ("Undo: Delete 5 chars", shown(entries));
    ASSERT_TRUE(CtDeltaEngine::applyForward(content, entries.front().deltaData));
    EXPECT_TRUE(before == content);
    ASSERT_TRUE(CtDeltaEngine::applyReverse(content, entries.front().deltaData));
    EXPECT_EQ("ab", content.getText().raw());
}

TEST(TimelineGrouping, SizesOfAPictureAndStrokes)
{
    std::vector<CtTimelineEntry> entries;
    CtWidgetDesc desc = picture_of_one_mb();
    CtNodeContent content;
    content.insertText(0, "abc", {});
    content.insertWidget(3, desc);
    const CtNodeContent before = content;
    for (int i = 0; i < 100; ++i) {
        CtWidgetDesc bigger = desc;
        bigger.setProperty("display_width", std::to_string(200 + i));
        const std::string delta = CtDeltaEngine::serializePropsChange("3", desc, bigger);
        ASSERT_TRUE(CtDeltaEngine::applyForward(content, delta));
        add_step(entries, step("Image size", "WMod", delta));
        desc = bigger;
    }
    EXPECT_EQ("Image size × 100", shown(entries));
    EXPECT_LT(entries.front().deltaData.size(), 60u);
    EXPECT_TRUE(CtDeltaEngine::applyReverse(content, entries.front().deltaData));
    EXPECT_TRUE(before == content);

    entries.clear();
    std::vector<CtDrawingCanvas> canvases(1);
    for (int i = 0; i < 30; ++i) {
        CtDrawingStroke stroke;
        stroke.points = {{1. * i, 2.}, {3., 4. * i}};
        const std::string delta = "DSt|0|" + CtBase64::encode(CtDeltaEngine::serializeStroke(stroke));
        ASSERT_TRUE(CtDeltaEngine::applyForwardDrawing(canvases, delta));
        add_step(entries, step("Draw stroke", "DSt", delta));
    }
    EXPECT_EQ("Draw stroke × 30", shown(entries));
    const std::string& strokes = entries.front().deltaData;
    ASSERT_TRUE(CtDeltaEngine::isDrawingDelta(strokes));
    ASSERT_TRUE(CtDeltaEngine::applyReverseDrawing(canvases, strokes));
    EXPECT_TRUE(canvases[0].strokes.empty());
    ASSERT_TRUE(CtDeltaEngine::applyForwardDrawing(canvases, strokes));
    ASSERT_EQ(30u, canvases[0].strokes.size());
    EXPECT_EQ(29., canvases[0].strokes[29].points[0].x);
}

// ---- Numbers, in a language that writes decimals with a comma

namespace {

// As older versions wrote them there
std::string with_commas(std::string text)
{
    std::replace(text.begin(), text.end(), '.', ',');
    return text;
}

} // namespace

TEST(DecimalComma, Drawings)
{
    CtDrawingCanvas canvas = UT::drawing_with_decimals();
    canvas.strokes[1].textContent = "text"; // with_commas() would change the encoded text of others
    const std::string withPoints = CtDeltaEngine::serializeCanvas(canvas);
    UT::expect_same_drawing(canvas, CtDeltaEngine::deserializeCanvas(withPoints));
    UT::expect_same_drawing(canvas, CtDeltaEngine::deserializeCanvas(with_commas(withPoints)));
    CtDrawingCanvas stroke;
    stroke.strokes = {canvas.strokes[0]};
    CtDrawingCanvas read;
    read.strokes = {CtDeltaEngine::deserializeStroke(with_commas(CtDeltaEngine::serializeStroke(canvas.strokes[0])))};
    UT::expect_same_drawing(stroke, read);

    if (not UT::set_decimal_comma()) GTEST_SKIP() << "there is no such language here";
    const auto on_scope_exit = scope_guard([](void*) { UT::set_decimal_point(); });
    EXPECT_EQ(withPoints, CtDeltaEngine::serializeCanvas(canvas));
    UT::expect_same_drawing(canvas, CtDeltaEngine::deserializeCanvas(withPoints));
    UT::expect_same_drawing(canvas, CtDeltaEngine::deserializeCanvas(with_commas(withPoints)));
}

TEST(DecimalComma, StepsOfADrawing)
{
    const auto f_steps = [](const bool isComma) {
        auto pModel = std::make_shared<CtDocumentModel>();
        auto pNode = std::make_shared<CtNodeModel>(1);
        pModel->addNode(pNode, 0);
        std::vector<CtDrawingCanvas>& canvases = pNode->getDrawingCanvasesMut();
        canvases = {UT::drawing_with_decimals()};
        std::vector<std::unique_ptr<CtCommand>> commands;
        commands.push_back(std::make_unique<MoveCanvasCommand>(pModel, 1, 0, 10.5, 20.25, 11.5, 21.75));
        commands.push_back(std::make_unique<ResizeCanvasCommand>(pModel, 1, 0, 11.5, 21.75, 300.75, 200.125, 12.5, 22.25, 100.5, 90.25));
        commands.push_back(std::make_unique<CanvasPropertiesCommand>(pModel, 1, 0, "", "", "", "", 0.25, 0.75, 7.5, 3.25, false, false));
        commands.push_back(std::make_unique<RotateStrokeCommand>(pModel, 1, 0, 0, 1.25, 2.5));
        std::vector<std::string> deltas;
        for (const auto& pCommand : commands) {
            const std::vector<CtDrawingCanvas> before = canvases;
            pCommand->execute();
            const std::vector<CtDrawingCanvas> after = canvases;
            deltas.push_back(pCommand->serializeDelta());
            for (const std::string& delta : {deltas.back(), with_commas(deltas.back())}) {
                SCOPED_TRACE(delta);
                std::vector<CtDrawingCanvas> replayed = after;
                EXPECT_TRUE(CtDeltaEngine::applyReverseDrawing(replayed, delta));
                UT::expect_same_drawing(before[0], replayed[0]);
                EXPECT_TRUE(CtDeltaEngine::applyForwardDrawing(replayed, delta));
                UT::expect_same_drawing(after[0], replayed[0]);
            }
        }
        if (isComma) UT::set_decimal_point();
        return deltas;
    };
    const std::vector<std::string> withPoints = f_steps(false);
    if (not UT::set_decimal_comma()) GTEST_SKIP() << "there is no such language here";
    EXPECT_EQ(withPoints, f_steps(true));
}
