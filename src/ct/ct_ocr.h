/*
 * ct_ocr.h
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

#pragma once

#include "ct_string.h"
#include "ct_text_buffer.h"
#include <QObject>
#include <QTimer>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

class CtMainWin;

// The text of a picture and where it is: "width,height;start,end,x1,y1,x2,y2,x3,y3,x4,y4;..."
struct CtOcrData
{
    CtString    text;
    std::string boxes;
};

// Reads the text of pictures in a thread of its own, one at a time
class CtOcrReader : public QObject
{
public:
    using ResultFunc = std::function<void(int64_t nodeId, const std::string& content, const CtOcrData& data)>;
    using FailedFunc = std::function<void()>;

    // Both are called in the thread of the user interface. f_failed: the models do not work, no
    // picture is waiting any more and none will be read
    CtOcrReader(const std::string& modelDir, ResultFunc f_result, FailedFunc f_failed);
    // Waits only for the picture that is being read
    ~CtOcrReader() override;

    static std::string model_dir();
    // The program was built with OCR, and its models are installed
    static bool is_available(const std::string& modelDir = model_dir());
    // Keep the work of the calling thread out of the way of the user interface: it uses one
    // core at most, and gives way to the threads of the user interface
    static void make_current_thread_background();

    // content is the picture in base64, as in the document. A picture that is waiting is not added again
    void enqueue(int64_t nodeId, const std::string& content, bool priority = false);
    size_t pending_count() const { return _pending.size(); }
    bool   is_pending(int64_t nodeId, const std::string& content) const;
    // The pictures that are waiting use too much memory to add more
    bool is_full() const { return _waitingBytes > 64u * 1024u * 1024u; }
    bool has_failed() const { return _hasFailed; }

private:
    struct Work { int64_t nodeId; std::string content; };
    void _thread_func();
    void _done(const Work& work, const CtOcrData& data);
    void _failed();

    const std::string _modelDir;
    const ResultFunc _f_result;
    const FailedFunc _f_failed;
    bool _hasFailed{false};
    std::set<std::pair<int64_t, size_t>> _pending;   // node and hash of the picture
    size_t _waitingBytes{0};
    std::deque<Work> _queue;
    std::mutex _mutex;
    std::condition_variable _condition;
    bool _shutDown{false};
    std::thread _thread;
};

// Reads the text of the pictures of a document, so that the search finds it
class CtOcrScan : public QObject
{
public:
    explicit CtOcrScan(CtMainWin* pCtMainWin);
    ~CtOcrScan() override { _connInsert.disconnect(); _connInsertInCell.disconnect(); }

    // A document was opened: its pictures without text are read some seconds later
    void document_opened();
    // Another document, or none
    void document_closed();
    // Pictures may be new in the page that is shown
    void page_shown(const CtTextBufferPtr& pBuffer);
    // or in the cell of a table that has the cursor
    void cell_entered(const CtTextBufferPtr& pBuffer);

    // All pictures of the document. With again, also the ones that were read before
    void read_all(bool again);
    void read_picture(int64_t nodeId, const std::string& content);
    // For the next picture that is read, when none was read before
    void set_model_dir(const std::string& modelDir) { _modelDir = modelDir; }

    size_t pending_count() const { return _uReader ? _uReader->pending_count() : 0; }
    bool   is_pending(int64_t nodeId, const std::string& content) const { return _uReader and _uReader->is_pending(nodeId, content); }
    size_t total_count() const { return _total; }

private:
    CtOcrReader& _reader();
    void _next_node();
    void _read_node(int64_t nodeId, bool again, bool priority);
    void _enqueue(int64_t nodeId, const std::string& content, bool priority, bool byUser);
    void _on_result(int64_t nodeId, const std::string& content, const CtOcrData& data);
    void _on_failed();
    void _show_progress();
    void _object_inserted(const CtChildAnchorPtr& pAnchor);

    CtMainWin* const _pCtMainWin;
    std::string _modelDir{CtOcrReader::model_dir()};
    std::unique_ptr<CtOcrReader> _uReader;
    bool _askedByUser{false};                        // the user waits for a result, and is told of an error
    std::deque<std::pair<int64_t, bool>> _nodes;     // to look into, with again
    QTimer _timerStart, _timerNextNode, _timerPage, _timerHide;
    CtConnection _connInsert, _connInsertInCell;
    size_t _total{0};
};
