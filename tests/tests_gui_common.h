/*
 * tests_gui_common.h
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

#include "ct_actions.h"
#include "ct_app.h"
#include "ct_buffer_converter.h"
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_object_host.h"
#include "ct_table.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"
#include "ct_text_iter_util.h"
#include "ct_treestore.h"
#include "ct_widgets.h"
#include "tests_common.h"
#include <QApplication>
#include <QKeyEvent>
#include <QRandomGenerator>
#include <QTest>
#include <filesystem>
#include <fstream>
#ifdef __linux__
#include <malloc.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

// Tests with the window of the program. Its dialogs are not shown and count as cancelled
class GuiTest : public ::testing::Test
{
protected:
    CtMainWin* new_window() { return _app.create_window(true/*no_gui*/); }
    CtMainWin* open_document(const fs::path& filepath)
    {
        CtMainWin* pWin = new_window();
        EXPECT_TRUE(pWin->file_open(filepath, "", ""));
        return pWin;
    }
    // Also gives the window its size, so that the texts have a layout
    CtMainWin* open_shown(const fs::path& filepath)
    {
        CtMainWin* pWin = open_document(filepath);
        pWin->setWindowState(Qt::WindowNoState);
        pWin->resize(963, 630);
        pWin->show();
        QApplication::processEvents();
        return pWin;
    }
    void close_window(CtMainWin* pWin)
    {
        pWin->force_exit() = true;
        _app.remove_window(pWin);
    }
    CtApp _app{CtConfig::GetCtConfig()};
};

// Another program changes the whole file, also one that is open here: Windows does not let it replace such a file
inline bool write_over(const fs::path& filepath, const std::string& content)
{
#ifdef _WIN32
    std::ofstream file{std::filesystem::u8path(filepath.string()), std::ios::binary | std::ios::trunc};
    file << content << std::flush;
    return file.good();
#else // !_WIN32
    return fs::file_set_contents(filepath.string(), content);
#endif // !_WIN32
}

// A picture with few bytes that needs more than the 256 MB of Qt, and less than the limit of the program
inline QImage large_image(const QSize& size = QSize{9000, 8000})
{
    QImage image{size, QImage::Format_Mono};
    image.fill(1);
    return image;
}

#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__)
#define HAS_LITTLE_MEMORY
// While it exists, the program gets only this much more memory from the system
class LittleMemory
{
public:
    explicit LittleMemory(const size_t megabytes)
    {
        mallopt(M_MMAP_THRESHOLD, 256 * 1024); // what is freed goes back to the system
        malloc_trim(0);
        getrlimit(RLIMIT_AS, &_before);
        size_t pages{0};
        std::ifstream{"/proc/self/statm"} >> pages;
        const rlimit limit{pages * static_cast<size_t>(sysconf(_SC_PAGESIZE)) + megabytes * 1024 * 1024, _before.rlim_max};
        setrlimit(RLIMIT_AS, &limit);
    }
    ~LittleMemory() { setrlimit(RLIMIT_AS, &_before); }
    LittleMemory(const LittleMemory&) = delete;
    LittleMemory& operator=(const LittleMemory&) = delete;
private:
    rlimit _before{};
};

// One that stays as large in a PNG file as in the memory
inline QImage noise_image(const int width, const int height)
{
    QImage image{width, height, QImage::Format_RGB32};
    QRandomGenerator{1}.fillRange(reinterpret_cast<quint32*>(image.bits()), width * height);
    return image;
}
#endif

struct PlacedObject { int offset; CtWidgetDesc desc; };

// The objects of a page, in the order of the text
inline std::vector<PlacedObject> objects_of(const CtTreeIter& treeIter)
{
    std::vector<PlacedObject> ret;
    const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
    if (not pBuffer) return ret;
    for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
        const int offset = pBuffer->get_iter_at_child_anchor(pAnchor).get_offset();
        ret.push_back(PlacedObject{offset, pAnchor->widget_desc(offset)});
    }
    return ret;
}

// Puts a table in the page that is shown, without a step for the undo
inline CtTableRich* insert_rich_table(CtMainWin* pWin, const std::vector<std::vector<CtCellContent>>& cells, const int col_width, const int offset)
{
    const CtTextBufferPtr pBuffer = pWin->curr_buffer();
    (void)insertObject(pBuffer, pBuffer->get_iter_at_offset(offset), CtTableOps::make_table(cells, col_width));
    QApplication::processEvents();
    return dynamic_cast<CtTableRich*>(get_anchored_widget(pBuffer->get_iter_at_offset(offset)));
}

inline void set_table_style(CtTableRich* pTable, const CtTableStyle& style)
{
    CtWidgetDesc desc = pTable->to_widget_desc(pTable->getOffset());
    style.toWidgetDesc(desc);
    change_object(pTable->getTextChildAnchor(), desc);
}

// One cell of a table
class RichCell
{
public:
    RichCell(CtTableRich* pTable, const size_t row, const size_t col) : _pTable{pTable}, _row{row}, _col{col} {}
    const RichCell* operator->() const { return this; }
    CtTextBufferPtr get_buffer() const { return _pTable->get_cell_buffer(_row, _col); }
    CtTextView& get_text_view() const { return *_pTable->get_cell_view(_row, _col); }
    std::vector<CtAnchoredWidget*> getEmbeddedWidgets() const { return get_anchored_widgets(get_buffer()); }
    CtCellContent extractContent() const { return _pTable->to_widget_desc(0).richTableData.at(_row).at(_col); }
    CtString get_text_content() const { return get_buffer()->get_text(); }
    CtCellBorders borders() const { return get_cell_borders(_pTable->getTableStyle(), _row, _col, _pTable->get_num_rows(), _pTable->get_num_columns()); }
    std::string corner_tl() const { return borders().cornerTL; }
    std::string corner_tr() const { return borders().cornerTR; }
    std::string corner_bl() const { return borders().cornerBL; }
    std::string corner_br() const { return borders().cornerBR; }
private:
    CtTableRich* const _pTable;
    const size_t _row, _col;
};

// The keyboard and the mouse
class GuiEventSimulator
{
public:
    static void process_pending_events() { QApplication::processEvents(); }

    static bool simulate_key_press(QWidget* pWidget, const int key, const Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        QString text;
        if (not (modifiers & (Qt::ControlModifier | Qt::AltModifier))) {
            if (Qt::Key_Return == key) text = "\r";
            else if (Qt::Key_Tab == key) text = "\t";
            else if (Qt::Key_Backspace == key) text = "\b";
            else if (key < 0x10000) text = QChar(key);
        }
        return _send(pWidget, QEvent::KeyPress, key, modifiers, text);
    }
    static bool simulate_key_release(QWidget* pWidget, const int key, const Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        return _send(pWidget, QEvent::KeyRelease, key, modifiers, QString{});
    }
    // Every key handler runs, as with a real keyboard
    static void simulate_char_typed(QWidget* pWidget, const char32_t c)
    {
        if ('\n' == c or '\t' == c) {
            simulate_key_press(pWidget, '\n' == c ? Qt::Key_Return : Qt::Key_Tab);
            return;
        }
        const char32_t upper = CtChar::to_upper(c);
        _send(pWidget, QEvent::KeyPress, static_cast<int>(upper), CtChar::is_upper(c) ? Qt::ShiftModifier : Qt::NoModifier, QString::fromUcs4(&c, 1));
    }
    static void simulate_text_typed(QWidget* pWidget, const CtString& text)
    {
        for (const uint c : text.toUcs4()) simulate_char_typed(pWidget, c);
    }
    static bool simulate_shortcut(QWidget* pWidget, const int key, const Qt::KeyboardModifiers modifiers)
    {
        QTest::keyClick(pWidget, static_cast<Qt::Key>(key), modifiers);
        process_pending_events();
        return true;
    }

private:
    static bool _send(QWidget* pWidget, const QEvent::Type type, const int key, const Qt::KeyboardModifiers modifiers, const QString& text)
    {
        if (not pWidget->hasFocus()) pWidget->setFocus();
        QKeyEvent event{type, key, modifiers, text};
        QApplication::sendEvent(pWidget, &event);
        process_pending_events();
        return event.isAccepted();
    }
};
