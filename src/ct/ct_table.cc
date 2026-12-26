/*
 * ct_table.cc
 *
 * Copyright 2026
 * martinakos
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


#include "ct_table.h"
#include "ct_buffer_converter.h"
#include "ct_const.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_object_host.h"
#include "ct_text_iter_util.h"
#include <QAbstractTextDocumentLayout>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <cmath>

namespace {

// The colour of a selected table, over its cells
class CtTableMarks : public QWidget
{
public:
    CtTableMarks(QWidget* pParent, std::function<void(QPainter&)> f_paint) : QWidget{pParent}, _f_paint{std::move(f_paint)} {
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter{this};
        _f_paint(painter);
    }
private:
    std::function<void(QPainter&)> _f_paint;
};

} // namespace

CtTableRich::CtTableRich(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
 : CtAnchoredWidget{pContext, desc, pParent}
{
    _colX = {0};
    _rowY = {0};
    _zoomFactor = pContext->get_rt_zoom_scale_factor();
    set_desc(desc);
}

CtTableRich::~CtTableRich()
{
    _busy = true;
}

std::unique_ptr<CtTableRich::Cell> CtTableRich::_make_cell(const CtCellContent& content)
{
    auto pCell = std::make_unique<Cell>();
    pCell->pBuffer = _pContext->get_new_text_buffer();
    _fill_cell(*pCell, content);
    pCell->pView = std::make_unique<CtTextView>(_pContext, this, CtTextView::Kind::TableCell);
    CtTextView* const pView = pCell->pView.get();
    pView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pView->set_buffer(pCell->pBuffer);
    pView->signal_key_press().connect([this, pView](QKeyEvent* pEvent) { return _on_cell_key_press(*pView, pEvent); });
    connect(pCell->pBuffer->document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, [this, pView]() { _cell_text_resized(pView); });
    connect(pView, &QTextEdit::cursorPositionChanged, this, [this, pView]() { if (pView->hasFocus()) _show_cursor_of(pView); });
    Cell* const pRaw = pCell.get();
    pCell->pBuffer->signal_changed().connect([this, pRaw]() {
        pRaw->contentIsOld = true;
        if (not _busy) _pContext->object_changed(this);
    });
    // a change of only the format is not a change of the text
    const auto f_format_changed = [pRaw](const CtTextTagPtr&, const CtTextIter&, const CtTextIter&) { pRaw->contentIsOld = true; };
    pCell->pBuffer->signal_apply_tag().connect(f_format_changed);
    pCell->pBuffer->signal_remove_tag().connect(f_format_changed);
    if (isVisible()) pView->show();
    return pCell;
}

void CtTableRich::_fill_cell(Cell& cell, const CtCellContent& content)
{
    const bool wasBusy = _busy;
    _busy = true;
    buildBufferFromCell(content, cell.pBuffer);
    cell.measureWidth = true;
    cell.laidOutWidth = -1;
    cell.contentIsOld = true;
    _busy = wasBusy;
}

const CtCellContent& CtTableRich::_content(const Cell& cell) const
{
    // the objects of a cell can change without a change of the text
    if (cell.contentIsOld or not cell.content.embeddedWidgets.empty()) {
        cell.content = buildCellFromBuffer(cell.pBuffer);
        cell.contentIsOld = false;
    }
    return cell.content;
}

CtWidgetDesc CtTableRich::to_widget_desc(const int charOffset) const
{
    CtWidgetDesc desc = CtAnchoredWidget::to_widget_desc(charOffset);
    desc.richTableData.clear();
    desc.richTableData.reserve(_rows.size());
    for (const Row& row : _rows) {
        desc.richTableData.emplace_back();
        desc.richTableData.back().reserve(row.size());
        for (const auto& pCell : row) desc.richTableData.back().push_back(_content(*pCell));
    }
    return desc;
}

bool CtTableRich::set_desc(const CtWidgetDesc& newDesc)
{
    if (CtAnchWidgType::TableRich != newDesc.type) return false;
    CtWidgetDesc desc = newDesc;
    CtTableOps::make_regular(desc);
    const auto& cells = desc.richTableData;
    const bool wasBusy = _busy;
    _busy = true;

    // The rows that are the same at the start and at the end stay as they are. If the number
    // of rows did not change it may be the columns
    const size_t oldCols = _rows.empty() ? 0u : _rows.front().size();
    const size_t newCols = cells.front().size();
    const auto f_common = [](const size_t oldNum, const size_t newNum, const std::function<bool(size_t, size_t)>& f_equal) {
        size_t start{0}, end{0};
        const size_t most = std::min(oldNum, newNum);
        while (start < most and f_equal(start, start)) ++start;
        while (end < most - start and f_equal(oldNum - 1 - end, newNum - 1 - end)) ++end;
        return start;
    };
    if (oldCols != newCols and not _rows.empty()) {
        const size_t rows = std::min(_rows.size(), cells.size());
        const size_t start = f_common(oldCols, newCols, [&](const size_t oldCol, const size_t newCol) {
            for (size_t r = 0; r < rows; ++r) if (_content(*_rows[r][oldCol]) != cells[r][newCol]) return false;
            return true;
        });
        for (Row& row : _rows) {
            if (oldCols > newCols) row.erase(row.begin() + start, row.begin() + start + (oldCols - newCols));
            else for (size_t c = 0; c < newCols - oldCols; ++c) row.insert(row.begin() + start + c, _make_cell(CtCellContent{}));
        }
    }
    if (_rows.size() != cells.size()) {
        const size_t oldRows = _rows.size();
        const size_t newRows = cells.size();
        const size_t start = f_common(oldRows, newRows, [&](const size_t oldRow, const size_t newRow) {
            for (size_t c = 0; c < newCols; ++c) if (_content(*_rows[oldRow][c]) != cells[newRow][c]) return false;
            return true;
        });
        if (oldRows > newRows) {
            _rows.erase(_rows.begin() + start, _rows.begin() + start + (oldRows - newRows));
        }
        else {
            for (size_t r = start; r < start + (newRows - oldRows); ++r) {
                Row row;
                for (size_t c = 0; c < newCols; ++c) row.push_back(_make_cell(cells[r][c]));
                _rows.insert(_rows.begin() + r, std::move(row));
            }
        }
    }
    for (size_t r = 0; r < _rows.size(); ++r) {
        for (size_t c = 0; c < newCols; ++c) {
            Cell& cell = *_rows[r][c];
            if (_content(cell) == cells[r][c]) continue;
            _fill_cell(cell, cells[r][c]);
        }
    }

    _desc = desc;
    _desc.richTableData.clear(); // it is in the cells
    _colWidths = CtTableOps::col_widths(desc);
    _style = CtTableStyle::fromWidgetDesc(desc);
    _currentRow = current_row();
    _colX.assign(newCols + 1, 0);
    _currentColumn = current_column();
    _busy = wasBusy;
    _apply_style();
    return true;
}

// The look of every cell, and then their places
void CtTableRich::_apply_style()
{
    const QColor pageBackground = to_qcolor(_pContext->get_ct_config()->rtDefBg);
    const bool wasBusy = _busy;
    _busy = true;
    const size_t rows = get_num_rows(), cols = get_num_columns();
    for (size_t r = 0; r < rows; ++r) {
        for (size_t c = 0; c < cols; ++c) {
            Cell& cell = *_rows[r][c];
            const std::string color = get_cell_bg_color(_style, r, c);
            cell.pView->set_background(color.empty() ? pageBackground : QColor{QString::fromStdString(color)});
            const std::string halign = get_cell_halign(_style, r, c);
            cell.pView->set_default_alignment("center" == halign ? Qt::AlignHCenter : ("right" == halign ? Qt::AlignRight : Qt::AlignLeft));
            // The objects of a cell follow the alignment of the cell
            for (const CtChildAnchorPtr& pAnchor : cell.pBuffer->get_child_anchors()) {
                const CtTextIter start = cell.pBuffer->get_iter_at_child_anchor(pAnchor);
                CtTextIter end = start;
                end.forward_char();
                const std::map<std::string, std::string> attributes = start.get_attributes();
                const auto it = attributes.find(CtConst::TAG_JUSTIFICATION);
                if (it != attributes.end() and it->second == halign) continue;
                const auto f_tag = [&cell](const std::string& value) { return cell.pBuffer->get_tag_table()->name_exist_or_create(CtConst::TAG_JUSTIFICATION, value); };
                if (it != attributes.end()) cell.pBuffer->remove_tag_by_name(f_tag(it->second), start, end);
                cell.pBuffer->apply_tag_by_name(f_tag(halign), start, end);
            }
            const bool wrap = get_cell_wrap(_style, r, c, CtConfig::tableLineWrapping);
            if (wrap != cell.wrap) cell.measureWidth = true;
            cell.wrap = wrap;
            cell.borders = get_cell_borders(_style, r, c, rows, cols);
        }
    }
    _busy = wasBusy;
    _layout_all();
    update();
}

// ---- Sizes

int CtTableRich::_scaled(const int pixels) const { return static_cast<int>(std::ceil(pixels * _zoomFactor)); }

int CtTableRich::get_col_width(const size_t col) const
{
    return col < _colWidths.size() and _colWidths[col] > 0 ? _colWidths[col] : get_col_width_default();
}

int CtTableRich::borderWidth(const size_t row, const size_t col, const Side side) const
{
    return _rows.at(row).at(col)->borderPixels[static_cast<size_t>(side)];
}

QRect CtTableRich::cell_rect(const size_t row, const size_t col) const
{
    return QRect{QPoint{_colX.at(col), _rowY.at(row)}, QPoint{_colX.at(col + 1) - 1, _rowY.at(row + 1) - 1}};
}

int CtTableRich::_text_width(const Cell& cell, const size_t col) const
{
    const int width = _colX[col + 1] - _colX[col];
    return std::max(8, width - cell.borderPixels[static_cast<size_t>(Side::Left)] - cell.borderPixels[static_cast<size_t>(Side::Right)]);
}

// The lines of a cell without wrapping make its column wider, and an object that does not fit too
void CtTableRich::_measure_width(Cell& cell, const size_t col)
{
    if (not cell.measureWidth) return;
    QTextDocument* const pDoc = cell.pBuffer->document();
    const int sides = cell.borderPixels[static_cast<size_t>(Side::Left)] + cell.borderPixels[static_cast<size_t>(Side::Right)];
    if (cell.wrap) {
        pDoc->setTextWidth(std::max(8, _scaled(get_col_width(col)) - sides));
        cell.neededWidth = static_cast<int>(std::ceil(pDoc->size().width())) + sides;
    }
    else {
        pDoc->setTextWidth(-1);
        cell.neededWidth = static_cast<int>(std::ceil(pDoc->idealWidth())) + 1/*the cursor*/ + sides;
    }
    cell.laidOutWidth = -1;
    cell.measureWidth = false;
}

void CtTableRich::_measure_height(Cell& cell, const int textWidth)
{
    if (textWidth == cell.laidOutWidth) return;
    QTextDocument* const pDoc = cell.pBuffer->document();
    pDoc->setTextWidth(textWidth);
    cell.textHeight = static_cast<int>(std::ceil(pDoc->size().height()));
    cell.laidOutWidth = textWidth;
}

// True if the width of the column is another one
bool CtTableRich::_update_col_width(const size_t col)
{
    int width = _scaled(get_col_width(col));
    for (const Row& row : _rows) width = std::max(width, row[col]->neededWidth);
    const int change = width - (_colX[col + 1] - _colX[col]);
    if (0 == change) return false;
    for (size_t c = col + 1; c < _colX.size(); ++c) _colX[c] += change;
    return true;
}

int CtTableRich::_row_height(const size_t row) const
{
    int height = std::max(1, _scaled(get_row_min_height(_style, row)));
    for (const auto& pCell : _rows[row]) {
        height = std::max(height, pCell->textHeight + pCell->borderPixels[static_cast<size_t>(Side::Top)] + pCell->borderPixels[static_cast<size_t>(Side::Bottom)]);
    }
    return height;
}

void CtTableRich::_layout_all()
{
    const bool wasBusy = _busy;
    _busy = true;
    // A border that is there can always be seen
    const auto f_border = [this](const CtTableBorder& border) { return border.width <= 0 ? 0 : std::max(1, _scaled(border.width)); };
    const size_t cols = get_num_columns();
    for (Row& row : _rows) {
        for (size_t c = 0; c < cols; ++c) {
            Cell& cell = *row[c];
            const std::array<int, 4> pixels{f_border(cell.borders.top), f_border(cell.borders.right), f_border(cell.borders.bottom), f_border(cell.borders.left)};
            if (pixels != cell.borderPixels) cell.measureWidth = true;
            cell.borderPixels = pixels;
            if (cell.wrap) cell.measureWidth = true; // the width of the column may be another one
            _measure_width(cell, c);
        }
    }
    for (size_t c = 0; c < cols; ++c) (void)_update_col_width(c);
    _rowY.assign(_rows.size() + 1, 0);
    for (size_t r = 0; r < _rows.size(); ++r) {
        for (size_t c = 0; c < cols; ++c) _measure_height(*_rows[r][c], _text_width(*_rows[r][c], c));
        _rowY[r + 1] = _rowY[r] + _row_height(r);
    }
    _place_rows(0);
    _busy = wasBusy;
    _set_size();
}

// After a change in the text of a row
void CtTableRich::_layout_row(const size_t row)
{
    const bool wasBusy = _busy;
    _busy = true;
    bool other_widths{false};
    for (size_t c = 0; c < get_num_columns(); ++c) {
        if (not _rows[row][c]->measureWidth) continue;
        _measure_width(*_rows[row][c], c);
        if (_update_col_width(c)) other_widths = true;
    }
    if (other_widths) {
        _busy = wasBusy;
        _layout_all();
        return;
    }
    for (size_t c = 0; c < get_num_columns(); ++c) _measure_height(*_rows[row][c], _text_width(*_rows[row][c], c));
    const int change = _row_height(row) - (_rowY[row + 1] - _rowY[row]);
    if (0 != change) {
        for (size_t r = row + 1; r < _rowY.size(); ++r) _rowY[r] += change;
        _place_rows(row);
    }
    else {
        for (size_t c = 0; c < get_num_columns(); ++c) _place_cell(row, c);
    }
    _busy = wasBusy;
    if (0 != change) _set_size();
}

void CtTableRich::_place_rows(const size_t from_row)
{
    for (size_t r = from_row; r < _rows.size(); ++r) {
        for (size_t c = 0; c < get_num_columns(); ++c) _place_cell(r, c);
    }
}

// In the middle or at the bottom the view is only as high as its text
void CtTableRich::_place_cell(const size_t row, const size_t col)
{
    Cell& cell = *_rows[row][col];
    const auto f_border = [&cell](const Side side) { return cell.borderPixels[static_cast<size_t>(side)]; };
    QRect rect = cell_rect(row, col).adjusted(f_border(Side::Left), f_border(Side::Top), -f_border(Side::Right), -f_border(Side::Bottom));
    const int spare = rect.height() - cell.textHeight;
    const std::string valign = get_cell_valign(_style, row, col);
    if (spare > 0 and "top" != valign) {
        rect.setTop(rect.top() + ("middle" == valign ? spare / 2 : spare));
        rect.setHeight(cell.textHeight);
    }
    if (cell.pView->geometry() != rect) cell.pView->setGeometry(rect);
    cell.pView->get_object_host()->schedule_placing();
}

void CtTableRich::_set_size()
{
    const QSize size{std::max(1, _colX.back()), std::max(1, _rowY.back())};
    if (size == _size) {
        update();
        return;
    }
    _size = size;
    _size_changed();
}

void CtTableRich::_cell_text_resized(const CtTextView* pView)
{
    if (_busy) return;
    size_t row, col;
    if (not find_cell(pView, row, col)) return;
    _rows[row][col]->measureWidth = true;
    _layout_row(row);
}

void CtTableRich::apply_zoom(const double scaleFactor)
{
    if (scaleFactor == _zoomFactor) return;
    _zoomFactor = scaleFactor;
    for (Row& row : _rows) {
        for (auto& pCell : row) {
            pCell->measureWidth = true;
            pCell->laidOutWidth = -1;
        }
    }
    _layout_all();
}

// ---- Cells

CtTextView* CtTableRich::get_cell_view(const size_t row, const size_t col) const
{
    return row < _rows.size() and col < _rows[row].size() ? _rows[row][col]->pView.get() : nullptr;
}

CtTextBufferPtr CtTableRich::get_cell_buffer(const size_t row, const size_t col) const
{
    return row < _rows.size() and col < _rows[row].size() ? _rows[row][col]->pBuffer : CtTextBufferPtr{};
}

bool CtTableRich::find_cell(const QWidget* pView, size_t& row, size_t& col) const
{
    for (row = 0; row < _rows.size(); ++row) {
        for (col = 0; col < _rows[row].size(); ++col) {
            if (_rows[row][col] and _rows[row][col]->pView.get() == pView) return true;
        }
    }
    return false;
}

CtString CtTableRich::get_line_content(const size_t row, const size_t col, const int match_end_offset) const
{
    const CtTextBufferPtr pBuffer = get_cell_buffer(row, col);
    return pBuffer ? CtTextIterUtil::get_line_content(pBuffer, match_end_offset) : CtString{"!?"};
}

void CtTableRich::set_current_row_column(const size_t row, const size_t col)
{
    if (row < get_num_rows()) _currentRow = row;
    if (col < get_num_columns()) _currentColumn = col;
}

void CtTableRich::grab_focus()
{
    CtTextView& view = curr_cell_text_view();
    view.setFocus();
    // it may have had the focus already
    _pContext->view_got_focus(view);
    _show_cursor_of(&view);
}

void CtTableRich::set_selection_at_offset_n_delta(const int offset, const int delta)
{
    curr_cell_text_view().set_selection_at_offset_n_delta(offset, delta);
    _show_cursor_of(&curr_cell_text_view());
}

// The page scrolls to the cursor, when the table has its place
void CtTableRich::_show_cursor_of(CtTextView* pView)
{
    QMetaObject::invokeMethod(this, [this, pGuard = QPointer<CtTextView>{pView}]() {
        CtTextView* const pPage = get_parent_view();
        if (not pGuard or not pPage or not pGuard->get_buffer() or not isVisible()) return;
        const QRect cursor = pGuard->get_iter_rect(pGuard->get_buffer()->get_insert()->get_iter());
        pPage->show_rect(QRect{pGuard->viewport()->mapTo(pPage->viewport(), cursor.topLeft()), cursor.size()});
    }, Qt::QueuedConnection);
}

bool CtTableRich::_on_cell_key_press(CtTextView& view, QKeyEvent* pEvent)
{
    size_t row, col;
    if (not find_cell(&view, row, col)) return false;
    set_current_row_column(row, col);
    const int key = pEvent->key();
    const bool enter = Qt::Key_Return == key or Qt::Key_Enter == key;
    // What was typed until now is a step for the undo
    if (enter or Qt::Key_Space == key or Qt::Key_Backspace == key or Qt::Key_Delete == key) _pContext->text_undo_point(view);

    const bool ctrl = pEvent->modifiers() & Qt::ControlModifier;
    const bool alt = pEvent->modifiers() & Qt::AltModifier;
    const bool shift = pEvent->modifiers() & Qt::ShiftModifier;
    const CtTextBufferPtr& pBuffer = view.get_buffer();
    const CtTextIter cursor = pBuffer->get_insert()->get_iter();
    const size_t cols = get_num_columns(), rows = get_num_rows();
    if (ctrl) {
        const CtTextBufferPtr pPageBuffer = get_parent_buffer();
        if (Qt::Key_Space == key and not alt and pPageBuffer and get_parent_view()) {
            CtTextIter after = pPageBuffer->get_iter_at_child_anchor(getTextChildAnchor());
            after.forward_char();
            pPageBuffer->place_cursor(after);
            get_parent_view()->setFocus();
            return true;
        }
        if (Qt::Key_Backslash != key) return false;
        if (alt) { if (row > 0) --row; }
        else if (row + 1 < rows) ++row;
    }
    else if (alt or shift) {
        return false;
    }
    else if (Qt::Key_Up == key) {
        if (0 == row or not view.cursor_is_in_first_line()) return false;
        --row;
    }
    else if (Qt::Key_Down == key) {
        if (row + 1 == rows or not view.cursor_is_in_last_line()) return false;
        ++row;
    }
    else if (Qt::Key_Left == key) {
        if (cursor.get_offset() > 0 or pBuffer->get_has_selection() or (0 == row and 0 == col)) return false;
        if (col > 0) --col;
        else { col = cols - 1; --row; }
    }
    else if (Qt::Key_Right == key) {
        if (not cursor.is_end() or pBuffer->get_has_selection() or (row + 1 == rows and col + 1 == cols)) return false;
        if (col + 1 < cols) ++col;
        else { col = 0; ++row; }
    }
    else {
        return false;
    }
    set_current_row_column(row, col);
    grab_focus();
    return true;
}

// ---- The mouse. Part of a cell may be outside its view, when its text is not at the top

CtTextView* CtTableRich::_view_at(const QPoint& pos) const
{
    for (size_t r = 0; r < get_num_rows(); ++r) {
        if (pos.y() < _rowY[r] or pos.y() >= _rowY[r + 1]) continue;
        for (size_t c = 0; c < get_num_columns(); ++c) {
            const QRect inside = cell_rect(r, c).adjusted(borderWidth(r, c, Side::Left), borderWidth(r, c, Side::Top), -borderWidth(r, c, Side::Right), -borderWidth(r, c, Side::Bottom));
            if (inside.contains(pos)) return _rows[r][c]->pView.get();
        }
    }
    return nullptr;
}

bool CtTableRich::_pass_to_cell(QMouseEvent* pEvent)
{
    if (not _pMouseCell) return false;
    QWidget* const pViewport = _pMouseCell->viewport();
    QPointF pos = pViewport->mapFrom(this, pEvent->position().toPoint());
    pos.setY(std::clamp(pos.y(), 0.0, std::max(0.0, pViewport->height() - 1.0)));
    QMouseEvent event{pEvent->type(), pos, pEvent->globalPosition(), pEvent->button(), pEvent->buttons(), pEvent->modifiers(), pEvent->pointingDevice()};
    event.setTimestamp(pEvent->timestamp());
    QCoreApplication::sendEvent(pViewport, &event);
    pEvent->accept();
    return true;
}

void CtTableRich::mousePressEvent(QMouseEvent* pEvent)
{
    _pMouseCell = _view_at(pEvent->position().toPoint());
    if (_pMouseCell) _pMouseCell->setFocus(Qt::MouseFocusReason);
    if (not _pass_to_cell(pEvent)) CtAnchoredWidget::mousePressEvent(pEvent);
}

void CtTableRich::mouseMoveEvent(QMouseEvent* pEvent)
{
    if (not _pass_to_cell(pEvent)) CtAnchoredWidget::mouseMoveEvent(pEvent);
}

void CtTableRich::mouseReleaseEvent(QMouseEvent* pEvent)
{
    if (not _pass_to_cell(pEvent)) CtAnchoredWidget::mouseReleaseEvent(pEvent);
    _pMouseCell = nullptr;
}

void CtTableRich::mouseDoubleClickEvent(QMouseEvent* pEvent)
{
    _pMouseCell = _view_at(pEvent->position().toPoint());
    if (not _pass_to_cell(pEvent)) CtAnchoredWidget::mouseDoubleClickEvent(pEvent);
}

void CtTableRich::contextMenuEvent(QContextMenuEvent* pEvent)
{
    if (CtTextView* const pView = _view_at(pEvent->pos())) {
        QWidget* const pViewport = pView->viewport();
        QContextMenuEvent event{pEvent->reason(), pViewport->mapFrom(this, pEvent->pos()), pEvent->globalPos(), pEvent->modifiers()};
        QCoreApplication::sendEvent(pViewport, &event);
    }
    pEvent->accept();
}

// ---- Painting

void CtTableRich::paintEvent(QPaintEvent* pEvent)
{
    QPainter painter{this};
    const QRect visible = pEvent->rect();
    for (size_t r = 0; r < get_num_rows(); ++r) {
        if (_rowY[r + 1] < visible.top()) continue;
        if (_rowY[r] > visible.bottom()) break;
        for (size_t c = 0; c < get_num_columns(); ++c) {
            const Cell& cell = *_rows[r][c];
            const QRect rect = cell_rect(r, c);
            painter.fillRect(rect, cell.pView->palette().color(QPalette::Base));
            const int top = borderWidth(r, c, Side::Top), right = borderWidth(r, c, Side::Right);
            const int bottom = borderWidth(r, c, Side::Bottom), left = borderWidth(r, c, Side::Left);
            const auto f_fill = [&painter](const int x, const int y, const int w, const int h, const std::string& color) {
                if (w > 0 and h > 0 and not color.empty()) painter.fillRect(x, y, w, h, QColor{QString::fromStdString(color)});
            };
            const int x = rect.x(), y = rect.y(), w = rect.width(), h = rect.height();
            f_fill(x + left, y, w - left - right, top, cell.borders.top.color);
            f_fill(x + left, y + h - bottom, w - left - right, bottom, cell.borders.bottom.color);
            f_fill(x, y + top, left, h - top - bottom, cell.borders.left.color);
            f_fill(x + w - right, y + top, right, h - top - bottom, cell.borders.right.color);
            f_fill(x, y, left, top, cell.borders.cornerTL);
            f_fill(x + w - right, y, right, top, cell.borders.cornerTR);
            f_fill(x, y + h - bottom, left, bottom, cell.borders.cornerBL);
            f_fill(x + w - right, y + h - bottom, right, bottom, cell.borders.cornerBR);
        }
    }
}

void CtTableRich::resizeEvent(QResizeEvent* pEvent)
{
    CtAnchoredWidget::resizeEvent(pEvent);
    if (_pMarks) _pMarks->setGeometry(rect());
}

void CtTableRich::_marks_changed()
{
    if (not get_selected() and not getFlashHighlight()) {
        if (_pMarks) _pMarks->hide();
        return;
    }
    if (not _pMarks) _pMarks = new CtTableMarks{this, [this](QPainter& painter) { _paint_marks(painter); }};
    _pMarks->setGeometry(rect());
    _pMarks->raise();
    _pMarks->show();
    _pMarks->update();
}
