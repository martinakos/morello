/*
 * tests_ocr_gui.cpp
 *
 * Tests of the application while it reads the text in images: the reading is background
 * work and must leave the user interface as fluid as without it, on every system.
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

#include "ct_dialogs.h"
#include "ct_find.h"
#include "ct_image.h"
#include "ct_ocr.h"
#include "ct_tool_strip.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "tests_gui_common.h"
#include <QBuffer>
#include <QDir>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QTemporaryDir>
#include <algorithm>
#include <functional>
#include <thread>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/resource.h>
#if defined(__linux__)
#include <malloc.h>
#include <sched.h>
#elif defined(__APPLE__)
#include <pthread.h>
#endif
#endif

namespace {

constexpr int kNodesWithImages{3};
constexpr int kImagesPerNode{10};
constexpr int kImages{kNodesWithImages * kImagesPerNode};

// scripts/ci_report_tests.py shows these lines
void print_measure(const std::string& text)
{
    std::cout << "[ MEASURE  ] " << text << std::endl;
}

double now_ms()
{
    return static_cast<double>(ct_monotonic_usec()) / 1000.0;
}

// Processor time used so far by all the threads of the program
double process_cpu_ms()
{
#if defined(_WIN32)
    FILETIME creation, exit, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user);
    auto f_ms = [](const FILETIME& ft) {
        return ((static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime) / 10000.0;
    };
    return f_ms(kernel) + f_ms(user);
#else
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    auto f_ms = [](const struct timeval& tv) { return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0; };
    return f_ms(usage.ru_utime) + f_ms(usage.ru_stime);
#endif
}

#ifndef __APPLE__ // it has no way to do this
// Leave the user interface and the reading of the images on one processor core, the worst
// case for the user interface
bool share_one_core()
{
#if defined(_WIN32)
    return SetProcessAffinityMask(GetCurrentProcess(), 1);
#else
    // the core that the reading of the images uses
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(std::thread::hardware_concurrency() - 1, &cpuset);
    // all the threads, as on a computer with one core: also the ones that Qt keeps to draw pictures
    for (const QString& thread : QDir{"/proc/self/task"}.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (0 != sched_setaffinity(thread.toInt(), sizeof(cpu_set_t), &cpuset)) return false;
    }
    return true;
#endif
}
#endif

struct Times
{
    std::vector<double> ms;

    double percentile(const double fraction) const
    {
        if (ms.empty()) return 0;
        std::vector<double> sorted{ms};
        std::sort(sorted.begin(), sorted.end());
        return sorted[std::min(sorted.size() - 1, static_cast<size_t>(fraction * sorted.size()))];
    }
    std::string str() const
    {
        return ct_format("{} times, median {:.1f} ms, 95% {:.1f} ms, 99% {:.1f} ms, longest {:.1f} ms",
                           ms.size(), percentile(0.5), percentile(0.95), percentile(0.99), percentile(1));
    }
};

// Nodes full of screenshots, none of them read yet, after one to type in
void make_document(CtMainWin* pWin, const fs::path& filepath, const int nodesWithImages)
{
    // a page of text as large as a usual screenshot, made of the small test images
    QImage page{1200, 800, QImage::Format_RGB32};
    page.fill(Qt::white);
    {
        QPainter painter{&page};
        int y{0};
        for (const char* name : {"ocr_test_hello.png", "ocr_test_invoice.png", "ocr_test_mixed.png", "ocr_test_dark_bg.png", "ocr_test_colored.png"}) {
            const QImage part{QString::fromStdString(UT::unitTestsDataDir + "/" + name)};
            for (const int x : {0, 600}) painter.drawImage(x, y, part);
            y += part.height();
        }
    }
    const auto f_node = [&](const int id, const std::string& name, const CtNodeContent& content) {
        CtNodeData nodeData;
        nodeData.nodeId = id;
        nodeData.name = name;
        nodeData.pTextBuffer = pWin->get_new_text_buffer();
        buildBufferFromContent(content, nodeData.pTextBuffer);
        pWin->get_tree_store().append_node(nodeData);
        pWin->get_ct_storage()->pending_new_db_node(id);
    };
    CtNodeContent content;
    content.insertText(0, "typing\n", {});
    f_node(1, "typing", content);
    for (int node = 0; node < nodesWithImages; ++node) {
        CtNodeContent images;
        for (int image = 0; image < kImagesPerNode; ++image) {
            page.setPixelColor(1199, 799, QColor{node, image, 0}); // each picture is another one
            QByteArray png;
            QBuffer buffer{&png};
            page.save(&buffer, "PNG");
            CtWidgetDesc desc{CtAnchWidgType::ImagePng};
            desc.contentData = png.toBase64().toStdString();
            images.insertWidget(image, desc);
        }
        f_node(2 + node, ct_format("images{}", node), images);
    }
    ASSERT_TRUE(pWin->file_save_as(filepath));
}

// Without using the processor while there is nothing to do
void run_events_once()
{
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents();
    std::this_thread::sleep_for(std::chrono::microseconds{300});
}

void run_events_for(const double ms)
{
    const double end = now_ms() + ms;
    while (now_ms() < end) run_events_once();
}

bool run_events_until(const double timeoutMs, const std::function<bool()>& f_done)
{
    const double end = now_ms() + timeoutMs;
    while (not f_done()) {
        if (now_ms() > end) return false;
        run_events_once();
    }
    return true;
}

void draw_now(CtMainWin* pWin)
{
    QCoreApplication::processEvents();
    pWin->get_text_view().viewport()->repaint();
}

// How long the user waits for each character typed to be on the screen. A key is pressed every
// 16 ms, also while the user interface is busy: the wait counts from there
void type_for(CtMainWin* pWin, const double ms, Times& times, const std::function<bool()>& f_go_on = []{ return true; })
{
    const double end = now_ms() + ms;
    double keyPress = now_ms();
    int typed{0};
    while (now_ms() < end and f_go_on()) {
        while (now_ms() < keyPress) run_events_once();
        GuiEventSimulator::simulate_char_typed(&pWin->get_text_view(), ++typed % 60 ? 'x' : '\n');
        draw_now(pWin);
        times.ms.push_back(now_ms() - keyPress);
        keyPress = std::max(keyPress + 16, now_ms());
    }
}

// How long the user waits for each node selected to be on the screen
void switch_nodes(CtMainWin* pWin, const int rounds, Times& times)
{
    for (int i = 0; i < rounds * (1 + kNodesWithImages); ++i) {
        const CtTreeIter treeIter = pWin->get_tree_store().get_node_from_node_id(1 + (i + 1) % (1 + kNodesWithImages));
        const double start = now_ms();
        pWin->get_tree_view().set_cursor_safe(treeIter);
        draw_now(pWin);
        times.ms.push_back(now_ms() - start);
        run_events_for(50);
    }
}

int count_read(CtMainWin* pWin, std::string* pWrongText = nullptr)
{
    int numRead{0};
    for (int node = 0; node < kNodesWithImages; ++node) {
        for (const PlacedObject& object : objects_of(pWin->get_tree_store().get_node_from_node_id(2 + node))) {
            if (object.desc.getProperty("ocr_boxes").empty()) continue;
            ++numRead;
            const std::string text = object.desc.getProperty("ocr_text");
            if (pWrongText and std::string::npos == text.find("12345")) *pWrongText = text;
        }
    }
    return numRead;
}

// The scan starts 3 s after the document is open
bool wait_scan_start(CtMainWin* pWin)
{
    return run_events_until(60000, [&]{
        const CtOcrScan* const pOcrScan = pWin->get_ocr_scan();
        return pOcrScan->total_count() == static_cast<size_t>(kImages) and pOcrScan->pending_count() < static_cast<size_t>(kImages);
    });
}

// The longest pause that is not noticed as a stutter
constexpr double kNoticeableMs{100};

void expect_as_fluid(const char* what, const Times& without, const Times& during)
{
    print_measure(ct_format("{} without a scan: {}", what, without.str()));
    print_measure(ct_format("{} during a scan: {}", what, during.str()));
    // one more frame at 60 per second, at most, on machines where drawing is slow already
    EXPECT_LE(during.percentile(0.5), without.percentile(0.5) + 8);
    EXPECT_LE(during.percentile(0.95), without.percentile(0.95) + 16);
    EXPECT_LE(during.percentile(0.99), std::max(kNoticeableMs, without.percentile(0.99) + 16));
}

std::string test_picture(const char* name)
{
    return CtBase64::encode(fs::file_get_contents(UT::unitTestsDataDir + "/" + name));
}

// A copy of the models, to damage it
class ModelsCopy
{
public:
    ModelsCopy()
    {
        EXPECT_TRUE(_dir.isValid());
        for (const QFileInfo& info : QDir{QString::fromStdString(CtOcrReader::model_dir())}.entryInfoList(QDir::Files)) {
            EXPECT_TRUE(QFile::copy(info.filePath(), _dir.filePath(info.fileName())));
        }
    }
    std::string dir() const { return _dir.path().toStdString(); }
    QStringList names() const { return QDir{_dir.path()}.entryList(QDir::Files); }
    void remove(const QString& name) { EXPECT_TRUE(QFile::remove(_dir.filePath(name))); }
    void cut_in_half(const QString& name)
    {
        QFile file{_dir.filePath(name)};
        EXPECT_TRUE(file.resize(file.size() / 2));
    }
    void repair(const QString& name)
    {
        (void)QFile::remove(_dir.filePath(name));
        EXPECT_TRUE(QFile::copy(QString::fromStdString(CtOcrReader::model_dir()) + "/" + name, _dir.filePath(name)));
    }

private:
    QTemporaryDir _dir{QDir::tempPath() + "/ct_models_XXXXXX"};
};

std::string to_content(const QImage& image)
{
    QByteArray png;
    QBuffer buffer{&png};
    image.save(&buffer, "PNG");
    return png.toBase64().toStdString();
}

// One line of text, from one end of the picture to the other
std::string long_text_picture(const int width, const int height)
{
    const int length = std::max(width, height), thickness = std::min(width, height);
    QImage image{width, height, QImage::Format_RGB32};
    image.fill(Qt::white);
    QPainter painter{&image};
    QFont font;
    font.setPixelSize(thickness * 7 / 10);
    painter.setFont(font);
    if (height > width) {
        painter.translate(width, 0);
        painter.rotate(90);
    }
    painter.drawText(QRect{0, 0, length, thickness}, Qt::AlignVCenter, QString{"HELLO world 123 "}.repeated(length / thickness));
    painter.end();
    return to_content(image);
}

} // namespace

// Reads pictures without a window
class OcrReaderTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        if (not CtOcrReader::is_available()) GTEST_SKIP() << "OCR models not available";
    }
    static CtOcrData read(const std::string& content, const std::string& modelDir = CtOcrReader::model_dir())
    {
        CtOcrData ret;
        bool done{false};
        CtOcrReader reader{modelDir, [&](int64_t, const std::string&, const CtOcrData& data) { ret = data; done = true; },
                           [&]() { ADD_FAILURE() << "the models do not work"; done = true; }};
        reader.enqueue(1, content);
        EXPECT_TRUE(reader.is_pending(1, content));
        EXPECT_TRUE(run_events_until(30000, [&]{ return done; }));
        EXPECT_FALSE(reader.is_pending(1, content));
        return ret;
    }
    static void expect_words(const char* name, const std::vector<std::string>& words, const int lines)
    {
        const CtOcrData data = read(test_picture(name));
        const std::string text = data.text;
        for (const std::string& word : words) EXPECT_NE(std::string::npos, text.find(word)) << name << ": " << word << " not in: " << text;
        if (lines > 0) {
            EXPECT_EQ(lines, std::count(data.boxes.begin(), data.boxes.end(), ';'));
        }
    }
};

TEST_F(OcrReaderTest, SimpleText)        { expect_words("ocr_test_hello.png", {"Hello", "World"}, 0); }
TEST_F(OcrReaderTest, MultiLineDocument) { expect_words("ocr_test_invoice.png", {"Invoice", "12345", "January", "2025", "42.50"}, 3); }
TEST_F(OcrReaderTest, MixedSizes)        { expect_words("ocr_test_mixed.png", {"Error", "404", "Page Not Found", "URL"}, 3); }
TEST_F(OcrReaderTest, DarkBackground)    { expect_words("ocr_test_dark_bg.png", {"Dark", "Background", "Text"}, 0); }
TEST_F(OcrReaderTest, ColoredText)       { expect_words("ocr_test_colored.png", {"Warning", "Check", "Input"}, 0); }

TEST_F(OcrReaderTest, PictureWithoutText)
{
    QImage blank{300, 100, QImage::Format_RGB32};
    blank.fill(Qt::white);
    QByteArray png;
    QBuffer buffer{&png};
    blank.save(&buffer, "PNG");
    const CtOcrData data = read(png.toBase64().toStdString());
    EXPECT_EQ("", std::string{data.text});
    EXPECT_EQ("300,100", data.boxes);
}

// More than Qt reads without the limit of the program
TEST_F(OcrReaderTest, VeryLargePicture)
{
    QImage image = large_image();
    {
        const QImage small{QString::fromStdString(UT::unitTestsDataDir + "/ocr_test_hello.png")};
        QPainter painter{&image};
        painter.drawImage(QRect{QPoint{0, 0}, small.size().scaled(image.size(), Qt::KeepAspectRatio)}, small);
    }
    const CtOcrData data = read(to_content(image));
    EXPECT_NE(std::string::npos, std::string{data.text}.find("Hello")) << data.text;
    EXPECT_EQ(0u, data.boxes.find("9000,8000;")) << data.boxes;
}

TEST_F(OcrReaderTest, BrokenPictureIsNotTriedAgain)
{
    const CtOcrData data = read(CtBase64::encode("this is no picture"));
    EXPECT_EQ("", std::string{data.text});
    EXPECT_EQ("0,0", data.boxes);
}

// The library cannot draw a line of text of more than 32767 pixels
TEST_F(OcrReaderTest, VeryLongTextDoesNotStopTheOthers)
{
    std::vector<CtOcrData> results;
    CtOcrReader reader{CtOcrReader::model_dir(), [&](int64_t, const std::string&, const CtOcrData& data) { results.push_back(data); },
                       []() { ADD_FAILURE() << "the models do not work"; }};
    reader.enqueue(1, long_text_picture(33000, 20));
    reader.enqueue(2, long_text_picture(60, 40000));
    reader.enqueue(3, test_picture("ocr_test_invoice.png"));
    EXPECT_TRUE(run_events_until(60000, [&]{ return 3u == results.size(); }));
    ASSERT_EQ(3u, results.size());
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ("", std::string{results[i].text});
        EXPECT_EQ("0,0", results[i].boxes);
    }
    EXPECT_NE(std::string::npos, std::string{results[2].text}.find("12345"));
}

TEST_F(OcrReaderTest, ThinPictures)
{
    for (const QSize& size : {QSize{1, 1}, QSize{1, 300}, QSize{300, 1}, QSize{2, 2}, QSize{2, 300}, QSize{300, 2}}) {
        QImage image{size, QImage::Format_RGB32};
        image.fill(Qt::black);
        const CtOcrData data = read(to_content(image));
        EXPECT_EQ("", std::string{data.text});
        EXPECT_EQ(ct_format("{},{}", size.width(), size.height()), data.boxes);
    }
}

TEST_F(OcrReaderTest, BoxesTellWhereEachLineIs)
{
    const CtOcrData data = read(test_picture("ocr_test_invoice.png"));
    const QStringList parts = QString::fromStdString(data.boxes).split(';');
    const QImage image{QString::fromStdString(UT::unitTestsDataDir + "/ocr_test_invoice.png")};
    ASSERT_EQ(4, parts.size());
    EXPECT_EQ(QString("%1,%2").arg(image.width()).arg(image.height()), parts[0]);
    int expectedStart{0};
    for (int i = 1; i < parts.size(); ++i) {
        const QStringList numbers = parts[i].split(',');
        ASSERT_EQ(10, numbers.size());
        // the lines follow each other in the text, with a space between them
        EXPECT_EQ(expectedStart, numbers[0].toInt());
        expectedStart = numbers[1].toInt() + 1;
    }
    EXPECT_EQ(CtOffset::num_chars(data.text) + 1, expectedStart);
}

TEST_F(OcrReaderTest, ModelsInAnotherFolder)
{
    const ModelsCopy models;
    const std::string text = read(test_picture("ocr_test_invoice.png"), models.dir()).text;
    EXPECT_NE(std::string::npos, text.find("12345")) << "got: " << text;
}

TEST_F(OcrReaderTest, NotAvailableWithoutOneOfTheFiles)
{
    ModelsCopy models;
    EXPECT_TRUE(CtOcrReader::is_available(models.dir()));
    const QStringList names = models.names();
    ASSERT_EQ(7, names.size());
    for (const QString& name : names) {
        models.remove(name);
        EXPECT_FALSE(CtOcrReader::is_available(models.dir())) << name.toStdString();
        models.repair(name);
    }
}

TEST_F(OcrReaderTest, DamagedFilesGiveAnErrorAndNoResult)
{
    ModelsCopy models;
    const std::string content = test_picture("ocr_test_hello.png");
    for (const QString& name : models.names()) {
        models.cut_in_half(name);
        int results{0}, failures{0};
        CtOcrReader reader{models.dir(), [&](int64_t, const std::string&, const CtOcrData&) { ++results; }, [&]() { ++failures; }};
        reader.enqueue(1, content);
        reader.enqueue(2, content);
        EXPECT_TRUE(run_events_until(30000, [&]{ return results + failures > 0; }));
        // nothing waits for ever
        reader.enqueue(3, content);
        run_events_for(50);
        EXPECT_EQ(0, results) << name.toStdString();
        EXPECT_EQ(1, failures) << name.toStdString();
        EXPECT_TRUE(reader.has_failed());
        EXPECT_EQ(0u, reader.pending_count());
        models.repair(name);
    }
}

TEST_F(OcrReaderTest, TheSamePictureWaitsOnce)
{
    int done{0};
    CtOcrReader reader{CtOcrReader::model_dir(), [&](int64_t, const std::string&, const CtOcrData&) { ++done; }, []() { ADD_FAILURE() << "the models do not work"; }};
    const std::string content = test_picture("ocr_test_hello.png");
    for (int i = 0; i < 3; ++i) reader.enqueue(1, content, 2 == i/*priority*/);
    reader.enqueue(2, content);
    EXPECT_EQ(2u, reader.pending_count());
    EXPECT_TRUE(run_events_until(30000, [&]{ return 0u == reader.pending_count(); }));
    EXPECT_EQ(2, done);
}

class OcrScanGui : public GuiTest
{
protected:
    void SetUp() override
    {
        if (not CtOcrReader::is_available()) GTEST_SKIP() << "OCR models not available";
        // a window with its user interface: without it no image is read
        _pWin = _app.create_window(false/*no_gui*/);
        _pWin->setWindowState(Qt::WindowNoState);
        _pWin->resize(900, 600);
        _pWin->show();
    }
    void TearDown() override
    {
        if (_pWin) close_window(_pWin);
    }
    void open_scan_document(const int nodesWithImages = kNodesWithImages)
    {
        ASSERT_TRUE(_dir.isValid());
        const fs::path filepath = fs::path{_dir.path().toStdString()} / "ocr_scan.ctbx";
        CtMainWin* const pMaker = new_window();
        make_document(pMaker, filepath, nodesWithImages);
        close_window(pMaker);
        ASSERT_TRUE(_pWin->file_open(filepath, "typing", ""));
        ASSERT_TRUE(_pWin->curr_tree_iter());
        ASSERT_EQ("typing", std::string{_pWin->curr_tree_iter().get_node_name()});
        _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->end());
    }
    void close_now()
    {
        close_window(_pWin);
        _pWin = nullptr;
    }

    QTemporaryDir _dir;
    CtMainWin* _pWin{nullptr};
};

TEST_F(OcrScanGui, TypingIsAsFluidDuringAScan)
{
    open_scan_document();
    Times without, during;
    type_for(_pWin, 2000, without);
    ASSERT_TRUE(wait_scan_start(_pWin));
    type_for(_pWin, 6000, during, [&]{ return _pWin->get_ocr_scan()->pending_count() > 0; });
    ASSERT_GT(during.ms.size(), 50u);
    expect_as_fluid("typing", without, during);
}

TEST_F(OcrScanGui, SwitchingNodesIsAsFluidDuringAScan)
{
    open_scan_document();
    Times first, without, during;
    switch_nodes(_pWin, 1, first); // loads the nodes
    switch_nodes(_pWin, 3, without);
    ASSERT_EQ(0u, _pWin->get_ocr_scan()->total_count()) << "the scan started too early to compare";
    ASSERT_TRUE(wait_scan_start(_pWin));
    switch_nodes(_pWin, 6, during);
    ASSERT_GT(_pWin->get_ocr_scan()->pending_count(), 0u) << "the scan ended too early to compare";
    expect_as_fluid("switching nodes", without, during);
}

TEST_F(OcrScanGui, ScanUsesOneCoreAndReadsAllImages)
{
    open_scan_document();
    ASSERT_TRUE(wait_scan_start(_pWin));
    const double cpuStart = process_cpu_ms();
    const double start = now_ms();
    const size_t pendingStart = _pWin->get_ocr_scan()->pending_count();
    ASSERT_TRUE(run_events_until(120000, [&]{ return _pWin->get_ocr_scan()->pending_count() == 0; }));
    const double elapsed = now_ms() - start;
    const double cpu = process_cpu_ms() - cpuStart;
    print_measure(ct_format("{} images, {:.0f} ms each, {:.2f} cores used", pendingStart, elapsed / static_cast<double>(pendingStart), cpu / elapsed));
    // the rest is the user interface, which shows the progress
    EXPECT_LE(cpu / elapsed, 1.25);

    std::string wrongText;
    EXPECT_EQ(kImages, count_read(_pWin, &wrongText));
    EXPECT_EQ("", wrongText);
    const auto labels = _pWin->get_status_bar().findChildren<QLabel*>();
    const QString expected = QString("OCR: %1/%1").arg(kImages);
    EXPECT_TRUE(std::any_of(labels.begin(), labels.end(), [&](const QLabel* pLabel) { return pLabel->text() == expected; }));
    // the text is in the file already, and the modification time of the pages is the one of the user
    EXPECT_FALSE(_pWin->get_file_save_needed());
    const auto missing = _pWin->get_ct_storage()->get_storage_entity()->get_nodes_with_images_missing_ocr();
    ASSERT_TRUE(missing.has_value());
    EXPECT_TRUE(missing->empty());
    EXPECT_EQ(0, _pWin->get_tree_store().get_node_from_node_id(2).get_node_modification_time());
    // nothing is left to read
    _pWin->get_ocr_scan()->read_all(false/*again*/);
    run_events_for(200);
    EXPECT_EQ(0u, _pWin->get_ocr_scan()->pending_count());
    // unless it is asked for
    _pWin->get_ct_actions()->reocr_all_images();
    EXPECT_TRUE(run_events_until(10000, [&]{ return _pWin->get_ocr_scan()->pending_count() == kImages; }));
}

TEST_F(OcrScanGui, NewPictureIsReadAndUndoKeepsTheText)
{
    open_scan_document(0);
    run_events_for(3200); // the first scan, that finds nothing
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    CtWidgetDesc desc{CtAnchWidgType::ImagePng};
    desc.contentData = test_picture("ocr_test_invoice.png");
    _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Other, "Insert image", [&]() { (void)insertObject(pBuffer, pBuffer->get_iter_at_offset(4), desc); });
    const auto f_text = [&]() {
        const std::vector<PlacedObject> objects = objects_of(_pWin->curr_tree_iter());
        return objects.empty() ? std::string{"no picture"} : std::string{objects.front().desc.getProperty("ocr_text")};
    };
    EXPECT_EQ("", f_text());
    EXPECT_TRUE(run_events_until(30000, [&]{ return std::string::npos != f_text().find("12345"); })) << f_text();
    // Undo builds the page again from the data
    pBuffer->place_cursor(pBuffer->end());
    GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), "abc");
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_NE(std::string::npos, f_text().find("12345")) << f_text();
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ("no picture", f_text());
}

// It is not tried again at each start
TEST_F(OcrScanGui, PictureThatCannotBeReadIsReadOnce)
{
    open_scan_document(0);
    const fs::path filepath = _pWin->get_ct_storage()->get_file_path();
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    CtWidgetDesc desc{CtAnchWidgType::ImagePng};
    desc.contentData = long_text_picture(33000, 20);
    _pWin->text_change(_pWin->get_text_view(), CtMainWin::TextChange::Other, "Insert image", [&]() { (void)insertObject(pBuffer, pBuffer->get_iter_at_offset(4), desc); });
    const auto f_boxes = [&]() {
        const std::vector<PlacedObject> objects = objects_of(_pWin->curr_tree_iter());
        return objects.empty() ? std::string{"no picture"} : std::string{objects.front().desc.getProperty("ocr_boxes")};
    };
    EXPECT_EQ("", f_boxes());
    EXPECT_TRUE(run_events_until(30000, [&]{ return "0,0" == f_boxes(); })) << f_boxes();
    ASSERT_TRUE(_pWin->file_save(false));
    close_now();
    _pWin = _app.create_window(false/*no_gui*/);
    ASSERT_TRUE(_pWin->file_open(filepath, "typing", ""));
    EXPECT_EQ("0,0", f_boxes());
    const auto missing = _pWin->get_ct_storage()->get_storage_entity()->get_nodes_with_images_missing_ocr();
    ASSERT_TRUE(missing.has_value());
    EXPECT_TRUE(missing->empty());
}

TEST_F(OcrScanGui, DamagedModels)
{
    const QString damaged{"PP_LCNet_x0_25_textline_ori.bin"};
    ModelsCopy models;
    models.cut_in_half(damaged);
    CtOcrScan* const pScan = _pWin->get_ocr_scan();
    pScan->set_model_dir(models.dir());
    open_scan_document();

    std::vector<QString> errors;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (not pBox) return;
        errors.push_back(pBox->text());
        pBox->buttons().at(0)->click();
    });
    timer.start(10);
    CtDialogs::set_no_gui(false);
    auto noGuiGuard = scope_guard([](void*) { CtDialogs::set_no_gui(true); });
    const auto f_progress = [&]() {
        for (const QLabel* pLabel : _pWin->get_status_bar().findChildren<QLabel*>()) {
            if (pLabel->text().startsWith("OCR:")) return pLabel->text().toStdString();
        }
        return std::string{};
    };

    // The scan of the document when it is opened: it ends, and does not say that it has read the pictures
    const std::string allRead = ct_format("OCR: {}/{}", kImages, kImages);
    bool started{false}, saidAllRead{false};
    EXPECT_TRUE(run_events_until(30000, [&]{
        started = started or pScan->pending_count() > 0;
        saidAllRead = saidAllRead or f_progress() == allRead;
        return started and 0u == pScan->pending_count();
    }));
    run_events_for(300);
    EXPECT_FALSE(saidAllRead);
    EXPECT_EQ("", f_progress());
    EXPECT_EQ(0u, pScan->pending_count());
    EXPECT_EQ(0, count_read(_pWin));
    // and it does not interrupt the user
    EXPECT_TRUE(errors.empty());

    // The commands of the user say what is wrong, each time
    CtActions* const pActions = _pWin->get_ct_actions();
    _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_node_from_node_id(2));
    pActions->curr_image_anchor = dynamic_cast<CtImagePng*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_offset(0)));
    ASSERT_TRUE(pActions->curr_image_anchor);
    pActions->image_ocr();
    EXPECT_TRUE(run_events_until(10000, [&]{ return 1u == errors.size(); }));
    pActions->reocr_all_images();
    EXPECT_TRUE(run_events_until(10000, [&]{ return 2u == errors.size(); }));
    run_events_for(300);
    ASSERT_EQ(2u, errors.size());
    for (const QString& error : errors) EXPECT_TRUE(error.contains(QString::fromStdString(models.dir()))) << error.toStdString();
    EXPECT_EQ("", f_progress());
    EXPECT_EQ(0, count_read(_pWin));

    // With the files repaired they work again
    models.repair(damaged);
    pActions->image_ocr();
    EXPECT_TRUE(run_events_until(30000, [&]{ return 1 == count_read(_pWin); }));
    EXPECT_EQ(2u, errors.size());
}

// A document whose first page has a table with a picture in its last cell
class OcrInTableGui : public OcrScanGui
{
protected:
    static constexpr int TABLE{3};
    void open_table_document(const bool withPicture)
    {
        _filepath = fs::path{_dir.path().toStdString()} / "ocr_table.ctbx";
        CtMainWin* const pMaker = new_window();
        make_document(pMaker, _filepath, 0);
        ASSERT_TRUE(pMaker->file_open(_filepath, "typing", ""));
        CtCellContent cell, last;
        cell.textSpans.push_back(CtTextSpan{CtString{"word"}});
        last = cell;
        if (withPicture) {
            CtWidgetDesc picture{CtAnchWidgType::ImagePng};
            picture.contentData = test_picture("ocr_test_invoice.png");
            picture.setProperty("char_offset", "4");
            last.embeddedWidgets.push_back(picture);
        }
        ASSERT_TRUE(insert_rich_table(pMaker, {{cell, cell}, {cell, last}}, 400, TABLE));
        pMaker->update_window_save_needed(CtSaveNeededUpdType::nbuf, false/*new_machine_state*/);
        pMaker->get_ct_actions()->file_save();
        ASSERT_FALSE(pMaker->get_file_save_needed());
        close_window(pMaker);
        open_it();
    }
    void open_it()
    {
        ASSERT_TRUE(_pWin->file_open(_filepath, "typing", ""));
        ASSERT_TRUE(table());
    }
    CtTableRich* table() { return dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_offset(TABLE))); }
    CtImagePng* picture()
    {
        for (const CtChildAnchorPtr& pAnchor : table()->get_cell_buffer(1, 1)->get_child_anchors()) {
            if (auto pPicture = dynamic_cast<CtImagePng*>(pAnchor->pObject.get())) return pPicture;
        }
        return nullptr;
    }
    std::string text() { return picture() ? std::string{picture()->get_ocr_text()} : std::string{"no picture"}; }
    bool is_read() { return std::string::npos != text().find("12345"); }
    std::vector<int64_t> missing_in_file() { return _pWin->get_ct_storage()->get_storage_entity()->get_nodes_with_images_in_tables_missing_ocr(); }

    fs::path _filepath;
};

TEST_F(OcrInTableGui, IsReadWhenOpenedAndSaved)
{
    open_table_document(true/*withPicture*/);
    EXPECT_EQ("", text());
    EXPECT_EQ(1u, missing_in_file().size());
    ASSERT_TRUE(run_events_until(30000, [&]{ return is_read(); })) << text();
    // It is not a change of the user, and it is saved without asking
    EXPECT_FALSE(_pWin->get_file_save_needed());
    EXPECT_TRUE(_pWin->file_save_ask_user()); // as when the window is closed
    close_now();
    _pWin = _app.create_window(false/*no_gui*/);
    open_it();
    EXPECT_TRUE(is_read()) << text();
    EXPECT_TRUE(missing_in_file().empty());
    // Search finds it
    CtFinder::Where where;
    where.image_texts = true;
    std::vector<CtFindMatch> matches = CtFinder{CtSearchOptions{}, "12345"}.in_content(buildContentFromBuffer(_pWin->curr_buffer()), where);
    ASSERT_EQ(1u, matches.size());
    EXPECT_TRUE(matches.front().in_cell());
    matches.front().node_id = _pWin->curr_tree_iter().get_node_id();
    _pWin->get_ct_actions()->find_show_match(matches.front());
    EXPECT_GE(picture()->get_highlight_display_y(), 0);
}

TEST_F(OcrInTableGui, ReadAgain)
{
    open_table_document(true/*withPicture*/);
    ASSERT_TRUE(run_events_until(30000, [&]{ return is_read(); }));
    // as it was before it was read
    picture()->set_ocr_text("");
    picture()->set_ocr_boxes("");
    _pWin->get_ct_actions()->curr_image_anchor = picture();
    _pWin->get_ct_actions()->image_ocr();
    EXPECT_TRUE(run_events_until(30000, [&]{ return is_read(); })) << text();
    picture()->highlight_ocr_match(0, static_cast<int>(picture()->get_ocr_text().size()));
    EXPECT_GE(picture()->get_highlight_display_y(), 0);
}

TEST_F(OcrInTableGui, NewPictureIsReadAndUndoKeepsTheText)
{
    open_table_document(false/*withPicture*/);
    run_events_for(3200); // the first scan, that finds nothing
    _pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    table()->set_current_row_column(1, 1);
    table()->grab_focus();
    QApplication::processEvents();
    CtTextView* const pCell = table()->get_cell_view(1, 1);
    CtWidgetDesc desc{CtAnchWidgType::ImagePng};
    desc.contentData = test_picture("ocr_test_invoice.png");
    _pWin->text_change(*pCell, CtMainWin::TextChange::Other, "Insert image", [&]() { (void)insertObject(pCell->get_buffer(), pCell->get_buffer()->get_iter_at_offset(4), desc); });
    EXPECT_EQ("", text());
    const size_t numSteps = _pWin->get_command_bridge()->getUndoStackDescriptions().size();
    ASSERT_TRUE(run_events_until(30000, [&]{ return is_read(); })) << text();
    // Typing and its undo
    pCell->get_buffer()->place_cursor(pCell->get_buffer()->end());
    GuiEventSimulator::simulate_text_typed(pCell, "abc");
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_TRUE(is_read()) << text();
    // The text that was read is no step of its own
    EXPECT_EQ(numSteps, _pWin->get_command_bridge()->getUndoStackDescriptions().size());
    _pWin->get_ct_actions()->requested_step_ahead();
    EXPECT_TRUE(is_read()) << text();
    _pWin->get_ct_actions()->requested_step_back();
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ("no picture", text());
    _pWin->get_ct_actions()->requested_step_ahead();
    EXPECT_TRUE(run_events_until(30000, [&]{ return is_read(); })) << text();
}

// Scan Text and Highlight Text of the tool strip
TEST_F(OcrScanGui, PictureTab)
{
    open_scan_document(0);
    run_events_for(3200); // the first scan, that finds nothing
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    CtWidgetDesc desc{CtAnchWidgType::ImagePng};
    desc.contentData = test_picture("ocr_test_invoice.png");
    // as if it had been read, with nothing found
    desc.setProperty("ocr_boxes", "10,10;");
    (void)insertObject(pBuffer, pBuffer->get_iter_at_offset(4), desc);
    _pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    _pWin->get_text_view().setFocus();
    pBuffer->select_range(pBuffer->get_iter_at_offset(4), pBuffer->get_iter_at_offset(5));
    CtToolStrip& strip = _pWin->get_tool_strip();
    strip.update_states();
    strip.set_current_tab("picture");
    ASSERT_EQ("picture", strip.get_current_tab());
    CtStripButton* const pRead = strip.get_button("img_ocr");
    auto pShow = strip.findChild<CtStripButton*>("strip_picture_show_text");
    ASSERT_TRUE(pRead and pShow);
    EXPECT_TRUE(pRead->isEnabled());
    EXPECT_FALSE(pShow->isEnabled());
    pRead->click();
    EXPECT_FALSE(pRead->isEnabled());
    EXPECT_TRUE(run_events_until(30000, [&]{ return pShow->isEnabled(); }));
    EXPECT_TRUE(pRead->isEnabled());
    pShow->click();
    EXPECT_TRUE(pShow->is_on());
    auto pPicture = dynamic_cast<CtImagePng*>(get_anchored_widget(pBuffer->get_iter_at_offset(4)));
    ASSERT_TRUE(pPicture);
    EXPECT_NE(std::string::npos, std::string{pPicture->get_ocr_text()}.find("12345"));
    EXPECT_GE(pPicture->get_highlight_display_y(), 0);
}

TEST_F(OcrScanGui, ClosingBeforeTheScanStarts)
{
#if defined(__GLIBC__)
    // overwrite the memory that is freed, so that using a closed window does not work by luck
    mallopt(M_PERTURB, 165);
    auto perturbGuard = scope_guard([](void*) { mallopt(M_PERTURB, 0); });
#endif
    open_scan_document();
    close_now();
    // the time when the scan of the closed window would have started
    run_events_for(3500);
}

TEST_F(OcrScanGui, ClosingDuringAScanIsQuick)
{
    open_scan_document();
    ASSERT_TRUE(wait_scan_start(_pWin));
    ASSERT_GT(_pWin->get_ocr_scan()->pending_count(), 10u);
    const double closeStart = now_ms();
    close_now();
    // only the image being read is waited for
    const double closeMs = now_ms() - closeStart;
    print_measure(ct_format("closed in {:.0f} ms", closeMs));
    EXPECT_LT(closeMs, 3000);
}

#ifndef __APPLE__
// Last: the limit to one core stays until the end of the process
TEST_F(OcrScanGui, ZTypingComesFirstOnASharedCore)
{
    open_scan_document();
    Times without, during;
    ASSERT_TRUE(share_one_core());
    type_for(_pWin, 2000, without);
    ASSERT_TRUE(wait_scan_start(_pWin));
    type_for(_pWin, 6000, during, [&]{ return _pWin->get_ocr_scan()->pending_count() > 0; });
    ASSERT_GT(during.ms.size(), 50u);
    expect_as_fluid("typing", without, during);
}
#endif

// What keeps the user interface fluid during a scan
TEST(OcrThreadTest, WorkGivesWayToTheUserInterface)
{
    std::thread worker{[]{
        CtOcrReader::make_current_thread_background();
#if defined(_WIN32)
        EXPECT_EQ(THREAD_PRIORITY_BELOW_NORMAL, GetThreadPriority(GetCurrentThread()));
#elif defined(__APPLE__)
        EXPECT_EQ(QOS_CLASS_UTILITY, qos_class_self());
#elif defined(__linux__)
        EXPECT_EQ(SCHED_BATCH, sched_getscheduler(0));
        if (std::thread::hardware_concurrency() > 1) {
            // also for the threads it starts
            std::thread{[]{
                EXPECT_EQ(SCHED_BATCH, sched_getscheduler(0));
                EXPECT_EQ(19, getpriority(PRIO_PROCESS, 0));
                cpu_set_t cpuset;
                ASSERT_EQ(0, sched_getaffinity(0, sizeof(cpu_set_t), &cpuset));
                EXPECT_EQ(1, CPU_COUNT(&cpuset));
                EXPECT_TRUE(CPU_ISSET(std::thread::hardware_concurrency() - 1, &cpuset));
            }}.join();
        }
#endif
    }};
    worker.join();
}
