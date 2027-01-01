/*
 * tests_content_edit.cpp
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

#include "ct_content_edit.h"
#include "ct_command.h"
#include "ct_misc_utils.h"
#include "tests_common.h"
#include <random>

namespace {

const std::string PICTURE_A(3000, 'A'), PICTURE_B(3000, 'B');

CtWidgetDesc picture(const std::string& data)
{
    CtWidgetDesc desc{CtAnchWidgType::ImagePng, {{"char_offset", "0"}, {"justification", "left"}, {"link", ""}}};
    desc.contentData = data;
    return desc;
}

CtWidgetDesc table_of(const std::vector<std::vector<CtCellContent>>& cells)
{
    CtWidgetDesc desc{CtAnchWidgType::TableRich, {{"char_offset", "0"}, {"justification", "left"}, {"col_max", "60"}, {"is_rich", "1"}}};
    desc.richTableData = cells;
    return desc;
}

CtNodeContent text(const CtString& added) { CtNodeContent ret; ret.append(added); return ret; }

// Pages and cells with everything that they can have
class Random
{
public:
    explicit Random(const unsigned seed) : _engine{seed} {}
    int below(const int end) { return std::uniform_int_distribution<int>{0, end - 1}(_engine); }
    CtNodeContent content(const bool isCell) {
        CtNodeContent ret;
        for (int i = below(7); i > 0; --i) add(ret, isCell);
        return ret;
    }
    // Some of its parts are others, or in another place
    CtNodeContent changed(const CtNodeContent& content, const bool isCell) {
        CtNodeContent ret;
        for (const CtContentElement& element : content.getElements()) {
            const int what = below(8);
            if (0 == what) continue;
            if (1 == what) add(ret, isCell);
            if (element.isWidget()) ret.append(2 == what ? object(isCell) : element.widget);
            else if (3 == what) ret.append(element.textSpan.text, attributes());
            else if (4 == what) ret.append(CtString{element.textSpan.text} + "a", element.textSpan.attributes);
            else ret.append(element.textSpan.text, element.textSpan.attributes);
        }
        if (0 == below(4)) add(ret, isCell);
        return ret;
    }

private:
    void add(CtNodeContent& content, const bool isCell) {
        if (0 == below(3)) content.append(object(isCell));
        else content.append(words(), attributes());
    }
    CtString words() {
        static const char* const all[]{"a", "aa", "\n", "b a", "\xF0\x9F\x98\x80", "\xF0\x9F\x98\x81", "é|:;=", "<&>\"", "\t", "日本"};
        CtString ret;
        for (int i = 1 + below(4); i > 0; --i) ret += all[below(10)];
        return ret;
    }
    std::map<std::string, std::string> attributes() {
        switch (below(4)) {
            case 0: return {{"weight", "heavy"}};
            case 1: return {{"link", "webs https://example.org/?a=1;b=2|c:d"}, {"style", "italic"}};
            default: return {};
        }
    }
    CtWidgetDesc object(const bool isCell) {
        const int what = below(isCell ? 3 : 5);
        if (0 == what) return picture(PICTURE_A);
        if (1 == what) return picture(PICTURE_B);
        if (2 == what) return CtWidgetDesc{CtAnchWidgType::ImageAnchor, {{"char_offset", "0"}, {"justification", "left"}, {"anchor", std::to_string(below(3))}}};
        std::vector<std::vector<CtCellContent>> cells(2, std::vector<CtCellContent>(2));
        for (auto& row : cells) for (CtCellContent& cell : row) cell = CtContentEdit::to_cell(content(true));
        return table_of(cells);
    }
    std::mt19937 _engine;
};

// A cell without text has an empty one once it was in a file
CtString xml_of(const CtNodeContent& content) { return str::replace(content.toXml(), "<rich_text></rich_text>", ""); }

std::vector<std::string> parts_of(const std::string& step) { return str::split(step, "|"); }

} // namespace

TEST(ContentEditTest, RandomPagesAndCells)
{
    for (unsigned seed = 0; seed < 3000u; ++seed) {
        SCOPED_TRACE(seed);
        Random random{seed};
        const bool isCell = 0u == seed % 2u;
        const CtNodeContent before = random.content(isCell), after = random.changed(before, isCell);
        const CtContentEdit edit{before, after};
        EXPECT_EQ(xml_of(before), xml_of(edit.undone(after)));
        EXPECT_EQ(xml_of(after), xml_of(edit.done(before)));
        if (isCell) {
            const CtCellContent cell = CtContentEdit::to_cell(before);
            EXPECT_EQ(xml_of(before), xml_of(CtContentEdit::from_cell(cell)));
            EXPECT_TRUE(cell == CtContentEdit::to_cell(CtContentEdit::from_cell(cell)));
        }
        if (edit.change().start < 0) {
            EXPECT_EQ(xml_of(before), xml_of(after));
            continue;
        }
        // the timeline
        const std::string step = "RPL|" + edit.serialize();
        EXPECT_EQ(std::string::npos, step.find('\n'));
        ASSERT_TRUE(CtDeltaEngine::isReplayable(step));
        CtNodeContent content = after;
        ASSERT_TRUE(CtDeltaEngine::applyReverse(content, step));
        EXPECT_EQ(xml_of(before), xml_of(content));
        ASSERT_TRUE(CtDeltaEngine::applyForward(content, step));
        EXPECT_EQ(xml_of(after), xml_of(content));
        // a step in a cell
        if (isCell) {
            CtNodeContent page = text("ab\xF0\x9F\x98\x80");
            page.append(table_of({{CtCellContent{}, CtContentEdit::to_cell(after)}}));
            const std::string inPage = xml_of(page).raw(), inCell = "CRpl|3|0|1|" + edit.serialize();
            ASSERT_TRUE(CtDeltaEngine::isReplayable(inCell));
            ASSERT_TRUE(CtDeltaEngine::applyReverse(page, inCell));
            EXPECT_EQ(xml_of(before), xml_of(CtContentEdit::from_cell(page.getWidgetDescAt(4).richTableData[0][1])));
            ASSERT_TRUE(CtDeltaEngine::applyForward(page, inCell));
            EXPECT_EQ(inPage, xml_of(page).raw());
        }
        if (HasFailure()) return;
    }
}

// The pictures that are on both sides of a change are not written
TEST(ContentEditTest, PicturesAroundTheChange)
{
    CtNodeContent before = text("one ");
    before.append(picture(PICTURE_A));
    CtCellContent cell;
    cell.embeddedWidgets = {picture(PICTURE_B)};
    before.append(table_of({{cell}}));
    before.append("two");
    CtNodeContent after = text("other ");
    after.append(picture(PICTURE_A));
    after.append(table_of({{cell}, {CtCellContent{}}}));
    after.append("three");
    const std::string step = CtContentEdit{before, after}.serialize();
    EXPECT_LT(step.size(), 2000u);
    CtNodeContent content = after;
    ASSERT_TRUE(CtContentEdit::replay(content, parts_of(step), 0u, false));
    EXPECT_EQ(before.toXml(), content.toXml());

    // one that goes away is written once
    after = text("other");
    const std::string deletes = CtContentEdit{before, after}.serialize();
    EXPECT_GT(deletes.size(), PICTURE_A.size() + PICTURE_B.size());
    EXPECT_LT(deletes.size(), 2u * (PICTURE_A.size() + PICTURE_B.size()));
}

TEST(ContentEditTest, CopiesHaveTheSameData)
{
    const CtWidgetDesc original = picture(PICTURE_A);
    CtNodeContent content;
    content.append(original);
    const CtNodeContent copy = content;
    EXPECT_TRUE(copy.getWidgetDescAt(0).contentData.isSameCopy(original.contentData));
    CtWidgetDesc other = original;
    other.contentData = PICTURE_B;
    EXPECT_EQ(PICTURE_A, original.contentData.str());
    EXPECT_FALSE(other.contentData == original.contentData);
    EXPECT_TRUE(CtContentData{}.empty());
    EXPECT_TRUE(CtContentData{""} == CtContentData{});
}

TEST(ContentEditTest, TextThatIsNotTheOneOfTheStep)
{
    const CtContentEdit edit{text("Dear Ann. one two"), text("Dear Ann. one and two")};
    EXPECT_EQ("Dear Ann. one two", edit.undone(text("Dear Ann. one and two")).getText());
    // also when the difference is far from the change
    for (const char* other : {"dear Ann. one and two", "Dear Ann. one and two.", "Dear Ann. one two", ""}) {
        EXPECT_THROW((void)edit.undone(text(other)), CtTextChangedError) << other;
    }
    EXPECT_THROW((void)edit.done(text("Dear Ann. one and two")), CtTextChangedError);
}

// The page shows other characters than the ones of an AI agent or of a file
TEST(ContentEditTest, LineEndsOfWindows)
{
    const CtNodeContent before = CtContentEdit::as_in_page(text("one\r\ntwo\r\nthree")), after = CtContentEdit::as_in_page(text("one\r\ntwo\r\nand\r\nthree"));
    EXPECT_EQ("one\ntwo\nthree", before.getText());
    const CtContentEdit edit{before, after};
    EXPECT_EQ("one\ntwo\nthree", edit.undone(text("one\r\ntwo\r\nand\r\nthree")).getText());
    EXPECT_EQ("one\ntwo\nthree", edit.undone(text("one\ntwo\nand\nthree")).getText());
}

TEST(ContentEditTest, WrongStepsChangeNothing)
{
    CtNodeContent before = text("abc");
    before.append(picture(PICTURE_A));
    CtNodeContent after = text("abcd");
    after.append(picture(PICTURE_A));
    after.append("e");
    const std::string step = "RPL|" + CtContentEdit{before, after}.serialize();
    // another text, and a picture that is not there
    CtNodeContent noPicture = text("abcd");
    noPicture.append(picture(PICTURE_B));
    noPicture.append("e");
    for (CtNodeContent content : {text("abxd"), text(""), noPicture}) {
        const std::string xml = content.toXml().raw();
        EXPECT_FALSE(CtDeltaEngine::applyReverse(content, step));
        EXPECT_EQ(xml, content.toXml().raw());
    }
    for (const char* wrong : {"RPL", "RPL|", "RPL|x|0", "RPL|0|1", "RPL|0|1|", "RPL|0|0|X", "RPL|0|0|W", "RPL|0|0|WYWJj", "CRpl|0|0|0|0", "CRpl|0|0|0|0|0", "CRpl|3|9|9|0|0|TYQ=="}) {
        CtNodeContent content = after;
        EXPECT_FALSE(CtDeltaEngine::applyForward(content, wrong)) << wrong;
        EXPECT_EQ(after.toXml(), content.toXml()) << wrong;
    }
}

// The steps of typing in a cell that the timeline shows as one
TEST(ContentEditTest, StepsPutTogether)
{
    const auto f_cell = [](const CtString& words) { CtNodeContent page; page.append(table_of({{CtContentEdit::to_cell(text(words))}})); return page; };
    const auto f_join = [&](const std::vector<const char*>& texts, const bool isOne) {
        std::string joined;
        for (size_t i = 1; i < texts.size(); ++i) {
            const std::string step = "CRpl|0|0|0|" + CtContentEdit{text(texts[i - 1u]), text(texts[i])}.serialize();
            joined = CtDeltaEngine::join(joined, step);
        }
        EXPECT_EQ(isOne, std::string::npos == joined.find('\n')) << texts.front();
        CtNodeContent page = f_cell(texts.back());
        ASSERT_TRUE(CtDeltaEngine::applyReverse(page, joined));
        EXPECT_EQ(f_cell(texts.front()).toXml(), page.toXml());
        ASSERT_TRUE(CtDeltaEngine::applyForward(page, joined));
        EXPECT_EQ(f_cell(texts.back()).toXml(), page.toXml());
    };
    f_join({"a\xF0\x9F\x98\x80", "a\xF0\x9F\x98\x80\n", "a\xF0\x9F\x98\x80\n\n", "a\xF0\x9F\x98\x80\n\n\n"}, true); // Enter
    f_join({"xy\xF0\x9F\x98\x80z", "xyz", "xz", "z"}, true);   // Backspace
    f_join({"xyz\xF0\x9F\x98\x80", "xz\xF0\x9F\x98\x80", "x\xF0\x9F\x98\x80", "x"}, true); // Delete
    f_join({"abcdef", "bcdef", "bcde"}, false);                 // in two places
    f_join({"ab", "aXb", "aYb"}, false);
}
