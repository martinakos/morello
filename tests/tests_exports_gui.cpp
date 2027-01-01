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
#include "tests_gui_common.h"
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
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
    EXPECT_GT(green, 50000);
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
            QFile file{url.path(QUrl::FullyDecoded)};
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
