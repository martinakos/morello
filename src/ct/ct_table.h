/*
 * ct_table.h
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


#pragma once

#include "ct_table_ops.h"
#include "ct_text_view.h"
#include "ct_widgets.h"
#include <QPointer>
#include <array>
#include <memory>
#include <vector>

// A table with rich text in its cells. Every cell has its own text view. The table paints the
// background and the borders of the cells, and gives each cell its place.
// The changes of rows, columns and look are made on the description of the table (CtTableOps)
// and shown with set_desc
class CtTableRich : public CtAnchoredWidget
{
    Q_OBJECT
public:
    enum class Side { Top, Right, Bottom, Left };

    CtTableRich(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);
    ~CtTableRich() override;

    CtWidgetDesc to_widget_desc(int charOffset) const override;
    // Builds only what is different
    bool set_desc(const CtWidgetDesc& desc) override;
    QSize get_object_size() const override { return _size; }
    void apply_zoom(double scaleFactor) override;
    CtTextBufferPtr get_cell_buffer(size_t row, size_t col) const override;

    size_t get_num_rows() const { return _rows.size(); }
    size_t get_num_columns() const { return _colX.empty() ? 0u : _colX.size() - 1u; }
    size_t current_row() const { return std::min(_currentRow, get_num_rows() - 1u); }
    size_t current_column() const { return std::min(_currentColumn, get_num_columns() - 1u); }
    void set_current_row_column(size_t row, size_t col);
    // Without zoom
    int get_col_width_default() const { return _desc.getColWidthDefault(); }
    int get_col_width(size_t col) const;
    const CtTableStyle& getTableStyle() const { return _style; }

    CtTextView* get_cell_view(size_t row, size_t col) const;
    CtTextView& curr_cell_text_view() const { return *get_cell_view(current_row(), current_column()); }
    // False when the view is not of this table
    bool find_cell(const QWidget* pView, size_t& row, size_t& col) const;

    // As they are on the screen
    QRect cell_rect(size_t row, size_t col) const;   // with its borders
    int  borderWidth(size_t row, size_t col, Side side) const;

    void grab_focus();

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;
    void contextMenuEvent(QContextMenuEvent* pEvent) override;
    void _marks_changed() override;

private:
    struct Cell {
        CtTextBufferPtr pBuffer;
        std::unique_ptr<CtTextView> pView;
        mutable CtCellContent content;
        mutable bool contentIsOld{true};
        CtCellBorders borders;
        std::array<int, 4> borderPixels{};  // by Side
        bool wrap{false};
        bool measureWidth{true};
        int  neededWidth{0};                // of the text, when it does not fit in the column
        int  laidOutWidth{-1};
        int  textHeight{0};
    };
    using Row = std::vector<std::unique_ptr<Cell>>;

    std::unique_ptr<Cell> _make_cell(const CtCellContent& content);
    void _fill_cell(Cell& cell, const CtCellContent& content);
    const CtCellContent& _content(const Cell& cell) const;
    void _apply_style();
    void _cell_text_resized(const CtTextView* pView);
    bool _on_cell_key_press(CtTextView& view, QKeyEvent* pEvent);
    void _show_cursor_of(CtTextView* pView);

    void _measure_width(Cell& cell, size_t col);
    void _measure_height(Cell& cell, int textWidth);
    int  _text_width(const Cell& cell, size_t col) const;
    int  _row_height(size_t row) const;
    int  _scaled(int pixels) const;
    bool _update_col_width(size_t col);
    void _layout_all();
    void _layout_row(size_t row);
    void _place_rows(size_t from_row);
    void _place_cell(size_t row, size_t col);
    void _set_size();
    CtTextView* _view_at(const QPoint& pos) const;
    bool _pass_to_cell(QMouseEvent* pEvent);

    std::vector<Row> _rows;       // the first one is the header
    std::vector<int> _colWidths;  // without zoom, 0 for the default width
    std::vector<int> _colX, _rowY; // where each one starts, and the end of the last one
    CtTableStyle _style;
    double _zoomFactor{1.0};
    QSize  _size;
    size_t _currentRow{0}, _currentColumn{0};
    bool   _busy{false};          // the table itself is changing the texts or their widths
    QPointer<CtTextView> _pMouseCell;
    QWidget* _pMarks{nullptr};
};
