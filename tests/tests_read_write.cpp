/*
 * tests_read_write.cpp
 *
 * Copyright 2009-2026 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2026 Evgenii Gurianov <https://github.com/txe>
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 * Changed for CherryTree DocModel and Morello in 2026
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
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

#include "tests_gui_common.h"
#include "ct_storage_control.h"
#include "ct_storage_sqlite.h"
#include "ct_protected_area.h"
#include "ct_timeline_panel.h"
#include <QTemporaryDir>
#include <algorithm>
#include <fstream>
#include <list>

namespace {

const char EMBEDDED_PNG[]{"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"};

// Different versions of libpng can write other bytes for the same picture
bool pngs_have_same_pixels(const std::string& left_raw_png, const std::string& right_raw_png)
{
    const QImage left = QImage::fromData(QByteArray::fromStdString(left_raw_png)).convertToFormat(QImage::Format_ARGB32);
    const QImage right = QImage::fromData(QByteArray::fromStdString(right_raw_png)).convertToFormat(QImage::Format_ARGB32);
    return not left.isNull() and left == right;
}

struct ExpectedTag {
    CtString text_slot;
    CtCurrAttributesMap attr_map;
    bool found{false};
};

// A link of the page goes to the node that has this number in the file
const int64_t NODE_E_LINKED_ID{5};

void process_rich_text_buffer(CtMainWin* pWin, std::list<ExpectedTag>& expectedTags, CtTextBufferPtr pTextBuffer)
{
    CtTextIterUtil::SerializeFunc test_slot = [&expectedTags](CtTextIter& start_iter,
                                                              CtTextIter& end_iter,
                                                              CtCurrAttributesMap& curr_attributes,
                                                              CtListInfo*/*pCurrListInfo*/)
    {
        const CtString slot_text = start_iter.get_buffer()->get_text(start_iter, end_iter);
        for (auto& expTag : expectedTags) {
            if (slot_text.find(expTag.text_slot) != std::string::npos) {
                expTag.found = true;
                for (const auto& currPair : curr_attributes) {
                    if (expTag.attr_map.count(currPair.first) != 0) {
                        // we defined it
                        ASSERT_STREQ(expTag.attr_map[currPair.first].c_str(), currPair.second.c_str());
                    }
                    else {
                        // we haven't defined, expect empty!
                        ASSERT_STREQ("", currPair.second.c_str());
                    }
                }
                break;
            }
        }
    };
    CtTextIterUtil::generic_process_slot(pWin->get_ct_config(), 0, -1, pTextBuffer, test_slot);
}

void assert_node_text(CtTreeIter& ctTreeIter, const CtString& expectedText)
{
    const CtTextBufferPtr pTextBuffer = ctTreeIter.get_node_text_buffer();
    ASSERT_TRUE(static_cast<bool>(pTextBuffer));
    ASSERT_STREQ(expectedText.c_str(), pTextBuffer->get_text().c_str());
}

void assert_tree_data(CtMainWin* pWin, const bool after_mods)
{
    CtSummaryInfo summaryInfo{};
    pWin->get_tree_store().populate_summary_info(summaryInfo);
    EXPECT_EQ(after_mods ? 9u : 10u, summaryInfo.nodes_num);
    EXPECT_EQ(3u, summaryInfo.images_num);
    EXPECT_EQ(2u, summaryInfo.embfile_num);
    EXPECT_EQ(6u, summaryInfo.tables_num);
    EXPECT_EQ(2u, summaryInfo.anchors_num);
    EXPECT_EQ(2u, summaryInfo.latexes_num);
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("йцукенгшщз");
        ASSERT_TRUE(ctTreeIter);
        ASSERT_STREQ("0", ctTreeIter.get_path().c_str());
        ASSERT_FALSE(ctTreeIter.get_node_is_bold());
        ASSERT_FALSE(ctTreeIter.get_node_read_only());
        ASSERT_FALSE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_FALSE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("йцукенгшщз", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
        ASSERT_TRUE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        const CtString expectedText{
            "ciao plain" _NL
            "йцукенгшщз"
        };
        assert_node_text(ctTreeIter, expectedText);
    }
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("b");
        ASSERT_TRUE(ctTreeIter);
        // assert node properties
        ASSERT_STREQ("1", ctTreeIter.get_path().c_str());
        ASSERT_FALSE(ctTreeIter.get_node_is_bold());
        ASSERT_FALSE(ctTreeIter.get_node_read_only());
        ASSERT_FALSE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_FALSE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
        ASSERT_TRUE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        // assert text
        const CtString expectedText{
            "BOLDWORDBOLDWORDBOLDWORD"
            "ciao rich" _NL
            "fore" _NL
            "back" _NL
            "bold" _NL
            "italic" _NL
            "under" _NL
            "strike" _NL
            "h1" _NL
            "h2" _NL
            "h3" _NL
            "h4" _NL
            "h5" _NL
            "h6" _NL
            "small" _NL
            "asuper" _NL
            "asub" _NL
            "mono" _NL
            "BOLDWORDBOLDWORDBOLDWORDBOLDWORD"
        };
        assert_node_text(ctTreeIter, expectedText);
        // assert rich text tags
        std::list<ExpectedTag> expectedTags = {
            ExpectedTag{
                .text_slot="ciao rich",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_FILL}}},
            ExpectedTag{
                .text_slot="fore",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_FOREGROUND, "#ffff00000000"}}},
            ExpectedTag{
                .text_slot="back",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_BACKGROUND, "#e6e6e6e6fafa"}}},
            ExpectedTag{
                .text_slot="bold",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY},
                                              {CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_CENTER}}},
            ExpectedTag{
                .text_slot="italic",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_STYLE, CtConst::TAG_PROP_VAL_ITALIC}}},
            ExpectedTag{
                .text_slot="under",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_UNDERLINE, CtConst::TAG_PROP_VAL_SINGLE},
                                              {CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_RIGHT}}},
            ExpectedTag{
                .text_slot="strike",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_STRIKETHROUGH, CtConst::TAG_PROP_VAL_TRUE}}},
            ExpectedTag{
                .text_slot="h1",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H1}}},
            ExpectedTag{
                .text_slot="h2",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H2}}},
            ExpectedTag{
                .text_slot="h3",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H3}}},
            ExpectedTag{
                .text_slot="h4",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H4}}},
            ExpectedTag{
                .text_slot="h5",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H5}}},
            ExpectedTag{
                .text_slot="h6",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H6}}},
            ExpectedTag{
                .text_slot="small",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SMALL}}},
            ExpectedTag{
                .text_slot="super",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUP},
                                              {CtConst::TAG_INDENT, "1"}}},
            ExpectedTag{
                .text_slot="sub",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_SUB},
                                              {CtConst::TAG_INDENT, "2"}}},
            ExpectedTag{
                .text_slot="mono",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE}}},
            ExpectedTag{
                .text_slot="BOLDWORDBOLDWORDBOLDWORDBOLDWORD",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_WEIGHT, CtConst::TAG_PROP_VAL_HEAVY}}},
        };
        process_rich_text_buffer(pWin, expectedTags, ctTreeIter.get_node_text_buffer());
        for (auto& expTag : expectedTags) {
            ASSERT_TRUE(expTag.found);
        }
    }
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("c");
        ASSERT_TRUE(ctTreeIter);
        ASSERT_STREQ("1:0", ctTreeIter.get_path().c_str());
        ASSERT_FALSE(ctTreeIter.get_node_is_bold());
        ASSERT_FALSE(ctTreeIter.get_node_read_only());
        ASSERT_FALSE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_FALSE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
        ASSERT_FALSE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        const CtString expectedText{
            "int main(int argc, char *argv[])" _NL
            "{" _NL
            "    return 0;" _NL
            "}" _NL
        };
        assert_node_text(ctTreeIter, expectedText);
    }
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("sh");
        ASSERT_TRUE(ctTreeIter);
        ASSERT_STREQ("1:1", ctTreeIter.get_path().c_str());
        ASSERT_FALSE(ctTreeIter.get_node_is_bold());
        ASSERT_FALSE(ctTreeIter.get_node_read_only());
        ASSERT_TRUE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_TRUE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
        ASSERT_FALSE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        const CtString expectedText{
            "echo \"ciao!\""
        };
        assert_node_text(ctTreeIter, expectedText);
    }
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("html");
        if (after_mods) {
            ASSERT_FALSE(ctTreeIter);
        }
        else {
            ASSERT_TRUE(ctTreeIter);
            ASSERT_STREQ("1:1:0", ctTreeIter.get_path().c_str());
            ASSERT_FALSE(ctTreeIter.get_node_is_bold());
            ASSERT_FALSE(ctTreeIter.get_node_read_only());
            ASSERT_TRUE(ctTreeIter.get_node_is_excluded_from_search());
            ASSERT_FALSE(ctTreeIter.get_node_children_are_excluded_from_search());
            ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
            ASSERT_STREQ("", ctTreeIter.get_node_tags().c_str());
            ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
            ASSERT_FALSE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
            const CtString expectedText{
                "<head>" _NL
                "<title>NO</title>" _NL
                "</head>"
            };
            assert_node_text(ctTreeIter, expectedText);
        }
    }
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("xml");
        ASSERT_TRUE(ctTreeIter);
        if (after_mods) ASSERT_STREQ("1:1:0", ctTreeIter.get_path().c_str());
        else ASSERT_STREQ("1:1:1", ctTreeIter.get_path().c_str());
        ASSERT_FALSE(ctTreeIter.get_node_is_bold());
        ASSERT_FALSE(ctTreeIter.get_node_read_only());
        ASSERT_FALSE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_TRUE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
        ASSERT_FALSE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        const CtString expectedText{
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        };
        assert_node_text(ctTreeIter, expectedText);
    }
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("py");
        ASSERT_TRUE(ctTreeIter);
        if (after_mods) ASSERT_STREQ("3:0", ctTreeIter.get_path().c_str());
        else ASSERT_STREQ("1:2", ctTreeIter.get_path().c_str());
        ASSERT_FALSE(ctTreeIter.get_node_is_bold());
        ASSERT_FALSE(ctTreeIter.get_node_read_only());
        ASSERT_FALSE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_FALSE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
        ASSERT_FALSE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        const CtString expectedText{
            "print(\"ciao!\")"
        };
        assert_node_text(ctTreeIter, expectedText);
    }
    int64_t node_d_id{0};
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("d");
        ASSERT_TRUE(ctTreeIter);
        node_d_id = ctTreeIter.get_node_id();
        ASSERT_TRUE(node_d_id > 0);
        ASSERT_STREQ("2", ctTreeIter.get_path().c_str());
        ASSERT_TRUE(ctTreeIter.get_node_is_bold());
        if (after_mods) {
            ASSERT_TRUE(ctTreeIter.get_node_is_italic());
            ASSERT_TRUE(ctTreeIter.get_node_is_underline());
            ASSERT_TRUE(ctTreeIter.get_node_is_strikethrough());
        }
        else {
            ASSERT_FALSE(ctTreeIter.get_node_is_italic());
            ASSERT_FALSE(ctTreeIter.get_node_is_underline());
            ASSERT_FALSE(ctTreeIter.get_node_is_strikethrough());
        }
        if (after_mods) ASSERT_FALSE(ctTreeIter.get_node_read_only());
        else ASSERT_TRUE(ctTreeIter.get_node_read_only());
        ASSERT_FALSE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_FALSE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(45, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("ciao", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("#ff0000", ctTreeIter.get_node_foreground().c_str());
        ASSERT_FALSE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        const CtString expectedText{
            "second rich" _NL
        };
        assert_node_text(ctTreeIter, expectedText);
    }
    {
        CtTreeIter ctTreeIter = pWin->get_tree_store().get_node_from_node_name("e");
        ASSERT_TRUE(ctTreeIter);
        // assert node properties
        const int64_t node_e_id = ctTreeIter.get_node_id();
        ASSERT_TRUE(node_e_id > 0);
        ASSERT_STREQ("3", ctTreeIter.get_path().c_str());
        ASSERT_FALSE(ctTreeIter.get_node_is_bold());
        ASSERT_FALSE(ctTreeIter.get_node_read_only());
        ASSERT_FALSE(ctTreeIter.get_node_is_excluded_from_search());
        ASSERT_FALSE(ctTreeIter.get_node_children_are_excluded_from_search());
        ASSERT_EQ(0, ctTreeIter.get_node_custom_icon_id());
        ASSERT_STREQ("", ctTreeIter.get_node_tags().c_str());
        ASSERT_STREQ("", ctTreeIter.get_node_foreground().c_str());
        ASSERT_FALSE(pWin->get_tree_store().is_node_bookmarked(ctTreeIter.get_node_id()));
        // assert text
        CtString expectedText{
            "anchored widgets:" _NL
            _NL
            "codebox:" _NL
            _NL
            _NL
            "anchor:" _NL
            _NL
            _NL
            "table:" _NL
            " " _NL
            _NL
            "image:" _NL
            _NL
            _NL
            "embedded file:" _NL
            _NL
            _NL
            "latex equation:" _NL
            _NL
            _NL
            "link to web ansa.it" _NL
            "link to node ‘d’" _NL
            "link to node ‘e’ + anchor" _NL
            "link to folder /etc" _NL
            "link to file /etc/fstab" _NL
        };
        if (after_mods) {
            expectedText += "after_mods";
        }
        assert_node_text(ctTreeIter, expectedText);
        // assert rich text tags
        std::list<ExpectedTag> expectedTags = {
            ExpectedTag{
                .text_slot="link to web ansa.it",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_LINK, "webs http://www.ansa.it"}}},
            ExpectedTag{
                .text_slot="link to node ‘d’",
                .attr_map=CtCurrAttributesMap{{
                    CtConst::TAG_LINK,
                    std::string{"node "} + std::to_string(node_d_id)
                }}},
            ExpectedTag{
                .text_slot="link to node ‘e’ + anchor",
                .attr_map=CtCurrAttributesMap{{
                    CtConst::TAG_LINK,
                    std::string{"node "} + std::to_string(NODE_E_LINKED_ID) + " йцукенгшщз"
                }}},
            ExpectedTag{
                .text_slot="link to folder /etc",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_LINK, "fold L2V0Yw=="}}},
            ExpectedTag{
                .text_slot="link to file /etc/fstab",
                .attr_map=CtCurrAttributesMap{{CtConst::TAG_LINK, "file L2V0Yy9mc3RhYg=="}}},
        };
        process_rich_text_buffer(pWin, expectedTags, ctTreeIter.get_node_text_buffer());
        for (auto& expTag : expectedTags) {
            ASSERT_TRUE(expTag.found);
        }
        // the objects: the code box and the old tables are rich tables now
        const std::vector<PlacedObject> objects = objects_of(ctTreeIter);
        ASSERT_EQ(7u, objects.size());
        const std::vector<std::pair<int, CtAnchWidgType>> expectedObjects{
            {28, CtAnchWidgType::TableRich}, {39, CtAnchWidgType::ImageAnchor}, {49, CtAnchWidgType::TableRich}, {51, CtAnchWidgType::TableRich},
            {61, CtAnchWidgType::ImagePng}, {79, CtAnchWidgType::ImageEmbFile}, {98, CtAnchWidgType::ImageLatex}};
        for (size_t i = 0; i < objects.size(); ++i) {
            EXPECT_EQ(expectedObjects[i].first, objects[i].offset);
            EXPECT_EQ(expectedObjects[i].second, objects[i].desc.type);
            EXPECT_EQ("left", objects[i].desc.getJustification());
        }
        const CtWidgetDesc& codeBox = objects[0].desc;
        ASSERT_EQ(1u, codeBox.richTableData.size());
        ASSERT_EQ(1u, codeBox.richTableData[0].size());
        EXPECT_EQ("def test_function:" _NL "    print \"hi there йцукенгшщз\"", codeBox.richTableData[0][0].getPlainText());
        EXPECT_EQ("йцукенгшщз", objects[1].desc.getAnchorName());
        for (const size_t t : {2u, 3u}) {
            const CtWidgetDesc& table = objects[t].desc;
            EXPECT_EQ(60, table.getColWidthDefault());
            EXPECT_EQ("105,75", table.getColWidthsStr());
            ASSERT_EQ(3u, table.richTableData.size());
            const std::vector<std::vector<CtString>> expectedCells{{"h1", "h2"}, {"йцукенгшщз", "2"}, {"3", "4"}};
            for (size_t r = 0; r < 3; ++r) {
                ASSERT_EQ(2u, table.richTableData[r].size());
                for (size_t c = 0; c < 2; ++c) EXPECT_EQ(expectedCells[r][c], table.richTableData[r][c].getPlainText());
            }
        }
        EXPECT_EQ("webs http://www.ansa.it", objects[4].desc.getLink());
        EXPECT_TRUE(pngs_have_same_pixels(CtBase64::decode(EMBEDDED_PNG), CtBase64::decode(objects[4].desc.getContent())));
        EXPECT_EQ("йцукенгшщз.txt", objects[5].desc.getFileName());
        EXPECT_EQ("0LnRhtGD0LrQtdC90LPRiNGJ0LcK", objects[5].desc.getContent());
        EXPECT_EQ(1565442560, objects[5].desc.getFileTime());
        EXPECT_EQ("\\documentclass{article}\n"
                  "\\pagestyle{empty}\n"
                  "\\begin{document}\n"
                  "$a^2+b^2=c^2$\n"
                  "\\end{document}", objects[6].desc.getContent());
    }
}

} // namespace

class ReadWrite : public GuiTest {};

TEST_F(ReadWrite, SqliteOpenSaveAsEditSave)
{
    CtMainWin* pWin = new_window();
    ASSERT_FALSE(pWin->get_tree_store().get_iter_first());
    ASSERT_TRUE(pWin->file_open(UT::testCtbDocPath, "", ""));
    // the pages are not visited before saving: all of them must be in the new file
    const fs::path tmp_filepath = pWin->get_ct_tmp()->getHiddenDirPath("UT") / "test_document.ctbx";
    ASSERT_TRUE(pWin->file_save_as(tmp_filepath));
    close_window(pWin);

    CtMainWin* pWin2 = open_document(tmp_filepath);
    assert_tree_data(pWin2, false/*after_mods*/);
    CtTreeStore& store = pWin2->get_tree_store();
    const auto& toWrite = pWin2->get_ct_storage()->get_storage_sync_pending()->nodes_to_write_dict;
    ASSERT_TRUE(toWrite.empty());
    {
        // edit node "e", buff
        CtTreeIter treeIter = store.get_node_from_node_name("e");
        const CtTextBufferPtr pTextBuffer = treeIter.get_node_text_buffer();
        pTextBuffer->insert(pTextBuffer->end(), "after_mods");
        pWin2->update_window_save_needed(CtSaveNeededUpdType::nbuf, false/*new_machine_state*/, &treeIter);
        const CtStorageNodeState& state = toWrite.at(treeIter.get_node_id());
        EXPECT_TRUE(state.buff);
        EXPECT_TRUE(state.is_update_of_existing);
        EXPECT_FALSE(state.prop);
        EXPECT_FALSE(state.hier);
    }
    {
        // edit node "d", prop
        CtTreeIter treeIter = store.get_node_from_node_name("d");
        treeIter.set_node_read_only(false);
        treeIter.set_node_is_italic(true);
        treeIter.set_node_is_underline(true);
        treeIter.set_node_is_strikethrough(true);
        pWin2->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &treeIter);
        const CtStorageNodeState& state = toWrite.at(treeIter.get_node_id());
        EXPECT_TRUE(state.prop);
        EXPECT_TRUE(state.is_update_of_existing);
        EXPECT_FALSE(state.buff);
        EXPECT_FALSE(state.hier);
    }
    {
        // move node "py" under "e"
        CtTreeIter treeIter = store.get_node_from_node_name("py");
        const int64_t nodeId = treeIter.get_node_id();
        store.move_node(treeIter, store.get_node_from_node_name("e"), -1);
        store.get_node_from_node_id(nodeId).pending_edit_db_node_hier();
        const CtStorageNodeState& state = toWrite.at(nodeId);
        EXPECT_TRUE(state.hier);
        EXPECT_TRUE(state.is_update_of_existing);
        EXPECT_FALSE(state.prop);
        EXPECT_FALSE(state.buff);
    }
    {
        // remove node "html"
        CtTreeIter treeIter = store.get_node_from_node_name("html");
        const int64_t nodeId = treeIter.get_node_id();
        pWin2->update_window_save_needed(CtSaveNeededUpdType::ndel, false/*new_machine_state*/, &treeIter);
        store.remove_node(treeIter);
        EXPECT_EQ(1u, pWin2->get_ct_storage()->get_storage_sync_pending()->nodes_to_rm_set.count(nodeId));
    }
    assert_tree_data(pWin2, true/*after_mods*/);
    ASSERT_TRUE(pWin2->file_save(false/*need_vacuum*/));
    close_window(pWin2);

    CtMainWin* pWin3 = open_document(tmp_filepath);
    assert_tree_data(pWin3, true/*after_mods*/);
    close_window(pWin3);
}

// The formats that cherrytree writes and this program does not open
// Whatever way such an object finds into a page, it does not stop the document from being saved
TEST_F(ReadWrite, CodeBoxInAPageIsSavedAsATable)
{
    CtMainWin* pWin = open_document(UT::testCtbDocPath);
    pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_name("e"));
    CtWidgetDesc box{CtAnchWidgType::CodeBox, {{"frame_width", "300"}, {"frame_height", "50"}, {"width_in_pixels", "1"}, {"_content", "echo"}}};
    box.contentData = "echo";
    CtNodeContent content;
    content.insertWidget(0, box);
    pWin->text_change(pWin->get_text_view(), CtMainWin::TextChange::Paste, "x", [&]() { (void)insertContent(pWin->curr_buffer(), 0, content); });
    const fs::path tmpDoc = pWin->get_ct_tmp()->getHiddenDirPath("UT_CODEBOX") / "box.ctbx";
    EXPECT_TRUE(pWin->file_save_as(tmpDoc));
    CtMainWin* pWin2 = open_document(tmpDoc);
    const std::vector<PlacedObject> objects = objects_of(pWin2->get_tree_store().get_node_from_node_name("e"));
    ASSERT_FALSE(objects.empty());
    EXPECT_EQ(CtAnchWidgType::TableRich, objects[0].desc.type);
    EXPECT_EQ("echo", objects[0].desc.richTableData.at(0).at(0).textSpans.at(0).text.raw());
    close_window(pWin2);
    close_window(pWin);
}

TEST_F(ReadWrite, OtherFormatsAreRefusedWithAnExplanation)
{
    for (const std::string& filepath : {UT::testCtdDocPath, UT::testCtxDocPath, UT::testCtzDocPath, UT::testRichTableDocPath, UT::unitTestsDataDir/*a folder*/}) {
        EXPECT_FALSE(CtStorageControl::why_not_supported(filepath).empty()) << filepath;
        CtMainWin* pWin = new_window();
        EXPECT_FALSE(pWin->file_open(filepath, "", "")) << filepath;
        close_window(pWin);
    }
    EXPECT_TRUE(CtStorageControl::why_not_supported(UT::testCtbDocPath).empty());
}

// ── Drawing canvas save/load round-trip integration test ────────────────────

class DrawingRoundTrip : public GuiTest {};

TEST_F(DrawingRoundTrip, SqliteSaveAndReload)
{
    // Phase 1: Open test CTB, add drawing canvases, save to temp file
    CtMainWin* pWin1 = new_window();
    ASSERT_TRUE(pWin1->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));

    // Use node "b" (not shared) — node "e" has a shared instance that
    // get_node_from_node_name finds first, whose canvases aren't persisted.
    CtTreeIter treeIter = pWin1->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(treeIter);
    const int64_t nodeId = treeIter.get_node_id();

    auto* bridge = pWin1->get_command_bridge();
    ASSERT_TRUE(bridge);
    ASSERT_TRUE(bridge->isActive());

    auto nodeModel = bridge->getDocumentModel()->getNodeById(nodeId);
    ASSERT_TRUE(nodeModel) << "Node 'b' (id=" << nodeId << ") not found in doc model";

    // Add a canvas with strokes directly to the doc model
    {
        auto& canvases = nodeModel->getDrawingCanvasesMut();
        CtDrawingCanvas canvas;
        canvas.x = 100.5;
        canvas.y = 200.5;
        canvas.width = 300.0;
        canvas.height = 250.0;
        canvas.cornerRadius = 12.0;
        CtDrawingStroke stroke1;
        stroke1.color = "#ff0000";
        stroke1.lineWidth = 3.0;
        stroke1.opacity = 1.0;
        stroke1.points = {{10.0, 20.0}, {30.0, 40.0}, {50.0, 25.0}};
        canvas.strokes.push_back(std::move(stroke1));
        CtDrawingStroke stroke2;
        stroke2.color = "#0000ff";
        stroke2.lineWidth = 5.0;
        stroke2.opacity = 0.75;
        stroke2.points = {{60.0, 70.0}, {80.0, 90.0}};
        canvas.strokes.push_back(std::move(stroke2));
        canvases.push_back(std::move(canvas));
    }

    // Sync to tree store and mark dirty (same as onNodeDrawingChanged does)
    treeIter.set_drawing_canvases(nodeModel->getDrawingCanvases());
    treeIter.pending_edit_db_node_buff();
    pWin1->update_window_save_needed(CtSaveNeededUpdType::None, false, &treeIter);

    // Save to a temp CTB file
    fs::path tmpDir = pWin1->get_ct_tmp()->getHiddenDirPath("UT_DRAW");
    fs::path tmpCtb = tmpDir / "drawing_test.ctbx";
    pWin1->file_save_as(tmpCtb);

    // Close
    close_window(pWin1);

    // Phase 2: Open the saved file and verify drawing canvases survived
    CtMainWin* pWin2 = new_window();
    ASSERT_FALSE(pWin2->get_tree_store().get_iter_first());
    ASSERT_TRUE(pWin2->file_open(tmpCtb, ""/*node*/, ""/*anchor*/));

    CtTreeIter treeIter2 = pWin2->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(treeIter2);

    // Check tree store column
    auto loadedFromTreeStore = treeIter2.get_drawing_canvases();
    ASSERT_EQ(1u, loadedFromTreeStore.size())
        << "Drawing canvases not found in tree store after reload";
    EXPECT_DOUBLE_EQ(100.5, loadedFromTreeStore[0].x);
    EXPECT_DOUBLE_EQ(200.5, loadedFromTreeStore[0].y);
    EXPECT_DOUBLE_EQ(300.0, loadedFromTreeStore[0].width);
    EXPECT_DOUBLE_EQ(250.0, loadedFromTreeStore[0].height);
    EXPECT_DOUBLE_EQ(12.0, loadedFromTreeStore[0].cornerRadius);
    ASSERT_EQ(2u, loadedFromTreeStore[0].strokes.size());
    EXPECT_EQ("#ff0000", loadedFromTreeStore[0].strokes[0].color);
    EXPECT_DOUBLE_EQ(3.0, loadedFromTreeStore[0].strokes[0].lineWidth);
    EXPECT_EQ(3u, loadedFromTreeStore[0].strokes[0].points.size());
    EXPECT_EQ("#0000ff", loadedFromTreeStore[0].strokes[1].color);
    EXPECT_DOUBLE_EQ(5.0, loadedFromTreeStore[0].strokes[1].lineWidth);
    EXPECT_DOUBLE_EQ(0.75, loadedFromTreeStore[0].strokes[1].opacity);
    EXPECT_EQ(2u, loadedFromTreeStore[0].strokes[1].points.size());

    // Check doc model
    auto* bridge2 = pWin2->get_command_bridge();
    ASSERT_TRUE(bridge2 && bridge2->isActive());
    auto nodeModel2 = bridge2->getDocumentModel()->getNodeById(treeIter2.get_node_id());
    ASSERT_TRUE(nodeModel2) << "Node not found in doc model after reload";
    const auto& docCanvases = nodeModel2->getDrawingCanvases();
    ASSERT_EQ(1u, docCanvases.size())
        << "Drawing canvases not found in doc model after reload";
    EXPECT_DOUBLE_EQ(100.5, docCanvases[0].x);
    EXPECT_EQ(2u, docCanvases[0].strokes.size());

    // Phase 3: Add another stroke via incremental save (file_save, not file_save_as)
    {
        auto& canvases = nodeModel2->getDrawingCanvasesMut();
        CtDrawingStroke stroke3;
        stroke3.color = "#00ff00";
        stroke3.lineWidth = 1.0;
        stroke3.opacity = 1.0;
        stroke3.points = {{5.0, 5.0}, {15.0, 15.0}};
        canvases[0].strokes.push_back(std::move(stroke3));
    }
    treeIter2.set_drawing_canvases(nodeModel2->getDrawingCanvases());
    treeIter2.pending_edit_db_node_buff();
    pWin2->update_window_save_needed(CtSaveNeededUpdType::None, false, &treeIter2);

    ASSERT_TRUE(pWin2->file_save(false/*need_vacuum*/));

    close_window(pWin2);

    // Phase 4: Reopen and verify all 3 strokes survived the incremental save
    CtMainWin* pWin3 = new_window();
    ASSERT_TRUE(pWin3->file_open(tmpCtb, ""/*node*/, ""/*anchor*/));

    CtTreeIter treeIter3 = pWin3->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(treeIter3);
    auto loadedAfterIncSave = treeIter3.get_drawing_canvases();
    ASSERT_EQ(1u, loadedAfterIncSave.size())
        << "Drawing canvases lost after incremental save";
    ASSERT_EQ(3u, loadedAfterIncSave[0].strokes.size())
        << "Expected 3 strokes after incremental save, got " << loadedAfterIncSave[0].strokes.size();
    EXPECT_EQ("#ff0000", loadedAfterIncSave[0].strokes[0].color);
    EXPECT_EQ("#0000ff", loadedAfterIncSave[0].strokes[1].color);
    EXPECT_EQ("#00ff00", loadedAfterIncSave[0].strokes[2].color);

    close_window(pWin3);
}

// ── Per-node line wrap save/load round-trip integration test ────────────────

class LineWrapRoundTrip : public GuiTest {};

TEST_F(LineWrapRoundTrip, SqliteSaveAndReload)
{
    // Phase 1: open test doc, enable line wrap on node "b", save to temp file
    CtMainWin* pWin1 = new_window();
    ASSERT_TRUE(pWin1->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));

    CtTreeIter treeIter = pWin1->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(treeIter);
    // default loaded from the test doc (which has no line_wrap attribute) is off
    EXPECT_FALSE(treeIter.get_node_line_wrap());

    treeIter.set_node_line_wrap(true);
    pWin1->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &treeIter);

    fs::path tmpDir = pWin1->get_ct_tmp()->getHiddenDirPath("UT_WRAP");
    fs::path tmpDoc = tmpDir / "linewrap_test.ctbx";
    pWin1->file_save_as(tmpDoc);

    close_window(pWin1);

    // Phase 2: reopen and verify line wrap survived in both tree store and doc model
    CtMainWin* pWin2 = new_window();
    ASSERT_TRUE(pWin2->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));

    CtTreeIter treeIter2 = pWin2->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(treeIter2);
    EXPECT_TRUE(treeIter2.get_node_line_wrap());

    auto* bridge2 = pWin2->get_command_bridge();
    ASSERT_TRUE(bridge2 && bridge2->isActive());
    auto nodeModel2 = bridge2->getDocumentModel()->getNodeById(treeIter2.get_node_id());
    ASSERT_TRUE(nodeModel2);
    EXPECT_TRUE(nodeModel2->isLineWrap());

    // a different node keeps the default (not wrapping)
    CtTreeIter treeIterD = pWin2->get_tree_store().get_node_from_node_name("d");
    ASSERT_TRUE(treeIterD);
    EXPECT_FALSE(treeIterD.get_node_line_wrap());

    close_window(pWin2);
}

// The "Hide from AI agents" flags of a node survive save and reload
class AgentPropsRoundTrip : public GuiTest {};

TEST_F(AgentPropsRoundTrip, SqliteSaveAndReload)
{
    // Phase 1: the test doc has no flags
    CtMainWin* pWin1 = new_window();
    ASSERT_TRUE(pWin1->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    CtTreeStore& store1 = pWin1->get_tree_store();
    CtTreeIter iterB = store1.get_node_from_node_name("b");
    CtTreeIter iterD = store1.get_node_from_node_name("d");
    CtTreeIter iterE = store1.get_node_from_node_name("e");
    ASSERT_TRUE(iterB and iterD and iterE);
    EXPECT_FALSE(iterB.get_node_is_hidden_from_agent());

    iterB.set_node_is_hidden_from_agent(true);
    iterD.set_node_children_are_hidden_from_agent(true);
    pWin1->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &iterB);
    pWin1->update_window_save_needed(CtSaveNeededUpdType::npro, false/*new_machine_state*/, &iterD);
    pWin1->update_window_save_needed(CtSaveNeededUpdType::nbuf, false/*new_machine_state*/, &iterE);

    fs::path tmpDir = pWin1->get_ct_tmp()->getHiddenDirPath("UT_AGENT");
    fs::path tmpDoc = tmpDir / "agentprops_test.ctbx";
    pWin1->file_save_as(tmpDoc);
    close_window(pWin1);

    // Phase 2: reopen
    CtMainWin* pWin2 = new_window();
    ASSERT_TRUE(pWin2->file_open(tmpDoc, ""/*node*/, ""/*anchor*/));
    CtTreeStore& store2 = pWin2->get_tree_store();
    CtTreeIter iterB2 = store2.get_node_from_node_name("b");
    CtTreeIter iterD2 = store2.get_node_from_node_name("d");
    CtTreeIter iterE2 = store2.get_node_from_node_name("e");
    ASSERT_TRUE(iterB2 and iterD2 and iterE2);
    EXPECT_TRUE(iterB2.get_node_is_hidden_from_agent());
    EXPECT_FALSE(iterB2.get_node_children_are_hidden_from_agent());
    EXPECT_FALSE(iterD2.get_node_is_hidden_from_agent());
    EXPECT_TRUE(iterD2.get_node_children_are_hidden_from_agent());
    auto* bridge2 = pWin2->get_command_bridge();
    ASSERT_TRUE(bridge2 and bridge2->isActive());
    EXPECT_TRUE(bridge2->getDocumentModel()->getNodeById(iterB2.get_node_id())->isHiddenFromAgent());

    close_window(pWin2);
}

// The startup OCR walk visits only the nodes the storage lists as having PNG images
// without OCR data; a storage that cannot tell gives no list and every node is visited
class OcrMissingNodes : public GuiTest {};

TEST_F(OcrMissingNodes, SqliteListsNodesWithUnscannedImages)
{
    auto f_missing = [](CtMainWin* pWin) {
        return pWin->get_ct_storage()->get_storage_entity()->get_nodes_with_images_missing_ocr();
    };
    auto f_sorted = [](std::vector<int64_t> ids) { std::sort(ids.begin(), ids.end()); return ids; };

    // test document written before the OCR columns existed
    CtMainWin* pWin1 = new_window();
    ASSERT_TRUE(pWin1->file_open(UT::testCtbDocPath, ""/*node*/, ""/*anchor*/));
    EXPECT_FALSE(f_missing(pWin1).has_value()) << "without the OCR columns every node must be visited";
    fs::path tmpDir = pWin1->get_ct_tmp()->getHiddenDirPath("UT_OCR_MISSING");
    fs::path tmpCtb = tmpDir / "ocr_missing.ctbx";
    pWin1->file_save_as(tmpCtb);
    close_window(pWin1);

    // saved with the current schema, no image scanned yet: nodes "b" (2) and the two "e" (5 and 10)
    CtMainWin* pWin2 = new_window();
    ASSERT_TRUE(pWin2->file_open(tmpCtb, ""/*node*/, ""/*anchor*/));
    auto missing = f_missing(pWin2);
    ASSERT_TRUE(missing.has_value());
    EXPECT_EQ(f_sorted(*missing), (std::vector<int64_t>{2, 5, 10}));

    // scan the images of node 5 and save
    CtTreeIter nodeIter = pWin2->get_tree_store().get_node_from_node_id(5);
    ASSERT_TRUE(nodeIter);
    int scanned{0};
    for (const CtChildAnchorPtr& pAnchor : nodeIter.get_node_text_buffer()->get_child_anchors()) {
        if (CtAnchWidgType::ImagePng != pAnchor->desc.type) continue;
        pAnchor->desc.setProperty("ocr_boxes", "10,10;0,8,1,1,9,1,9,9,1,9");
        pAnchor->desc.setProperty("ocr_text", "Счёт 日本 😀");
        ++scanned;
    }
    ASSERT_GT(scanned, 0);
    pWin2->update_window_save_needed(CtSaveNeededUpdType::nbuf, false/*new_machine_state*/, &nodeIter);
    pWin2->get_ct_actions()->file_save();
    close_window(pWin2);

    CtMainWin* pWin3 = new_window();
    ASSERT_TRUE(pWin3->file_open(tmpCtb, ""/*node*/, ""/*anchor*/));
    missing = f_missing(pWin3);
    ASSERT_TRUE(missing.has_value());
    EXPECT_EQ(f_sorted(*missing), (std::vector<int64_t>{2, 10}));
    int kept{0};
    for (const PlacedObject& object : objects_of(pWin3->get_tree_store().get_node_from_node_id(5))) {
        if (CtAnchWidgType::ImagePng != object.desc.type) continue;
        EXPECT_EQ("10,10;0,8,1,1,9,1,9,9,1,9", std::string{object.desc.getProperty("ocr_boxes")});
        EXPECT_EQ("Счёт 日本 😀", std::string{object.desc.getProperty("ocr_text")});
        ++kept;
    }
    EXPECT_EQ(scanned, kept);
    close_window(pWin3);
}

// What Morello does by itself goes into the file without a question, and without the changes of the user
class BackgroundSaves : public GuiTest
{
protected:
    static constexpr const char* BOXES{"10,10;0,8,1,1,9,1,9,9,1,9"};

    CtMainWin* open(const fs::path& path)
    {
        CtMainWin* const pWin = new_window();
        EXPECT_TRUE(pWin->file_open(path, ""/*node*/, ""/*anchor*/));
        return pWin;
    }
    fs::path saved_copy()
    {
        CtMainWin* const pWin = open(UT::testCtbDocPath);
        const fs::path path = fs::path{_dir.path().toStdString()} / "background.ctbx";
        EXPECT_TRUE(pWin->file_save_as(path));
        close_window(pWin);
        return path;
    }
    // As the scan does: the picture gets it, and then the file
    static void set_ocr(CtMainWin* pWin, const int64_t nodeId, const std::string& text)
    {
        for (const CtChildAnchorPtr& pAnchor : pWin->get_tree_store().get_node_from_node_id(nodeId).get_node_text_buffer()->get_child_anchors()) {
            const CtWidgetDesc desc = pAnchor->widget_desc(0);
            if (CtAnchWidgType::ImagePng != desc.type) continue;
            pAnchor->desc.setProperty("ocr_text", text);
            pAnchor->desc.setProperty("ocr_boxes", BOXES);
            pWin->get_ct_storage()->write_ocr(nodeId, desc.getContent(), text, BOXES, false/*in_table*/);
        }
    }
    static std::string get_ocr(CtMainWin* pWin, const int64_t nodeId)
    {
        for (const PlacedObject& object : objects_of(pWin->get_tree_store().get_node_from_node_id(nodeId))) {
            if (CtAnchWidgType::ImagePng == object.desc.type) return object.desc.getProperty("ocr_text");
        }
        return "no picture";
    }

    QTemporaryDir _dir;
};

TEST_F(BackgroundSaves, OcrWithoutTheChangesOfTheUser)
{
    const fs::path path = saved_copy();
    CtMainWin* pWin = open(path);
    const CtString before = pWin->get_tree_store().get_node_from_node_id(5).get_node_text_buffer()->get_text();
    set_ocr(pWin, 5, "Счёт 😀");
    EXPECT_FALSE(pWin->get_file_save_needed());
    EXPECT_FALSE(pWin->get_ct_storage()->is_changed_outside()) << "it would be opened again";
    // the user has changes in the same page
    pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_id(5));
    pWin->curr_buffer()->insert(pWin->curr_buffer()->end(), "not saved");
    EXPECT_TRUE(pWin->get_ct_storage()->has_real_changes());
    set_ocr(pWin, 5, "Счёт 日本");
    EXPECT_TRUE(pWin->get_ct_storage()->has_real_changes());
    close_window(pWin); // without saving

    pWin = open(path);
    EXPECT_EQ("Счёт 日本", get_ocr(pWin, 5));
    EXPECT_EQ(before, pWin->get_tree_store().get_node_from_node_id(5).get_node_text_buffer()->get_text());
    close_window(pWin);
}

TEST_F(BackgroundSaves, OcrInAProtectedArea)
{
    const fs::path path = saved_copy();
    CtMainWin* pWin = open(path);
    CtString error;
    CtTreeIter rootIter = pWin->get_tree_store().get_node_from_node_id(5);
    ASSERT_TRUE(pWin->get_protected_areas().protect(rootIter, "swordfish", error)) << error.raw();
    ASSERT_TRUE(pWin->file_save(false/*need_vacuum*/));
    set_ocr(pWin, 5, "secret text");
    EXPECT_FALSE(pWin->get_file_save_needed());
    EXPECT_TRUE(pWin->file_save_ask_user()); // no question, which would wait for an answer
    close_window(pWin);

    std::ifstream file{path.string(), std::ios::binary};
    const std::string bytes{std::istreambuf_iterator<char>{file}, {}};
    EXPECT_EQ(std::string::npos, bytes.find("secret text")) << "it must only be in the encrypted part";
    pWin = open(path);
    ASSERT_TRUE(pWin->get_protected_areas().unlock(5, "swordfish", error)) << error.raw();
    EXPECT_EQ("secret text", get_ocr(pWin, 5));
    close_window(pWin);
}

// A file of an older version gets no new columns until the user saves
TEST_F(BackgroundSaves, OlderFileStaysAsItIs)
{
    const fs::path path = fs::path{_dir.path().toStdString()} / "older.ctb";
    ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, path));
    const auto f_bytes = [&path]() {
        std::ifstream file{path.string(), std::ios::binary};
        return std::string{std::istreambuf_iterator<char>{file}, {}};
    };
    const std::string before = f_bytes();
    CtMainWin* const pWin = open(path);
    set_ocr(pWin, 5, "text");
    EXPECT_FALSE(pWin->get_file_save_needed());
    EXPECT_TRUE(pWin->file_save_ask_user());
    close_window(pWin);
    EXPECT_TRUE(before == f_bytes());
}

TEST_F(BackgroundSaves, VisitsInTheTimeline)
{
    const fs::path path = saved_copy();
    const auto f_visits = [](CtMainWin* pWin, const int64_t nodeId) {
        const auto entries = pWin->get_timeline_panel()->get_all_entries();
        return std::count_if(entries.begin(), entries.end(), [nodeId](const CtTimelineEntry& entry) { return entry.nodeId == nodeId and "VIS" == entry.actionType; });
    };
    CtMainWin* pWin = open(path);
    const auto before = f_visits(pWin, 2);
    // 3 first: the timeline of the test document may end with 2, and then a visit to 2 adds nothing
    for (const int64_t nodeId : {3, 2, 1}) pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_id(nodeId));
    const auto visits = f_visits(pWin, 2);
    EXPECT_GT(visits, before);
    EXPECT_TRUE(pWin->file_save_ask_user());
    close_window(pWin);

    pWin = open(path);
    EXPECT_EQ(visits, f_visits(pWin, 2));
    close_window(pWin);
}
