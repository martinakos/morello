/*
 * tests_xml.cpp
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

#include "ct_logging.h"
#include "ct_signal.h"
#include "ct_xml.h"
#include "gtest/gtest.h"

TEST(XmlGroup, text_of_spaces_and_line_ends_is_kept)
{
    const std::string xml{"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<node a=\"1 &amp; &quot;2&quot;&#10;\"><rich_text>   </rich_text><rich_text b=\"x\">a&lt;b&gt;\n\n c \xF0\x9F\x98\x80\t&#13;\"'</rich_text><empty/></node>\n"};
    CtXmlDocument doc;
    doc.parse(xml);
    ASSERT_EQ(3u, doc.get_root_node()->get_children().size());
    EXPECT_EQ("   ", static_cast<CtXmlElement*>(doc.get_root_node()->get_first_child())->get_child_text()->get_content());
    EXPECT_EQ("1 & \"2\"\n", doc.get_root_node()->get_attribute_value("a"));
    EXPECT_EQ(xml, doc.write_to_string());
}

TEST(XmlGroup, formatted_only_around_elements)
{
    CtXmlDocument doc;
    CtXmlElement* pRoot = doc.create_root_node("r");
    pRoot->add_child("a")->add_child_text("text");
    pRoot->add_child("b")->add_child("c");
    EXPECT_EQ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<r>\n  <a>text</a>\n  <b>\n    <c/>\n  </b>\n</r>\n", doc.write_to_string_formatted());
}

TEST(XmlGroup, errors_and_nodes)
{
    CtXmlParser parser;
    EXPECT_THROW(parser.parse_memory("<a><b></a>"), CtXmlError);
    EXPECT_FALSE(parser);
    parser.parse_memory("<a><b/>t<c/></a>");
    CtXmlElement* pRoot = parser.get_document()->get_root_node();
    CtXmlNode* pB = pRoot->get_first_child("b");
    CtXmlNode::remove_node(pB);
    EXPECT_EQ(2u, pRoot->get_children().size());
    CtXmlDocument other;
    other.create_root_node_by_import(pRoot);
    EXPECT_EQ(parser.get_document()->write_to_string(), other.write_to_string());
}

// XML has no place for them. Each one is a space, so that the places of the objects stay right
TEST(XmlGroup, control_characters)
{
    const std::string text{"a\x0C" "b\x01\x1F" "c\td\ne\x7F\xEF\xBF\xBF" "f\xF0\x9F\x98\x80"};
    const std::string spaces{"a b  c\td\ne\x7F f\xF0\x9F\x98\x80"};
    CtXmlDocument doc;
    CtXmlElement* const pRoot = doc.create_root_node("r");
    pRoot->set_attribute("a", text);
    pRoot->add_child_text(text);
    const auto f_expect = [&](const std::string& xml) {
        SCOPED_TRACE(xml);
        CtXmlDocument read;
        ASSERT_NO_THROW(read.parse(xml));
        EXPECT_EQ(spaces, read.get_root_node()->get_attribute_value("a").raw());
        EXPECT_EQ(spaces, read.get_root_node()->get_child_text()->get_content().raw());
    };
    f_expect(doc.write_to_string());
    // as it is in older files
    f_expect("<r a=\"a\x0C" "b\x01\x1F" "c&#9;d&#10;e\x7F\xEF\xBF\xBF" "f\xF0\x9F\x98\x80\">" + text + "</r>");
    f_expect("<r a=\"a&#xC;b&#1;&#x1F;c&#9;d&#10;e&#x7F;&#xFFFF;f&#x1F600;\">a&#12;b&#x1;&#31;c&#x9;d&#xA;e&#127;&#65535;f&#x1F600;</r>");
    // and other errors are errors
    CtXmlDocument other;
    EXPECT_THROW(other.parse("<r>\x0C<b></r>"), CtXmlError);
    EXPECT_THROW(other.parse(""), CtXmlError);
}

TEST(StringGroup, positions_and_file_offsets)
{
    const CtString s{"a\xF0\x9F\x98\x80" "b\xC3\xA9"};
    EXPECT_EQ(5u, s.size());
    EXPECT_EQ(4, CtOffset::num_chars(s));
    EXPECT_EQ(3u, s.find("b"));
    EXPECT_EQ(CtFileOffset{2}, CtOffset::to_file(s, 3));
    EXPECT_EQ(3, CtOffset::from_file(s, CtFileOffset{2}));
    EXPECT_EQ(5, CtOffset::from_file(s, CtFileOffset{4}));
    EXPECT_EQ(7, CtOffset::from_file(s, CtFileOffset{6}));
    EXPECT_EQ("b", s.substr(3, 1));
    EXPECT_EQ("", s.substr(9));
    EXPECT_EQ("x" + s, CtString{"x"} + s.raw());
}

TEST(LogGroup, format)
{
    EXPECT_EQ("a 1 b", ct_format("a {} {}", 1, "b"));
    EXPECT_EQ("0a 007 1.50 {x} 0.1", ct_format("{:02x} {:03d} {:.2f} {{x}} {}", 10, 7, 1.5, 0.1));
    EXPECT_EQ("    ab|ab  |-05", ct_format("{:>6}|{:<4}|{:03d}", "ab", "ab", -5));
    EXPECT_EQ("b a", ct_format("{1} {0}", "a", "b"));
    EXPECT_EQ("true -9223372036854775808", ct_format("{} {}", true, INT64_MIN));
}

TEST(SignalGroup, connect_block_disconnect)
{
    CtSignal<void(int)> signal;
    int sum{0};
    CtConnection c1 = signal.connect([&](int n) { sum += n; });
    CtConnection c2;
    c2 = signal.connect([&](int n) { sum += 10 * n; c2.disconnect(); });
    signal.emit(1);
    signal.emit(1);
    EXPECT_EQ(12, sum);
    c1.block();
    signal.emit(1);
    EXPECT_EQ(12, sum);
    c1.unblock();
    signal.emit(1);
    EXPECT_EQ(13, sum);
}
