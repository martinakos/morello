/*
 * tests_reference.cpp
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

// The same editing steps in Morello and in cherrytree-docmodel, whose results are recorded,
// and a document that cherrytree-docmodel saved

#include "ct_protected_area.h"
#include "tests_gui_common.h"
#include "reference/program_scenario.h"
#include <QClipboard>
#include <QRegularExpression>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace {

class QtProgram
{
public:
    explicit QtProgram(CtMainWin* pWin) : _pWin{pWin} {}

    CtActions* actions() { return _pWin->get_ct_actions(); }
    void settle() { QApplication::processEvents(); }
    int count() { return _pWin->curr_buffer()->get_char_count(); }
    void select(const int a, const int b) {
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        pBuffer->select_range(pBuffer->get_iter_at_offset(b), pBuffer->get_iter_at_offset(a));
        (void)page(); // the undo remembers this place
    }
    void type(const char* text) { GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), CtString{text}); }
    void key(const ScenarioKey key) {
        GuiEventSimulator::simulate_key_press(&_pWin->get_text_view(), ScenarioKey::Enter == key ? Qt::Key_Return : ScenarioKey::Tab == key ? Qt::Key_Tab :
                                              ScenarioKey::Delete == key ? Qt::Key_Delete : Qt::Key_Backspace);
    }
    std::string selection() {
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        return std::to_string(pBuffer->get_iter_at_mark(pBuffer->get_insert()).get_offset()) + " " +
               std::to_string(pBuffer->get_iter_at_mark(pBuffer->get_selection_bound()).get_offset());
    }
    std::string page() {
        CtCommandBridge* const pBridge = _pWin->get_command_bridge();
        const auto nodeId = _pWin->curr_tree_iter().get_node_id();
        pBridge->endTextEditSession();
        const std::string page = pBridge->getDocumentModel()->getNodeById(nodeId)->getContent().toXml().raw();
        pBridge->beginTextEditSession(nodeId);
        return page;
    }
    void undo_all() { for (int i = 0; i < 600 and _pWin->get_command_bridge()->canUndo(); ++i) { actions()->requested_step_back(); settle(); } }
    void redo_all() { for (int i = 0; i < 600 and _pWin->get_command_bridge()->canRedo(); ++i) { actions()->requested_step_ahead(); settle(); } }

private:
    CtMainWin* const _pWin;
};

} // namespace

class ReferenceTest : public GuiTest, public ::testing::WithParamInterface<int> {};

TEST_P(ReferenceTest, SameAsDocmodel)
{
    CtMainWin* const pWin = open_shown(UT::testCtbDocPath);
    pWin->activateWindow();
    pWin->get_tree_view().set_cursor_safe(pWin->get_tree_store().get_node_from_node_name("b"));
    QApplication::clipboard()->clear();
    QtProgram program{pWin};
    program.settle();
    std::stringstream ours;
    run_program_scenario(ours, program, static_cast<uint32_t>(GetParam()), 200);
    close_window(pWin);
    if (const char* const folder = std::getenv("MORELLO_SCENARIO_FULL")) {
        std::ofstream{std::string{folder} + "/" + std::to_string(GetParam()) + ".txt"} << ours.str();
        GTEST_SKIP();
    }

    std::ifstream docmodel{fs::path{UT::unitTestsDataDir}.parent_path().string() + "/reference/program_gtk.txt"};
    ASSERT_TRUE(docmodel.good());
    std::string expected, got;
    const std::string title = "seed " + std::to_string(GetParam());
    while (expected != title) ASSERT_TRUE(std::getline(docmodel, expected));
    ASSERT_TRUE(std::getline(ours, got));
    int lines{0};
    while (std::getline(docmodel, expected) and 0 != expected.rfind("seed ", 0)) {
        ++lines;
        ASSERT_TRUE(std::getline(ours, got));
        // what comes after a difference is different too
        ASSERT_EQ(expected, got);
    }
    EXPECT_EQ(202, lines);
}
INSTANTIATE_TEST_SUITE_P(Steps, ReferenceTest, ::testing::Range(1, 7));

// A document with every kind of object and format, that cherrytree-docmodel saved
class ExchangeTest : public GuiTest
{
protected:
    // The pages, without the times. Unlocks the protected area
    static std::map<std::string, std::string> pages(CtMainWin* pWin)
    {
        std::map<std::string, std::string> ret;
        CtString error;
        const CtTreeIter root = pWin->get_tree_store().get_node_from_node_name("protected");
        EXPECT_TRUE(root and pWin->get_protected_areas().unlock(root.get_node_id(), "swordfish", error)) << error.raw();
        const std::function<void(CtTreeIter, const std::string&)> f_add = [&](CtTreeIter treeIter, const std::string& parent) {
            for (; treeIter; ++treeIter) {
                const std::string name = parent + "/" + treeIter.get_node_name().raw();
                QString xml = buildContentFromBuffer(treeIter.get_node_text_buffer()).toXml();
                xml.remove(QRegularExpression{" ts_(creation|lastsave)=\"[0-9]*\""});
                ret[name] = xml.toStdString() + " canvases " + std::to_string(treeIter.get_drawing_canvases().size());
                f_add(treeIter.first_child(), name);
            }
        };
        f_add(pWin->get_tree_store().get_iter_first(), "");
        return ret;
    }
};

TEST_F(ExchangeTest, DocumentSavedByDocmodel)
{
    CtMainWin* const pWin = new_window();
    const fs::path folder = pWin->get_ct_tmp()->getHiddenDirPath("UT_EXCHANGE");
    const fs::path document = folder / "document.ctbx", saved = folder / "saved.ctbx";
    ASSERT_TRUE(fs::copy_file(fs::path{UT::unitTestsDataDir}.parent_path() / "reference" / "saved_by_docmodel.ctbx", document));
    ASSERT_TRUE(pWin->file_open(document, "", ""));
    const std::map<std::string, std::string> before = pages(pWin);
    EXPECT_EQ(22u, before.size());
    const auto f_node = [&pWin](const char* name) { return pWin->get_tree_store().get_node_from_node_name(name); };
    // a picture in the middle of the text of a cell
    const std::vector<PlacedObject> objects = objects_of(f_node("object 7 \xF0\x9F\x98\x80"));
    ASSERT_EQ(2u, objects.size());
    const CtCellContent cell = objects[0].desc.richTableData.at(0).at(0);
    ASSERT_EQ(1u, cell.embeddedWidgets.size());
    EXPECT_EQ(5, cell.embeddedWidgets[0].getCharOffset());
    ASSERT_EQ(1u, f_node("drawing").get_drawing_canvases().size());
    EXPECT_EQ(5u, f_node("drawing").get_drawing_canvases()[0].strokes.at(0).points.size());

    ASSERT_TRUE(pWin->file_save_as(saved));
    CtMainWin* const pWin2 = open_document(saved);
    const std::map<std::string, std::string> after = pages(pWin2);
    ASSERT_EQ(before.size(), after.size());
    for (const auto& [name, page] : before) EXPECT_EQ(page, after.at(name)) << name;
    close_window(pWin2);
    close_window(pWin);
}
