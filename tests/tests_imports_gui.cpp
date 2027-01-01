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
#include "ct_storage_xml.h"
#include "ct_image.h"
#include "ct_table_ops.h"
#include "tests_gui_common.h"
#include "ct_command_bridge.h"
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStringDecoder>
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

// ---- What an import leaves out or changes

namespace {

CtNodeContent content_of(const CtImportedNode& node)
{
    return CtStorageXmlHelper::clip_from_xml(node.xml_content->write_to_string());
}

} // namespace

TEST_F(ImportsGuiTest, MarkdownObjectsStayInTheirPlace)
{
    CtMDImport importer{CtConfig::GetCtConfig()};
    const auto f_page = [&](const std::string& markdown) { return UT::in_short(content_of(*importer.import_file(write("page.md", markdown)))); };
    EXPECT_EQ("1. Run this:\n[[`make`]]\n2. Then the button[img] is green.\n",
              f_page("1. Run this:\n```\nmake\n```\n2. Then ![the button](" + UT::testImagePng + ") is green.\n"));
    EXPECT_EQ("a\n[---]\nb\n[---]\n[---]\n**c**\n[[x|y//1|2]]\nd\n", f_page("a\n***\nb\n***\n***\n\\*\\*c\\*\\*\n| x | y |\n|---|---|\n| 1 | 2 |\nd\n"));
    EXPECT_EQ("[img][img]*end*", f_page("![](" + UT::testImagePng + ")![](" + UT::testImagePng + ")**end**"));
}

TEST_F(ImportsGuiTest, MarkdownPicturesBesideTheFile)
{
    std::filesystem::create_directories((_folder / "images").string());
    fs::copy_file(UT::testImagePng, _folder / "images" / "the plan.png");
    fs::copy_file(UT::testImagePng, _folder / "other.png");
    CtMDImport importer{CtConfig::GetCtConfig()};
    const auto pNode = importer.import_file(write("sub/notes.md", "![plan](../images/the%20plan.png) ![](<../images/the plan.png>) ![](../other.png) ![gone](../gone.png)\n"));
    const CtNodeContent content = content_of(*pNode);
    EXPECT_EQ("plan[img] [img] [img] gone\n", UT::in_short(content));
    EXPECT_EQ("", content.getElements().at(1).widget.getLink());
    EXPECT_EQ((std::vector<CtString>{"notes.md: ../gone.png"}), importer.left_out_pictures);
    EXPECT_TRUE(importer.left_out_files.empty());
}

TEST_F(ImportsGuiTest, MarkdownTableCells)
{
    CtMDImport importer{CtConfig::GetCtConfig()};
    const CtNodeContent content = content_of(*importer.import_file(write("page.md",
        "| Shop | **b** |\n|---|---|\n| [open](https://shop.example.com) now | a `c\\|d` 😀![p](" + UT::testImagePng + ")![](" + UT::testImagePng + ") ~~e~~ |\n|  | [![x](" + UT::testImagePng + ")](https://ci.example.com) |\n")));
    EXPECT_EQ("[[Shop|*b*//open{webs https://shop.example.com} now|a `c|d` 😀p[img][img] e//|x{webs https://ci.example.com}[img]]]\n", UT::in_short(content));
    const auto& cells = content.getElements().at(0).widget.richTableData;
    EXPECT_EQ("webs https://ci.example.com", cells.at(2).at(1).embeddedWidgets.at(0).getLink());
    // as the page shows it
    _pWin->get_ct_actions()->import_nodes(*importer.import_file(_folder / "page.md"), CtTreeIter{});
    EXPECT_EQ(UT::in_short(content), UT::in_short(buildContentFromBuffer(last_root().get_node_text_buffer())));
}

TEST_F(ImportsGuiTest, MarkdownPictureWithALink)
{
    CtMDImport importer{CtConfig::GetCtConfig()};
    const CtNodeContent content = content_of(*importer.import_file(write("page.md", "[![build](" + UT::testImagePng + ")](https://ci.example.com) end")));
    EXPECT_EQ("build{webs https://ci.example.com}[img] end", UT::in_short(content));
    EXPECT_EQ("webs https://ci.example.com", content.getElements().at(1).widget.getLink());
}

TEST_F(ImportsGuiTest, HtmlPicturesOfASavedPage)
{
    std::filesystem::create_directories((_folder / "My trip_files").string());
    fs::copy_file(UT::testImagePng, _folder / "My trip_files" / "a.jpg");
    fs::copy_file(UT::testImagePng, _folder / "My trip_files" / "100%20.jpg");
    fs::copy_file(UT::testImagePng, _folder / "secret.png");
    CtHtmlImport importer{CtConfig::GetCtConfig()};
    const auto pNode = importer.import_file(write("sub/../My trip.html", "<html><body><img src=\"My%20trip_files/a.jpg\"><img src=\"./My%20trip_files/100%2520.jpg\"><img src=\"My trip_files/a.jpg\">"
                                                  "<img src=\"My%20trip_files/gone.jpg\"></body></html>"));
    EXPECT_EQ("[img][img][img]", UT::in_short(content_of(*pNode)));
    EXPECT_EQ((std::vector<CtString>{"My trip.html: My%20trip_files/gone.jpg"}), importer.left_out_pictures);
    // also in this form nothing outside of the folder
    const auto pOther = importer.import_file(write("sub/page.html", "<html><body>a<img src=\"%2e%2e/secret.png\"><img src=\"%2Fetc/x.png\"></body></html>"));
    EXPECT_EQ("a", UT::in_short(content_of(*pOther)));
}

TEST_F(ImportsGuiTest, EncodingOfThePage)
{
    CtHtmlImport html{CtConfig::GetCtConfig()};
    CtMDImport markdown{CtConfig::GetCtConfig()};
    const auto f_page = [&](const std::string& head, const std::string& text) {
        return UT::in_short(content_of(*html.import_file(write("page.html", "<html><head><!-- saved -->" + head + "</head><body><p>" + text + "</p></body></html>"))));
    };
    const auto f_md = [&](const std::string& text) { return UT::in_short(content_of(*markdown.import_file(write("page.md", text)))); };
    const std::string latin = "M\xFCller \x80 5 \x96 it\x92s";
    for (const std::string head : {"<meta charset=\"iso-8859-1\">", "<META HTTP-EQUIV='Content-Type' CONTENT='text/html; charset=windows-1252'>", "<meta charset=utf-8>", ""}) {
        SCOPED_TRACE(head);
        EXPECT_EQ("Müller € 5 – it’s\n", f_page(head, latin));
        EXPECT_EQ("Müller €\n", f_page(head, "Müller €")); // most files that say another encoding are UTF-8 now
        EXPECT_EQ("plain\n", f_page(head, "plain"));
    }
    EXPECT_EQ("Müller € 5 – it’s", f_md(latin));
    EXPECT_EQ("Müller", f_md("M\xFCller"));
    EXPECT_EQ("Größe: 20 µm", f_md("Gr\xF6\xDF" "e: 20 \xB5m"));
    // One wrong byte in a long text
    EXPECT_EQ("äöüäöü�äöü\n", f_page("", "äöüäöü\xFC" "äöü"));
    // The mark at the start is no text
    EXPECT_NE(std::string::npos, content_of(*markdown.import_file(write("page.md", "\xEF\xBB\xBF# Title"))).toXml().find(">Title<"));
    std::string utf16{"\xFF\xFE"};
    for (const char c : std::string{"# T\xFC"}) utf16 += std::string{c, '\0'};
    EXPECT_EQ("Tü", f_md(utf16));
    // Other alphabets, when Qt has them
    if (QStringDecoder{"windows-1251"}.isValid()) {
        EXPECT_EQ("Привет\n", f_page("<meta charset=\"windows-1251\">", "\xCF\xF0\xE8\xE2\xE5\xF2"));
        EXPECT_EQ("Привет, мир", f_md("\xCF\xF0\xE8\xE2\xE5\xF2, \xEC\xE8\xF0"));
        EXPECT_EQ("日本\n", f_page("<?xml version=\"1.0\" encoding=\"Shift_JIS\"?>", "\x93\xFA\x96\x7B"));
        EXPECT_EQ("日本\n", f_page("<meta charset=\"iso-2022-jp\">", "\x1B$BF|K\\\x1B(B"));
    }
    // A character that XML does not allow
    EXPECT_EQ("ab\n", f_page("", "a\x0C\x01" "b").erase(1, std::string{f_page("", "a\x0C\x01" "b")}.size() - 3));
    EXPECT_EQ("ab", f_md("a\x0C\x01" "b"));
}

TEST_F(ImportsGuiTest, FilesThatCannotBeRead)
{
    namespace stdfs = std::filesystem;
    write("all/good.txt", "good");
    write("all/good.html", "<p>good</p>");
    write("all/good.md", "good");
    const std::vector<fs::path> locked{write("all/bad.txt", "bad"), write("all/bad"/*the kind is not known*/, "bad"), write("all/bad.html", "bad"), write("all/bad.md", "bad")};
    write("all/folder/page.txt", "x");
    for (const fs::path& file : locked) stdfs::permissions(file.string(), stdfs::perms::none);
    stdfs::permissions((_folder / "all" / "folder").string(), stdfs::perms::none);
    const auto f_unlock = scope_guard([&](void*) { stdfs::permissions((_folder / "all" / "folder").string(), stdfs::perms::owner_all); });
    if (std::ifstream{locked.front().string()}.good()) GTEST_SKIP() << "this user can read every file";

    CtPlainTextImport text;
    CtHtmlImport html{CtConfig::GetCtConfig()};
    CtMDImport markdown{CtConfig::GetCtConfig()};
    for (CtImporterInterface* const pImporter : std::vector<CtImporterInterface*>{&text, &html, &markdown}) {
        SCOPED_TRACE(pImporter->file_patterns().front().raw());
        std::unique_ptr<CtImportedNode> pNode;
        EXPECT_NO_THROW(pNode = CtImports::traverse_dir(_folder / "all", pImporter));
        ASSERT_TRUE(pNode);
        const std::vector<CtString>& files = pImporter->left_out_files;
        const auto f_has = [&](const char* name) { return files.end() != std::find(files.begin(), files.end(), CtString{(_folder / "all" / name).string()}); };
        EXPECT_TRUE(f_has("folder"));
        if (pImporter == &text) {
            EXPECT_TRUE(f_has("bad.txt"));
            EXPECT_TRUE(f_has("bad"));
        }
        else {
            EXPECT_TRUE(f_has(pImporter == &html ? "bad.html" : "bad.md"));
            EXPECT_EQ(2u, files.size());
        }
    }
    // One file alone: the error says why
    EXPECT_THROW((void)text.import_file(locked.front()), CtError);
}

// One message at the end, with the number and the first names
TEST_F(ImportsGuiTest, MessageAboutWhatIsLeftOut)
{
    std::string markdown;
    for (int i = 1; i <= 14; ++i) markdown += "![](gone" + std::to_string(i) + ".png)\n";
    write("with/notes.md", markdown + "text");
    write("without/notes.md", "text");
    const auto f_import = [&](const fs::path& folder) {
        std::vector<QString> messages;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                messages.push_back(pBox->text());
                pBox->accept();
            }
            else if (auto pFiles = qobject_cast<QFileDialog*>(pModal)) {
                pFiles->findChild<QLineEdit*>("fileNameEdit")->setText(QString::fromStdString(folder.string()));
                static_cast<QDialog*>(pFiles)->accept();
            }
            else if (auto pDialog = qobject_cast<QDialog*>(pModal)) pDialog->accept();
        });
        timer.start(10);
        CtDialogs::set_no_gui(false);
        _pWin->get_ct_actions()->import_nodes_from_md_directory();
        CtDialogs::set_no_gui(true);
        return messages;
    };
    EXPECT_TRUE(f_import(_folder / "without").empty());
    EXPECT_EQ("text", text_of(last_root()));
    const std::vector<QString> messages = f_import(_folder / "with");
    ASSERT_EQ(1u, messages.size());
    EXPECT_TRUE(messages[0].contains("14")) << messages[0].toStdString();
    EXPECT_TRUE(messages[0].contains("notes.md: gone1.png"));
    EXPECT_TRUE(messages[0].contains("gone10.png"));
    EXPECT_FALSE(messages[0].contains("gone11.png"));
    EXPECT_EQ("notes", last_root().get_node_name());
}

// The links between the nodes of another document go to the imported nodes
TEST_F(ImportsGuiTest, LinksOfAnotherDocument)
{
    std::filesystem::create_directories(_folder.string());
    const fs::path filepath = _folder / "links.ctbx";
    CtMainWin* const pOther = open_document(UT::testCtbDocPath);
    CtActions* const pActions = pOther->get_ct_actions();
    const int64_t firstId = pActions->node_child_exist_or_create(CtTreeIter{}, "first").get_node_id();
    const int64_t laterId = pActions->node_child_exist_or_create(pOther->get_tree_store().get_node_from_node_id(firstId), "later").get_node_id();
    CtString error;
    const int64_t areaId = pActions->node_child_exist_or_create(CtTreeIter{}, "area").get_node_id();
    const int64_t insideId = pActions->node_child_exist_or_create(pOther->get_tree_store().get_node_from_node_id(areaId), "inside").get_node_id();
    const auto f_link = [](const char* text, const int64_t nodeId, const char* anchor = "") { return CtTextSpan{text, {{"link", "node " + std::to_string(nodeId) + anchor}, {"weight", "heavy"}}}; };
    const CtPixbufPtr picture = CtPixbuf::create_from_file(UT::testImagePng);
    CtNodeContent content;
    for (const CtTextSpan& span : {f_link("later", laterId), CtTextSpan{" "}, f_link("anchor", firstId, " h1-1 My title"), CtTextSpan{" "}, f_link("inside", insideId), CtTextSpan{" "},
                                   f_link("deleted", 987654), CtTextSpan{" "}, CtTextSpan{"web", {{"link", "webs http://node 1"}}}, CtTextSpan{"\n"}}) {
        content.append(span.text, span.attributes);
    }
    content.append(CtImagePng::make_desc(picture, "node " + std::to_string(laterId)));
    content.append(CtImagePng::make_desc(picture, "node " + std::to_string(insideId)));
    std::vector<std::vector<CtCellContent>> cells(1, std::vector<CtCellContent>(2));
    cells[0][0].textSpans = {f_link("cell", laterId)};
    cells[0][1].embeddedWidgets = {CtImagePng::make_desc(picture, "node " + std::to_string(laterId))};
    content.append(CtTableOps::make_table(cells, 100));
    pOther->get_tree_view().set_cursor_safe(pOther->get_tree_store().get_node_from_node_id(firstId));
    pOther->text_change(pOther->get_text_view(), CtMainWin::TextChange::Other, "test", [&]() { (void)insertContent(pOther->curr_buffer(), 0, content); });
    ASSERT_TRUE(pOther->get_protected_areas().protect(pOther->get_tree_store().get_node_from_node_id(areaId), "swordfish", error)) << error.raw();
    ASSERT_TRUE(pOther->file_save_as(filepath));
    close_window(pOther);

    // other numbers than in the file
    for (int i = 0; i < 3; ++i) (void)_pWin->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "more" + std::to_string(i));
    _pWin->get_ct_storage()->add_nodes_from_storage(filepath, CtTreeIter{});
    const CtTreeIter first = _pWin->get_tree_store().get_node_from_node_name("first");
    const CtTreeIter later = _pWin->get_tree_store().get_node_from_node_name("later");
    ASSERT_TRUE(first and later);
    ASSERT_NE(laterId, later.get_node_id());
    const std::string newFirst = "node " + std::to_string(first.get_node_id()), newLater = "node " + std::to_string(later.get_node_id());
    const CtNodeContent imported = buildContentFromBuffer(first.get_node_text_buffer());
    EXPECT_EQ("*later*{" + newLater + "} *anchor*{" + newFirst + " h1-1 My title} *inside* *deleted* web{webs http://node 1}\n[img][img][[*cell*{" + newLater + "}|[img]]]",
              UT::in_short(imported));
    std::vector<std::string> links;
    for (const CtContentElement& element : imported.getElements()) {
        if (not element.isWidget()) continue;
        if (CtAnchWidgType::ImagePng == element.widget.type) links.push_back(element.widget.getLink());
        else links.push_back(element.widget.richTableData.at(0).at(1).embeddedWidgets.at(0).getLink());
    }
    EXPECT_EQ((std::vector<std::string>{newLater, "", newLater}), links);
    _pWin->get_command_bridge()->undo();
    _pWin->get_command_bridge()->redo();
    EXPECT_EQ(imported, buildContentFromBuffer(_pWin->get_tree_store().get_node_from_node_name("first").get_node_text_buffer()));
}
