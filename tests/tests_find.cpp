/*
 * tests_find.cpp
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

#include "ct_base.h"
#include "ct_const.h"
#include "ct_find.h"
#include "tests_common.h"
#include <QElapsedTimer>

namespace {

using Kind = CtFindMatch::Kind;

CtFinder finder(const char* pattern, const CtSearchOptions& options = {}) { return CtFinder{options, pattern}; }

std::string places(const std::vector<CtFindMatch>& matches)
{
    std::string all;
    for (const CtFindMatch& m : matches) {
        if (m.in_cell()) all += std::to_string(m.table) + "/" + std::to_string(m.row) + "," + std::to_string(m.col) + ":";
        all += std::to_string(m.start) + "-" + std::to_string(m.end);
        if (m.in_start >= 0) all += "(" + std::to_string(m.in_start) + "-" + std::to_string(m.in_end) + ")";
        all += " ";
    }
    return all;
}

CtNodeContent page(const std::vector<CtTextSpan>& spans)
{
    CtNodeContent content;
    for (const CtTextSpan& span : spans) content.insertText(static_cast<int>(content.length()), span.text, span.attributes);
    return content;
}

CtWidgetDesc table_desc(const std::vector<std::vector<CtCellContent>>& cells)
{
    CtWidgetDesc desc{CtAnchWidgType::TableRich};
    desc.richTableData = cells;
    return desc;
}

CtCellContent cell(const char* text)
{
    CtCellContent content;
    content.textSpans.emplace_back(CtString{text});
    return content;
}

} // namespace

TEST(Find, TextOptions)
{
    const CtNodeContent content = page({CtTextSpan{"Cat cat\nconcat Çat\n😀 cat"}});
    CtSearchOptions options;
    EXPECT_EQ("0-3 4-7 11-14 22-25 ", places(finder("cat").in_content(content, {})));
    options.match_case = true;
    EXPECT_EQ("0-3 ", places(finder("Cat", options).in_content(content, {})));
    options = {};
    options.whole_word = true;
    EXPECT_EQ("0-3 4-7 22-25 ", places(finder("cat", options).in_content(content, {})));
    options = {};
    options.start_word = true;
    EXPECT_EQ("8-11 ", places(finder("con", options).in_content(content, {})));
    EXPECT_EQ("", places(finder("onc", options).in_content(content, {})));
    options = {};
    options.accent_insensitive = true;
    EXPECT_EQ("0-3 4-7 11-14 15-18 22-25 ", places(finder("cát", options).in_content(content, {})));
    // The characters of regular expressions are only characters
    EXPECT_EQ("1-3 ", places(finder(".*").in_content(page({CtTextSpan{"a.*b"}}), {})));

    const std::vector<CtFindMatch> matches = finder("cat").in_content(content, {});
    EXPECT_EQ(1, matches[1].line_num);
    EXPECT_STREQ("Cat cat", matches[1].line.c_str());
    EXPECT_EQ(3, matches[3].line_num);
    EXPECT_STREQ("😀 cat", matches[3].line.c_str());
    // the place in the line, to mark it
    EXPECT_EQ(4, matches[1].line_start);
    EXPECT_EQ(7, matches[1].line_end);
    EXPECT_EQ(3, matches[3].line_start);
    EXPECT_EQ(6, matches[3].line_end);
}

TEST(Find, SeveralWords)
{
    const CtNodeContent content = page({CtTextSpan{"one two three\nthree one\ntwo\nfour"}});
    CtSearchOptions options;
    EXPECT_EQ("4-13 ", places(finder("two three", options).in_content(content, {})));
    options.multiple_words = 1; // all, in any order
    EXPECT_EQ("0-13 14-23 ", places(finder("one three", options).in_content(content, {})));
    options.multiple_words = 2; // any
    EXPECT_EQ("0-3 4-7 24-27 ", places(finder("one two", options).in_content(page({CtTextSpan{"one two three\nthree onx\ntwo\nfour"}}), {})));
}

TEST(Find, AccentsThatChangeTheLength)
{
    CtSearchOptions options;
    options.accent_insensitive = true;
    const CtFinder e = finder("e", options);
    // The second one is a letter and a separate accent
    EXPECT_EQ("1-2 3-5 ", places(e.in_content(page({CtTextSpan{CtString{"xéxe\u0301x"}}}), {})));
}

TEST(Find, WrongRegularExpression)
{
    CtSearchOptions options;
    options.reg_exp = true;
    EXPECT_THROW((CtFinder{options, "(a"}), CtError);
    options.reg_exp = false;
    EXPECT_NO_THROW((CtFinder{options, "(a"}));
}

TEST(Find, ObjectsAndLinks)
{
    CtNodeContent content = page({CtTextSpan{"see "}, CtTextSpan{"here", {{CtConst::TAG_LINK, "webs https://cat.org/cat"}}}, CtTextSpan{" cat "}});
    CtWidgetDesc image{CtAnchWidgType::ImagePng, {{"link", "webs http://cat.com"}, {"ocr_text", "a cat and a cat"}}};
    CtWidgetDesc file{CtAnchWidgType::ImageEmbFile, {{"filename", "cats.txt"}}};
    CtWidgetDesc anchor{CtAnchWidgType::ImageAnchor, {{"anchor", "cat"}}};
    CtCellContent second = cell("x cat");
    second.embeddedWidgets.push_back(file);
    second.embeddedWidgets.back().setProperty("char_offset", "1");
    content.insertWidget(13, image);
    content.insertWidget(14, table_desc({{cell("no"), second}, {cell("cat cat"), cell("")}}));
    content.insertWidget(15, file);
    content.insertWidget(16, anchor);

    CtFinder::Where where;
    where.image_texts = true;
    const CtFinder cat = finder("cat");
    const std::vector<CtFindMatch> matches = cat.in_content(content, where);
    EXPECT_EQ("4-8(8-11) 4-8(16-19) 9-12 13-14(7-10) 13-14(2-5) 13-14(12-15) "
              "14/0,1:1-2 14/0,1:3-6 14/1,0:0-3 14/1,0:4-7 15-16 16-17 ", places(matches));
    EXPECT_EQ(Kind::LinkTarget, matches[0].kind);
    EXPECT_EQ(Kind::ImageLink, matches[3].kind);
    EXPECT_EQ(Kind::ImageText, matches[4].kind);
    EXPECT_EQ(Kind::FileName, matches[6].kind);
    EXPECT_EQ(Kind::AnchorName, matches[11].kind);
    where = {true, false, false};
    EXPECT_EQ("9-12 14/0,1:1-2 14/0,1:3-6 14/1,0:0-3 14/1,0:4-7 15-16 16-17 ", places(cat.in_content(content, where)));
    where = {false, false, true};
    EXPECT_EQ("13-14(2-5) 13-14(12-15) ", places(cat.in_content(content, where)));
}

TEST(Find, ReplaceKeepsFormatsAndObjects)
{
    CtNodeContent content = page({CtTextSpan{"a cat "}, CtTextSpan{"cat", {{CtConst::TAG_WEIGHT, "heavy"}}}, CtTextSpan{" and cat"}});
    content.insertWidget(11, table_desc({{cell("cat 1 cat 2")}})); // "a cat cat a|nd cat"
    content.insertWidget(3, CtWidgetDesc{CtAnchWidgType::HorizLine});
    CtSearchOptions options;
    const CtFinder cat = finder("cat", options);
    std::vector<CtFindMatch> matches = cat.in_content(content, {});
    EXPECT_EQ("7-10 12/0,0:0-3 12/0,0:6-9 16-19 ", places(matches)); // an object is in the middle of the first one
    const CtNodeContent changed = cat.replace(content, matches, "horse");
    EXPECT_STREQ("a c\xEF\xBF\xBC" "at horse a\xEF\xBF\xBCnd horse", changed.getText().c_str());
    EXPECT_EQ("7-12 14/0,0:0-5 14/0,0:8-13 18-23 ", places(matches));
    EXPECT_STREQ("horse 1 horse 2", changed.getWidgetDescAt(14).richTableData[0][0].getPlainText().c_str());
    EXPECT_TRUE(changed.hasAttributeValueInRange(7, 5, CtConst::TAG_WEIGHT, "heavy"));
    EXPECT_FALSE(changed.hasAttributeInRange(12, 3, CtConst::TAG_WEIGHT));
    // The new positions are the ones of the new text
    std::vector<CtFindMatch> again = finder("horse").in_content(changed, {});
    EXPECT_EQ(places(matches), places(again));

    // With nothing
    matches = cat.in_content(content, {});
    EXPECT_STREQ("a c\xEF\xBF\xBC" "at  a\xEF\xBF\xBCnd ", cat.replace(content, matches, "").getText().c_str());

    // An object inside the match stays
    options.reg_exp = true;
    const CtFinder all = finder("^a.*$", options);
    matches = all.in_content(content, {true, true, false});
    ASSERT_EQ(1u, matches.size());
    const CtNodeContent kept = all.replace(content, matches, "new");
    EXPECT_STREQ("new\xEF\xBF\xBC\xEF\xBF\xBC", kept.getText().c_str());
    EXPECT_EQ(CtAnchWidgType::TableRich, kept.getWidgetDescAt(4).type);
}

TEST(Find, ReplaceInLinks)
{
    CtNodeContent content = page({CtTextSpan{"old", {{CtConst::TAG_LINK, "webs http://old.org/old"}}}, CtTextSpan{" old"}});
    content.insertWidget(3, CtWidgetDesc{CtAnchWidgType::ImagePng, {{"link", "webs http://x.old"}}});
    const CtFinder old = finder("old");
    std::vector<CtFindMatch> matches = old.in_content(content, {});
    EXPECT_EQ("0-3 0-3(7-10) 0-3(15-18) 3-4(9-12) 5-8 ", places(matches));
    const CtNodeContent changed = old.replace(content, matches, "newer");
    EXPECT_STREQ("newer\xEF\xBF\xBC newer", changed.getText().c_str());
    EXPECT_EQ("webs http://newer.org/newer", changed.getElements()[0].textSpan.getAttribute(CtConst::TAG_LINK));
    EXPECT_EQ("webs http://x.newer", changed.getWidgetDescAt(5).getLink());
}

TEST(Find, ReplacementOfARegularExpression)
{
    CtSearchOptions options;
    options.reg_exp = true;
    EXPECT_STREQ("b-a d-c", finder("(\\w)(\\w)", options).replace_in_text("ab cd", "\\2-\\1").c_str());
    EXPECT_STREQ("[ab]\n[cd]\n", finder("(\\w+) ?", options).replace_in_text("ab cd", "[\\1]\\n").c_str());
    EXPECT_STREQ("Ab CD x", finder("(\\w+) (\\w+)", options).replace_in_text("ab cd", "\\u\\1 \\U\\2\\E x").c_str());
    EXPECT_STREQ("2026/12", finder("(?<m>\\d+)-(?<y>\\d+)", options).replace_in_text("12-2026", "\\g<y>/\\g<1>").c_str());
    EXPECT_STREQ("a\\b", finder("x", options).replace_in_text("axb", "\\\\").c_str());
    // The groups keep the accents
    options.accent_insensitive = true;
    EXPECT_STREQ("<é>", finder("(e)", options).replace_in_text("é", "<\\1>").c_str());
    // Out of a regular expression a backslash is a backslash
    EXPECT_STREQ("a\\1b", finder("x").replace_in_text("axb", "\\1").c_str());
}

TEST(Find, CellAsAPage)
{
    CtCellContent source = cell("ab");
    source.textSpans.emplace_back(CtString{"cd"}, std::map<std::string, std::string>{{CtConst::TAG_WEIGHT, "heavy"}});
    source.embeddedWidgets.push_back(CtWidgetDesc{CtAnchWidgType::HorizLine, {{"char_offset", "1"}}});
    source.embeddedWidgets.push_back(CtWidgetDesc{CtAnchWidgType::HorizLine, {{"char_offset", "5"}}});
    const CtNodeContent content = content_from_cell(source);
    EXPECT_STREQ("a\xEF\xBF\xBC" "bcd\xEF\xBF\xBC", content.getText().c_str());
    EXPECT_EQ(source, cell_from_content(content));
}

TEST(Find, RangeOfAnAttribute)
{
    const CtNodeContent content = page({CtTextSpan{"ab"}, CtTextSpan{"cd", {{CtConst::TAG_LINK, "x"}}}, CtTextSpan{"e", {{CtConst::TAG_LINK, "x"}, {CtConst::TAG_WEIGHT, "heavy"}}}, CtTextSpan{"f"}});
    EXPECT_EQ(std::make_pair(2, 5), attribute_range(content, 4, CtConst::TAG_LINK));
    EXPECT_EQ(std::make_pair(0, 2), attribute_range(content, 0, CtConst::TAG_LINK));
    EXPECT_EQ(std::make_pair(5, 6), attribute_range(content, 5, CtConst::TAG_LINK));
}

TEST(Find, SeveralWordsWithBorders)
{
    CtSearchOptions options;
    options.multiple_words = 2;
    const CtNodeContent content = page({CtTextSpan{"cat cats concat dog\ndogs"}});
    // of two words that start in the same place, the longer one
    EXPECT_EQ("0-3 4-8 12-15 ", places(finder("cat cats", options).in_content(content, {})));
    options.whole_word = true;
    EXPECT_EQ("0-3 16-19 ", places(finder("cat dog", options).in_content(content, {})));
    options.whole_word = false;
    options.start_word = true;
    EXPECT_EQ("0-3 4-7 16-19 20-23 ", places(finder("cat dog", options).in_content(content, {})));
    options.start_word = false;
    options.whole_word = true;
    options.multiple_words = 1;
    EXPECT_EQ("0-19 ", places(finder("dog cat", options).in_content(content, {})));
    EXPECT_EQ("", places(finder("dog con", options).in_content(content, {})));
}

// A whole line is found, and the new text is for the words
TEST(Find, AllWordsCannotBeReplaced)
{
    CtSearchOptions options;
    for (const int words : {0, 1, 2}) {
        options.multiple_words = words;
        EXPECT_EQ(1 != words, finder("two three", options).can_replace());
        EXPECT_TRUE(finder("two", options).can_replace());
    }
    EXPECT_STREQ("a X and a X", finder("dog cat", options).replace_in_text("a cat and a dog", "X").c_str());
}

TEST(Find, WholeWordWithOtherCharacters)
{
    CtSearchOptions options;
    options.whole_word = true;
    EXPECT_EQ("7-10 15-18 ", places(finder("C++", options).in_content(page({CtTextSpan{"I like C++ and C++. ABC++"}}), {})));
    EXPECT_EQ("2-6 ", places(finder("#tag", options).in_content(page({CtTextSpan{"a #tag #tags"}}), {})));
    EXPECT_EQ("0-5 ", places(finder("ñandú", options).in_content(page({CtTextSpan{"ñandú ñandúes"}}), {})));
    options.whole_word = false;
    options.start_word = true;
    EXPECT_EQ("0-2 ", places(finder("C+", options).in_content(page({CtTextSpan{"C++ ABC++"}}), {})));
}

// The text is searched once, and not once for each match
TEST(Find, ReplaceManyWithARegularExpression)
{
    constexpr int NUM{20000};
    std::string text;
    for (int i = 0; i < NUM; ++i) text += "a cat here\n";
    CtSearchOptions options;
    options.reg_exp = true;
    options.accent_insensitive = true;
    const CtFinder many = finder("(c)(at)", options);
    const CtNodeContent content = page({CtTextSpan{CtString{text}}});
    std::vector<CtFindMatch> matches = many.in_content(content, {});
    ASSERT_EQ(static_cast<size_t>(NUM), matches.size());
    QElapsedTimer timer;
    timer.start();
    const CtNodeContent replaced = many.replace(content, matches, "\\2\\1");
    EXPECT_LT(timer.elapsed(), 5000);
    EXPECT_EQ(0u, replaced.getText().raw().find("a atc here\na atc here\n"));
    EXPECT_EQ(std::string::npos, replaced.getText().raw().find("cat"));
}
