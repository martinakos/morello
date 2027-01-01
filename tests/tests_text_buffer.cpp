/*
 * tests_text_buffer.cpp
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

#include "ct_buffer_converter.h"
#include "ct_delta_engine.h"
#include "ct_document_model.h"
#include "ct_text_edit_session.h"
#include "ct_text_iter_util.h"
#include "reference/text_engine_scenario.h"
#include "tests_common.h"
#include <fstream>
#include <set>

struct MorelloEngine
{
    CtTextBufferPtr buf{CtTextBuffer::create()};
    CtTextTagPtr tag(const char* name) { auto t = buf->get_tag_table()->lookup(name); return t ? t : buf->create_tag(name); }
    // characters to positions and back
    int offset(const CtTextIter& i) { return static_cast<int>(buf->get_slice(buf->begin(), i).toUcs4().size()); }
    CtTextIter iter(const int offset) {
        CtTextIter i = buf->begin();
        for (int n = 0; n < offset; ++n) i.forward_char();
        return i;
    }
    int count() { return offset(buf->end()); }
    int lines() { return buf->get_line_count(); }
    int line_offset(const CtTextIter& i) { CtTextIter start = i; start.set_line_offset(0); return offset(i) - offset(start); }
    // insert() also gives the start of a line the format of the line, which GTK does not do
    void insert(const int offset, const char* text) { buf->insert_with_tags_by_name(iter(offset), text, {}); }
    void insert_tagged(const int offset, const char* text, const char* name) { tag(name); buf->insert_with_tags_by_name(iter(offset), text, {name}); }
    void erase(const int a, const int b) { buf->erase(iter(a), iter(b)); }
    void insert_object(const int offset) { buf->create_child_anchor(iter(offset)); }
    void apply(const char* name, const int a, const int b) { buf->apply_tag(tag(name), iter(a), iter(b)); }
    void remove(const char* name, const int a, const int b) { buf->remove_tag(tag(name), iter(a), iter(b)); }
    bool forward_toggle(CtTextIter& i, const char* name) { return i.forward_to_tag_toggle(name ? tag(name) : CtTextTagPtr{}); }
    bool backward_toggle(CtTextIter& i, const char* name) { return i.backward_to_tag_toggle(name ? tag(name) : CtTextTagPtr{}); }
    std::string names(const std::vector<CtTextTagPtr>& list) { std::set<std::string> s; for (auto& t : list) s.insert(t->property_name().raw()); std::string r; for (auto& n : s) r += "[" + n + "]"; return r; }
    std::string tags(const CtTextIter& i) { return names(i.get_tags()); }
    std::string toggled(const CtTextIter& i, const bool on) { return names(i.get_toggled_tags(on)); }
    bool has_object(const CtTextIter& i) { return static_cast<bool>(i.get_child_anchor()); }
    std::string content() {
        std::string out, last;
        for (CtTextIter i = buf->begin(); not i.is_end(); i.forward_char()) {
            const std::string t = tags(i);
            if (t != last) out += "{" + t + "}";
            last = t;
            if (has_object(i)) out += "<O>";
            else if ('\n' == i.get_char()) out += "\\n";
            else out += CtString(1u, i.get_char()).raw();
        }
        return out;
    }
};

TEST(TextBufferTest, SameAsGtk)
{
    std::stringstream ours;
    dump_iterators<MorelloEngine>(ours);
    for (const uint32_t seed : {1u, 2u, 3u}) dump_edits<MorelloEngine>(ours, seed, 400);
    std::ifstream gtk{fs::path{UT::unitTestsDataDir}.parent_path().string() + "/reference/text_engine_gtk.txt"};
    ASSERT_TRUE(gtk.good());
    std::string expected, got;
    int differences{0}, line{0};
    while (std::getline(gtk, expected)) {
        ++line;
        ASSERT_TRUE(std::getline(ours, got));
        if (expected != got and ++differences <= 12) ADD_FAILURE() << "line " << line << "\n  GTK     " << expected << "\n  Morello " << got;
    }
    EXPECT_FALSE(std::getline(ours, got));
    EXPECT_EQ(0, differences);
    EXPECT_GT(line, 1300);
}

static std::vector<CtNodeContent> contents_of_test_documents()
{
    std::vector<CtNodeContent> contents;
    for (const char* name : {"test_document.ctd", "test_rich_table.ctdx"}) {
        CtXmlParser parser;
        parser.parse_memory(CtString{fs::file_get_contents(UT::unitTestsDataDir + std::string{"/"} + name)});
        std::function<void(CtXmlElement*)> f_node = [&](CtXmlElement* pElement) {
            for (CtXmlNode* pChild : pElement->get_children("node")) {
                CtXmlElement* pNode = static_cast<CtXmlElement*>(pChild);
                CtXmlDocument doc;
                CtXmlElement* pCopy = doc.create_root_node_by_import(pNode);
                for (CtXmlNode* pNested : pCopy->get_children("node")) pCopy->remove_node(pNested);
                contents.push_back(CtNodeContent::fromXml(doc.write_to_string()));
                f_node(pNode);
            }
        };
        f_node(parser.get_document()->get_root_node());
    }
    return contents;
}

TEST(TextBufferTest, RoundTripOfTheTestDocuments)
{
    const std::vector<CtNodeContent> contents = contents_of_test_documents();
    EXPECT_GE(contents.size(), 11u);
    size_t objects{0}, cells{0};
    for (const CtNodeContent& content : contents) {
        const CtTextBufferPtr buffer = CtTextBuffer::create();
        buildBufferFromContent(content, buffer);
        EXPECT_EQ(static_cast<int>(content.length()), buffer->get_char_count());
        EXPECT_EQ(content.toXml(), buildContentFromBuffer(buffer).toXml());
        for (const CtContentElement& elem : content.getElements()) {
            if (not elem.isWidget()) continue;
            ++objects;
            for (const auto& row : elem.widget.richTableData) {
                for (const CtCellContent& cell : row) {
                    ++cells;
                    const CtTextBufferPtr cellBuffer = CtTextBuffer::create();
                    buildBufferFromCell(cell, cellBuffer);
                    EXPECT_EQ(cell.toXml(), buildCellFromBuffer(cellBuffer).toXml());
                }
            }
        }
    }
    EXPECT_GE(objects, 8u);
    EXPECT_GT(cells, 0u);
}

// What the edit sessions do: the signals before each change are enough to keep a copy of the page
TEST(TextBufferTest, SignalsKeepTheModelInStep)
{
    const CtTextBufferPtr buffer = CtTextBuffer::create();
    CtNodeContent model;
    buffer->signal_insert().connect([&](const CtTextIter& pos, const CtString& text, int) {
        CtTextIter prev = pos;
        std::map<std::string, std::string> attributes;
        if (prev.backward_char()) {
            const auto before = prev.get_attributes();
            for (const auto& [key, value] : pos.get_attributes()) {
                const auto it = before.find(key);
                if (it != before.end() and it->second == value) attributes[key] = value;
            }
        }
        model.insertText(pos.get_offset(), text, attributes);
    }, false);
    buffer->signal_erase().connect([&](const CtTextIter& start, const CtTextIter& end) { model.deleteRange(start.get_offset(), end.get_offset() - start.get_offset()); }, false);
    buffer->signal_apply_tag().connect([&](const CtTextTagPtr& pTag, const CtTextIter& start, const CtTextIter& end) {
        const std::string name = pTag->property_name().raw();
        model.applyFormat(start.get_offset(), end.get_offset() - start.get_offset(), name.substr(0, name.find('_')), name.substr(name.find('_') + 1));
    });
    uint32_t state{7};
    auto rnd = [&state](const int limit) { state = state * 1664525u + 1013904223u; return static_cast<int>((state >> 8) % static_cast<uint32_t>(limit)); };
    const char* pieces[] = {"a", "word ", "\n", "\xF0\x9F\x98\x80", "x\r\ny", "\xE2\x80\xA9", "\xC3\xA9"};
    for (int i = 0; i < 3000; ++i) {
        const int a = rnd(buffer->get_char_count() + 1);
        const int b = a + rnd(10);
        switch (rnd(6)) {
            case 0: case 1: case 2: buffer->insert(buffer->get_iter_at_offset(a), pieces[rnd(7)]); break;
            case 3: case 4: if (buffer->get_char_count() > 80) buffer->erase(buffer->get_iter_at_offset(a), buffer->get_iter_at_offset(b)); break;
            case 5: buffer->apply_tag_by_name(buffer->get_tag_table()->name_exist_or_create("weight", "heavy"), buffer->get_iter_at_offset(a), buffer->get_iter_at_offset(b)); break;
        }
        const CtTextBufferPtr copy = CtTextBuffer::create(); // the model may keep neighbour texts with the same format apart
        buildBufferFromContent(model, copy);
        ASSERT_EQ(buildContentFromBuffer(copy).toXml(), buildContentFromBuffer(buffer).toXml()) << i;
    }
    EXPECT_GT(buffer->get_char_count(), 20);
}

TEST(TextBufferTest, MarksAndSelection)
{
    const CtTextBufferPtr buffer = CtTextBuffer::create();
    buffer->set_text("one two");
    buffer->select_range(buffer->get_iter_at_offset(3), buffer->get_iter_at_offset(0));
    const CtTextMarkPtr left = buffer->create_mark(buffer->get_iter_at_offset(3), true);
    const CtTextMarkPtr right = buffer->create_mark(buffer->get_iter_at_offset(3), false);
    buffer->insert(buffer->get_iter_at_offset(3), "XY");
    EXPECT_EQ(3, left->get_iter().get_offset());
    EXPECT_EQ(5, right->get_iter().get_offset());
    CtTextIter start, end;
    ASSERT_TRUE(buffer->get_selection_bounds(start, end));
    EXPECT_EQ(0, start.get_offset());
    EXPECT_EQ(5, end.get_offset());
    EXPECT_EQ("oneXY", CtTextIterUtil::get_selected_text(buffer).raw());
    buffer->erase_selection();
    EXPECT_FALSE(buffer->get_has_selection());
    EXPECT_EQ(" two", buffer->get_text().raw());
    EXPECT_EQ(0, buffer->property_cursor_position());
}

TEST(TextBufferTest, LineFormats)
{
    const CtTextBufferPtr buffer = CtTextBuffer::create();
    buffer->set_text("title\nfolded 1\nfolded 2\nnext");
    const auto tag = [&](const char* property, const char* value) { return buffer->get_tag_table()->name_exist_or_create(property, value); };
    buffer->apply_tag_by_name(tag("justification", "center"), buffer->get_iter_at_offset(0), buffer->get_iter_at_offset(3));
    buffer->apply_tag_by_name(tag("indent", "2"), buffer->get_iter_at_line(1), buffer->get_iter_at_offset(9));
    buffer->apply_tag_by_name(tag("invisible", "h1"), buffer->get_iter_at_line(1), buffer->get_iter_at_line(3));
    const auto block = [&](const int n) { return buffer->document()->findBlockByNumber(n); };
    EXPECT_EQ(Qt::AlignHCenter, block(0).blockFormat().alignment() & Qt::AlignHorizontal_Mask);
    EXPECT_EQ(100, block(1).blockFormat().leftMargin());
    EXPECT_EQ(0, block(2).blockFormat().leftMargin());
    // Text that CherryTree folded under a heading is shown, and the file keeps its format
    for (int i = 0; i < 4; ++i) EXPECT_TRUE(block(i).isVisible());
    EXPECT_NE(std::string::npos, buildContentFromBuffer(buffer).toXml().find("invisible"));
}

TEST(TextBufferTest, LookOfTheTags)
{
    const auto pTable = CtTextTagTable::create(CtConfig::GetCtConfig());
    QFont font{"Sans"};
    font.setPointSizeF(10);
    pTable->set_base_font(font);
    const auto format = [&](std::map<std::string, std::string> attributes) { return pTable->set_format(pTable->set_of(attributes)); };
    EXPECT_EQ(QFont::Bold, format({{"weight", "heavy"}}).fontWeight());
    const CtScalableTag& h1 = CtConfig::GetCtConfig()->scalableH1;
    EXPECT_NEAR(10 * h1.scale, format({{"scale", "h1"}}).fontPointSize(), 0.01);
    // the colour that the user chose is seen in a link and in monospace text
    EXPECT_EQ(QColor("#ff0000"), format({{"link", "webs http://a"}, {"foreground", "#ff0000"}, {"family", "monospace"}}).foreground().color());
    EXPECT_EQ(QColor("#ffff00"), format({{"background", "#ffffffff0000"}}).background().color());
    // a link has a line, and may be without it
    EXPECT_TRUE(format({{"link", "node 1"}}).fontUnderline());
    EXPECT_FALSE(format({{"link", "node 1"}, {"underline", "none"}}).fontUnderline());
    EXPECT_EQ(format({{"link", "node 1"}}).foreground(), format({{"link", "node 1"}, {"underline", "none"}}).foreground());
    // zoom
    const CtTextBufferPtr buffer = CtTextBuffer::create(pTable);
    buffer->insert_with_attributes(buffer->begin(), "big", {{"scale", "h1"}});
    font.setPointSizeF(20);
    pTable->set_base_font(font);
    buffer->update_formats();
    QTextCursor cursor{buffer->document()};
    cursor.setPosition(1);
    EXPECT_NEAR(20 * h1.scale, cursor.charFormat().fontPointSize(), 0.01);
    EXPECT_EQ("h1", buffer->begin().get_attributes().at("scale"));
}

TEST(TextBufferTest, Words)
{
    const CtTextBufferPtr buffer = CtTextBuffer::create();
    buffer->set_text("one two\n\nthree, caf\xC3\xA9");
    CtTextIter iter = buffer->end();
    std::vector<int> starts;
    while (iter.backward_word_start()) starts.push_back(iter.get_offset());
    EXPECT_EQ((std::vector<int>{16, 9, 4, 0}), starts);
    EXPECT_TRUE(iter.forward_word_end());
    EXPECT_EQ(3, iter.get_offset());
}

TEST(TextBufferTest, BigPage)
{
    std::string text;
    for (int i = 0; i < 20000; ++i) text += "This is a line of a long page, with some words in it\n";
    CtNodeContent content;
    content.insertText(0, text, {});
    for (int i = 0; i < 500; ++i) content.applyFormat(i * 1000, 20, "weight", "heavy");
    const auto start = std::chrono::steady_clock::now();
    const CtTextBufferPtr buffer = CtTextBuffer::create();
    buildBufferFromContent(content, buffer);
    const CtNodeContent back = buildContentFromBuffer(buffer);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    EXPECT_EQ(content.getElements().size(), back.getElements().size());
    EXPECT_EQ(content.length(), back.length());
    RecordProperty("milliseconds", static_cast<int>(ms));
    EXPECT_LT(ms, 5000);
}

// Undo changes only what is different. The result is the one of building the whole page
TEST(TextBufferTest, UpdateOnlyWhatIsDifferent)
{
    const std::map<std::string, std::string> bold{{"weight", "heavy"}}, red{{"foreground", "#ff0000"}}, both{{"foreground", "#ff0000"}, {"weight", "heavy"}}, right{{"justification", "right"}};
    const auto f_anchor = [](const char* name) { return CtWidgetDesc{CtAnchWidgType::ImageAnchor, {{"anchor", name}, {"justification", "left"}}}; };
    std::vector<CtNodeContent> pages(1);
    const auto f_page = [&pages](const std::vector<std::pair<const char*, std::map<std::string, std::string>>>& texts, const CtWidgetDesc& object, const size_t place) {
        CtNodeContent page;
        for (size_t i = 0; i < texts.size(); ++i) {
            if (place == i) page.append(object);
            page.append(CtString{texts[i].first}, texts[i].second);
        }
        pages.push_back(page);
    };
    const std::map<std::string, std::string> none;
    f_page({{"one two\nthree\n", none}}, f_anchor("a"), 9);
    f_page({{"one two\nthree\n", none}}, f_anchor("a"), 0);
    f_page({{"one ", none}, {"two", bold}, {"\nthree\n", none}}, f_anchor("a"), 2);
    f_page({{"one ", bold}, {"plain", none}, {"two\nthree\n", bold}}, f_anchor("a"), 9); // no format between two bold ones
    f_page({{"one ", bold}, {"two\n", both}, {"three\n", bold}}, f_anchor("b"), 1);
    f_page({{"one ", bold}, {"two\n", both}, {"three\n", bold}}, f_anchor("c"), 1);
    f_page({{"\xF0\x9F\x98\x80\xF0\x9F\x98\x81", red}}, f_anchor("a"), 9);
    f_page({{"\xF0\x9F\x98\x81\xF0\x9F\x98\x81", red}}, f_anchor("a"), 9); // the first half of the emoji is the same
    f_page({{"\xF0\x9F\x98\x81\xF0\x9F\x98\x80", red}, {"\n\n", right}, {"end", none}}, f_anchor("a"), 2);
    f_page({{"aaaa", none}}, f_anchor("a"), 9);
    f_page({{"aa", none}}, f_anchor("a"), 9);
    for (const CtNodeContent& from : pages) {
        for (const CtNodeContent& to : pages) {
            const CtTextBufferPtr pBuffer = CtTextBuffer::create(), pWhole = CtTextBuffer::create();
            buildBufferFromContent(from, pBuffer);
            buildBufferFromContent(to, pWhole);
            updateBufferFromContent(buildContentFromBuffer(pBuffer), to, pBuffer);
            EXPECT_EQ(buildContentFromBuffer(pWhole), buildContentFromBuffer(pBuffer)) << from.toXml() << " -> " << to.toXml();
        }
    }

    // the objects that are the same stay
    const CtTextBufferPtr pBuffer = CtTextBuffer::create();
    buildBufferFromContent(pages[3], pBuffer);
    const std::vector<CtChildAnchorPtr> before = pBuffer->get_child_anchors();
    ASSERT_EQ(1u, before.size());
    CtNodeContent changed = pages[3];
    changed.insertText(0, "new ", bold);
    updateBufferFromContent(buildContentFromBuffer(pBuffer), changed, pBuffer);
    EXPECT_EQ(before, pBuffer->get_child_anchors());
    changed.insertText(static_cast<int>(changed.length()), "end", {});
    updateBufferFromContent(buildContentFromBuffer(pBuffer), changed, pBuffer);
    EXPECT_EQ(before, pBuffer->get_child_anchors());
    changed.deleteRange(0, 4);
    updateBufferFromContent(buildContentFromBuffer(pBuffer), changed, pBuffer);
    EXPECT_EQ(before, pBuffer->get_child_anchors());
}

// A session that was cancelled or destroyed does not listen to the buffer any more
TEST(TextEditSession, CancelStopsTheCaptureOfTags)
{
    const CtTextBufferPtr pBuffer = CtTextBuffer::create();
    pBuffer->set_text("some text");
    const std::string tag = pBuffer->get_tag_table()->name_exist_or_create("weight", "heavy");
    const auto f_apply = [&]() { pBuffer->apply_tag_by_name(tag, pBuffer->begin(), pBuffer->end()); };
    auto pSession = std::make_unique<CtTextEditSession>(std::make_shared<CtDocumentModel>());

    pSession->startTagCapture(pBuffer);
    f_apply();
    EXPECT_EQ(1u, pSession->drainAndCoalesceTagChanges().size());

    for (const bool isActive : {true, false}) {
        if (isActive) pSession->begin(1, pBuffer);
        pSession->startTagCapture(pBuffer);
        f_apply();
        pSession->cancel();
        f_apply();
        EXPECT_TRUE(pSession->drainAndCoalesceTagChanges().empty()) << isActive;
    }

    pSession->startTagCapture(pBuffer);
    pSession.reset();
    f_apply(); // must not reach the session
}
