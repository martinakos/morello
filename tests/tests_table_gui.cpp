/*
 * tests_table_gui.cpp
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
#include "ct_image.h"
#include "ct_menu.h"
#include "tests_gui_common.h"
#include <QAction>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>
#include <tuple>

// The commands of a table while its cells or the page are in use
class TableInUseTest : public GuiTest
{
protected:
    void SetUp() override {
        CtConfig::GetCtConfig()->import_preferences(CtConfig::defaults());
        const fs::path filepath = fs::path{_dir.path().toStdString()} / "document.ctb";
        ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, filepath));
        _pWin = open_shown(filepath);
        _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_iter_first());
        _pWin->activateWindow();
        ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
        go_to_page();
    }
    void TearDown() override {
        _uOther.reset();
        close_window(_pWin);
        CtConfig::GetCtConfig()->import_preferences(CtConfig::defaults());
    }
    CtTextBufferPtr buffer() { return _pWin->curr_buffer(); }
    CtCommandBridge& bridge() { return *_pWin->get_command_bridge(); }
    // A page with this text, and a table of 2 x 2 at each offset
    void set_page(const CtString& text, const std::vector<int>& offsets) {
        buffer()->set_text(text);
        CtCellContent cell;
        cell.textSpans.push_back(CtTextSpan{CtString{"word"}});
        for (const int offset : offsets) ASSERT_TRUE(insert_rich_table(_pWin, {{cell, cell}, {cell, cell}}, 120, offset));
        _pWin->text_undo_point(_pWin->get_text_view());
        _numStepsBefore = bridge().getUndoStackDescriptions().size();
    }
    size_t steps() { return bridge().getUndoStackDescriptions().size() - _numStepsBefore; }
    CtTableRich* table(const int offset) {
        return offset < buffer()->get_char_count() ? dynamic_cast<CtTableRich*>(get_anchored_widget(buffer()->get_iter_at_offset(offset))) : nullptr;
    }
    std::string size_of(const int offset) {
        const CtTableRich* const pTable = table(offset);
        return pTable ? std::to_string(pTable->get_num_rows()) + "x" + std::to_string(pTable->get_num_columns()) : "no table";
    }
    std::string last_cell(const int offset) {
        const CtTableRich* const pTable = table(offset);
        return pTable ? pTable->get_cell_buffer(1, 1)->get_text().raw() : "no table";
    }
    void enter(const int offset) {
        table(offset)->set_current_row_column(1, 1);
        table(offset)->grab_focus();
        QApplication::processEvents();
    }
    void go_to_page() {
        _pWin->get_text_view().setFocus();
        QApplication::processEvents();
    }
    // Another window has the keyboard
    void leave_window() {
        _uOther = std::make_unique<QWidget>();
        _uOther->resize(200, 200);
        _uOther->show();
        _uOther->activateWindow();
        ASSERT_TRUE(QTest::qWaitForWindowActive(_uOther.get()));
        ASSERT_FALSE(_pWin->isActiveWindow());
    }
    // As with its shortcut, or from the menu bar
    void run(const char* command) {
        _pWin->get_ct_menu().find_action(command)->pAction->trigger();
        QApplication::processEvents();
    }
    // The right button on the last cell, and then this entry of the menu
    void run_from_menu(const int offset, const char* command) {
        CtTableRich* const pTable = table(offset);
        const QPoint pos = pTable->get_cell_view(1, 1)->viewport()->mapTo(pTable, QPoint{5, 5});
        const QPoint globalPos = pTable->mapToGlobal(pos);
        QMouseEvent press{QEvent::MouseButtonPress, QPointF{pos}, QPointF{globalPos}, Qt::RightButton, Qt::RightButton, Qt::NoModifier};
        QApplication::sendEvent(pTable, &press);
        QContextMenuEvent event{QContextMenuEvent::Mouse, pos, globalPos};
        QApplication::sendEvent(pTable, &event);
        auto pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        ASSERT_TRUE(pMenu);
        QAction* pChosen{nullptr};
        const std::function<void(QMenu*)> f_find = [&](QMenu* pIn) {
            for (QAction* pAction : pIn->actions()) {
                if (pAction->menu()) f_find(pAction->menu());
                else if (pAction->objectName() == command) pChosen = pAction;
            }
        };
        f_find(pMenu);
        pMenu->close();
        ASSERT_TRUE(pChosen) << command;
        pChosen->trigger();
        QApplication::processEvents();
    }
    void step_back()  { _pWin->get_ct_actions()->requested_step_back(); QApplication::processEvents(); }
    void step_ahead() { _pWin->get_ct_actions()->requested_step_ahead(); QApplication::processEvents(); }
    void expect_page_is_the_model() {
        const auto pNode = bridge().getDocumentModel()->getNodeById(_pWin->curr_tree_iter().get_node_id());
        EXPECT_EQ(pNode->getContent().toXml(), buildContentFromBuffer(buffer()).toXml());
    }
    static constexpr int FIRST{7}, SECOND{13};
    QTemporaryDir _dir;
    CtMainWin* _pWin{nullptr};
    std::unique_ptr<QWidget> _uOther;
    size_t _numStepsBefore{0};
};

class RemoveTableInUseTest : public TableInUseTest, public ::testing::WithParamInterface<std::tuple<const char*, bool, bool, bool>> {};

INSTANTIATE_TEST_SUITE_P(Table, RemoveTableInUseTest,
                         ::testing::Combine(::testing::Values("table_delete", "table_cut"), ::testing::Bool(), ::testing::Bool(), ::testing::Bool()));

// The cursor is in a cell. What was typed there comes back with the first undo
TEST_P(RemoveTableInUseTest, UndoAndRedo)
{
    const auto [command, typed, last, active] = GetParam();
    set_page(last ? "one two" : "one two three", {FIRST});
    enter(FIRST);
    if (typed) QTest::keyClicks(QApplication::focusWidget(), "xyz");
    const std::string text = last_cell(FIRST);
    EXPECT_EQ(typed, "word" != text);
    if (not active) leave_window();
    run(command);
    EXPECT_FALSE(table(FIRST));
    EXPECT_FALSE(bridge().isTrackingRichCell());
    EXPECT_EQ(typed ? 2u : 1u, steps());
    expect_page_is_the_model();
    step_back();
    EXPECT_EQ(text, last_cell(FIRST));
    expect_page_is_the_model();
    if (typed) {
        step_back();
        EXPECT_EQ("word", last_cell(FIRST));
        expect_page_is_the_model();
        step_ahead();
        EXPECT_EQ(text, last_cell(FIRST));
        expect_page_is_the_model();
    }
    step_ahead();
    EXPECT_FALSE(table(FIRST));
    expect_page_is_the_model();
}

// The cursor was in the first table, and text of the page is selected
TEST_F(TableInUseTest, TheMenuIsForTheTableThatWasClicked)
{
    for (const bool active : {true, false}) {
        for (const auto& [command, expected] : std::vector<std::pair<const char*, const char*>>{
                 {"table_row_add", "3x2"}, {"table_column_add", "2x3"}, {"table_row_delete", "1x2"}, {"table_delete", "no table"}, {"table_cut", "no table"}}) {
            SCOPED_TRACE(std::string{command} + (active ? "" : ", in a window that is not active"));
            _uOther.reset();
            _pWin->activateWindow();
            ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
            go_to_page();
            set_page("one two three four", {FIRST, SECOND});
            enter(FIRST);
            go_to_page();
            buffer()->select_range(buffer()->get_iter_at_offset(0), buffer()->get_iter_at_offset(3));
            if (not active) leave_window();
            run_from_menu(SECOND, command);
            EXPECT_EQ("2x2", size_of(FIRST));
            EXPECT_EQ(expected, size_of(SECOND));
            expect_page_is_the_model();
            step_back();
            EXPECT_EQ("2x2", size_of(SECOND));
            expect_page_is_the_model();
        }
    }
}

// The question comes only when the table has something that a CSV file cannot have
TEST_F(TableInUseTest, ExportAsCsv)
{
    set_page("before after", {FIRST});
    enter(FIRST);
    const fs::path path = fs::path{_dir.path().toStdString()} / "table.csv";
    CtDialogs::set_no_gui(false);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs); // the window for files of Qt
    auto guard = scope_guard([](void*) {
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
        CtDialogs::set_no_gui(true);
    });
    // The text of the question, and whether a file was asked for
    const auto f_export = [&](const QMessageBox::StandardButton answer) {
        std::pair<QString, bool> seen{"", false};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                seen.first = pBox->text();
                pBox->button(answer)->click();
            }
            else if (auto pFiles = qobject_cast<QFileDialog*>(pModal); pFiles and not seen.second) {
                seen.second = true;
                auto pName = pFiles->findChild<QLineEdit*>("fileNameEdit");
                if (pName) pName->setText(QString::fromStdString(path.string()));
                QTest::keyClick(pName ? static_cast<QWidget*>(pName) : pFiles, pName ? Qt::Key_Return : Qt::Key_Escape);
            }
        });
        timer.start(30);
        _pWin->get_ct_actions()->table_export();
        return seen;
    };
    EXPECT_EQ((std::pair<QString, bool>{"", true}), f_export(QMessageBox::No));
    const std::string csv = fs::file_get_contents(path.string());
    EXPECT_EQ(4, QString::fromStdString(csv).count("word"));
    fs::remove(path);

    CtWidgetDesc anchor{CtAnchWidgType::ImageAnchor};
    anchor.setProperty("anchor", "name");
    const CtTextBufferPtr pCell = table(FIRST)->get_cell_buffer(1, 1);
    (void)insertObject(pCell, pCell->end(), anchor);
    enter(FIRST);
    const auto [question, askedForFile] = f_export(QMessageBox::No);
    EXPECT_TRUE(question.contains("1 × Anchor")) << question.toStdString();
    EXPECT_FALSE(question.contains("Image")) << question.toStdString();
    EXPECT_FALSE(askedForFile);
    EXPECT_FALSE(fs::exists(path));
    EXPECT_TRUE(f_export(QMessageBox::Yes).second);
    EXPECT_EQ(csv, fs::file_get_contents(path.string()));
}

TEST_F(TableInUseTest, ATableThatWasLeftDoesNotChange)
{
    set_page("one two three four", {FIRST, SECOND});
    enter(FIRST);
    run("table_row_add");
    EXPECT_EQ("3x2", size_of(FIRST));
    // the cursor is in the page
    go_to_page();
    buffer()->place_cursor(buffer()->get_iter_at_offset(1));
    for (const char* command : {"table_row_add", "table_row_delete", "table_delete", "table_cut"}) run(command);
    ASSERT_EQ("3x2", size_of(FIRST));
    // the tree has the keyboard
    enter(FIRST);
    _pWin->get_tree_view().setFocus();
    QApplication::processEvents();
    run("table_row_add");
    EXPECT_EQ("3x2", size_of(FIRST));
    // back in a cell
    enter(FIRST);
    run("table_row_delete");
    EXPECT_EQ("2x2", size_of(FIRST));
    EXPECT_EQ("2x2", size_of(SECOND));
}

// With the keyboard: the table is selected in the page, and its menu is open
TEST_F(TableInUseTest, ATableSelectedInThePage)
{
    set_page("one two three four", {FIRST, SECOND});
    go_to_page();
    table(SECOND)->select_in_text();
    QContextMenuEvent event{QContextMenuEvent::Keyboard, QPoint{}, QPoint{}};
    QApplication::sendEvent(&_pWin->get_text_view(), &event);
    QWidget* const pMenu = QApplication::activePopupWidget();
    ASSERT_TRUE(pMenu);
    pMenu->close();
    run("table_row_add");
    EXPECT_EQ("2x2", size_of(FIRST));
    EXPECT_EQ("3x2", size_of(SECOND));
}

// The document is saved and opened again, also through a protected area, the clipboard and the undo
TEST_F(TableInUseTest, CellWithMarkupInItsText)
{
    const fs::path path = fs::path{_dir.path().toStdString()} / "saved.ctbx";
    const std::string texts[]{"a < b", "#include <stdio.h>", "&lt; <b>&"};
    set_page("one two three four", {FIRST});
    CtWidgetDesc desc = table(FIRST)->to_widget_desc(FIRST);
    desc.richTableData[0][0].textSpans = {CtTextSpan{texts[0]}};
    desc.richTableData[0][1].textSpans = {CtTextSpan{texts[1]}};
    desc.richTableData[1][0].textSpans = {CtTextSpan{texts[2]}};
    CtWidgetDesc formula = CtImageLatex::make_desc("$a < b$ &amp; $c$");
    formula.setProperty("char_offset", "0");
    desc.richTableData[1][0].embeddedWidgets = {formula};
    _pWin->get_ct_actions()->object_change(table(FIRST), desc, "Change");
    QApplication::processEvents();
    const auto expect_cells = [&](CtMainWin* pWin, const char* where) {
        SCOPED_TRACE(where);
        for (const PlacedObject& object : objects_of(pWin->curr_tree_iter())) {
            if (CtAnchWidgType::TableRich != object.desc.type) continue;
            const auto& cells = object.desc.richTableData;
            EXPECT_EQ(texts[0], cells[0][0].getPlainText());
            EXPECT_EQ(texts[1], cells[0][1].getPlainText());
            EXPECT_EQ(texts[2], cells[1][0].getPlainText());
            ASSERT_EQ(1u, cells[1][0].embeddedWidgets.size());
            EXPECT_EQ("$a < b$ &amp; $c$", cells[1][0].embeddedWidgets[0].getContent());
            return;
        }
        ADD_FAILURE() << "no table";
    };
    expect_cells(_pWin, "in the page");
    step_back();
    step_ahead();
    expect_cells(_pWin, "after undo and redo");
    go_to_page();
    buffer()->select_range(buffer()->begin(), buffer()->end());
    _pWin->clipboard_copy(_pWin->get_text_view());
    buffer()->select_range(buffer()->begin(), buffer()->end());
    _pWin->clipboard_paste(_pWin->get_text_view());
    expect_cells(_pWin, "after a copy and a paste");
    const int64_t nodeId = _pWin->curr_tree_iter().get_node_id();
    ASSERT_TRUE(_pWin->file_save_as(path));
    CtMainWin* const pOther = open_document(path);
    pOther->get_tree_view().set_cursor_safe(pOther->get_tree_store().get_node_from_node_id(nodeId));
    expect_cells(pOther, "in the file");
    close_window(pOther);
}

// Every button of the mouse, on the text of a cell, on a picture in it, and on the table beside the text
TEST_F(TableInUseTest, ButtonsOfTheMouseInACell)
{
    class Presses : public QObject
    {
    public:
        int count{0};
        bool eventFilter(QObject*, QEvent* pEvent) override {
            if (QEvent::MouseButtonPress == pEvent->type() or QEvent::MouseButtonDblClick == pEvent->type()) ++count;
            return false;
        }
    };
    set_page("one two three four", {FIRST});
    CtWidgetDesc desc = table(FIRST)->to_widget_desc(FIRST);
    CtWidgetDesc anchor = CtImageAnchor::make_desc("name");
    anchor.setProperty("char_offset", "0");
    desc.richTableData[1][1].embeddedWidgets = {anchor};
    _pWin->get_ct_actions()->object_change(table(FIRST), desc, "Change");
    QApplication::processEvents();
    for (const bool readOnly : {false, true}) {
        _pWin->get_text_view().setReadOnly(readOnly);
        for (const Qt::MouseButton button : {Qt::LeftButton, Qt::MiddleButton, Qt::BackButton, Qt::ForwardButton}) {
            SCOPED_TRACE(std::to_string(button) + (readOnly ? " read only" : ""));
            CtTableRich* const pTable = table(FIRST);
            CtTextView* const pCell = pTable->get_cell_view(0, 0);
            CtTextView* const pOther = pTable->get_cell_view(1, 1);
            pCell->setReadOnly(readOnly);
            pOther->setReadOnly(readOnly);
            Presses presses;
            pCell->viewport()->installEventFilter(&presses);
            QTest::mouseClick(pCell->viewport(), button, Qt::NoModifier, QPoint{5, 5});
            EXPECT_EQ(1, presses.count);
            QTest::mouseDClick(pCell->viewport(), button, Qt::NoModifier, QPoint{5, 5}); // three: a click and the double one
            const int inTheText = presses.count;
            QTest::mouseClick(pTable, button, Qt::NoModifier, pCell->viewport()->mapTo(pTable, QPoint{5, 5}));
            EXPECT_EQ(inTheText + 1, presses.count);
            const std::vector<CtAnchoredWidget*> objects = get_anchored_widgets(pOther->get_buffer());
            ASSERT_EQ(1u, objects.size());
            if (Qt::LeftButton != button) QTest::mouseClick(objects.front(), button); // the left one opens a window
            QTest::qWait(10);
        }
    }
}

// Another page is shown while the cursor is in a cell
TEST_F(TableInUseTest, TheWordInTheCellIsAStepWhenAnotherPageIsShown)
{
    const CtTreeIter other = _pWin->get_tree_store().get_node_from_node_name("b");
    ASSERT_TRUE(other);
    const CtTreeIter page = _pWin->curr_tree_iter();
    for (const bool active : {true, false}) {
        SCOPED_TRACE(active ? "the window is active" : "the window is not active");
        _uOther.reset();
        _pWin->activateWindow();
        ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
        _pWin->get_tree_view().set_cursor_safe(page);
        go_to_page();
        set_page("one two three four", {FIRST});
        enter(FIRST);
        GuiEventSimulator::simulate_text_typed(&_pWin->active_text_view(), "price");
        ASSERT_EQ("wordprice", last_cell(FIRST));
        if (not active) leave_window();
        _pWin->get_tree_view().set_cursor_safe(other);
        QApplication::processEvents();
        EXPECT_EQ(1u, steps());

        // what is typed in the other page is a step of it
        const std::string before = buffer()->get_text().raw();
        if (not active) {
            _uOther.reset();
            _pWin->activateWindow();
            ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
        }
        go_to_page();
        buffer()->place_cursor(buffer()->begin());
        GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), "typed");
        ASSERT_EQ("typed" + before, buffer()->get_text().raw());
        step_back();
        EXPECT_EQ(before, buffer()->get_text().raw());

        _pWin->get_tree_view().set_cursor_safe(page);
        go_to_page();
        EXPECT_EQ("wordprice", last_cell(FIRST));
        expect_page_is_the_model();
        buffer()->place_cursor(buffer()->begin());
        GuiEventSimulator::simulate_text_typed(&_pWin->get_text_view(), "zero");
        step_back();
        EXPECT_EQ("wordprice", last_cell(FIRST));
        step_back();
        EXPECT_EQ("word", last_cell(FIRST));
        step_ahead();
        EXPECT_EQ("wordprice", last_cell(FIRST));
        expect_page_is_the_model();
        if (HasFailure()) return;
    }
}

// The search shows a match of another page and leaves the keyboard where it is
TEST_F(TableInUseTest, TypedAfterAMatchOfAnotherPage)
{
    const CtTreeIter page = _pWin->curr_tree_iter();
    const CtTreeIter other = _pWin->get_tree_store().get_node_from_node_name("b");
    set_page("one two three four", {FIRST});
    enter(FIRST);
    leave_window();
    _pWin->get_tree_view().set_cursor_safe(other);
    _pWin->view_got_focus(_pWin->get_text_view());
    const std::string before = buffer()->get_text().raw();
    buffer()->place_cursor(buffer()->begin());
    _pWin->get_text_view().insert_typed_text("typed");
    step_back();
    EXPECT_EQ(before, buffer()->get_text().raw());
    expect_page_is_the_model();
}

// An object of the page changes, and the cursor stays in the cell
TEST_F(TableInUseTest, TypedInTheCellAfterAChangeOfAnotherObject)
{
    set_page("one two three four", {FIRST, SECOND});
    enter(FIRST);
    CtTextView* const pCell = table(FIRST)->get_cell_view(1, 1);
    CtWidgetDesc desc = table(SECOND)->to_widget_desc(SECOND);
    desc.setProperty("name", "changed");
    _pWin->get_ct_actions()->object_change(table(SECOND), desc, "Change");
    QApplication::processEvents();
    ASSERT_EQ(1u, steps());
    ASSERT_TRUE(pCell->hasFocus());
    GuiEventSimulator::simulate_text_typed(pCell, "price");
    ASSERT_EQ("wordprice", last_cell(FIRST));
    step_back();
    EXPECT_EQ("word", last_cell(FIRST));
    EXPECT_EQ(1u, steps());
    expect_page_is_the_model();
}

// The table is higher than the window. The page goes to the changed place of the cell, also from another place
TEST_F(TableInUseTest, UndoShowsTheCell)
{
    CtString text{"first"};
    for (int i = 0; i < 80; ++i) text = text + "\nline";
    CtCellContent lines, word;
    lines.textSpans.push_back(CtTextSpan{text});
    word.textSpans.push_back(CtTextSpan{CtString{"word"}});
    buffer()->set_text("before\nafter");
    ASSERT_TRUE(insert_rich_table(_pWin, {{lines, lines}, {lines, word}}, 120, FIRST));
    _pWin->text_undo_point(_pWin->get_text_view());
    CtTextView& page = _pWin->get_text_view();
    QScrollBar* const pBar = page.verticalScrollBar();
    for (const auto& [row, col] : {std::pair<size_t, size_t>{1, 1}, {0, 0}}) {
        const auto f_expect_shown = [&, row = row, col = col](const char* when) {
            QTest::qWait(100);
            CtTextView* const pCell = table(FIRST)->get_cell_view(row, col);
            const QRect rect = pCell->get_iter_rect(pCell->get_buffer()->get_insert()->get_iter());
            const int y = pCell->viewport()->mapTo(page.viewport(), rect.topLeft()).y();
            EXPECT_TRUE(y >= 0 and y + rect.height() <= page.viewport()->height()) << when << " " << y << " " << page.viewport()->height();
        };
        SCOPED_TRACE(row);
        table(FIRST)->set_current_row_column(row, col);
        table(FIRST)->grab_focus();
        const CtTextBufferPtr pCellBuffer = table(FIRST)->get_cell_buffer(row, col);
        pCellBuffer->place_cursor(pCellBuffer->end());
        QTest::qWait(100);
        (void)pCellBuffer->insert(pCellBuffer->end(), " changed");
        const std::string changed = pCellBuffer->get_text().raw();
        step_back();
        f_expect_shown("undo in the cell");
        step_ahead();
        f_expect_shown("redo in the cell");
        for (const bool fromTop : {true, false}) {
            for (const bool isUndo : {true, false}) {
                go_to_page();
                buffer()->place_cursor(fromTop ? buffer()->begin() : buffer()->end());
                pBar->setValue(fromTop ? 0 : pBar->maximum());
                QTest::qWait(100);
                isUndo ? step_back() : step_ahead();
                EXPECT_EQ(not isUndo, changed == table(FIRST)->get_cell_buffer(row, col)->get_text().raw());
                f_expect_shown(isUndo ? "undo" : "redo");
            }
        }
    }
}

// The selected text is dragged with the mouse between the page and the cells
class DragOfTextTest : public TableInUseTest
{
protected:
    CtTextView& page() { return _pWin->get_text_view(); }
    CtTextView& cell(const int offset, const size_t row, const size_t col) { return *table(offset)->get_cell_view(row, col); }
    static std::string text_of(const CtTextView& view) { return view.get_buffer()->get_text().raw(); }
    void drag(CtTextView& from, const int start, const int end, CtTextView& to, const int offset, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        const QRect rect = to.get_iter_rect(to.get_buffer()->get_iter_at_offset(offset));
        drag(from, start, end, to.viewport(), QPoint{rect.left() + 1, rect.center().y()}, modifiers);
    }
    void drag(CtTextView& from, const int start, const int end, QWidget* const pTarget, const QPoint& target, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        from.setFocus();
        from.get_buffer()->select_range(from.get_buffer()->get_iter_at_offset(start), from.get_buffer()->get_iter_at_offset(end));
        QApplication::processEvents();
        const QPoint source = from.get_iter_rect(from.get_buffer()->get_iter_at_offset(start)).center();
        bool isDropped{false};
        QTimer::singleShot(0, [&]() {
            const auto f_send = [&](const QEvent::Type type, const Qt::MouseButton button, const Qt::MouseButtons buttons, const QPoint& pos) {
                QMouseEvent event{type, QPointF{pos}, QPointF{pTarget->mapToGlobal(pos)}, button, buttons, modifiers};
                QApplication::sendEvent(pTarget, &event);
            };
            f_send(QEvent::MouseMove, Qt::NoButton, Qt::LeftButton, target + QPoint{1, 0});
            f_send(QEvent::MouseMove, Qt::NoButton, Qt::LeftButton, target);
            isDropped = true;
            f_send(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton, target);
        });
        QTest::mousePress(from.viewport(), Qt::LeftButton, Qt::NoModifier, source);
        const QPoint away = source + QPoint{QApplication::startDragDistance() + 5, 0};
        QMouseEvent move{QEvent::MouseMove, QPointF{away}, QPointF{from.viewport()->mapToGlobal(away)}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(from.viewport(), &move);
        QApplication::processEvents();
        ASSERT_TRUE(isDropped);
    }
    // What the page and its cells show, one line for each view
    std::string all() {
        std::string ret;
        const CtNodeContent content = buildContentFromBuffer(buffer());
        for (const CtContentElement& element : content.getElements()) {
            if (element.isTextSpan()) {
                ret += element.textSpan.text.raw();
                continue;
            }
            ret += CtAnchWidgType::TableRich == element.widget.type ? "<" : "<object";
            for (const auto& row : element.widget.richTableData) {
                for (const CtCellContent& one : row) {
                    for (const CtTextSpan& span : one.textSpans) ret += span.text.raw();
                    ret += "|";
                }
            }
            ret += ">";
        }
        return ret;
    }
    // One step brings everything back
    void expect_one_step(const std::string& before, const std::string& after) {
        ASSERT_EQ(after, all());
        EXPECT_EQ(1u, steps());
        expect_page_is_the_model();
        for (int i = 0; i < 2; ++i) {
            step_back();
            EXPECT_EQ(before, all());
            expect_page_is_the_model();
            step_ahead();
            EXPECT_EQ(after, all());
            expect_page_is_the_model();
        }
        step_back();
    }
};

TEST_F(DragOfTextTest, FromThePageToACell)
{
    set_page("alpha beta gamma\n\nend", {17});
    const std::string before = "alpha beta gamma\n<word|word|word|word|>\nend";
    ASSERT_EQ(before, all());
    drag(page(), 0, 6, cell(17, 0, 1), 0);
    expect_one_step(before, "beta gamma\n<word|alpha word|word|word|>\nend");
    // text after the table
    drag(page(), 19, 22, cell(17, 1, 0), 4);
    expect_one_step(before, "alpha beta gamma\n<word|word|wordend|word|>\n");
}

// What was typed before and after the drag
TEST_F(DragOfTextTest, StepsAroundTheDrag)
{
    set_page("\nend", {1});
    const std::string before = all();
    page().get_buffer()->place_cursor(buffer()->begin());
    GuiEventSimulator::simulate_text_typed(&page(), "alpha beta gamma");
    drag(page(), 0, 6, cell(17, 0, 1), 0);
    const std::string after = "beta gamma\n<word|alpha word|word|word|>end";
    ASSERT_EQ(after, all());
    CtTextView& target = cell(11, 0, 1);
    EXPECT_TRUE(target.hasFocus());
    GuiEventSimulator::simulate_text_typed(&target, "new");
    EXPECT_EQ("beta gamma\n<word|alpha newword|word|word|>end", all());
    step_back();
    EXPECT_EQ(after, all());
    step_back();
    EXPECT_EQ("alpha beta gamma\n<word|word|word|word|>end", all());
    while (steps() > 0) step_back();
    EXPECT_EQ(before, all());
    while (bridge().canRedo()) step_ahead();
    EXPECT_EQ("beta gamma\n<word|alpha newword|word|word|>end", all());
    expect_page_is_the_model();
}

TEST_F(DragOfTextTest, FromACellToThePageAndToAnotherCell)
{
    set_page("one two\n\nend", {8});
    const std::string before = "one two\n<word|word|word|word|>\nend";
    ASSERT_EQ(before, all());
    drag(cell(8, 0, 0), 0, 3, page(), 4);
    expect_one_step(before, "one wortwo\n<d|word|word|word|>\nend");
    drag(cell(8, 0, 0), 0, 3, cell(8, 1, 1), 4);
    expect_one_step(before, "one two\n<d|word|word|wordwor|>\nend");
}

TEST_F(DragOfTextTest, InsideOfOneView)
{
    set_page("one two three\n\nend", {14});
    const std::string before = "one two three\n<word|word|word|word|>\nend";
    ASSERT_EQ(before, all());
    drag(page(), 0, 4, page(), 8);
    expect_one_step(before, "two one three\n<word|word|word|word|>\nend");
    drag(page(), 8, 13, page(), 0);
    expect_one_step(before, "threeone two \n<word|word|word|word|>\nend");
    drag(cell(14, 0, 0), 0, 2, cell(14, 0, 0), 3);
    expect_one_step(before, "one two three\n<rwod|word|word|word|>\nend");
}

// The text goes to a field of the window
TEST_F(DragOfTextTest, OutOfThePage)
{
    set_page("one two three\n\nend", {14});
    const std::string before = "one two three\n<word|word|word|word|>\nend";
    ASSERT_EQ(before, all());
    QLineEdit field{_pWin};
    field.setGeometry(_pWin->width() - 210, _pWin->height() - 60, 200, 40);
    field.setDragEnabled(true);
    field.show();
    field.raise();
    drag(page(), 0, 4, &field, QPoint{5, 20});
    EXPECT_EQ("one ", field.text().toStdString());
    expect_one_step(before, "two three\n<word|word|word|word|>\nend");
    field.clear();
    CtTextView& source = cell(14, 0, 0);
    source.setFocus();
    GuiEventSimulator::simulate_text_typed(&source, "new");
    _pWin->text_undo_point(source);
    ASSERT_EQ("one two three\n<wordnew|word|word|word|>\nend", all());
    drag(source, 1, 5, &field, QPoint{5, 20});
    EXPECT_EQ("ordn", field.text().toStdString());
    EXPECT_EQ("one two three\n<wew|word|word|word|>\nend", all());
    EXPECT_EQ(2u, steps());
    expect_page_is_the_model();
    step_back();
    EXPECT_EQ("one two three\n<wordnew|word|word|word|>\nend", all());
    step_back();
    EXPECT_EQ(before, all());
    expect_page_is_the_model();
}

TEST_F(DragOfTextTest, Copy)
{
    set_page("one two three\n\nend", {14});
    const std::string before = all();
    drag(page(), 0, 4, cell(14, 0, 0), 0, Qt::ControlModifier);
    expect_one_step(before, "one two three\n<one word|word|word|word|>\nend");
}

// A cell cannot have a table or a horizontal line
TEST_F(DragOfTextTest, WhatACellCannotHaveStays)
{
    CtDialogs::set_no_gui(false);
    auto on_scope_exit = scope_guard([](void*) { CtDialogs::set_no_gui(true); });
    std::vector<std::string> messages;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        if (auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            messages.push_back(pBox->text().toStdString());
            pBox->accept();
        }
    });
    timer.start(20);
    const auto f_wait = [&]() { (void)QTest::qWaitFor([&]() { return not messages.empty(); }, 1000); };

    set_page("first\n\nsecond\n\nend", {6, 15});
    const std::string before = "first\n<word|word|word|word|>\nsecond\n<word|word|word|word|>\nend";
    ASSERT_EQ(before, all());
    for (const int target : {15, 6}) { // another table, and the selected one itself
        SCOPED_TRACE(target);
        drag(page(), 0, 14, cell(target, 0, 0), 0);
        f_wait();
        EXPECT_EQ(std::vector<std::string>{"Inserting a Table inside a Rich Table Cell is not supported."}, messages);
        messages.clear();
        const std::string cellText = "first\n\nsecondword";
        expect_one_step(before, 15 == target ? "first\n<word|word|word|word|>\nsecond\n<" + cellText + "|word|word|word|>\nend"
                                             : "first\n<" + cellText + "|word|word|word|>\nsecond\n<word|word|word|word|>\nend");
    }
    // the same with the clipboard
    page().setFocus();
    buffer()->select_range(buffer()->begin(), buffer()->get_iter_at_offset(14));
    _pWin->clipboard_copy(page());
    enter(15);
    _pWin->clipboard_paste(cell(15, 1, 1));
    f_wait();
    EXPECT_EQ(std::vector<std::string>{"Inserting a Table inside a Rich Table Cell is not supported."}, messages);
    messages.clear();

    buffer()->set_text("");
    set_page("first\n\nsecond\n", {14});
    (void)insertObject(buffer(), buffer()->get_iter_at_offset(6), CtHorizLine::make_desc());
    _pWin->text_undo_point(page());
    _numStepsBefore = bridge().getUndoStackDescriptions().size();
    ASSERT_EQ("first\n<object>\nsecond\n<word|word|word|word|>", all());
    drag(page(), 0, 14, cell(15, 0, 0), 0);
    f_wait();
    EXPECT_EQ(std::vector<std::string>{"Inserting a Horizontal Line inside a Table Cell is not supported."}, messages);
    EXPECT_EQ("first\n<object>\nsecond\n<first\n\nsecondword|word|word|word|>", all());
}
