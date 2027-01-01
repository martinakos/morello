/*
 * tests_imports_gui.cpp
 *
 * Copyright 2009-2026 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2026 Evgenii Gurianov <https://github.com/txe>
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 * Changed for CherryTree DocModel and Morello in 2026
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
#include "ct_dialogs.h"
#include "ct_imports.h"
#include "ct_parser.h"
#include "ct_protected_area.h"
#include "ct_storage_control.h"
#include "tests_gui_common.h"
#include "ct_command_bridge.h"
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <filesystem>
#include <sqlite3.h>

class ImportsGuiTest : public GuiTest
{
protected:
    void SetUp() override {
        _pWin = open_shown(UT::testCtbDocPath);
        _folder = _tmp.getHiddenDirPath("import");
    }
    void TearDown() override { close_window(_pWin); }
    fs::path write(const std::string& name, const std::string& text) {
        const fs::path filepath = _folder / name;
        std::filesystem::create_directories(filepath.parent_path().string());
        fs::file_set_contents(filepath.string(), text);
        return filepath;
    }
    CtTreeIter last_root() {
        CtTreeIter last;
        for (CtTreeIter iter = _pWin->get_tree_store().get_iter_first(); iter; ++iter) last = iter;
        return last;
    }
    std::string text_of(const CtTreeIter& iter) { return iter.get_node_text_buffer()->get_text().raw(); }
    CtMainWin* _pWin{nullptr};
    CtTmp      _tmp;
    fs::path   _folder;
};

TEST_F(ImportsGuiTest, MarkdownFolder)
{
    write("notes/one.md", "# Title 😀\n\nSome **bold** text\n\n| a | b |\n|---|---|\n| 1 | 2 |\n");
    write("notes/two.markdown", "- item\n");
    write("notes/other.txt", "not this one");
    write("notes/one/below.md", "```\ncode\n```\n");
    CtMDImport importer{CtConfig::GetCtConfig()};
    const auto pNode = CtImports::traverse_dir(_folder / "notes", &importer);
    ASSERT_TRUE(pNode);

    const std::string lastBefore = last_root().get_node_name();
    CtTreeIter parent = _pWin->get_tree_store().get_ct_iter_first();
    const int childrenBefore = static_cast<int>(parent.get_children_node_ids().size());
    _pWin->get_ct_actions()->import_nodes(*pNode, parent);

    std::map<std::string, CtTreeIter> nodes;
    for (CtTreeIter iter = parent.first_child(); iter; ++iter) nodes[iter.get_node_name()] = iter;
    ASSERT_EQ(2u, nodes.size());
    // the folder and the file with the same name are one node
    ASSERT_TRUE(nodes.count("one") and nodes.count("two"));
    EXPECT_EQ(0u, text_of(nodes["one"]).find("Title 😀\n"));
    ASSERT_EQ(1u, objects_of(nodes["one"]).size());
    EXPECT_EQ("2", objects_of(nodes["one"]).front().desc.richTableData.at(1).at(1).getPlainText());
    CtTreeIter below = nodes["one"].first_child();
    ASSERT_TRUE(below);
    EXPECT_EQ("below", below.get_node_name());
    EXPECT_EQ(1u, objects_of(below).size()); // the code is a table
    EXPECT_EQ(lastBefore, last_root().get_node_name());

    // one step
    _pWin->get_command_bridge()->undo();
    EXPECT_EQ(childrenBefore, static_cast<int>(parent.get_children_node_ids().size()));
    _pWin->get_command_bridge()->redo();
    EXPECT_EQ(childrenBefore + 3, static_cast<int>(parent.get_children_node_ids().size()));

    // and it is in the file
    const fs::path saved = _folder / "saved.ctbx";
    ASSERT_TRUE(_pWin->file_save_as(saved));
    CtMainWin* pOther = open_document(saved);
    CtTreeIter again = pOther->get_tree_store().get_node_from_node_name("below");
    ASSERT_TRUE(again);
    EXPECT_EQ(1u, objects_of(again).size());
    close_window(pOther);
}

TEST_F(ImportsGuiTest, LinesWrapAsInNewNodes)
{
    write("wrap/one.md", "text\n");
    CtMDImport importer{CtConfig::GetCtConfig()};
    const auto pNode = CtImports::traverse_dir(_folder / "wrap", &importer);
    ASSERT_TRUE(pNode);
    for (const bool wrap : {true, false}) {
        CtConfig::GetCtConfig()->newNodeLineWrap = wrap;
        _pWin->get_ct_actions()->import_nodes(*pNode, CtTreeIter{});
        EXPECT_EQ(wrap, last_root().get_node_line_wrap());
    }
}

TEST_F(ImportsGuiTest, HtmlFile)
{
    fs::copy_file(UT::testImagePng, _folder / "pic.png");
    const fs::path filepath = write("page.html", "<html><body><h1>Big</h1><p>a <b>bold</b> <a href=\"https://example.com\">link</a></p><img src=\"pic.png\"></body></html>");
    CtHtmlImport importer{CtConfig::GetCtConfig()};
    const auto pNode = importer.import_file(filepath);
    ASSERT_TRUE(pNode);
    _pWin->get_ct_actions()->import_nodes(*pNode, CtTreeIter{});
    CtTreeIter page = last_root();
    EXPECT_EQ("page", page.get_node_name());
    EXPECT_NE(std::string::npos, text_of(page).find("bold link"));
    ASSERT_EQ(1u, objects_of(page).size());
    EXPECT_FALSE(objects_of(page).front().desc.contentData.empty());
    EXPECT_FALSE(importer.import_file(write("other.md", "x")));
}

TEST_F(ImportsGuiTest, HtmlFolderWithTooLargeFontSize)
{
    write("pages/good.html", "<html><body><p>good</p></body></html>");
    write("pages/large.html", "<html><body><p style=\"font-size: 99999999999px\">large</p></body></html>");
    CtHtmlImport importer{CtConfig::GetCtConfig()};
    std::unique_ptr<CtImportedNode> pNode;
    ASSERT_NO_THROW(pNode = CtImports::traverse_dir(_folder / "pages", &importer));
    ASSERT_TRUE(pNode);
    EXPECT_EQ(2u, pNode->children.size());
}

TEST_F(ImportsGuiTest, FolderWithLinks)
{
    write("links/one.md", "one");
    write("links/sub/two.md", "two");
    write("other/three.md", "three");
    const auto f_link = [&](const char* target, const char* link) {
        std::error_code error;
        std::filesystem::create_directory_symlink((_folder / target).string(), (_folder / link).string(), error);
        return not error;
    };
    if (not f_link("links", "links/sub/loop1")) GTEST_SKIP() << "no links to folders here";
    ASSERT_TRUE(f_link("links", "links/sub/loop2"));
    ASSERT_TRUE(f_link("links/sub", "links/sub/loop3"));
    ASSERT_TRUE(f_link("other", "links/other1"));
    ASSERT_TRUE(f_link("other", "links/other2"));

    // Without an end the number of files doubles in each folder: this stops it
    struct Importer : public CtMDImport {
        using CtMDImport::CtMDImport;
        std::unique_ptr<CtImportedNode> import_file(const fs::path& file) override {
            if (++files[file.filename().string()] > 100) throw std::runtime_error("no end");
            return CtMDImport::import_file(file);
        }
        std::map<std::string, int> files;
    } importer{CtConfig::GetCtConfig()};
    std::unique_ptr<CtImportedNode> pNode;
    ASSERT_NO_THROW(pNode = CtImports::traverse_dir(_folder / "links", &importer));
    ASSERT_TRUE(pNode);
    // The links to a folder that is not a parent work
    EXPECT_EQ((std::map<std::string, int>{{"one.md", 1}, {"two.md", 1}, {"three.md", 2}}), importer.files);
}

TEST_F(ImportsGuiTest, PlainTextOfOtherEncodings)
{
    CtPlainTextImport importer;
    for (const char* name : {"bom_utf8.txt", "bom_utf16le.txt", "bom_utf16be.txt", "bom_utf32le.txt", "bom_utf32be.txt"}) {
        const auto pNode = importer.import_file(fs::path{UT::unitTestsDataDir} / name);
        if (not pNode) continue; // not taken for a text by its content
        _pWin->get_ct_actions()->import_nodes(*pNode, CtTreeIter{});
        EXPECT_NE(std::string::npos, text_of(last_root()).find("Привет")) << name << ": " << text_of(last_root());
    }
    const auto pNode = importer.import_file(write("plain.txt", "a < b & c\f\n\tüñí\n"));
    ASSERT_TRUE(pNode);
    _pWin->get_ct_actions()->import_nodes(*pNode, CtTreeIter{});
    EXPECT_EQ("plain", last_root().get_node_name());
    EXPECT_EQ("a < b & c\n\tüñí", text_of(last_root()));
    EXPECT_FALSE(importer.import_file(UT::testImagePng));
}

TEST_F(ImportsGuiTest, NodesOfAnotherDocument)
{
    CtTreeIter parent = _pWin->get_tree_store().get_ct_iter_first();
    _pWin->get_ct_storage()->add_nodes_from_storage(fs::path{UT::unitTestsDataDir} / "test_rich_table.ctbx", parent);
    ASSERT_TRUE(parent.first_child());
    size_t objects{0u};
    std::function<void(CtTreeIter)> f_count;
    f_count = [&](CtTreeIter iter) {
        for (; iter; ++iter) { objects += objects_of(iter).size(); f_count(iter.first_child()); }
    };
    f_count(parent.first_child());
    EXPECT_GT(objects, 0u);
    EXPECT_THROW(_pWin->get_ct_storage()->add_nodes_from_storage(UT::testCtdDocPath, parent), std::runtime_error);
}

TEST_F(ImportsGuiTest, NodesOfAnotherDocumentAreOneStep)
{
    CtCommandBridge& bridge = *_pWin->get_command_bridge();
    const auto f_nodes = [this]() {
        std::string ret;
        _pWin->get_tree_store().foreach([&](CtTreeIter& iter) {
            ret += std::to_string(iter.get_node_id()) + "<" + (iter.parent() ? iter.parent().get_node_name().raw() : "") + "|" + iter.get_node_name().raw() + "|";
            ret += buildContentFromBuffer(iter.get_node_text_buffer()).toXml().raw() + "\n";
            return false;
        });
        return ret;
    };
    const std::string before = f_nodes();
    const int64_t oldNotesId = _pWin->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "Old notes").get_node_id();
    const std::string withoutImport = f_nodes();
    _pWin->get_ct_storage()->add_nodes_from_storage(fs::path{UT::unitTestsDataDir} / "test_rich_table.ctbx", last_root());
    CtTreeIter page = _pWin->get_tree_store().get_node_from_node_id(oldNotesId).first_child();
    ASSERT_TRUE(page);
    const std::string withImport = f_nodes();
    _pWin->get_tree_view().set_cursor_safe(page);
    (void)_pWin->curr_buffer()->insert(_pWin->curr_buffer()->begin(), "typed ");
    const std::string typed = f_nodes();
    ASSERT_NE(withImport, typed);

    bridge.undo();
    EXPECT_EQ(withImport, f_nodes());
    EXPECT_NE(std::string::npos, bridge.getUndoStackDescriptions().at(0).find("Import"));
    bridge.undo();
    EXPECT_EQ(withoutImport, f_nodes());
    bridge.undo();
    EXPECT_EQ(before, f_nodes());
    bridge.redo(3);
    EXPECT_EQ(typed, f_nodes());
}

// Nothing is imported when the last node cannot be read
TEST_F(ImportsGuiTest, DamagedDocumentAddsNothing)
{
    std::filesystem::create_directories(_folder.string());
    const std::string last = " WHERE node_id=(SELECT node_id FROM children WHERE father_id=0 ORDER BY sequence DESC LIMIT 1)";
    for (const std::string& damage : {"UPDATE node SET txt='<node><rich_text>broken'" + last, "DELETE FROM node" + last}) {
        SCOPED_TRACE(damage);
        const fs::path filepath = _folder / "damaged.ctbx";
        CtMainWin* const pOther = open_document(UT::testCtbDocPath);
        ASSERT_TRUE(pOther->file_save_as(filepath));
        close_window(pOther);
        sqlite3* pDb{nullptr};
        ASSERT_EQ(SQLITE_OK, sqlite3_open(filepath.string().c_str(), &pDb));
        EXPECT_EQ(SQLITE_OK, sqlite3_exec(pDb, damage.c_str(), nullptr, nullptr, nullptr)) << sqlite3_errmsg(pDb);
        EXPECT_EQ(1, sqlite3_changes(pDb));
        sqlite3_close(pDb);

        const auto f_nodes = [this]() {
            std::vector<int64_t> ids;
            _pWin->get_tree_store().foreach([&ids](CtTreeIter& iter) { ids.push_back(iter.get_node_id()); return false; });
            return ids;
        };
        const auto f_num_pending = [this]() { return _pWin->get_ct_storage()->get_storage_sync_pending()->nodes_to_write_dict.size(); };
        const std::vector<int64_t> nodes = f_nodes();
        const size_t numPending = f_num_pending();
        EXPECT_THROW(_pWin->get_ct_storage()->add_nodes_from_storage(filepath, CtTreeIter{}), std::runtime_error);
        EXPECT_EQ(nodes, f_nodes());
        EXPECT_EQ(numPending, f_num_pending());
    }
}

// The content of a protected area is not imported, and the user can cancel
TEST_F(ImportsGuiTest, ProtectedAreasOfAnotherDocument)
{
    std::filesystem::create_directories(_folder.string());
    const fs::path withArea = _folder / "area.ctbx", withoutArea = _folder / "plain.ctbx";
    CtMainWin* const pOther = open_document(UT::testCtbDocPath);
    ASSERT_TRUE(pOther->file_save_as(withoutArea));
    ASSERT_TRUE(pOther->file_save_as(withArea));
    CtString error;
    ASSERT_TRUE(pOther->get_protected_areas().protect(pOther->get_tree_store().get_node_from_node_name("b"), "swordfish", error)) << error.raw();
    ASSERT_TRUE(pOther->file_save(false));
    close_window(pOther);

    // Answers the warning, and accepts the root of the tree as the parent
    QString warning;
    const auto f_import = [&](const fs::path& filepath, const QMessageBox::StandardButton answer) {
        warning.clear();
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                warning += pBox->text();
                pBox->button(answer)->click();
            }
            else if (auto pDialog = qobject_cast<QDialog*>(pModal)) pDialog->accept();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        _pWin->get_ct_actions()->import_nodes_from_ct_file(filepath);
        CtDialogs::set_no_gui(true);
    };
    const auto f_num_roots = [this]() {
        int num{0};
        for (CtTreeIter iter = _pWin->get_tree_store().get_iter_first(); iter; ++iter) ++num;
        return num;
    };
    const int before = f_num_roots();
    f_import(withArea, QMessageBox::No);
    EXPECT_TRUE(warning.contains("\t• b")) << warning.toStdString();
    EXPECT_EQ(before, f_num_roots());
    f_import(withArea, QMessageBox::Yes);
    EXPECT_FALSE(warning.isEmpty());
    const int after = f_num_roots();
    EXPECT_GT(after, before);
    f_import(withoutArea, QMessageBox::No);
    EXPECT_TRUE(warning.isEmpty()) << warning.toStdString();
    EXPECT_GT(f_num_roots(), after);
}

TEST_F(ImportsGuiTest, HtmlImageFileProtocolAndTraversalBlocked)
{
    // a page of the clipboard: the files of the computer are not put in
    CtHtml2Xml parserClipboard{CtConfig::GetCtConfig()};
    parserClipboard.feed("<html><body><img src=\"file:///" + UT::testImagePng + "\"><img src=\"" + UT::testImagePng + "\"></body></html>");
    EXPECT_EQ(std::string::npos, parserClipboard.to_string().find("encoded_png"));

    // a page of a folder: only what is inside of the folder
    CtHtml2Xml parserTraversal{CtConfig::GetCtConfig()};
    parserTraversal.set_local_dir((fs::path{UT::unitTestsDataDir} / "sub_test_dir").string());
    parserTraversal.feed("<html><body><img src=\"../testimage.png\"><img src=\"" + UT::testImagePng + "\"></body></html>");
    EXPECT_EQ(std::string::npos, parserTraversal.to_string().find("encoded_png"));
}
