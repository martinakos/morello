/*
 * tests_offsets.cpp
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

// An emoji is two positions in memory and one character in files. These tests put emoji
// before, inside and after each kind of object, and check what goes to the files

#include "ct_delta_engine.h"
#include "ct_node_content.h"
#include "ct_text_commands.h"
#include "ct_widget_commands.h"
#include "tests_common.h"

static const CtString EMOJI{"\xF0\x9F\x98\x80"};             // 1 character
static const CtString FAMILY{"\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7"}; // 3 characters drawn as one

static std::vector<CtWidgetDesc> all_objects()
{
    auto make = [](CtAnchWidgType type, std::map<std::string, std::string> props, const std::string& content = "") {
        CtWidgetDesc desc{type, props};
        desc.setProperty("char_offset", "0");
        desc.setProperty("justification", "left");
        desc.contentData = content;
        if (not content.empty()) desc.setProperty("_content", content);
        return desc;
    };
    std::vector<CtWidgetDesc> objects{
        make(CtAnchWidgType::ImagePng, {{"link", ""}}, "iVBORw0KGgo="),
        make(CtAnchWidgType::ImageAnchor, {{"anchor", "here " + EMOJI.raw()}}),
        make(CtAnchWidgType::ImageLatex, {{"filename", "__ct_special.tex"}}, "x^2"),
        make(CtAnchWidgType::ImageEmbFile, {{"filename", EMOJI.raw() + ".txt"}, {"time", "5"}}, "YQ=="),
        make(CtAnchWidgType::HorizLine, {{"filename", "__ct_horiz_line"}}),
        make(CtAnchWidgType::CodeBox, {{"frame_width", "300"}, {"frame_height", "50"}, {"width_in_pixels", "1"}, {"syntax_highlighting", "sh"}}, "echo " + EMOJI.raw()),
    };
    CtWidgetDesc plain = make(CtAnchWidgType::TableHeavy, {{"col_max", "60"}});
    plain.tableData = {{"head" + EMOJI, "b"}, {EMOJI, "d"}};
    objects.push_back(plain);
    CtWidgetDesc rich = make(CtAnchWidgType::TableRich, {{"col_max", "60"}});
    CtCellContent cell;
    cell.textSpans.emplace_back(EMOJI + EMOJI, std::map<std::string, std::string>{{"weight", "heavy"}});
    cell.textSpans.emplace_back("ab");
    CtWidgetDesc image = objects.front();
    image.setProperty("char_offset", "5"); // after "a": two emoji are 4 positions
    cell.embeddedWidgets.push_back(image);
    CtCellContent other;
    other.textSpans.emplace_back("x");
    rich.richTableData = {{cell, other}};
    objects.push_back(rich);
    return objects;
}

static CtNodeContent page_with(const CtWidgetDesc& object)
{
    CtNodeContent content;
    content.insertText(0, "a" + EMOJI, {});
    content.insertText(static_cast<int>(content.length()), FAMILY, {{"weight", "heavy"}});
    content.insertWidget(static_cast<int>(content.length()), object);
    content.insertText(static_cast<int>(content.length()), EMOJI + "b", {});
    content.insertWidget(static_cast<int>(content.length()), object);
    content.insertText(static_cast<int>(content.length()), "\n" + EMOJI, {{"scale", "h1"}});
    return content;
}

TEST(OffsetsTest, FileOffsetsOfAPage)
{
    const CtNodeContent content = page_with(all_objects().front());
    // a, emoji, family (3 characters, 5 positions), object, emoji, b, object, newline, emoji
    const std::vector<std::pair<int, int>> positionAndChars{{0, 0}, {1, 1}, {3, 2}, {8, 5}, {9, 6}, {11, 7}, {12, 8}, {13, 9}, {14, 10}, {16, 11}};
    for (const auto& [position, chars] : positionAndChars) {
        EXPECT_EQ(chars, content.toFileOffset(position).value) << position;
        EXPECT_EQ(position, content.fromFileOffset(CtFileOffset{chars})) << chars;
    }
    EXPECT_EQ(16u, content.length());
}

TEST(OffsetsTest, EveryObjectKeepsItsPlaceInTheFile)
{
    for (const CtWidgetDesc& object : all_objects()) {
        const CtNodeContent content = page_with(object);
        const CtString xml = content.toXml();
        EXPECT_NE(std::string::npos, xml.raw().find("char_offset=\"5\"")) << xml;
        EXPECT_NE(std::string::npos, xml.raw().find("char_offset=\"8\"")) << xml;
        const CtNodeContent back = CtNodeContent::fromXml("<node>" + xml + "</node>");
        ASSERT_EQ(content.length(), back.length()) << xml;
        EXPECT_EQ(content.getText(), back.getText());
        EXPECT_EQ(object.type, back.getWidgetDescAt(8).type) << xml;
        EXPECT_EQ(object.type, back.getWidgetDescAt(12).type) << xml;
        EXPECT_EQ(xml, back.toXml());
    }
}

TEST(OffsetsTest, ObjectInACell)
{
    const CtWidgetDesc table = all_objects().back();
    const CtString xml = table.toXml(0);
    // two emoji and "a": 3 characters
    EXPECT_NE(std::string::npos, xml.raw().find("char_offset=\"3\"")) << xml;
    const CtWidgetDesc back = CtWidgetDesc::fromXml(xml);
    ASSERT_EQ(1u, back.richTableData.size());
    ASSERT_EQ(1u, back.richTableData[0][0].embeddedWidgets.size());
    EXPECT_EQ(5, back.richTableData[0][0].embeddedWidgets[0].getCharOffset());
}

TEST(OffsetsTest, TextOfACellEndsAtEachObject)
{
    const CtWidgetDesc image = all_objects().front();
    CtCellContent cell;
    cell.textSpans.emplace_back("a" + EMOJI + "bc", std::map<std::string, std::string>{{"weight", "heavy"}});
    cell.textSpans.emplace_back("d");
    // an object at the start, two after the emoji, and one at the end
    for (const int position : {0, 4, 5, 9}) {
        cell.embeddedWidgets.push_back(image);
        cell.embeddedWidgets.back().setProperty("char_offset", std::to_string(position));
    }
    const std::vector<CtTextSpan> spans = cell.spansBetweenObjects();
    ASSERT_EQ(3u, spans.size());
    EXPECT_EQ("a" + EMOJI, spans[0].text);
    EXPECT_EQ("bc", spans[1].text);
    EXPECT_EQ(cell.textSpans[0].attributes, spans[1].attributes);
    EXPECT_EQ("d", spans[2].text);
    const CtCellContent back = CtCellContent::fromXml(cell.toXml());
    EXPECT_EQ(cell.getPlainText(), back.getPlainText());
    ASSERT_EQ(4u, back.embeddedWidgets.size());
    EXPECT_EQ(5, back.embeddedWidgets[2].getCharOffset());
    EXPECT_EQ(9, back.embeddedWidgets[3].getCharOffset());
}

class OffsetsCommandTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        model = std::make_shared<CtDocumentModel>();
        auto pNode = model->createNode(1);
        pNode->setContent(page_with(all_objects().front()));
        model->addNode(pNode, 0, -1);
    }
    CtNodeContent& content() { return model->getNodeById(1)->getContent(); }

    // The command, and its recorded change applied to a copy, give the same page
    void check(CtCommand& cmd, const std::string& start)
    {
        const CtNodeContent before = content();
        cmd.execute();
        const CtNodeContent after = content();
        const std::string delta = cmd.serializeDelta();
        EXPECT_EQ(start, delta.substr(0, start.size())) << delta;
        CtNodeContent replayed = before;
        ASSERT_TRUE(CtDeltaEngine::applyForward(replayed, delta)) << delta;
        EXPECT_EQ(after.toXml(), replayed.toXml()) << delta;
        ASSERT_TRUE(CtDeltaEngine::applyReverse(replayed, delta)) << delta;
        EXPECT_EQ(before.toXml(), replayed.toXml()) << delta;
        cmd.undo();
        EXPECT_EQ(before.toXml(), content().toXml()) << delta;
        cmd.redo();
        EXPECT_EQ(after.toXml(), content().toXml()) << delta;
    }
    std::shared_ptr<CtDocumentModel> model;
};

TEST_F(OffsetsCommandTest, Insert) { InsertTextCommand cmd{model, 1, 9, "x" + EMOJI, {}}; check(cmd, "INS|6|"); }
TEST_F(OffsetsCommandTest, Delete) { DeleteRangeCommand cmd{model, 1, 1, 8}; check(cmd, "DEL|1|"); }
TEST_F(OffsetsCommandTest, Format) { ApplyFormatCommand cmd{model, 1, 9, 3, "style", "italic"}; check(cmd, "FMT|6|2|style|italic|6,2,"); }
TEST_F(OffsetsCommandTest, RemoveFormat) { RemoveFormatCommand cmd{model, 1, 3, 5, "weight"}; check(cmd, "RFM|2|3|weight||2,3,heavy"); }
TEST_F(OffsetsCommandTest, InsertObject) { InsertWidgetDeltaCommand cmd{model, 1, 14, all_objects()[3], "file"}; check(cmd, "WIns|10|"); }
TEST_F(OffsetsCommandTest, ModifyObject)
{
    ModifyWidgetDeltaCommand cmd{model, 1, 12, content().getWidgetDescAt(12), all_objects()[2], "change"};
    check(cmd, "WMod|8|");
}

// Each command of a group records its offset in the text as it was at its turn. The bridge
// makes them one by one while the text changes
TEST_F(OffsetsCommandTest, Group)
{
    const CtNodeContent before = content();
    CompoundCommand group{"group"};
    auto add = [&](std::unique_ptr<CtCommand> cmd) { cmd->execute(); group.addCommand(std::move(cmd)); };
    add(std::make_unique<InsertTextCommand>(model, 1, 0, EMOJI + EMOJI, std::map<std::string, std::string>{}));
    add(std::make_unique<InsertTextCommand>(model, 1, 5, "z", std::map<std::string, std::string>{}));
    add(std::make_unique<DeleteRangeCommand>(model, 1, 0, 2));
    const CtNodeContent after = content();
    const std::string delta = group.serializeDelta();
    EXPECT_NE(std::string::npos, delta.find("\nINS|3|")) << delta;
    CtNodeContent replayed = before;
    ASSERT_TRUE(CtDeltaEngine::applyForward(replayed, delta));
    EXPECT_EQ(after.toXml(), replayed.toXml());
    ASSERT_TRUE(CtDeltaEngine::applyReverse(replayed, delta));
    EXPECT_EQ(before.toXml(), replayed.toXml());
    group.undo();
    EXPECT_EQ(before.toXml(), content().toXml());
    group.redo();
    EXPECT_EQ(after.toXml(), content().toXml());
    std::vector<CtCommand::OffsetShift> shifts;
    group.appendShifts(shifts, false/*isUndo*/);
    ASSERT_EQ(3u, shifts.size());
    EXPECT_EQ(2, shifts[0].delta); // two characters
    EXPECT_EQ(-1, shifts[2].delta);
}

// The place in the timeline is in characters, and the one in memory stays a position
TEST_F(OffsetsCommandTest, PlaceInTheTimeline)
{
    auto check_place = [](CtCommand& cmd, const int position, const int start, const int length) {
        cmd.execute();
        const std::string type = cmd.getActionType();
        EXPECT_EQ(position, cmd.getRegionOffset()) << type;
        EXPECT_EQ(start, cmd.getFileRegion().offset.value) << type;
        EXPECT_EQ(length, cmd.getFileRegion().length) << type;
        cmd.undo();
        EXPECT_EQ(start, cmd.getFileRegion().offset.value) << type;
    };
    InsertTextCommand insert{model, 1, 9, "x" + EMOJI, {}};
    check_place(insert, 9, 6, 2);
    DeleteRangeCommand erase{model, 1, 9, 3};
    check_place(erase, 9, 6, 0);
    ApplyFormatCommand format{model, 1, 9, 3, "style", "italic"};
    check_place(format, 9, 6, 2);
    RemoveFormatCommand unformat{model, 1, 3, 5, "weight"};
    check_place(unformat, 3, 2, 3);
    InsertWidgetDeltaCommand insertObject{model, 1, 14, all_objects()[3], "file"};
    check_place(insertObject, 14, 10, 1);
    ModifyWidgetDeltaCommand modifyObject{model, 1, 12, content().getWidgetDescAt(12), all_objects()[2], "change"};
    check_place(modifyObject, 12, 8, 1);
    CtNodeContent pasted = content();
    pasted.insertText(9, "y" + EMOJI + "z", {});
    TextEditCommand paste{model, 1, content(), pasted, 9, 13};
    check_place(paste, 9, 6, 3);
}

// What a change of the whole content does to the older places, and its undo
TEST(OffsetsTest, ShiftsOfAChangedContent)
{
    auto make = [](const CtString& text) { CtNodeContent content; content.insertText(0, text, {}); return content; };
    struct Case { CtString before, after; std::vector<std::pair<int, int>> places; };
    const std::vector<Case> cases{
        {EMOJI + "abcd", EMOJI + "a" + EMOJI + "XYbcd", {{0, 0}, {1, 1}, {2, 5}, {4, 7}}},  // added
        {EMOJI + "aXYZbcd", EMOJI + "abcd", {{1, 1}, {5, 2}, {7, 4}}},                      // deleted
        {EMOJI + "a123bcd", EMOJI + "aXYZTUbcd", {{1, 1}, {2, 2}, {5, 7}, {7, 9}}},         // pasted over a selection
        {EMOJI + "a123bcd", EMOJI + "aXbcd", {{1, 1}, {2, 2}, {5, 3}, {7, 5}}},             // the same, with a shorter text
        {EMOJI + "a123bcd", EMOJI + "aXYZbcd", {{2, 2}, {5, 5}}},                           // the same length
    };
    for (const Case& test : cases) {
        for (const int cursor : {-1, 0, 7}) { // it does not count
            const TextEditCommand cmd{nullptr, 1, make(test.before), make(test.after), cursor, cursor};
            std::vector<CtCommand::OffsetShift> shifts, undoShifts;
            cmd.appendShifts(shifts, false/*isUndo*/);
            cmd.appendShifts(undoShifts, true/*isUndo*/);
            for (const auto& [before, after] : test.places) {
                EXPECT_EQ(after, CtCommand::applyOffsetShifts(before, shifts)) << test.before << " -> " << test.after << " " << before;
                EXPECT_EQ(before, CtCommand::applyOffsetShifts(after, undoShifts)) << test.after << " -> " << test.before << " " << after;
            }
        }
    }
}

TEST(OffsetsTest, ChangedRangeNeverSplitsAnEmoji)
{
    CtNodeContent before, after;
    before.insertText(0, "a\xF0\x9F\x98\x80z", {});
    after.insertText(0, "a\xF0\x9F\x98\x81z", {}); // the first half is the same
    const CtContentChange change = CtDeltaEngine::changedRange(before, after);
    EXPECT_EQ(1, change.start);
    EXPECT_EQ(3, change.endBefore);
    EXPECT_EQ(3, change.endAfter);
}
