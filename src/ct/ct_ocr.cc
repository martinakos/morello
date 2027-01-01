/*
 * ct_ocr.cc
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

#include "ct_ocr.h"
#include "ct_const.h"
#include "ct_dialogs.h"
#include "ct_filesystem.h"
#include "ct_image.h"
#include "ct_command_bridge.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_storage_sqlite.h"
#include "ct_table.h"

#ifdef HAVE_NCNN

#include "ocr_engine.h"
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>
#include <fcntl.h>
#include <opencv2/core/mat.hpp>
#include <opencv2/core/utility.hpp>
#include <unistd.h>
#if defined(_WIN32)
#include <clocale>
#include <io.h>
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
#endif

namespace {

// Hides what the OCR libraries write to the standard error
class StderrSilencer
{
public:
    StderrSilencer()
    {
#if defined(_WIN32)
        if (_fileno(stderr) < 0) return; // no console: there is nothing to hide
        const char* const nullDevice{"NUL"};
#else
        const char* const nullDevice{"/dev/null"};
#endif
        _savedStderr = dup(STDERR_FILENO);
        const int devNull = open(nullDevice, O_WRONLY);
        if (devNull >= 0) {
            (void)dup2(devNull, STDERR_FILENO);
            close(devNull);
        }
    }
    ~StderrSilencer()
    {
        if (_savedStderr < 0) return;
        (void)dup2(_savedStderr, STDERR_FILENO);
        close(_savedStderr);
    }
    StderrSilencer(const StderrSilencer&) = delete;
    StderrSilencer& operator=(const StderrSilencer&) = delete;

private:
    int _savedStderr{-1};
};

// All the files that the engine loads
constexpr const char* MODEL_FILES[]{"PP_OCRv6_tiny_det.param", "PP_OCRv6_tiny_det.bin",
                                    "PP_LCNet_x0_25_textline_ori.param", "PP_LCNet_x0_25_textline_ori.bin",
                                    "PP_OCRv6_tiny_rec.param", "PP_OCRv6_tiny_rec.bin", "ppocr_keys_v6_tiny.txt"};

// The characters that PP_OCRv6_tiny_rec tells apart, one in each line of ppocr_keys_v6_tiny.txt. With
// another number of lines the engine starts, and finds no text in any picture
constexpr int NUM_CHARACTERS{6906};

bool has_all_characters(const QString& keysPath)
{
    QFile file{keysPath};
    if (not file.open(QIODevice::ReadOnly)) return false;
    const QByteArray keys = file.readAll();
    return NUM_CHARACTERS == keys.count('\n') + (keys.isEmpty() or keys.endsWith('\n') ? 0 : 1);
}

// Null when the models do not work
std::unique_ptr<OCR::OCREngine> make_engine(const std::string& model_dir)
{
    const auto f_model = [&model_dir](const char* name) { return QString::fromStdString(model_dir + "/" + name); };
    const QJsonObject config{
        {"save", false},
        {"det", QJsonObject{{"infer_threads", 1}, {"model_path", f_model("PP_OCRv6_tiny_det")}, {"padding", 0}, {"max_side_len", 768},
                            {"box_thres", 0.45}, {"bitmap_thres", 0.2}, {"unclip_ratio", 1.4}, {"fp16", false}}},
        {"cls", QJsonObject{{"infer_threads", 1}, {"reco_threads", 1}, {"model_path", f_model("PP_LCNet_x0_25_textline_ori")},
                            {"enable", true}, {"most_angle", true}, {"fp16", false}}},
        {"rec", QJsonObject{{"infer_threads", 1}, {"reco_threads", 1}, {"model_path", f_model("PP_OCRv6_tiny_rec")},
                            {"keys_path", f_model("ppocr_keys_v6_tiny.txt")}, {"fp16", false}}}};
    if (not has_all_characters(f_model("ppocr_keys_v6_tiny.txt"))) return {};
    QTemporaryFile file;
    if (not file.open()) return {};
    file.write(QJsonDocument{config}.toJson());
    file.close();
    auto uEngine = std::make_unique<OCR::OCREngine>();
    StderrSilencer stderrSilencer;
    return uEngine->Initialize(file.fileName().toStdString()) ? std::move(uEngine) : nullptr;
}

CtOcrData read_picture(OCR::OCREngine& engine, const std::string& data)
{
    const QImage picture = QImage::fromData(QByteArray::fromStdString(data)).convertToFormat(QImage::Format_BGR888);
    // A picture that cannot be read counts as one without text: it is not tried again each time
    if (picture.isNull()) return {"", "0,0"};
    // A line has no text, and the library would read memory outside of it
    if (picture.width() < 2 or picture.height() < 2) return {"", std::to_string(picture.width()) + "," + std::to_string(picture.height())};
    const cv::Mat image{picture.height(), picture.width(), CV_8UC3, const_cast<uchar*>(picture.constBits()), static_cast<size_t>(picture.bytesPerLine())};
    std::vector<OCR::OCRResult> results;
    {
        StderrSilencer stderrSilencer;
        results = engine.Run(image);
    }
    CtOcrData ret;
    ret.boxes = std::to_string(image.cols) + "," + std::to_string(image.rows);
    int pos{0};
    for (const OCR::OCRResult& result : results) {
        if (not ret.text.empty()) {
            ret.text += " ";
            ++pos;
        }
        ret.text += result.line.text;
        const int end = pos + CtOffset::num_chars(CtString{result.line.text});
        if (4u == result.box.points.size()) {
            ret.boxes += ";" + std::to_string(pos) + "," + std::to_string(end);
            for (const auto& point : result.box.points) ret.boxes += "," + std::to_string(point.x) + "," + std::to_string(point.y);
        }
        pos = end;
    }
    return ret;
}

} // namespace

/*static*/bool CtOcrReader::is_available(const std::string& modelDir)
{
    const fs::path dir = modelDir;
    for (const char* name : MODEL_FILES) {
        if (not fs::is_regular_file(dir / name)) {
            ctlog::info("OCR not available: no {}", (dir / name).string());
            return false;
        }
    }
    return true;
}

/*static*/void CtOcrReader::make_current_thread_background()
{
#if defined(__linux__)
    // one core, also for the threads started by this one, which inherit this
    const unsigned numCpus = std::thread::hardware_concurrency();
    if (numCpus > 1) {
        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        CPU_SET(numCpus - 1, &cpuset);
        pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
    }
    sched_param param{};
    pthread_setschedparam(pthread_self(), SCHED_BATCH, &param);
    // for this thread only, on Linux: the user interface comes first also on the same core
    setpriority(PRIO_PROCESS, 0, 19);
#else
#if defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__APPLE__)
    // for long work whose progress is shown; there is no way to choose the core
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#endif
    // other threads would not inherit this and could use all the cores: let OpenCV start none
    cv::setNumThreads(0);
#endif
}

void CtOcrReader::_thread_func()
{
    make_current_thread_background();
#if defined(_WIN32)
    // the OCR libraries open the files with the functions of the C library, which take the
    // paths, here in UTF-8, in the encoding of the locale: use UTF-8 in this thread only
    _configthreadlocale(_ENABLE_PER_THREAD_LOCALE);
    setlocale(LC_CTYPE, ".UTF-8");
#endif
    // An exception that leaves the thread ends the program
    std::unique_ptr<OCR::OCREngine> uEngine;
    try { uEngine = make_engine(_modelDir); }
    catch (const std::exception& e) { ctlog::error("OCR: {}", e.what()); }
    if (not uEngine) {
        ctlog::error("OCR: the models in {} do not work", _modelDir);
        QMetaObject::invokeMethod(this, [this]() { _failed(); }, Qt::QueuedConnection);
        return;
    }
    ctlog::info("OCR: the models in {} are ready", _modelDir);
    while (true) {
        Work work;
        {
            std::unique_lock<std::mutex> lock{_mutex};
            _condition.wait(lock, [this]() { return _shutDown or not _queue.empty(); });
            if (_shutDown) return;
            work = std::move(_queue.front());
            _queue.pop_front();
        }
        CtOcrData data;
        try { data = read_picture(*uEngine, CtBase64::decode(work.content)); }
        catch (const std::exception& e) {
            // E.g. a line of text longer than 32767 pixels. It counts as a picture without text, so that it is not tried again each time
            ctlog::error("OCR: a picture of the node {} cannot be read: {}", work.nodeId, e.what());
            data = {"", "0,0"};
        }
        // Not called when this object is not there any more
        QMetaObject::invokeMethod(this, [this, work = std::move(work), data = std::move(data)]() { _done(work, data); }, Qt::QueuedConnection);
    }
}

#else // HAVE_NCNN

/*static*/bool CtOcrReader::is_available(const std::string&) { return false; }
/*static*/void CtOcrReader::make_current_thread_background() {}
void CtOcrReader::_thread_func() {}

#endif // HAVE_NCNN

/*static*/std::string CtOcrReader::model_dir()
{
    return (fs::get_cherrytree_datadir() / "data" / "ocr_models").string();
}

CtOcrReader::CtOcrReader(const std::string& modelDir, ResultFunc f_result, FailedFunc f_failed)
 : _modelDir{modelDir}
 , _f_result{std::move(f_result)}
 , _f_failed{std::move(f_failed)}
{
    _thread = std::thread{&CtOcrReader::_thread_func, this};
}

CtOcrReader::~CtOcrReader()
{
    {
        std::lock_guard<std::mutex> lock{_mutex};
        _shutDown = true;
    }
    _condition.notify_one();
    _thread.join();
}

bool CtOcrReader::is_pending(const int64_t nodeId, const std::string& content) const
{
    return 0u != _pending.count({nodeId, std::hash<std::string>{}(content)});
}

void CtOcrReader::enqueue(const int64_t nodeId, const std::string& content, const bool priority)
{
    if (_hasFailed) return;
    const bool isNew = _pending.insert({nodeId, std::hash<std::string>{}(content)}).second;
    if (not isNew and not priority) return;
    {
        std::lock_guard<std::mutex> lock{_mutex};
        if (not isNew) {
            const auto it = std::find_if(_queue.begin(), _queue.end(), [&](const Work& work) { return work.nodeId == nodeId and work.content == content; });
            if (it == _queue.end()) return; // it is being read now
            _queue.erase(it);
        }
        else {
            _waitingBytes += content.size();
        }
        if (priority) _queue.push_front({nodeId, content});
        else _queue.push_back({nodeId, content});
    }
    _condition.notify_one();
}

void CtOcrReader::_done(const Work& work, const CtOcrData& data)
{
    _pending.erase({work.nodeId, std::hash<std::string>{}(work.content)});
    _waitingBytes -= work.content.size();
    _f_result(work.nodeId, work.content, data);
}

void CtOcrReader::_failed()
{
    _hasFailed = true; // the thread has ended
    _pending.clear();
    _queue.clear();
    _waitingBytes = 0;
    _f_failed();
}

// ---- CtOcrScan

namespace {

// The picture, or the ones in the cells of the table
void for_each_picture(const CtWidgetDesc& desc, const std::function<void(const CtWidgetDesc&)>& f_picture)
{
    if (CtAnchWidgType::ImagePng == desc.type) f_picture(desc);
    for (const auto& row : desc.richTableData) {
        for (const CtCellContent& cell : row) {
            for (const CtWidgetDesc& object : cell.embeddedWidgets) for_each_picture(object, f_picture);
        }
    }
}

// The text that was read, for each place that has this picture
struct ReadPicture
{
    const std::string& content;
    const CtOcrData&   data;

    // False when the picture is not there
    bool set_in(CtWidgetDesc& desc) const
    {
        bool found{false};
        if (CtAnchWidgType::ImagePng == desc.type and desc.getContent() == content) {
            if (data.text.empty()) desc.properties.erase("ocr_text");
            else desc.setProperty("ocr_text", data.text);
            desc.setProperty("ocr_boxes", data.boxes);
            found = true;
        }
        for (auto& row : desc.richTableData) for (CtCellContent& cell : row) found = set_in(cell) or found;
        return found;
    }
    bool set_in(CtCellContent& cell) const
    {
        bool found{false};
        for (CtWidgetDesc& object : cell.embeddedWidgets) found = set_in(object) or found;
        return found;
    }
    bool set_in(const CtChildAnchorPtr& pAnchor) const
    {
        if (auto pTable = dynamic_cast<CtTableRich*>(pAnchor->pObject.get())) {
            bool found{false};
            for (size_t row = 0; row < pTable->get_num_rows(); ++row) {
                for (size_t col = 0; col < pTable->get_num_columns(); ++col) {
                    for (const CtChildAnchorPtr& pInCell : pTable->get_cell_buffer(row, col)->get_child_anchors()) found = set_in(pInCell) or found;
                }
            }
            return found;
        }
        auto pImage = dynamic_cast<CtImagePng*>(pAnchor->pObject.get());
        if (not pImage) return set_in(pAnchor->desc);
        if (pImage->to_widget_desc(0).getContent() != content) return false;
        pImage->set_ocr_text(data.text);
        pImage->set_ocr_boxes(data.boxes);
        return true;
    }
};

} // namespace

CtOcrScan::CtOcrScan(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
{
    for (QTimer* pTimer : {&_timerStart, &_timerNextNode, &_timerPage, &_timerHide}) pTimer->setSingleShot(true);
    _timerStart.setInterval(3000);
    _timerPage.setInterval(1000);
    _timerHide.setInterval(3000);
    connect(&_timerStart, &QTimer::timeout, this, [this]() { read_all(false/*again*/); });
    connect(&_timerNextNode, &QTimer::timeout, this, &CtOcrScan::_next_node);
    connect(&_timerPage, &QTimer::timeout, this, [this]() {
        if (const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter()) _read_node(treeIter.get_node_id(), false/*again*/, true/*priority*/);
    });
    connect(&_timerHide, &QTimer::timeout, this, [this]() { _pCtMainWin->get_status_bar().set_ocr_text(""); });
}

CtOcrReader& CtOcrScan::_reader()
{
    if (not _uReader) {
        _uReader = std::make_unique<CtOcrReader>(_modelDir, [this](const int64_t nodeId, const std::string& content, const CtOcrData& data) {
            _on_result(nodeId, content, data);
        }, [this]() { _on_failed(); });
    }
    return *_uReader;
}

void CtOcrScan::document_opened()
{
    _timerStart.start();
}

void CtOcrScan::document_closed()
{
    for (QTimer* pTimer : {&_timerStart, &_timerNextNode, &_timerPage, &_timerHide}) pTimer->stop();
    _connInsert.disconnect();
    _connInsertInCell.disconnect();
    _nodes.clear();
    _uReader.reset();
    _askedByUser = false;
    _total = 0;
    _pCtMainWin->get_status_bar().set_ocr_text("");
}

void CtOcrScan::page_shown(const CtTextBufferPtr& pBuffer)
{
    _connInsert.disconnect();
    if (not pBuffer) return;
    _connInsert = pBuffer->signal_insert_child_anchor().connect([this](const CtTextIter&, const CtChildAnchorPtr& pAnchor) { _object_inserted(pAnchor); });
}

void CtOcrScan::cell_entered(const CtTextBufferPtr& pBuffer)
{
    _connInsertInCell.disconnect();
    if (not pBuffer) return;
    _connInsertInCell = pBuffer->signal_insert_child_anchor().connect([this](const CtTextIter&, const CtChildAnchorPtr& pAnchor) { _object_inserted(pAnchor); });
}

void CtOcrScan::_object_inserted(const CtChildAnchorPtr& pAnchor)
{
    if (_timerStart.isActive()) return; // the scan of the whole document comes first
    for_each_picture(pAnchor->widget_desc(0), [this](const CtWidgetDesc&) { _timerPage.start(); });
}

void CtOcrScan::read_all(const bool again)
{
    _timerStart.stop();
    _nodes.clear();
    // Looking into a page reads it from the file: the file tells which pages are of interest
    std::optional<std::vector<int64_t>> nodeIds;
    const CtStorageSqlite* const pStorage = again ? nullptr : _pCtMainWin->get_ct_storage()->get_storage_entity();
    if (pStorage) nodeIds = pStorage->get_nodes_with_images_missing_ocr();
    if (nodeIds) {
        vec::vector_extend(*nodeIds, pStorage->get_nodes_with_images_in_tables_missing_ocr());
        std::sort(nodeIds->begin(), nodeIds->end());
        nodeIds->erase(std::unique(nodeIds->begin(), nodeIds->end()), nodeIds->end());
        for (const int64_t nodeId : *nodeIds) _nodes.push_back({nodeId, false});
    }
    (void)_pCtMainWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
        // What was read before may have changed since the last save
        if (not nodeIds or treeIter.get_node_buffer_already_loaded()) _nodes.push_back({treeIter.get_node_id(), again});
        return false;
    });
    _timerNextNode.start(1);
}

// One page each time. It is a short timer, for the events of the user to come first
void CtOcrScan::_next_node()
{
    if (_nodes.empty()) return;
    if (not _uReader or not _uReader->is_full()) {
        const auto [nodeId, again] = _nodes.front();
        _nodes.pop_front();
        _read_node(nodeId, again, false/*priority*/);
    }
    _timerNextNode.start(_uReader and _uReader->is_full() ? 500 : 1);
}

void CtOcrScan::_read_node(const int64_t nodeId, const bool again, const bool priority)
{
    const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    const CtTextBufferPtr pBuffer = treeIter ? treeIter.get_node_text_buffer() : CtTextBufferPtr{};
    if (not pBuffer) return;
    for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
        for_each_picture(pAnchor->widget_desc(0), [&](const CtWidgetDesc& desc) {
            if (again or desc.getProperty("ocr_boxes").empty()) _enqueue(nodeId, desc.getContent(), priority, again/*byUser*/);
        });
    }
}

void CtOcrScan::read_picture(const int64_t nodeId, const std::string& content)
{
    _enqueue(nodeId, content, true/*priority*/, true/*byUser*/);
}

void CtOcrScan::_enqueue(const int64_t nodeId, const std::string& content, const bool priority, const bool byUser)
{
    if (byUser) _askedByUser = true;
    if (_uReader and _uReader->has_failed()) {
        if (not byUser) return;
        _uReader.reset(); // try again: the files may have been repaired
    }
    const size_t before = _reader().pending_count();
    if (0 == before) _total = 0;
    _reader().enqueue(nodeId, content, priority);
    _total += _reader().pending_count() - before;
    _show_progress();
}

void CtOcrScan::_show_progress()
{
    const size_t pending = pending_count();
    _pCtMainWin->get_status_bar().set_ocr_text(ct_format("OCR: {}/{}", _total - pending, _total));
    if (0 == pending) _timerHide.start();
    else _timerHide.stop();
}

void CtOcrScan::_on_failed()
{
    for (QTimer* pTimer : {&_timerStart, &_timerNextNode, &_timerPage, &_timerHide}) pTimer->stop();
    _nodes.clear();
    _total = 0;
    _pCtMainWin->get_status_bar().set_ocr_text("");
    if (not _askedByUser) return;
    _askedByUser = false;
    // Later: the document can be closed, and the reader with it, while the dialog is open
    QMetaObject::invokeMethod(_pCtMainWin, [pCtMainWin = _pCtMainWin, modelDir = _modelDir]() {
        CtDialogs::error_dialog(str::format(_("The files to read the text of images in %s do not work"), modelDir), *pCtMainWin);
    }, Qt::QueuedConnection);
}

void CtOcrScan::_on_result(const int64_t nodeId, const std::string& content, const CtOcrData& data)
{
    _show_progress();
    CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    // The page or the picture may have been deleted meanwhile
    if (data.boxes.empty() or not treeIter or not treeIter.get_node_buffer_already_loaded()) return;
    const auto pModel = _pCtMainWin->get_command_bridge()->getDocumentModel()->getNodeById(nodeId);
    const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
    const ReadPicture picture{content, data};
    bool changed{false}, inTable{false};
    for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
        if (not picture.set_in(pAnchor)) continue;
        changed = true;
        const int offset = pBuffer->get_iter_at_child_anchor(pAnchor).get_offset();
        if (CtAnchWidgType::TableRich == pAnchor->widget_desc(offset).type) inTable = true;
        // An undo of another change keeps the text
        if (pModel) {
            CtWidgetDesc modelDesc = pModel->getContent().getWidgetDescAt(offset);
            if (picture.set_in(modelDesc)) (void)pModel->getContent().replaceWidget(offset, modelDesc);
        }
    }
    if (not changed) return;
    // The text is not something that the user has changed in the cell
    if (CtCellContent* const pEdited = _pCtMainWin->get_command_bridge()->editedCellBefore(nodeId)) (void)picture.set_in(*pEdited);
    _pCtMainWin->get_ct_storage()->write_ocr(nodeId, content, data.text, data.boxes, inTable);
}
