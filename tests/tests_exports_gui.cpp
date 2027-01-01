/*
 * tests_exports_gui.cpp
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

#include "ct_actions.h"
#include "ct_export2html.h"
#include "ct_export2pdf.h"
#include "ct_dialogs.h"
#include "ct_parser.h"
#include "ct_storage_xml.h"
#include "ct_table_ops.h"
#include "ct_dialogs.h"
#include "ct_object_host.h"
#include "ct_status_bar.h"
#include "ct_table.h"
#include "ct_text_view.h"
#include "tests_gui_common.h"
#include <QDesktopServices>
#include <QFileDialog>
#include <QLineEdit>
#include <QCheckBox>
#include <QMessageBox>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QProcess>
#include <QProgressBar>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <regex>
#ifdef __linux__
#include <csignal>
#include <sys/resource.h>
#endif

namespace {

const std::string richTableDoc{(fs::path{UT::unitTestsDataDir} / "test_rich_table.ctbx").string()};

std::string read_file(const fs::path& filepath) { return fs::file_get_contents(filepath.string()); }

// All the streams of a PDF file without their compression, after the file itself
std::string pdf_content(const fs::path& filepath)
{
    const std::string file = read_file(filepath);
    std::string all{file};
    size_t pos{0};
    while (std::string::npos != (pos = file.find("stream\n", pos))) {
        pos += 7;
        const size_t end = file.find("endstream", pos);
        if (std::string::npos == end) break;
        if (pos < 10 or 0 != file.compare(pos - 10, 3, "end")) {
            // qUncompress wants the size first, that can be wrong
            QByteArray data(4, '\1');
            data.append(file.data() + pos, static_cast<qsizetype>(end - pos));
            all += qUncompress(data).toStdString();
        }
        pos = end + 9;
    }
    return all;
}

int count_of(const std::string& text, const std::string& what)
{
    int count{0};
    for (size_t pos = text.find(what); std::string::npos != pos; pos = text.find(what, pos + what.size())) ++count;
    return count;
}

} // namespace

class ExportsGuiTest : public GuiTest
{
protected:
    fs::path dir() const { return fs::path{_dir.path().toStdString()}; }
    void set_page(CtMainWin* pWin, const CtNodeContent& content)
    {
        buildBufferFromContent(content, pWin->get_tree_store().get_ct_iter_first().get_node_text_buffer());
    }
    // The text of the pages, empty when the computer has no pdftotext
    CtString pdf_text(const fs::path& filepath)
    {
        if (QStandardPaths::findExecutable("pdftotext").isEmpty()) return {};
        QProcess process;
        process.start("pdftotext", {"-layout", CtString{filepath.string()}, "-"});
        process.waitForFinished();
        return CtString{QString::fromUtf8(process.readAllStandardOutput())};
    }
    QTemporaryDir _dir;
};

TEST_F(ExportsGuiTest, TxtOfDocument)
{
    CtMainWin* pWin = open_document(UT::testCtbDocPath);
    ASSERT_TRUE(pWin->get_ct_actions()->export_to_txt_auto((dir() / "missing" / "folder").string(), false, true/*single_file*/));
    const fs::path filepath = dir() / "missing" / "folder" / (fs::path_get_basename(UT::testCtbDocPath) + ".txt");
    const std::string expected = read_file(fs::path{UT::unitTestsDataDir} / "test.export.txt");
    EXPECT_EQ(expected, str::replace(read_file(filepath), "\r\n", "\n"));

    // Without overwrite the file stays as it is
    fs::file_set_contents(filepath.string(), "mine");
    EXPECT_TRUE(pWin->get_ct_actions()->export_to_txt_auto(filepath.parent_path().string(), false, true));
    EXPECT_EQ("mine", read_file(filepath));
    EXPECT_TRUE(pWin->get_ct_actions()->export_to_txt_auto(filepath.parent_path().string(), true, true));
    EXPECT_NE("mine", read_file(filepath));

    // One file for each page
    ASSERT_TRUE(pWin->get_ct_actions()->export_to_txt_auto(dir().string(), true, false));
    const fs::path folder = dir() / (fs::path_get_basename(UT::testCtbDocPath) + "_TXT");
    EXPECT_EQ(pWin->get_tree_store().nodes_count(), fs::get_dir_entries(folder).size());
    close_window(pWin);
}

TEST_F(ExportsGuiTest, HtmlOfDocument)
{
    CtMainWin* pWin = open_document(UT::testCtbDocPath);
    ASSERT_TRUE(pWin->get_ct_actions()->export_to_html_auto(dir().string(), true, true/*single_file*/));
    const fs::path folder = dir() / (fs::path_get_basename(UT::testCtbDocPath) + "_HTML");
    const auto f_body = [](const std::string& html) { return html.substr(html.find("<body>")); };
    const std::string expected = read_file(fs::path{UT::unitTestsDataDir} / "test.export.html");
    EXPECT_EQ(f_body(expected), f_body(read_file(folder / "index.html")));
    EXPECT_TRUE(fs::is_regular_file(folder / "res" / "styles5.css"));
    EXPECT_TRUE(fs::is_regular_file(folder / "images" / "2-1.png"));
    close_window(pWin);
}

TEST_F(ExportsGuiTest, HtmlOfPictureShownSmaller)
{
    CtMainWin* pWin = open_document(UT::testCtbDocPath);
    QImage image{60, 40, QImage::Format_ARGB32};
    image.fill(Qt::red);
    CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(image));
    desc.setProperty("display_width", "30");
    desc.setProperty("display_height", "20");
    CtNodeContent content;
    content.append(desc);
    set_page(pWin, content);
    ASSERT_TRUE(pWin->get_ct_actions()->export_to_html_auto(dir().string(), true/*overwrite*/, false/*single_file*/));
    bool isFound{false};
    for (const auto& entry : std::filesystem::recursive_directory_iterator{dir().string()}) {
        if (entry.path().extension() != ".html") continue;
        const std::string html = read_file(fs::path{entry.path().string()});
        if (std::string::npos == html.find("width=\"30\" height=\"20\" />")) continue;
        isFound = true;
        const std::string start{"<img src=\"images/"};
        const size_t to = html.find("\" alt=", html.find("width=\"30\"") - 40);
        const size_t from = html.rfind(start, to) + start.size();
        EXPECT_EQ((QSize{60, 40}), QImage{QString::fromStdString((entry.path().parent_path() / "images" / html.substr(from, to - from)).string())}.size());
    }
    EXPECT_TRUE(isFound);
    close_window(pWin);
}

TEST_F(ExportsGuiTest, PdfOfDocument)
{
    CtMainWin* pWin = open_document(UT::testCtbDocPath);
    ASSERT_TRUE(pWin->get_ct_actions()->export_to_pdf_auto(dir().string(), false));
    const fs::path filepath = dir() / (fs::path_get_basename(UT::testCtbDocPath) + ".pdf");
    const std::string pdf = pdf_content(filepath);
    EXPECT_EQ(0u, pdf.rfind("%PDF", 0));
    EXPECT_NE(std::string::npos, pdf.find("%%EOF"));
    // Two pages with the same five links: two of them go to other pages
    EXPECT_NE(std::string::npos, pdf.find("(http://www.ansa.it)"));
    EXPECT_NE(std::string::npos, pdf.find("(file:///etc/fstab)"));
    const CtString text = pdf_text(filepath);
    if (not text.empty()) {
        for (const char* words : {"Table of Contents", "ciao plain", "link to web ansa.it", "йцукенгшщз", "print(\"ciao!\")", "1/"}) {
            EXPECT_NE(CtString::npos, text.find(words)) << words;
        }
    }
    close_window(pWin);
}

// The error must not open a dialog, that would stop the program for ever
TEST_F(ExportsGuiTest, FolderThatCannotBeMade)
{
    CtMainWin* pWin = open_document(UT::testCtbDocPath);
    fs::file_set_contents((dir() / "file").string(), "not a folder");
    const std::string folder = (dir() / "file" / "folder").string();
    EXPECT_FALSE(pWin->get_ct_actions()->export_to_txt_auto(folder, true, true));
    EXPECT_FALSE(pWin->get_ct_actions()->export_to_html_auto(folder, true, true));
    EXPECT_FALSE(pWin->get_ct_actions()->export_to_pdf_auto(folder, true));
    EXPECT_EQ("not a folder", read_file(dir() / "file"));
    close_window(pWin);
}

TEST_F(ExportsGuiTest, HtmlOfRichTable)
{
    CtMainWin* pWin = open_document(richTableDoc);
    ASSERT_TRUE(pWin->get_ct_actions()->export_to_html_auto(dir().string(), true, false));
    const fs::path folder = dir() / (fs::path_get_basename(richTableDoc) + "_HTML");
    const std::string html = read_file(folder / "rich_table_test_1.html");
    for (const char* part : {
            R"(<colgroup><col style="width: 200px;"/><col style="width: 200px;"/><col style="width: 200px;"/></colgroup>)",
            R"(<tr style="height: 200px;">)",
            "border: 6px solid #000000", "border-collapse: collapse", "background-color: #ffffff",
            "background-color: #ffbe6f",      // of a cell
            "border: 6px solid #e01b24",      // of a cell
            "<th style=", "text-align: right", "vertical-align: middle", "white-space: pre; ",
            "<strong>inside</strong>", R"(<img src="images/)", "this is one text that expands the column"})
    {
        EXPECT_NE(std::string::npos, html.find(part)) << part;
    }
    // This cell wraps, the others do not
    const size_t pos = html.find("this is something very interesting until you realise");
    ASSERT_NE(std::string::npos, pos);
    const size_t tag = html.rfind('<', pos);
    EXPECT_EQ(std::string::npos, html.substr(tag, pos - tag).find("white-space: pre;"));
    EXPECT_LE(5u, fs::get_dir_entries(folder / "images").size()); // and the icons of the tree
    close_window(pWin);
}

TEST_F(ExportsGuiTest, PdfOfTableOnSeveralPages)
{
    CtMainWin* pWin = open_document(richTableDoc);
    std::vector<std::vector<CtCellContent>> cells(200, std::vector<CtCellContent>(3));
    for (size_t row = 0; row < cells.size(); ++row) {
        for (size_t col = 0; col < 3; ++col) cells[row][col].textSpans = {CtTextSpan{ct_format("r{}c{}", row, col)}};
    }
    // Taller than a page, and wider than its column
    cells[50][1].textSpans = {CtTextSpan{str::repeat("tall\n", 120)}};
    CtWidgetDesc table = CtTableOps::make_table(cells, 100);
    CtNodeContent content;
    (void)content.insertText(0, "before\n", {});
    content.insertWidget(7, table);
    set_page(pWin, content);

    CtPrintPages pages{pWin, CtPageSetup::load()};
    pages.add_node(pWin->get_tree_store().get_ct_iter_first(), false);
    EXPECT_GT(pages.size(), 4);
    EXPECT_LT(pages.size(), 12);
    const fs::path filepath = dir() / "table.pdf";
    pages.write_pdf(filepath);
    const CtString text = pdf_text(filepath);
    if (not text.empty()) {
        for (size_t row = 0; row < cells.size(); ++row) {
            EXPECT_NE(CtString::npos, text.find(ct_format("r{}c0 ", row))) << row;
        }
        EXPECT_EQ(120, text.count("tall"));
        EXPECT_GT(text.count("r0c0"), 3); // the header is on each page
    }
    close_window(pWin);
}

TEST_F(ExportsGuiTest, PdfLinks)
{
    CtMainWin* pWin = open_document(richTableDoc);
    const int64_t nodeId = pWin->get_tree_store().get_ct_iter_first().get_node_id();
    const auto f_link = [](const CtString& text, const std::string& link) { return CtTextSpan{text, {{"link", link}}}; };
    CtNodeContent content;
    int pos{0};
    for (const CtTextSpan& span : {
            f_link("quotes", "webs http://a.b/?x=1&y=it's"), CtTextSpan{" "},
            f_link("spaces", "webs http://a.b/ñ\u00A0"), CtTextSpan{" "},
            f_link("file", "file " + CtBase64::encode("/tmp/a b'ñ.txt")), CtTextSpan{" "},
            f_link("itself", "node " + std::to_string(nodeId)), CtTextSpan{" "},
            f_link("missing page", "node 987654"), CtTextSpan{"\n"},
            CtTextSpan{str::repeat("long words ", 40), {{"link", "webs http://long.com"}}}})
    {
        pos = content.insertText(pos, span.text, span.attributes);
    }
    // The same link inside a table
    std::vector<std::vector<CtCellContent>> cells(2, std::vector<CtCellContent>(1));
    cells[1][0].textSpans = {f_link("in a cell", "webs http://cell.com")};
    content.insertWidget(pos, CtTableOps::make_table(cells, 100));
    set_page(pWin, content);

    CtPrintPages pages{pWin, CtPageSetup::load()};
    pages.add_node(pWin->get_tree_store().get_ct_iter_first(), false);
    const fs::path filepath = dir() / "links.pdf";
    pages.write_pdf(filepath);
    const std::string pdf = pdf_content(filepath);
    EXPECT_NE(std::string::npos, pdf.find("(http://a.b/?x=1&y=it's)"));
    EXPECT_NE(std::string::npos, pdf.find("(http://a.b/%C3%B1)")) << pdf.substr(pdf.find("http://a.b"), 60);
    EXPECT_NE(std::string::npos, pdf.find("(file:///tmp/a%20b'%C3%B1.txt)"));
    EXPECT_NE(std::string::npos, pdf.find("(http://cell.com)"));
    EXPECT_NE(std::string::npos, pdf.find("n." + std::to_string(nodeId)));
    EXPECT_EQ(std::string::npos, pdf.find("n.987654"));
    // Each line of the text has its part of the link
    EXPECT_GT(count_of(pdf, "(http://long.com)"), 2);
    close_window(pWin);
}

// In the window with what to export, the options that do nothing cannot be chosen
TEST_F(ExportsGuiTest, OptionsOfASingleFile)
{
    CtMainWin* pWin = open_document(richTableDoc);
    bool name{true}, linksTree{true}, singleFile{false};
    int numShown{0};
    CtDialogs::set_no_gui(false);
    // the widgets of the window, in their order
    const auto f_show = [&](bool* pLinksTree, const std::function<void(const QList<QRadioButton*>&, const QList<QCheckBox*>&)>& f_check) {
        QTimer::singleShot(0, pWin, [&]() {
            auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            ASSERT_TRUE(pDialog);
            f_check(pDialog->findChildren<QRadioButton*>(), pDialog->findChildren<QCheckBox*>());
            ++numShown;
            pDialog->accept();
        });
        (void)CtDialogs::selnode_selnodeandsub_alltree_dialog(*pWin, true/*also_selection*/, &name, nullptr, pLinksTree, &singleFile);
    };
    f_show(&linksTree, [](const QList<QRadioButton*>& nodes, const QList<QCheckBox*>& options) {
        ASSERT_EQ(4, nodes.size());
        ASSERT_EQ(3, options.size());
        for (const bool isSingle : {false, true, false, true}) {
            options[2]->setChecked(isSingle);
            for (int i = 0; i < 4; ++i) {
                SCOPED_TRACE(std::to_string(i) + (isSingle ? " one file" : " files"));
                nodes[i]->setChecked(true);
                EXPECT_EQ(not isSingle or i < 2, options[0]->isEnabled()); // the name of one node alone
                EXPECT_EQ(not isSingle, options[1]->isEnabled());
                EXPECT_TRUE(options[2]->isEnabled());
            }
        }
    });
    // they keep their values, and it is the same when the window opens again
    EXPECT_TRUE(name and linksTree and singleFile);
    f_show(&linksTree, [](const QList<QRadioButton*>&, const QList<QCheckBox*>& options) { EXPECT_FALSE(options[1]->isEnabled()); });
    // in a single file of plain text, the names can be left out
    f_show(nullptr, [](const QList<QRadioButton*>& nodes, const QList<QCheckBox*>& options) {
        ASSERT_EQ(2, options.size());
        nodes[3]->setChecked(true);
        EXPECT_TRUE(options[0]->isEnabled());
    });
    CtDialogs::set_no_gui(true);
    EXPECT_EQ(3, numShown);
    close_window(pWin);
}

// A picture goes to HTML as it is in the document, and a damaged one is made again or left out
TEST_F(ExportsGuiTest, PicturesAsTheyAre)
{
    QImage image{64, 48, QImage::Format_RGB32};
    image.fill(Qt::red);
    const CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(image));
    const std::string png = CtBase64::decode(desc.getContent());
    QSize size;
    EXPECT_EQ(png, CtImagePng::export_png_of(desc, size));
    EXPECT_EQ(image.size(), size);
    CtWidgetDesc small = desc;
    small.setProperty("display_width", "16");
    small.setProperty("display_height", "12");
    EXPECT_EQ(QSize(32, 24), QImage::fromData(QByteArray::fromStdString(CtImagePng::export_png_of(small, size))).size());
    EXPECT_EQ(QSize(32, 24), size);
    CtWidgetDesc damaged = desc;
    damaged.contentData = CtBase64::encode(png.substr(0, 30));
    EXPECT_EQ("", CtImagePng::export_png_of(damaged, size));
}

// The links of a table of contents go to the headings, that have no anchor
TEST_F(ExportsGuiTest, LinksToHeadings)
{
    CtMainWin* pWin = open_document(richTableDoc);
    const std::string id = std::to_string(pWin->get_tree_store().get_ct_iter_first().get_node_id());
    CtNodeContent content;
    int pos{0};
    for (const CtTextSpan& span : {
            CtTextSpan{"• ", {{"underline", "none"}}}, CtTextSpan{"Fruit", {{"link", "node " + id + " h1-1 Fruit"}, {"underline", "none"}}},
            CtTextSpan{"\n"}, CtTextSpan{"   • ", {{"underline", "none"}}}, CtTextSpan{"Pears", {{"link", "node " + id + " h2-7 Pears"}, {"underline", "none"}}}, CtTextSpan{"\ntext\n"},
            CtTextSpan{"Fruit", {{"scale", "h1"}}}, CtTextSpan{"\nmore\n"},
            CtTextSpan{"Pears", {{"scale", "h2"}}}, CtTextSpan{"\nend"}})
    {
        pos = content.insertText(pos, span.text, span.attributes);
    }
    set_page(pWin, content);

    for (const bool single_file : {true, false}) {
        const fs::path folder = dir() / (single_file ? "single" : "several");
        ASSERT_TRUE(pWin->get_ct_actions()->export_to_html_auto(folder.string(), true, single_file));
        std::string html;
        for (const fs::path& file : fs::get_dir_entries(folder / (fs::path_get_basename(richTableDoc) + "_HTML"))) {
            if (file.extension() == ".html" and (single_file or file.string().find("index") == std::string::npos)) html += read_file(file);
        }
        EXPECT_EQ(1, count_of(html, "<a name=\"node-" + id + "-heading-1-1\"></a><h1")) << html.substr(0, 3000);
        EXPECT_EQ(1, count_of(html, "<a name=\"node-" + id + "-heading-2-1\"></a><h2"));
        EXPECT_EQ(1, count_of(html, "</a><ul><li><a href")) << html.substr(0, 3000); // the second level is a list inside the first one
        EXPECT_GE(count_of(html, "#node-" + id + "-heading-1-1\" style=\"text-decoration:none;\">Fruit</a>"), 1);
        EXPECT_GE(count_of(html, "#node-" + id + "-heading-2-1\" style=\"text-decoration:none;\">Pears</a>"), 1);
    }

    CtPrintPages pages{pWin, CtPageSetup::load()};
    pages.add_node(pWin->get_tree_store().get_ct_iter_first(), false);
    const fs::path filepath = dir() / "headings.pdf";
    pages.write_pdf(filepath);
    const std::string pdf = pdf_content(filepath);
    // The place of each heading is in the list of names. A link goes to the name, or to the same place when cairo is 1.18.0
    for (const std::string name : {"heading-1-1", "heading-2-1"}) {
        SCOPED_TRACE(name);
        std::smatch place;
        ASSERT_TRUE(std::regex_search(pdf, place, std::regex{"(\\([^()\n]*" + name + "\\)) (\\[\\d+ 0 R /XYZ [^\\]\n]*\\])"}));
        EXPECT_TRUE(count_of(pdf, "/Dest " + place.str(1)) > 0 or count_of(pdf, "/Dest " + place.str(2)) > 0) << place.str(0);
    }
    close_window(pWin);
}

TEST_F(ExportsGuiTest, PdfOfPictureAndCanvas)
{
    CtMainWin* pWin = open_document(richTableDoc);
    CtNodeContent content;
    QImage big{3000, 4000, QImage::Format_RGB32};
    big.fill(Qt::red);
    (void)content.insertText(0, "text ", {});
    content.insertWidget(5, CtImagePng::make_desc(CtPixbuf::create(big), "webs http://picture.com"));
    set_page(pWin, content);
    CtDrawingCanvas canvas;
    canvas.width = 2000;
    canvas.height = 500;
    canvas.bgColor = "#00ff00";
    canvas.bgOpacity = 1.0;
    pWin->get_tree_store().get_ct_iter_first().set_drawing_canvases({canvas});

    CtPrintPages pages{pWin, CtPageSetup::load()};
    pages.add_node(pWin->get_tree_store().get_ct_iter_first(), true);
    EXPECT_TRUE(pages.pictures_reduced());
    EXPECT_GT(pages.size(), 1);
    // Both are inside the paper
    int red{0}, green{0};
    for (int page = 0; page < pages.size(); ++page) {
        QImage image{pages.paper_size().toSize(), QImage::Format_ARGB32_Premultiplied};
        image.fill(Qt::white);
        {
            CtCairo cr{image};
            pages.draw_page(cr, page);
        }
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor color = image.pixelColor(x, y);
                const bool isRed = color == QColor{Qt::red}, isGreen = color == QColor{Qt::green};
                red += isRed;
                green += isGreen;
                if (0 == x or image.width() - 1 == x) {
                    EXPECT_FALSE(isRed or isGreen);
                }
            }
        }
    }
    EXPECT_GT(red, 300000);
    EXPECT_GT(green, 30000); // over a picture that is smaller on paper, and as much smaller
    pages.write_pdf(dir() / "pictures.pdf");
    EXPECT_NE(std::string::npos, pdf_content(dir() / "pictures.pdf").find("(http://picture.com)"));
    close_window(pWin);
}

// More than Qt reads without the limit of the program, and longer than Cairo takes
TEST_F(ExportsGuiTest, VeryLargePictures)
{
    for (const auto& [size, shown] : std::vector<std::pair<QSize, QSize>>{{{9000, 8000}, {450, 400}}, {{40000, 20}, {300, 300}}, {{20, 40000}, {300, 300}}}) {
        SCOPED_TRACE(size.width());
        CtMainWin* pWin = open_document(richTableDoc);
        QImage image = large_image(size);
        image.setColorTable({qRgb(0, 0, 0), qRgb(255, 0, 0)});
        CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(image));
        desc.setProperty("display_width", std::to_string(shown.width()));
        desc.setProperty("display_height", std::to_string(shown.height()));
        CtNodeContent content;
        content.append(desc);
        set_page(pWin, content);
        CtPrintPages pages{pWin, CtPageSetup::load()};
        pages.add_node(pWin->get_tree_store().get_ct_iter_first(), false);
        QImage page{pages.paper_size().toSize(), QImage::Format_ARGB32_Premultiplied};
        page.fill(Qt::white);
        {
            CtCairo cr{page};
            pages.draw_page(cr, 0);
            EXPECT_EQ("", cr.error());
        }
        int red{0};
        for (int y = 0; y < page.height(); ++y) for (int x = 0; x < page.width(); ++x) red += page.pixelColor(x, y) == QColor{Qt::red};
        EXPECT_GT(red, 40000);
        EXPECT_NO_THROW(pages.write_pdf(dir() / "large.pdf"));
        const CtString html = CtExport2Html{pWin}.selection_export_to_html(pWin->get_tree_store().get_ct_iter_first().get_node_text_buffer(),
            pWin->get_tree_store().get_ct_iter_first().get_node_text_buffer()->begin(), pWin->get_tree_store().get_ct_iter_first().get_node_text_buffer()->end());
        EXPECT_NE(CtString::npos, html.find("data:image/png;base64,iVBOR"));
        close_window(pWin);
    }
}

#ifdef HAS_LITTLE_MEMORY
// A picture that the memory has no room for is left out, and the rest is exported
TEST_F(ExportsGuiTest, NotEnoughMemory)
{
    CtMainWin* pWin = open_document(richTableDoc);
    QImage image{4000, 3000, QImage::Format_Grayscale8}; // 12 MB, and 48 MB when it is made smaller
    image.fill(Qt::black);
    CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(image));
    desc.setProperty("display_width", "40");
    desc.setProperty("display_height", "30");
    CtNodeContent content;
    content.append("before ");
    content.append(desc);
    content.append(" after");
    set_page(pWin, content);
    const CtTreeIter node = pWin->get_tree_store().get_ct_iter_first();
    const CtTextBufferPtr pBuffer = node.get_node_text_buffer();
    CtPrintPages pages{pWin, CtPageSetup::load()};
    pages.add_node(node, false);
    const auto f_export = [&]() {
        pages.write_pdf(dir() / "memory.pdf");
        return CtExport2Html{pWin}.selection_export_to_html(pBuffer, pBuffer->begin(), pBuffer->end());
    };
    EXPECT_NE(CtString::npos, f_export().find("<img"));
    int numWithout{0}, numWith{0};
    for (size_t megabytes = 6; megabytes <= 90; megabytes += 6) {
        SCOPED_TRACE(megabytes);
        CtString html;
        {
            const LittleMemory littleMemory{megabytes};
            EXPECT_NO_THROW(html = f_export());
        }
        EXPECT_NE(CtString::npos, html.find("before")) << html.raw();
        EXPECT_NE(CtString::npos, html.find("after"));
        ++(CtString::npos == html.find("<img") ? numWithout : numWith);
        EXPECT_EQ(CtString::npos, html.find("base64,\"")) << "an empty picture";
        EXPECT_NE(std::string::npos, pdf_content(dir() / "memory.pdf").find("%%EOF"));
    }
    EXPECT_GT(numWithout, 0);
    EXPECT_GT(numWith, 0);
    close_window(pWin);
}
#endif

TEST_F(ExportsGuiTest, SelectionOfPage)
{
    CtMainWin* pWin = open_document(richTableDoc);
    CtNodeContent content;
    (void)content.insertText(0, "one two three", {});
    set_page(pWin, content);
    CtPrintPages pages{pWin, CtPageSetup::load()};
    pages.add_node(pWin->get_tree_store().get_ct_iter_first(), false, 4, 7);
    pages.write_pdf(dir() / "selection.pdf");
    const CtString text = pdf_text(dir() / "selection.pdf");
    if (not text.empty()) {
        EXPECT_NE(CtString::npos, text.find("two"));
        EXPECT_EQ(CtString::npos, text.find("one"));
        EXPECT_EQ(CtString::npos, text.find("three"));
    }
    close_window(pWin);
}

TEST_F(ExportsGuiTest, PageSetup)
{
    const fs::path filepath = fs::get_cherrytree_print_page_setup_cfg_filepath();
    (void)fs::remove(filepath);
    EXPECT_EQ(QPageSize::A4, CtPageSetup::load().pageSize().id());
    const QPageLayout layout{QPageSize{QPageSize::Letter}, QPageLayout::Landscape, QMarginsF{10, 20, 30, 40}, QPageLayout::Point};
    ASSERT_TRUE(CtPageSetup::save(layout));
    const QPageLayout loaded = CtPageSetup::load();
    EXPECT_EQ(QPageLayout::Landscape, loaded.orientation());
    EXPECT_NEAR(792.0, loaded.fullRect(QPageLayout::Point).width(), 1.0);
    EXPECT_NEAR(612.0, loaded.fullRect(QPageLayout::Point).height(), 1.0);
    EXPECT_NEAR(20.0, loaded.margins(QPageLayout::Point).top(), 0.5);
    (void)fs::remove(filepath);
}

// The format of a list line, also of its bullet, does not change the list
TEST_F(ExportsGuiTest, HtmlOfListsWithFormat)
{
    CtMainWin* pWin = open_document(richTableDoc);
    // Text between * is bold
    const auto f_html = [&](const std::string& text) {
        CtNodeContent content;
        int pos{0};
        bool bold{false};
        for (const auto& part : str::split(text, "*")) {
            if (not part.empty()) pos = content.insertText(pos, part, bold ? std::map<std::string, std::string>{{"weight", "heavy"}} : std::map<std::string, std::string>{});
            bold = not bold;
        }
        set_page(pWin, content);
        EXPECT_TRUE(pWin->get_ct_actions()->export_to_html_auto(dir().string(), true, true));
        const std::string html = read_file(dir() / (fs::path_get_basename(richTableDoc) + "_HTML") / "index.html");
        const size_t start = html.find("</h1><br/>") + 10;
        return html.substr(start, html.find("</body>") - start);
    };
    const auto f_plain = [](const std::string& html) { return str::replace(str::replace(CtString{html}, "<strong>", ""), "</strong>", "").raw(); };

    const std::string html = f_html("plain\n*• one*\n*   • two*\n*• three*\nend");
    EXPECT_NE(std::string::npos, html.find("<ul><li><strong>one</strong><ul><li><strong>two</strong></li></ul></li><li><strong>three</strong></li></ul>")) << html;

    // The boxes of the to-do items stay
    const std::string todo = f_html("☐ one\n☑ two\n   ☐ deep\n☒ three\nend");
    EXPECT_NE(std::string::npos, todo.find("<ul><li>☐ one</li><li>☑ two<ul><li>☐ deep</li></ul></li><li>☒ three</li></ul>")) << todo;

    for (const std::vector<std::string>& texts : std::vector<std::vector<std::string>>{
        {"plain\n• one\n   • two\n      • deep\n• three\nend",
         "plain\n*• one*\n*   • two*\n*      • deep*\n*• three*\nend",
         "plain\n*•* one\n*   •* two\n   *   • deep*\n*•* three\nend",
         "plain\n• *one*\n   • *two*\n *     •* d*ee*p\n• t*hree\nend*",
         "*plain\n• one\n   • two\n      • deep\n• three\nend*"},
        {"1. one\n2. two\n   1. deep\n3. three\n\nend",
         "*1. one*\n*2. two*\n*   1. deep*\n*3. three*\n\nend",
         "*1*. one\n2*.* two\n *  1.* deep\n*3. *three\n\nend"},
        {"☐ one\n☑ two\n   ☐ deep\n☒ three\nend",
         "*☐ one*\n*☑ two*\n*   ☐ deep*\n*☒ three*\nend",
         "*☐* one\n☑ *two*\n*   *☐ deep\n*☒* three\nend"}})
    {
        const std::string expected = f_html(texts.front());
        for (const std::string& text : texts) EXPECT_EQ(expected, f_plain(f_html(text))) << text;
    }
    close_window(pWin);
}

// The old files that cannot be deleted are not mixed with the new ones
TEST_F(ExportsGuiTest, OverwriteWithFilesThatCannotBeDeleted)
{
    namespace stdfs = std::filesystem;
    CtMainWin* pWin = open_document(UT::testCtbDocPath);
    CtActions* pActions = pWin->get_ct_actions();
    const auto f_export = [&](const bool html) {
        return html ? pActions->export_to_html_auto(dir().string(), true/*overwrite*/, false/*single_file*/) :
                      pActions->export_to_txt_auto(dir().string(), true/*overwrite*/, false/*single_file*/);
    };
    for (const bool html : {true, false}) {
        EXPECT_TRUE(f_export(html));
        const stdfs::path folder{(dir() / (fs::path_get_basename(UT::testCtbDocPath) + (html ? "_HTML" : "_TXT"))).string()};
        const stdfs::path old_folder = folder / "old";
        stdfs::create_directories(old_folder);
        ASSERT_TRUE(fs::file_set_contents((old_folder / "page.html").string(), "old"));
        stdfs::permissions(old_folder, stdfs::perms::owner_read | stdfs::perms::owner_exec);
        if (fs::file_set_contents((old_folder / "other.html").string(), "")) {
            close_window(pWin);
            GTEST_SKIP() << "this user can write in every folder";
        }
        EXPECT_FALSE(f_export(html));
        // and when they can be deleted again, only the new ones are there
        stdfs::permissions(old_folder, stdfs::perms::owner_all);
        EXPECT_TRUE(f_export(html));
        EXPECT_FALSE(stdfs::exists(old_folder));
        EXPECT_FALSE(stdfs::is_empty(folder));
    }
    close_window(pWin);
}

// The first row is above the others on each page, and alone when none of them has room below it
TEST_F(ExportsGuiTest, PdfOfTableWithTallRows)
{
    CtMainWin* pWin = open_document(richTableDoc);
    for (const auto& [lines, before] : std::vector<std::pair<std::vector<int>, std::string>>{
            {{35, 35}, ""}, {{35, 35}, "before\n"}, {{35, 35, 35, 1}, ""}, {{120, 120}, "before\n"}, {{2, 120, 120, 2}, ""}}) {
        SCOPED_TRACE(lines.size());
        std::vector<std::vector<CtCellContent>> cells;
        for (size_t row = 0; row < lines.size(); ++row) {
            cells.emplace_back(1);
            cells[row][0].textSpans = {CtTextSpan{str::repeat("row" + std::to_string(row) + "\n", lines[row])}};
        }
        CtNodeContent content;
        content.append(before);
        content.append(CtTableOps::make_table(cells, 100));
        set_page(pWin, content);
        CtPrintPages pages{pWin, CtPageSetup::load()};
        pages.add_node(pWin->get_tree_store().get_ct_iter_first(), false);
        const fs::path filepath = dir() / "tall.pdf";
        pages.write_pdf(filepath);
        const CtString text = pdf_text(filepath);
        if (text.empty()) GTEST_SKIP() << "no pdftotext";
        size_t lastPos{0};
        for (size_t row = 0; row < lines.size(); ++row) {
            const CtString name = "row" + std::to_string(row);
            EXPECT_GE(text.count(name), lines[row]) << name.raw();
            if (row > 0) {
                EXPECT_EQ(text.count(name), lines[row]) << name.raw();
            }
            const size_t pos = text.find(name);
            EXPECT_TRUE(0 == row or pos > lastPos) << name.raw();
            lastPos = pos;
        }
    }
    close_window(pWin);
}

TEST_F(ExportsGuiTest, HtmlOfAttachedFiles)
{
    CtMainWin* pWin = open_document(richTableDoc);
    CtNodeContent content;
    const std::vector<std::pair<std::string, std::string>> files{{"report.pdf", "January"}, {"report.pdf", "February"}, {"Report.pdf", "March"}, {"2-report.pdf", "April"},
                                                                 {"Report #3 50%20 a&b's ü?.pdf", "May"}};
    for (const auto& [name, data] : files) content.append(CtImageEmbFile::make_desc(name, data, 1));
    set_page(pWin, content);
    for (const bool single_file : {true, false}) {
        ASSERT_TRUE(pWin->get_ct_actions()->export_to_html_auto(dir().string(), true, single_file));
        const fs::path folder = dir() / (fs::path_get_basename(richTableDoc) + "_HTML");
        const std::string html = read_file(folder / (single_file ? "index.html" : "rich_table_test_1.html"));
        // each link opens its file, as a browser finds it
        static const QRegularExpression re{"href=\"(EmbeddedFiles/[^\"]*)\">Linked file: ([^<]*) </a>"};
        std::vector<std::string> found;
        for (auto it = re.globalMatch(QString::fromStdString(html)); it.hasNext();) {
            const QString href = it.next().captured(1).replace("&#39;", "'").replace("&apos;", "'").replace("&amp;", "&");
            const QUrl url = QUrl::fromLocalFile(QString::fromStdString((folder / "index.html").string())).resolved(QUrl{href});
            EXPECT_FALSE(url.hasFragment() or url.hasQuery()) << href.toStdString();
            QFile file{url.toLocalFile()};
            EXPECT_TRUE(file.open(QIODevice::ReadOnly)) << href.toStdString();
            found.push_back(file.readAll().toStdString());
        }
        EXPECT_EQ((std::vector<std::string>{"January", "February", "March", "April", "May"}), found) << html.substr(html.find("<body>"), 2000);
    }
    close_window(pWin);
}

// The browser does not count on its own
TEST_F(ExportsGuiTest, HtmlKeepsTheNumbersOfLists)
{
    CtMainWin* pWin = open_document(richTableDoc);
    const auto f_html = [&](const std::string& text) {
        const CtTextBufferPtr pBuffer = pWin->get_new_text_buffer();
        CtNodeContent content;
        content.append(text);
        buildBufferFromContent(content, pBuffer);
        const std::string html = CtExport2Html{pWin}.selection_export_to_html(pBuffer, pBuffer->begin(), pBuffer->end());
        const size_t start = html.find("<body>") + 41;
        return html.substr(start, html.find("\n</div></body>") - start);
    };
    EXPECT_NE(std::string::npos, f_html("15. August 2026\nnext").find("<ol><li value=\"15\">August 2026</li></ol>")) << f_html("15. August 2026\nnext");
    EXPECT_NE(std::string::npos, f_html("1. one\n2. two\n\n3. three").find("<ol><li value=\"3\">three</li></ol>")) << f_html("1. one\n2. two\n\n3. three");
    const std::string html = f_html("5. five\n   7. deep\n6. six\n• dot");
    EXPECT_NE(std::string::npos, html.find("<li value=\"5\">five<ol><li value=\"7\">deep</li></ol></li><li value=\"6\">six</li></ol><ul><li>dot</li></ul>")) << html;

    // and a paste or an import reads the same numbers
    for (const std::string text : {"15. August 2026\nnext", "1. one\n2. two\n\n3. three\n9. nine"}) {
        CtHtml2Xml parser{CtConfig::GetCtConfig()};
        const CtTextBufferPtr pBuffer = pWin->get_new_text_buffer();
        CtNodeContent content;
        content.append(text);
        buildBufferFromContent(content, pBuffer);
        parser.feed(CtExport2Html{pWin}.selection_export_to_html(pBuffer, pBuffer->begin(), pBuffer->end()));
        const std::string page = CtStorageXmlHelper::clip_from_xml(parser.to_string()).getText().raw();
        for (const CtString& line : str::split(CtString{text}, "\n")) EXPECT_NE(std::string::npos, page.find(line.raw())) << page;
    }
    close_window(pWin);
}

#ifdef __linux__
// The last part of the file is written when it is closed
TEST_F(ExportsGuiTest, HtmlWithoutRoomForTheEnd)
{
    CtMainWin* pWin = open_document(richTableDoc);
    CtNodeContent content;
    content.append(str::repeat("a long text ", 20000));
    set_page(pWin, content);
    const auto f_export = [&]() { return pWin->get_ct_actions()->export_to_html_auto(dir().string(), true/*overwrite*/, true/*single_file*/); };
    const fs::path filepath = dir() / (fs::path_get_basename(richTableDoc) + "_HTML") / "index.html";
    ASSERT_TRUE(f_export());
    const size_t size = read_file(filepath).size();
    for (const size_t missing : {size_t{5}, size_t{100000}}) {
        rlimit before{};
        getrlimit(RLIMIT_FSIZE, &before);
        const auto previous = std::signal(SIGXFSZ, SIG_IGN);
        const rlimit limit{size - missing, before.rlim_max};
        setrlimit(RLIMIT_FSIZE, &limit);
        const bool is_exported = f_export();
        setrlimit(RLIMIT_FSIZE, &before);
        std::signal(SIGXFSZ, previous);
        EXPECT_FALSE(is_exported) << missing;
        EXPECT_FALSE(fs::is_regular_file(filepath)) << "half a page " << missing;
    }
    EXPECT_TRUE(f_export());
    close_window(pWin);
}

TEST_F(ExportsGuiTest, PdfWithoutRoomForTheEnd)
{
    CtMainWin* pWin = open_document(richTableDoc);
    CtPrintPages pages{pWin, CtPageSetup::load()};
    pages.add_node(pWin->get_tree_store().get_ct_iter_first(), false);
    const fs::path filepath = dir() / "room.pdf";
    pages.write_pdf(filepath);
    const size_t size = read_file(filepath).size();
    ASSERT_TRUE(fs::file_set_contents(filepath.string(), "before"));
    rlimit before{};
    getrlimit(RLIMIT_FSIZE, &before);
    const auto previous = std::signal(SIGXFSZ, SIG_IGN);
    const rlimit limit{size - 5, before.rlim_max};
    setrlimit(RLIMIT_FSIZE, &limit);
    EXPECT_THROW(pages.write_pdf(filepath), std::runtime_error);
    setrlimit(RLIMIT_FSIZE, &before);
    std::signal(SIGXFSZ, previous);
    EXPECT_EQ("before", read_file(filepath));
    close_window(pWin);
}
#endif

// ---- A print of a long document: it goes on in a window that answers

#if !defined(_WIN32) && !defined(__APPLE__) // there the system draws the window of the printer
class PrintGuiTest : public ExportsGuiTest
{
protected:
    void SetUp() override {
        ExportsGuiTest::SetUp();
        CtBusyWindow::s_exportAfter = 10;
        CtDialogs::set_no_gui(true);
        _document = dir() / "long.ctbx";
        ASSERT_TRUE(fs::copy_file(richTableDoc, _document));
        _pWin = _app.create_window(false/*no_gui*/);
        ASSERT_TRUE(_pWin->file_open(_document, "", ""));
        _pWin->resize(900, 600);
        _pWin->show();
        for (int i = 0; i < NUM; ++i) {
            (void)_pWin->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, "page" + std::to_string(i));
            std::string lines;
            for (int line = 0; line < 30; ++line) lines += "text" + std::to_string(i) + " of the line " + std::to_string(line) + "\n";
            _pWin->curr_buffer()->set_text(lines);
        }
        ASSERT_TRUE(_pWin->file_save(false));
        ASSERT_TRUE(_pWin->file_open(_document, "", "", true/*is_reload*/));
        QApplication::processEvents();
    }
    void TearDown() override {
        CtBusyWindow::s_exportAfter = _exportAfter;
        CtDialogs::set_no_gui(true);
        if (_pWin) close_window(_pWin);
        ExportsGuiTest::TearDown();
    }
    size_t num_loaded() {
        size_t num{0};
        _pWin->get_tree_store().foreach([&num](CtTreeIter& treeIter) { num += treeIter.get_node_buffer_already_loaded() ? 1u : 0u; return false; });
        return num;
    }
    QWidget* progress() { return _pWin->get_status_bar().findChild<QProgressBar*>(); }
    // Chooses the whole tree with a new page for each node, and a PDF file. f_during is called while it is printed
    void print(const fs::path& filepath, const std::function<void()>& f_during = {}, const int first = 0, const int last = 0) {
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pPrint = qobject_cast<QPrintDialog*>(pModal)) {
                _loadedBefore = num_loaded();
                pPrint->findChild<QLineEdit*>("filename")->setText(CtString{filepath.string()});
                if (first > 0) {
                    pPrint->findChild<QRadioButton*>("printRange")->setChecked(true);
                    pPrint->findChild<QSpinBox*>("to")->setValue(last);
                    pPrint->findChild<QSpinBox*>("from")->setValue(first);
                }
                pPrint->accept();
            }
            else if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                if (QAbstractButton* const pYes = pBox->button(QMessageBox::Yes)) return pYes->click(); // to write over a file
                _message += pBox->text();
                pBox->buttons().at(0)->click();
            }
            else if (auto pDialog = qobject_cast<QDialog*>(pModal)) {
                pDialog->findChildren<QRadioButton*>().at(3)->setChecked(true); // the whole tree
                pDialog->accept();
            }
            else if (progress()->isVisible()) {
                const QString text = static_cast<QProgressBar*>(progress())->text();
                _shown.insert(text);
                EXPECT_GE(progress()->width(), progress()->fontMetrics().horizontalAdvance(text)) << text.toStdString();
                if (f_during) f_during();
            }
        });
        timer.start(5);
        CtDialogs::set_no_gui(false);
        _pWin->get_ct_actions()->export_print();
        CtDialogs::set_no_gui(true);
        // everything is as before
        EXPECT_FALSE(progress()->isVisible());
        EXPECT_TRUE(_pWin->get_text_view().isEnabled());
        EXPECT_FALSE(_pWin->is_user_busy());
    }
    static constexpr int NUM{400};
    const int _exportAfter{CtBusyWindow::s_exportAfter};
    fs::path _document;
    QPointer<CtMainWin> _pWin;
    size_t _loadedBefore{0};
    std::set<QString> _shown;
    QString _message;
};

TEST_F(PrintGuiTest, ToAFile)
{
    const fs::path filepath = dir() / "print.pdf";
    print(filepath);
    EXPECT_LT(_loadedBefore, 5u) << "the window of the printer comes before the pages are made";
    EXPECT_GE(_shown.size(), 2u);
    for (const QString& text : _shown) EXPECT_TRUE(text.contains(" / ")) << text.toStdString();
    const CtString text = pdf_text(filepath);
    if (text.empty()) GTEST_SKIP() << "no pdftotext";
    for (const char* words : {"text0 of the line 29", "text200 of the line 0", "text399 of the line 29"}) EXPECT_NE(CtString::npos, text.find(words)) << words;
    EXPECT_LT(fs::file_size(filepath), 3000000u) << "the pages are text, and no pictures";
}

TEST_F(PrintGuiTest, SomePages)
{
    const fs::path filepath = dir() / "print.pdf";
    print(filepath, {}, 20, 22);
    const CtString text = pdf_text(filepath);
    if (text.empty()) GTEST_SKIP() << "no pdftotext";
    for (const char* page : {"20/", "21/", "22/"}) EXPECT_NE(CtString::npos, text.find(page)) << page;
    for (const char* page : {"19/", "23/"}) EXPECT_EQ(CtString::npos, text.find(page)) << page;
    // more than there are
    fs::remove(filepath);
    print(filepath, {}, 90000, 90001);
    EXPECT_TRUE(_message.contains("pages")) << _message.toStdString();
    EXPECT_FALSE(fs::exists(filepath));
}

// A file that was there stays when the user stops
TEST_F(PrintGuiTest, StopWithEscapeAndWithTheButton)
{
    const fs::path filepath = dir() / "print.pdf";
    ASSERT_TRUE(fs::file_set_contents(filepath.string(), "the file of before"));
    const std::vector<std::function<void()>> stops{
        [this]() { QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Escape); },
        [this]() { QTest::mouseClick(_pWin->get_status_bar().findChild<QToolButton*>("progress_stop"), Qt::LeftButton); },
        [this]() { _pWin->close(); }};
    for (size_t i = 0; i < stops.size(); ++i) {
        SCOPED_TRACE(i);
        print(filepath, stops[i]);
        ASSERT_TRUE(_pWin and _pWin->isVisible());
        EXPECT_EQ("the file of before", fs::file_get_contents(filepath.string()));
        EXPECT_EQ("", _message.toStdString());
    }
}

// Nothing that the user types or clicks meanwhile changes the document
TEST_F(PrintGuiTest, NothingChangesMeanwhile)
{
    const std::string before = _pWin->curr_buffer()->get_text().raw();
    const size_t nodes = _pWin->get_tree_store().nodes_count();
    print(dir() / "print.pdf", [this]() {
        EXPECT_TRUE(_pWin->is_user_busy());
        QTest::keyClicks(&_pWin->get_text_view(), "x");
        QTest::keyClick(_pWin.data(), Qt::Key_N, Qt::ControlModifier);
        QTest::keyClick(_pWin.data(), Qt::Key_Z, Qt::ControlModifier);
    });
    EXPECT_GE(_shown.size(), 2u);
    EXPECT_EQ(before, _pWin->curr_buffer()->get_text().raw());
    EXPECT_EQ(nodes, _pWin->get_tree_store().nodes_count());
    EXPECT_FALSE(_pWin->get_file_save_needed());
}

// The same for an export to HTML
class HtmlProgressTest : public PrintGuiTest
{
protected:
    void SetUp() override {
        PrintGuiTest::SetUp();
        ASSERT_TRUE(fs::mkdir_with_parents(target().string()));
        _pickDirExport = CtConfig::GetCtConfig()->pickDirExport;
        CtConfig::GetCtConfig()->pickDirExport = target().string();
        // pictures that are shown much smaller than they are, which have to be made again
        QImage image{800, 600, QImage::Format_RGB32};
        for (int y = 0; y < image.height(); ++y) for (int x = 0; x < image.width(); ++x) image.setPixel(x, y, qRgb(x * y % 251, x % 256, y % 256));
        CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(image));
        desc.setProperty("display_width", "300");
        desc.setProperty("display_height", "225");
        CtNodeContent content;
        for (int i = 0; i < 5; ++i) { content.append(desc); content.append("\n"); }
        set_page(_pWin, content);
        QDesktopServices::setUrlHandler("file", &_opened, "setSource"); // instead of the program for folders
    }
    void TearDown() override {
        QDesktopServices::unsetUrlHandler("file");
        CtConfig::GetCtConfig()->pickDirExport = _pickDirExport;
        PrintGuiTest::TearDown();
    }
    fs::path target() { return dir() / "to"; }
    void export_html(const bool singleFile, const std::function<void()>& f_during = {}) {
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pFolder = qobject_cast<QFileDialog*>(pModal)) {
                auto pName = pFolder->findChild<QLineEdit*>("fileNameEdit");
                _proposed = pName->text();
                if (not _name.isEmpty()) pName->setText(_name);
                QMetaObject::invokeMethod(pFolder, "accept");
            }
            else if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                _message += pBox->text();
                pBox->buttons().at(0)->click();
            }
            else if (auto pDialog = qobject_cast<QDialog*>(pModal)) {
                pDialog->findChildren<QRadioButton*>().at(3)->setChecked(true); // the whole tree
                pDialog->findChildren<QCheckBox*>().last()->setChecked(singleFile);
                pDialog->accept();
            }
            else if (progress()->isVisible()) {
                _shown.insert(static_cast<QProgressBar*>(progress())->text());
                if (f_during) f_during();
            }
        });
        timer.start(5);
        CtDialogs::set_no_gui(false);
        _pWin->get_ct_actions()->export_to_html();
        CtDialogs::set_no_gui(true);
        EXPECT_EQ("", _message.toStdString());
        EXPECT_FALSE(progress()->isVisible());
        EXPECT_TRUE(_pWin->get_text_view().isEnabled());
        EXPECT_FALSE(_pWin->is_user_busy());
    }
    std::string _pickDirExport;
    fs::path folder() { return target() / "long.ctbx_HTML"; }
    QTextBrowser _opened;
    QString _proposed;
    QString _name; // empty for the proposed one
};

TEST_F(HtmlProgressTest, AllTheTree)
{
    for (const bool singleFile : {false, true}) {
        SCOPED_TRACE(singleFile);
        _shown.clear();
        _opened.setSource(QUrl{});
        export_html(singleFile);
        EXPECT_GE(_shown.size(), 2u);
        for (const QString& text : _shown) EXPECT_TRUE(text.contains(" / " + QString::number(_pWin->get_tree_store().nodes_count()))) << text.toStdString();
        const fs::path made = singleFile ? target() / "long.ctbx_HTML002" : folder();
        EXPECT_EQ(made.filename().string(), fs::path{_proposed.toStdString()}.filename().string());
        EXPECT_EQ(made.string(), _opened.source().toLocalFile().toStdString());
        std::string html;
        for (const fs::path& file : fs::get_dir_entries(made)) if (file.extension() == ".html") html += read_file(file);
        for (const char* words : {"text0 of the line 29", "text399 of the line 29", "-5.png"}) EXPECT_NE(std::string::npos, html.find(words)) << words;
        EXPECT_EQ(QSize(600, 450), QImage(CtString{(made / "images" / (std::to_string(_pWin->get_tree_store().get_ct_iter_first().get_node_id()) + "-5.png")).string()}).size());
    }
}

// The user writes another name, and maybe another place
TEST_F(HtmlProgressTest, NameOfTheFolder)
{
    const fs::path other = dir() / "other";
    ASSERT_TRUE(fs::mkdir_with_parents(other.string()));
    _name = "My pages";
    export_html(false);
    EXPECT_TRUE(fs::is_regular_file(target() / "My pages" / "index.html"));
    EXPECT_FALSE(fs::exists(folder()));
    _name = CtString{(other / "v1.0 notes").string()};
    export_html(true);
    EXPECT_TRUE(fs::is_regular_file(other / "v1.0 notes" / "index.html"));
    EXPECT_EQ((other / "v1.0 notes").string(), _opened.source().toLocalFile().toStdString());
    EXPECT_EQ(other.string(), CtConfig::GetCtConfig()->pickDirExport);
}

// Nothing stays of an export that was stopped, and an older one is as it was
TEST_F(HtmlProgressTest, Stop)
{
    ASSERT_TRUE(fs::mkdir_with_parents(folder().string()));
    ASSERT_TRUE(fs::file_set_contents((folder() / "index.html").string(), "the export of before"));
    const std::vector<std::function<void()>> stops{
        [this]() { QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Escape); },
        [this]() { QTest::mouseClick(_pWin->get_status_bar().findChild<QToolButton*>("progress_stop"), Qt::LeftButton); },
        [this]() { _pWin->close(); }};
    for (size_t i = 0; i < stops.size(); ++i) {
        for (const bool singleFile : {false, true}) {
            SCOPED_TRACE(std::to_string(i) + (singleFile ? " one file" : " files"));
            export_html(singleFile, stops[i]);
            ASSERT_TRUE(_pWin and _pWin->isVisible());
            EXPECT_TRUE(_opened.source().isEmpty());
            EXPECT_EQ(1u, fs::get_dir_entries(target()).size());
            EXPECT_EQ("the export of before", read_file(folder() / "index.html"));
        }
    }
}
#endif // !_WIN32 && !__APPLE__

// ---- The drawings are printed over the same text as in the window

class CanvasPrintTest : public ExportsGuiTest
{
protected:
    void SetUp() override {
        ExportsGuiTest::SetUp();
        _rtFont = config()->rtFont;
        _pWin = open_shown(richTableDoc);
        _pWin->resize(1100, 700);
        _pWin->get_tree_view().set_cursor_safe(tree_iter());
        QApplication::processEvents();
    }
    void TearDown() override {
        config()->rtFont = _rtFont;
        close_window(_pWin);
        ExportsGuiTest::TearDown();
    }
    CtConfig* config() { return CtConfig::GetCtConfig(); }
    CtTreeIter tree_iter() { return _pWin->get_tree_store().get_ct_iter_first(); }
    CtTextView& view() { return _pWin->get_text_view(); }
    void set_content(const CtNodeContent& content, const bool isWrapped = true) {
        tree_iter().set_node_line_wrap(isWrapped);
        view().set_line_wrap(isWrapped);
        set_page(_pWin, content);
        view().finish_layout();
        QApplication::processEvents();
    }
    static void add_lines(CtNodeContent& content, const int num) {
        for (int i = 0; i < num; ++i) content.append("line " + std::to_string(i) + (0 == i % 5 ? " with many more words, so many that the line has to be wrapped in the window and also on the paper, at another word, as it happens in all the notes of real people who write a lot" : "") + "\n");
    }
    // A word with a red background
    static void add_mark(CtNodeContent& content) { content.append("MARK", {{"background", "#ff0000"}}); }
    // Where the word is, as the places of the canvases
    QRectF mark() {
        const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
        const int offset = static_cast<int>(pBuffer->get_slice(pBuffer->begin(), pBuffer->end()).find("MARK"));
        const QRect first = view().get_iter_rect(pBuffer->get_iter_at_offset(offset)), last = view().get_iter_rect(pBuffer->get_iter_at_offset(offset + 3));
        const QRectF rect = QRectF{first.united(last)}.translated(view().scroll_offset());
        const double zoom = _pWin->get_rt_zoom_scale_factor();
        return QRectF{rect.topLeft() / zoom, rect.size() / zoom};
    }
    // A green frame, 6 pixels wide, inside of this place
    static CtDrawingCanvas frame(const QRectF& rect) {
        CtDrawingCanvas canvas;
        canvas.x = rect.x();
        canvas.y = rect.y();
        canvas.width = rect.width();
        canvas.height = rect.height();
        canvas.cornerRadius = 0;
        canvas.bgOpacity = 0;
        CtDrawingStroke stroke;
        stroke.type = CtDrawingElementType::Rectangle;
        stroke.color = "#00ff00";
        stroke.lineWidth = 6;
        stroke.points = {{3, 3}, {rect.width() - 3, rect.height() - 3}};
        canvas.strokes = {stroke};
        return canvas;
    }
    struct Found { QRect red, green; };
    // What each page has of both colours
    std::vector<Found> print(const std::vector<CtDrawingCanvas>& canvases, const bool isTwice = false) {
        tree_iter().set_drawing_canvases(canvases);
        CtPrintPages pages{_pWin, CtPageSetup::load()};
        pages.add_node(tree_iter(), false);
        if (isTwice) pages.add_node(tree_iter(), false);
        std::vector<Found> ret;
        for (int page = 0; page < pages.size(); ++page) {
            QImage image{pages.paper_size().toSize(), QImage::Format_ARGB32_Premultiplied};
            image.fill(Qt::white);
            {
                CtCairo cr{image};
                pages.draw_page(cr, page);
            }
            Found found;
            for (int y = 0; y < image.height(); ++y) {
                const auto pLine = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                for (int x = 0; x < image.width(); ++x) {
                    const QRgb c = pLine[x];
                    if (qRed(c) > 200 and qGreen(c) < 60 and qBlue(c) < 60) found.red = found.red.united(QRect{x, y, 1, 1});
                    if (qGreen(c) > 200 and qRed(c) < 60 and qBlue(c) < 60) found.green = found.green.united(QRect{x, y, 1, 1});
                }
            }
            ret.push_back(found);
        }
        _picturesReduced = pages.pictures_reduced();
        return ret;
    }
    // The frame is around the red place, and not much larger
    void expect_around(const std::vector<Found>& pages) {
        int num{0};
        for (const Found& page : pages) {
            EXPECT_EQ(page.red.isNull(), page.green.isNull()) << "on the same page";
            if (page.red.isNull()) continue;
            ++num;
            EXPECT_TRUE(page.green.adjusted(-1, -1, 1, 1).contains(page.red)) << page.green.x() << "," << page.green.y() << " " << page.green.width() << "x" << page.green.height() << " around "
                                                  << page.red.x() << "," << page.red.y() << " " << page.red.width() << "x" << page.red.height();
            EXPECT_LT(page.green.width(), page.red.width() + 32);
            EXPECT_LT(page.green.height(), page.red.height() + 32);
        }
        EXPECT_EQ(1, num);
    }
    static constexpr int ROOM{9};
    CtString _rtFont;
    CtMainWin* _pWin{nullptr};
    bool _picturesReduced{false};
};

// At many places of the page, also just before and after the end of a sheet
TEST_F(CanvasPrintTest, FrameAroundAWord)
{
    for (const int lines : {0, 1, 6, 17, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 75}) {
        SCOPED_TRACE(lines);
        CtNodeContent content;
        add_lines(content, lines);
        content.append("some words before the ");
        add_mark(content);
        content.append(" and after it\n");
        add_lines(content, 4);
        set_content(content);
        expect_around(print({frame(mark().adjusted(-ROOM, -ROOM, ROOM, ROOM))}));
        if (HasFailure()) return;
    }
}

TEST_F(CanvasPrintTest, OtherLines)
{
    for (const std::map<std::string, std::string>& attributes : std::vector<std::map<std::string, std::string>>{
             {{"justification", "center"}}, {{"justification", "right"}}, {{"indent", "2"}}, {{"scale", "h1"}}}) {
        SCOPED_TRACE(attributes.begin()->first + " " + attributes.begin()->second);
        CtNodeContent content;
        add_lines(content, 7);
        content.append("words ", attributes);
        auto marked = attributes;
        marked["background"] = "#ff0000";
        content.append("MARK", marked);
        content.append(" words\n", attributes);
        set_content(content);
        expect_around(print({frame(mark().adjusted(-ROOM, -ROOM, ROOM, ROOM))}));
    }
}

// The places of the drawings are the ones without zoom. In a narrow window, or without wrapping, the lines end elsewhere
TEST_F(CanvasPrintTest, ZoomAndWidthOfTheWindow)
{
    CtNodeContent content;
    add_lines(content, 22);
    add_mark(content);
    content.append(" at the start\n");
    for (const int width : {700, 1500}) {
        for (const bool isWrapped : {true, false}) {
            for (const int zoomSteps : {0, 8, -4}) {
                SCOPED_TRACE(std::to_string(width) + " " + std::to_string(isWrapped) + " " + std::to_string(zoomSteps));
                _pWin->resize(width, 700);
                QApplication::processEvents();
                set_content(content, isWrapped);
                for (int i = 0; i < std::abs(zoomSteps); ++i) _pWin->zoom_text(zoomSteps > 0);
                view().finish_layout();
                QApplication::processEvents();
                const auto pages = print({frame(mark().adjusted(-ROOM, -ROOM, ROOM, ROOM))});
                _pWin->zoom_text(std::nullopt);
                expect_around(pages);
                if (HasFailure()) return;
            }
        }
    }
}

// In a picture, and on a row of a table that goes on on the next page
TEST_F(CanvasPrintTest, PicturesAndTables)
{
    const auto f_rect = [this](const CtAnchWidgType type) {
        for (const CtChildAnchorPtr& pAnchor : _pWin->curr_buffer()->get_child_anchors()) {
            if (pAnchor->desc.type != type and pAnchor->widget_desc(0).type != type) continue;
            return QRectF{view().get_object_host()->anchor_rect(_pWin->curr_buffer()->get_iter_at_child_anchor(pAnchor))}.translated(view().scroll_offset());
        }
        return QRectF{};
    };
    QImage image{400, 300, QImage::Format_RGB32};
    image.fill(Qt::white);
    for (int y = 200; y < 230; ++y) for (int x = 300; x < 350; ++x) image.setPixelColor(x, y, Qt::red);
    for (const int lines : {3, 25, 33, 38}) {
        SCOPED_TRACE(lines);
        CtNodeContent content;
        add_lines(content, lines);
        content.append(CtImagePng::make_desc(CtPixbuf::create(image)));
        content.append("\n");
        add_lines(content, 3);
        set_content(content);
        const QRectF picture = f_rect(CtAnchWidgType::ImagePng);
        expect_around(print({frame(QRectF{picture.x() + 300, picture.y() + 200, 50, 30}.adjusted(-ROOM, -ROOM, ROOM, ROOM))}));
        if (HasFailure()) return;
    }
    for (const size_t row : {0u, 4u, 20u, 39u}) {
        SCOPED_TRACE(row);
        CtNodeContent content;
        add_lines(content, 12);
        std::vector<std::vector<CtCellContent>> cells(40, std::vector<CtCellContent>(2));
        for (size_t i = 0; i < cells.size(); ++i) cells[i][0].textSpans.emplace_back(CtString{"row " + std::to_string(i)}, i == row ? std::map<std::string, std::string>{{"background", "#ff0000"}} : std::map<std::string, std::string>{});
        content.append(CtTableOps::make_table(cells, 100));
        content.append("\n");
        set_content(content);
        const auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_child_anchor(_pWin->curr_buffer()->get_child_anchors().at(0))));
        ASSERT_TRUE(pTable);
        const QRectF table = f_rect(CtAnchWidgType::TableRich);
        const CtTextView* const pCell = pTable->get_cell_view(row, 0);
        const QRectF cell{table.topLeft() + pCell->mapTo(pTable, QPoint{0, 0}), pCell->size()};
        // the text takes a part of its cell
        const std::vector<Found> pages = print({frame(cell.adjusted(-ROOM, -ROOM, ROOM, ROOM))});
        // the header is above each part of the table, and the drawing only above the first one
        int num{0};
        for (const Found& page : pages) {
            if (page.green.isNull()) continue;
            ++num;
            EXPECT_TRUE(page.green.contains(page.red)) << page.green.y() << " " << page.green.height() << " around " << page.red.y() << " " << page.red.height();
            EXPECT_LT(page.green.height(), page.red.height() + 40);
        }
        EXPECT_EQ(1, num);
        if (HasFailure()) return;
    }
}

// After the end of the text, and in a page without text. The next page starts below it
TEST_F(CanvasPrintTest, BelowTheText)
{
    for (const int lines : {0, 2, 36}) {
        SCOPED_TRACE(lines);
        CtNodeContent content;
        add_lines(content, lines);
        set_content(content);
        const double end = view().document()->size().height();
        CtDrawingCanvas first = frame({100, end + 50, 100, 60}), second = frame({300, end + 90, 100, 60});
        second.strokes[0].color = "#ff0000";
        const std::vector<Found> pages = print({first, second}, true/*isTwice*/);
        int num{0};
        for (const Found& page : pages) {
            EXPECT_EQ(page.red.isNull(), page.green.isNull());
            if (page.red.isNull()) continue;
            ++num;
            // one beside the other as in the window. Two times on one page they are together in these places
            EXPECT_NEAR(150, page.red.left() - page.green.left(), 3);
            EXPECT_GT(page.red.bottom(), page.green.bottom());
        }
        EXPECT_GE(num, 1);
    }
}

// Higher and wider than the paper: all of it is printed, inside the paper
TEST_F(CanvasPrintTest, LargerThanThePaper)
{
    CtNodeContent content;
    add_lines(content, 90);
    set_content(content);
    const std::vector<Found> pages = print({frame({20, 300, 3000, 1900})});
    EXPECT_TRUE(_picturesReduced);
    int num{0};
    for (const Found& page : pages) num += page.green.isNull() ? 0 : 1;
    EXPECT_GE(num, 1);
    const QSize paper = QPageLayout{CtPageSetup::load()}.fullRect(QPageLayout::Point).size().toSize();
    for (const Found& page : pages) EXPECT_TRUE(page.green.isNull() or (page.green.left() > 0 and page.green.right() < paper.width() - 1));
    // one that is only too high goes on on the next sheet
    const std::vector<Found> high = print({frame({20, 300, 300, 1900})});
    num = 0;
    for (const Found& page : high) num += page.green.isNull() ? 0 : 1;
    EXPECT_GE(num, 2);
}
