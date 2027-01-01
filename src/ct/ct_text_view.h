/*
 * ct_text_view.h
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

#include "ct_page_context.h"
#include "ct_types.h"
#include <QPointer>
#include <QTextEdit>
#include <functional>
#include <QTimer>
#include <memory>
#include <optional>

class CtObjectHost;
class CtSpellHighlighter;

// Shows and edits the text of a page or of a table cell. Everything that changes the text goes
// through its CtTextBuffer: QTextEdit only draws the text and moves the cursor
class CtTextView : public QTextEdit
{
    Q_OBJECT
public:
    enum class Kind { Page, TableCell };
    explicit CtTextView(CtPageContext* pContext, QWidget* pParent = nullptr, Kind kind = Kind::Page);
    ~CtTextView() override;

    void set_buffer(const CtTextBufferPtr& pBuffer);
    const CtTextBufferPtr& get_buffer() const { return _pBuffer; }
    CtObjectHost* get_object_host() const { return _pHost.get(); }
    bool is_table_cell() const { return Kind::TableCell == _kind; }

    void set_theme_colors(const CtConfig& config);
    void set_colors(const QColor& text, const QColor& background, const QColor& selText, const QColor& selBackground);
    void set_background(const QColor& color);
    // Paints over the top corner of the page at the side of the tree, from (0, 0) to this size
    static constexpr int CORNER_SIZE{8};
    void set_corner_painter(std::function<void(QPainter&)> f_paint) { _fPaintCorner = std::move(f_paint); }
    // Of the lines without an alignment of their own
    void set_default_alignment(Qt::Alignment alignment);
    void set_line_wrap(bool wrap);
    // The same text stays at the top
    void change_line_wrap(bool wrap);
    // The page can be scrolled at least this far, for what goes beyond the text, such as a drawing
    void set_minimum_extent(int width, int height);
    // Gives the whole text and its objects their places now. Qt leaves the end of a long text for later
    void finish_layout();

    // Shows the text from this offset, with the selection
    void set_selection_at_offset_n_delta(int offset, int delta);
    void list_change_level(const CtTextIter& iter_insert, const CtListInfo& list_info, bool level_increase);
    void replace_text(const CtString& text, int start_offset, int end_offset);
    // The part of the height, from 0 to 0.5, that stays free above and below
    void scroll_to(const CtTextIter& iter, double margin = TEXT_SCROLL_MARGIN);
    // Scrolls only if it cannot be seen
    // The spelling was switched on or off
    void update_spell_check();
    // Nothing when the spelling is not checked
    CtSpellHighlighter* get_spell() const { return _uSpell.get(); }
    void show_rect(const QRect& rect);

    // A line of the page, or of a cell of a table in it, and the height of the view where a point of it is
    struct Place {
        QPointer<const QWidget> pView; // a CtTextView
        int    offset{0};
        double part{0.0}; // of the height of the line, from its top
        int    y{0};
    };
    Place get_place_at(const QPoint& pos) const;
    // Scrolls until the point is at its height again, after the size of the text has changed
    void scroll_place_back(const Place& place);
    bool cursor_is_in_first_line() const;
    bool cursor_is_in_last_line() const;
    void insert_typed_text(const CtString& text);
    void delete_text(bool forward, bool whole_word);
    // What an input method is composing goes into the text
    void commit_composition();
    void select_paragraph(CtTextIter iter);
    void select_line(const QPoint& pos);

    // Between the margins of the page
    int get_text_width() const;
    // In the coordinates of the viewport
    QPointF scroll_offset() const;                              // of the text
    std::optional<CtTextIter> get_char_at(const QPoint& pos) const; // only when it is over a character
    CtTextIter get_iter_at(const QPoint& pos) const;            // the nearest place for the cursor
    QRect get_iter_rect(const CtTextIter& iter) const;
    // One for each line of the text between the two offsets
    std::vector<QRect> get_range_rects(int start, int end) const;
    int get_hovering_link_offset() const { return _hoveringLinkOffset; }

    // Called first. A function that returns true has done what the key asked for
    CtSignal<bool(QKeyEvent*)>& signal_key_press() { return _signalKeyPress; }
    CtSignal<void()>& signal_scrolled() { return _signalScrolled; }

    static constexpr double TEXT_SCROLL_MARGIN{0.1};

protected:
    bool event(QEvent* pEvent) override;
    bool viewportEvent(QEvent* pEvent) override;
    void keyPressEvent(QKeyEvent* pEvent) override;
    void inputMethodEvent(QInputMethodEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;
    void contextMenuEvent(QContextMenuEvent* pEvent) override;
    void wheelEvent(QWheelEvent* pEvent) override;
    void paintEvent(QPaintEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    void scrollContentsBy(int dx, int dy) override;
    void focusInEvent(QFocusEvent* pEvent) override;
    void focusOutEvent(QFocusEvent* pEvent) override;
    void dragEnterEvent(QDragEnterEvent* pEvent) override;
    void dragMoveEvent(QDragMoveEvent* pEvent) override;
    void dragLeaveEvent(QDragLeaveEvent* pEvent) override;
    void dropEvent(QDropEvent* pEvent) override;
    QMimeData* createMimeDataFromSelection() const override;
    bool canInsertFromMimeData(const QMimeData* pSource) const override;
    void insertFromMimeData(const QMimeData* pSource) override;

private:
    bool _can_change() const;
    void _setup_document();
    void _apply_margins();
    void _give_width_to_aligned_lines();
    void _apply_minimum_extent();
    QRect _corner_rect() const;
    // Top and height of the line, in the viewport
    std::pair<double, double> _line_span(int offset) const;
    void _apply_buffer_cursor();
    void _on_view_cursor_moved();
    bool _handle_tab(bool backwards);
    void _handle_return(bool shift);
    void _clear_composition();
    void _handle_navigation(QKeyEvent* pEvent);
    bool _smart_home_end(QKeyEvent* pEvent);
    void _after_quote(char32_t quote);
    void _after_space();
    void _after_return(bool shift);
    bool _apply_tag_try_link(CtTextIter iter_end, int offset_cursor);
    CtString _get_former_line_indentation(CtTextIter iter_start) const;
    void _special_char_replace(char32_t special_char, const CtTextIter& iter_start, const CtTextIter& iter_insert);
    void _update_pointer(const QPoint& pos);
    void _start_drag();
    void _erase_dragged();
    void _share_selection();

    CtPageContext* const _pContext;
    const Kind _kind;
    std::unique_ptr<CtObjectHost> _pHost;
    CtTextBufferPtr _pBuffer;
    std::unique_ptr<CtSpellHighlighter> _uSpell;
    CtConnection _connCursorSet, _connFormats;
    CtSignal<bool(QKeyEvent*)> _signalKeyPress;
    CtSignal<void()> _signalScrolled;
    QTimer _primaryTimer;
    bool _syncingCursor{false};
    QTextCursor _composition;                // where an input method is composing. Null when it is not
    QSize _minimumExtent{0, 0};
    int  _hoveringLinkOffset{-1};
    CtString _toolTip;

    std::optional<QPoint> _pressInSelection; // a drag of the selected text may start
    bool _dragging{false};
    bool _dropDone{false};                   // the view where it was dropped has moved the text
    CtTextMarkPtr _pDragStart, _pDragEnd;
    int  _dropPos{-1};
    std::function<void(QPainter&)> _fPaintCorner;
    CtString _pressedLink;
    QPoint _pressPos;
    ulong _doubleClickTime{0};
    QPoint _doubleClickPos;
};
