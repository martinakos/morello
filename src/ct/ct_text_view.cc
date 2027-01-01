/*
 * ct_text_view.cc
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


#include "ct_text_view.h"
#include "ct_image.h"
#include "ct_list.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_object_host.h"
#include "ct_spell.h"
#include "ct_text_iter_util.h"
#include "ct_widgets.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QDrag>
#include <QHelpEvent>
#include <QInputMethod>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QtMath>
#include <QStyleHints>
#include <QTextFrame>
#include <QTextLayout>
#include <QToolTip>

namespace {

// The link of a text that is a web address
CtString web_link(const CtString& text)
{
    return CtConst::LINK_TYPE_WEBS + CtConst::CHAR_SPACE + (str::startswith_url(text.c_str()) ? text : "http://" + text);
}

} // namespace

CtTextView::CtTextView(CtPageContext* pContext, QWidget* pParent/*= nullptr*/, const Kind kind/*= Kind::Page*/)
 : QTextEdit{pParent}
 , _pContext{pContext}
 , _kind{kind}
{
    setFrameShape(QFrame::NoFrame);
    setAcceptRichText(false);
    setLineWrapMode(LineWrapMode::WidgetWidth);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    viewport()->setMouseTracking(true);
    verticalScrollBar()->setSingleStep(20);
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, [this]() { _apply_minimum_extent(); });
    connect(horizontalScrollBar(), &QScrollBar::rangeChanged, this, [this]() { _apply_minimum_extent(); });
    _pHost = std::make_unique<CtObjectHost>(this, pContext);
    const CtConfig* const pConfig = pContext->get_ct_config();
    set_theme_colors(*pConfig);
    connect(this, &QTextEdit::cursorPositionChanged, this, &CtTextView::_on_view_cursor_moved);
    connect(this, &QTextEdit::selectionChanged, this, &CtTextView::_on_view_cursor_moved);
    _connFormats = pContext->get_text_tag_table()->signal_formats_changed().connect([this]() {
        if (not _pBuffer) return;
        _pBuffer->update_formats();
        _setup_document();
        _pHost->apply_zoom(_pContext->get_rt_zoom_scale_factor());
    });
    // Not at every step of a selection made with the mouse
    _primaryTimer.setSingleShot(true);
    _primaryTimer.setInterval(100);
    connect(&_primaryTimer, &QTimer::timeout, this, &CtTextView::_share_selection);
    set_buffer(nullptr);
}

CtTextView::~CtTextView()
{
    _connFormats.disconnect();
    set_buffer(nullptr); // the text belongs to the buffer, and may be deleted before QTextEdit
    _pHost.reset();
}

void CtTextView::set_theme_colors(const CtConfig& config)
{
    set_colors(to_qcolor(config.get_colour(CtThemeColour::PageText)), to_qcolor(config.get_colour(CtThemeColour::PageBackground)),
               to_qcolor(config.get_colour(CtThemeColour::PageSelectedText)), to_qcolor(config.get_colour(CtThemeColour::PageSelectedBackground)));
}

void CtTextView::set_colors(const QColor& text, const QColor& background, const QColor& selText, const QColor& selBackground)
{
    QPalette colors = palette();
    colors.setColor(QPalette::Text, text);
    colors.setColor(QPalette::Base, background);
    for (const auto group : {QPalette::Active, QPalette::Inactive}) {
        colors.setColor(group, QPalette::HighlightedText, selText);
        colors.setColor(group, QPalette::Highlight, selBackground);
    }
    setPalette(colors);
}

void CtTextView::set_buffer(const CtTextBufferPtr& pBuffer)
{
    _connCursorSet.disconnect();
    _uSpell.reset();
    _pHost->set_buffer(nullptr);
    _hoveringLinkOffset = -1;
    _pressInSelection.reset();
    _composition = QTextCursor{};
    const CtTextBufferPtr pOld = _pBuffer; // must live until QTextEdit has the new document
    _pBuffer = pBuffer;
    _syncingCursor = true;
    if (_pBuffer) {
        _pBuffer->update_formats();
        _pBuffer->set_wrapping_indent(Kind::Page == _kind ? -CtConfig::wrappingIndent : 0);
        _pHost->apply_zoom(_pContext->get_rt_zoom_scale_factor());
        _pHost->set_buffer(_pBuffer);
        setDocument(_pBuffer->document());
        connect(document(), &QTextDocument::contentsChanged, this, &CtTextView::_give_width_to_aligned_lines, Qt::UniqueConnection);
        _setup_document();
        _apply_buffer_cursor();
        _connCursorSet = _pBuffer->signal_cursor_set().connect([this]() { _apply_buffer_cursor(); });
    }
    else {
        setDocument(new QTextDocument{this});
    }
    _syncingCursor = false;
    setReadOnly(not _pBuffer);
    _pHost->place_widgets();
    update_spell_check();
}

void CtTextView::update_spell_check()
{
    const bool on = _pBuffer and _pContext->get_ct_config()->enableSpellCheck;
    if (on and not _uSpell) _uSpell = std::make_unique<CtSpellHighlighter>(_pBuffer);
    else if (not on) _uSpell.reset();
}

void CtTextView::_setup_document()
{
    QTextOption option = document()->defaultTextOption();
    const QFontMetricsF metrics{_pContext->get_text_tag_table()->get_base_font()};
    const qreal tabStop = CtConfig::tabsWidth * metrics.horizontalAdvance(' ');
    if (option.tabStopDistance() != tabStop) {
        option.setTabStopDistance(tabStop);
        document()->setDefaultTextOption(option);
    }
    _apply_margins();
}

// A page without wrapping has no width in Qt until it is laid out with an aligned line in it
void CtTextView::_give_width_to_aligned_lines()
{
    if (Kind::Page != _kind or not _pBuffer or NoWrap != lineWrapMode() or document()->pageSize().width() > 0) return;
    if (document()->documentLayout()->property("contentHasAlignment").toBool()) document()->setPageSize(QSizeF(viewport()->width(), -1));
}

void CtTextView::_apply_margins()
{
    if (not _pBuffer) return;
    QTextFrame* const pFrame = document()->rootFrame();
    QTextFrameFormat format = pFrame->frameFormat();
    const bool isPage = Kind::Page == _kind;
    const int beyond = isPage ? CtConfig::scrollBeyondLastLine : 0;
    const qreal left = isPage ? CtConfig::textMarginLeft : 2;
    const qreal right = isPage ? CtConfig::textMarginRight : 2;
    const qreal top = isPage ? 1 : 0;
    const qreal bottom = beyond;
    if (format.leftMargin() == left and format.rightMargin() == right and format.topMargin() == top and format.bottomMargin() == bottom) return;
    format.setLeftMargin(left);
    format.setRightMargin(right);
    format.setTopMargin(top);
    format.setBottomMargin(bottom);
    const int scroll = verticalScrollBar()->value();
    pFrame->setFrameFormat(format);
    // Qt leaves an empty text without a line, and then the cursor is not drawn
    if (document()->isEmpty()) document()->markContentsDirty(0, document()->characterCount());
    verticalScrollBar()->setValue(scroll);
}

void CtTextView::set_minimum_extent(const int width, const int height)
{
    if (QSize{width, height} == _minimumExtent) return;
    _minimumExtent = {width, height};
    // From the size of the text, which may be the larger one now
    const QSizeF text = document()->documentLayout()->documentSize();
    horizontalScrollBar()->setRange(0, std::max(0, qCeil(text.width()) - viewport()->width()));
    verticalScrollBar()->setRange(0, std::max(0, qCeil(text.height()) - viewport()->height()));
    _apply_minimum_extent();
}

void CtTextView::finish_layout()
{
    (void)document()->documentLayout()->blockBoundingRect(document()->lastBlock());
    _pHost->place_widgets();
}

// QTextEdit sets the scroll bars for the text alone, each time that the size of the text or of
// the view changes
void CtTextView::_apply_minimum_extent()
{
    const int right = _minimumExtent.width() - viewport()->width();
    const int bottom = _minimumExtent.height() - viewport()->height();
    if (_minimumExtent.width() > 0 and horizontalScrollBar()->maximum() < right) horizontalScrollBar()->setRange(0, right);
    if (_minimumExtent.height() > 0 and verticalScrollBar()->maximum() < bottom) verticalScrollBar()->setRange(0, bottom);
}

void CtTextView::set_background(const QColor& color)
{
    QPalette colors = palette();
    if (colors.color(QPalette::Base) == color) return;
    colors.setColor(QPalette::Base, color);
    setPalette(colors);
}

void CtTextView::set_default_alignment(const Qt::Alignment alignment)
{
    QTextOption option = document()->defaultTextOption();
    if (option.alignment() == alignment) return;
    option.setAlignment(alignment);
    document()->setDefaultTextOption(option);
}

void CtTextView::set_line_wrap(const bool wrap)
{
    const LineWrapMode mode = wrap ? LineWrapMode::WidgetWidth : LineWrapMode::NoWrap;
    if (mode != lineWrapMode()) setLineWrapMode(mode);
}

void CtTextView::change_line_wrap(const bool wrap)
{
    if (wrap == (NoWrap != lineWrapMode())) return;
    const QTextCursor top = cursorForPosition(QPoint{0, 0});
    const int before = cursorRect(top).top();
    set_line_wrap(wrap);
    finish_layout();
    if (verticalScrollBar()->value() > 0) verticalScrollBar()->setValue(verticalScrollBar()->value() + cursorRect(top).top() - before);
}

// The cursor

void CtTextView::_apply_buffer_cursor()
{
    const bool wasSyncing = _syncingCursor;
    _syncingCursor = true;
    if (textCursor().position() != _pBuffer->cursor().position() or textCursor().anchor() != _pBuffer->cursor().anchor()) {
        // Moving the cursor must not scroll the text: who wants that calls scroll_to()
        const int v = verticalScrollBar()->value();
        const int h = horizontalScrollBar()->value();
        setTextCursor(_pBuffer->cursor());
        verticalScrollBar()->setValue(v);
        horizontalScrollBar()->setValue(h);
    }
    _syncingCursor = wasSyncing;
    _pHost->schedule_placing();
    if (_pBuffer->get_has_selection() and hasFocus()) _primaryTimer.start();
    if (not wasSyncing) _pContext->cursor_moved(*this);
}

// The selected text can be pasted with the middle button, on the systems that work like that
void CtTextView::_share_selection()
{
    _primaryTimer.stop();
    QClipboard* pClipboard = QGuiApplication::clipboard();
    if (_pBuffer and _pBuffer->get_has_selection() and pClipboard->supportsSelection()) {
        pClipboard->setMimeData(_pContext->selection_to_mime(*this), QClipboard::Selection);
    }
}

void CtTextView::_on_view_cursor_moved()
{
    if (not _pBuffer or _syncingCursor) return;
    _pBuffer->cursor_moved_by_view(textCursor());
    _pHost->schedule_placing();
    if (_pBuffer->get_has_selection()) _primaryTimer.start();
    _pContext->cursor_moved(*this);
}

QPointF CtTextView::scroll_offset() const
{
    return QPointF{static_cast<qreal>(isRightToLeft() ? horizontalScrollBar()->maximum() - horizontalScrollBar()->value() : horizontalScrollBar()->value()),
                   static_cast<qreal>(verticalScrollBar()->value())};
}

QRect CtTextView::get_iter_rect(const CtTextIter& iter) const
{
    const QTextBlock block = document()->findBlock(iter.get_offset());
    const QTextLayout* const pLayout = block.layout();
    const int inBlock = iter.get_offset() - block.position();
    const QTextLine line = pLayout ? pLayout->lineForTextPosition(inBlock) : QTextLine{};
    const QPointF origin = document()->documentLayout()->blockBoundingRect(block).topLeft() - scroll_offset();
    if (not line.isValid()) return QRect{origin.toPoint(), QSize{0, 0}};
    const qreal x1 = line.cursorToX(inBlock);
    const int length = iter.ends_line() or iter.is_end() ? 0 : (iter.get_char() > 0xffff ? 2 : 1);
    const qreal x2 = line.cursorToX(inBlock + length);
    return QRectF{origin.x() + std::min(x1, x2), origin.y() + line.y(), std::abs(x2 - x1), line.height()}.toRect();
}

std::vector<QRect> CtTextView::get_range_rects(const int start, const int end) const
{
    std::vector<QRect> rects;
    const QPointF scroll = scroll_offset();
    for (QTextBlock block = document()->findBlock(start); block.isValid() and block.position() < end; block = block.next()) {
        const QTextLayout* const pLayout = block.layout();
        if (not pLayout) continue;
        const QPointF origin = document()->documentLayout()->blockBoundingRect(block).topLeft() - scroll;
        for (int i = 0; i < pLayout->lineCount(); ++i) {
            const QTextLine line = pLayout->lineAt(i);
            const int from = std::max(start - block.position(), line.textStart());
            const int to = std::min(end - block.position(), line.textStart() + line.textLength());
            // an empty line has only its line end
            const bool isEmptyLine = 0 == line.textLength() and start <= block.position();
            if (from >= to and not isEmptyLine) continue;
            const qreal x1 = line.cursorToX(from);
            const qreal x2 = line.cursorToX(std::max(from, to));
            rects.push_back(QRectF{origin.x() + std::min(x1, x2), origin.y() + line.y(), std::max(std::abs(x2 - x1), 2.0), line.height()}.toRect());
        }
    }
    return rects;
}

CtTextIter CtTextView::get_iter_at(const QPoint& pos) const
{
    if (not _pBuffer) return {};
    return _pBuffer->get_iter_at_offset(std::max(0, document()->documentLayout()->hitTest(pos + scroll_offset(), Qt::FuzzyHit)));
}

std::optional<CtTextIter> CtTextView::get_char_at(const QPoint& pos) const
{
    if (not _pBuffer) return std::nullopt;
    CtTextIter iter = get_iter_at(pos);
    for (int i = 0; i < 2; ++i) {
        if (not iter.is_end() and not iter.ends_line()) {
            const QRect rect = get_iter_rect(iter);
            if (rect.width() > 0 and rect.left() <= pos.x() and pos.x() <= rect.right() + 1 and rect.top() <= pos.y() and pos.y() <= rect.bottom()) return iter;
        }
        if (not iter.backward_char()) break;
    }
    return std::nullopt;
}

void CtTextView::scroll_to(const CtTextIter& iter, const double margin/*= TEXT_SCROLL_MARGIN*/)
{
    const QRect rect = get_iter_rect(iter);
    const int height = viewport()->height();
    const int free = static_cast<int>(height * std::clamp(margin, 0.0, 0.5));
    if (rect.top() < free) verticalScrollBar()->setValue(verticalScrollBar()->value() + rect.top() - free);
    else if (rect.bottom() > height - free) verticalScrollBar()->setValue(verticalScrollBar()->value() + rect.bottom() - (height - free));
    const int width = viewport()->width();
    if (rect.left() < 0) horizontalScrollBar()->setValue(horizontalScrollBar()->value() + rect.left() - 10);
    else if (rect.left() > width) horizontalScrollBar()->setValue(horizontalScrollBar()->value() + rect.left() - width + 10);
}

std::pair<double, double> CtTextView::_line_span(const int offset) const
{
    const QTextBlock block = document()->findBlock(offset);
    const QRectF rect = document()->documentLayout()->blockBoundingRect(block);
    const double top = rect.top() - scroll_offset().y();
    const QTextLine line = block.layout() ? block.layout()->lineForTextPosition(offset - block.position()) : QTextLine{};
    return line.isValid() ? std::pair{top + line.y(), line.height()} : std::pair{top, rect.height()};
}

CtTextView::Place CtTextView::get_place_at(const QPoint& pos) const
{
    const CtTextView* pView = this;
    for (const QWidget* pWidget = viewport()->childAt(pos); pWidget and pWidget != viewport(); pWidget = pWidget->parentWidget()) {
        if (const auto pCell = qobject_cast<const CtTextView*>(pWidget)) {
            pView = pCell;
            break;
        }
    }
    const QPoint inView = pView->viewport()->mapFrom(viewport(), pos);
    const int offset = pView->get_iter_at(inView).get_offset();
    const auto [top, height] = pView->_line_span(offset);
    return Place{pView, offset, height > 0.0 ? std::clamp((inView.y() - top) / height, 0.0, 1.0) : 0.0, pos.y()};
}

void CtTextView::scroll_place_back(const Place& place)
{
    finish_layout();
    const auto pView = qobject_cast<const CtTextView*>(place.pView.data());
    if (not pView) return;
    const auto [top, height] = pView->_line_span(place.offset);
    const double y = pView->viewport()->mapTo(viewport(), QPoint{0, 0}).y() + top + place.part * height;
    verticalScrollBar()->setValue(verticalScrollBar()->value() + static_cast<int>(std::lround(y - place.y)));
}

void CtTextView::show_rect(const QRect& rect)
{
    const auto f_scroll = [](QScrollBar* pBar, const int start, const int end, const int size) {
        if (start < 0) pBar->setValue(pBar->value() + start - 4);
        else if (end > size) pBar->setValue(pBar->value() + std::min(start - 4, end + 4 - size));
    };
    f_scroll(verticalScrollBar(), rect.top(), rect.bottom() + 1, viewport()->height());
    f_scroll(horizontalScrollBar(), rect.left(), rect.right() + 1, viewport()->width());
}

bool CtTextView::cursor_is_in_first_line() const
{
    QTextCursor cursor = textCursor();
    return not cursor.movePosition(QTextCursor::Up);
}

bool CtTextView::cursor_is_in_last_line() const
{
    QTextCursor cursor = textCursor();
    return not cursor.movePosition(QTextCursor::Down);
}

void CtTextView::set_selection_at_offset_n_delta(const int offset, const int delta)
{
    const CtTextIter iterStart = _pBuffer->get_iter_at_offset(offset);
    CtTextIter iterEnd{iterStart};
    (void)iterEnd.forward_chars(delta);
    _pBuffer->select_range(iterStart, iterEnd);
    scroll_to(iterStart);
}

// Tries to select the full paragraph
void CtTextView::select_paragraph(CtTextIter iter_start)
{
    CtTextIter iter_end = iter_start;
    if (not iter_end.ends_line()) (void)iter_end.forward_to_line_end();
    while (iter_end.forward_char()) {
        // The paragraph goes on in the next line, unless it is empty or starts with a space
        const char32_t next_char = iter_end.get_char();
        if ('\n' == next_char or ' ' == next_char) break;
        if (not iter_end.forward_to_line_end()) break;
    }
    iter_start.set_line_offset(0);
    while ('\n' != iter_start.get_char() and ' ' != iter_start.get_char()) {
        if (not iter_start.backward_line()) break;
    }
    if ('\n' == iter_start.get_char()) (void)iter_start.forward_char();
    _pBuffer->select_range(iter_start, iter_end);
}

// The line as it is on the screen, which may be a part of a long one
void CtTextView::select_line(const QPoint& pos)
{
    QTextCursor cursor = cursorForPosition(pos);
    cursor.select(QTextCursor::LineUnderCursor);
    _pBuffer->select_range(_pBuffer->get_iter_at_offset(cursor.selectionStart()), _pBuffer->get_iter_at_offset(cursor.selectionEnd()));
}

// Typing

bool CtTextView::_can_change() const
{
    return _pBuffer and not _pContext->page_is_read_only();
}

bool CtTextView::event(QEvent* pEvent)
{
    if (QEvent::ShortcutOverride == pEvent->type()) {
        // The keys that write or move the cursor are for the text, and the others for the menus
        const auto pKey = static_cast<QKeyEvent*>(pEvent);
        const auto modifiers = pKey->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier | Qt::ShiftModifier);
        bool take{false};
        if (Qt::NoModifier == modifiers) {
            switch (pKey->key()) {
                case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Backspace: case Qt::Key_Delete: case Qt::Key_Tab: case Qt::Key_Backtab:
                case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Home: case Qt::Key_End:
                case Qt::Key_PageUp: case Qt::Key_PageDown: take = true; break;
                default: take = not pKey->text().isEmpty() and pKey->text().at(0).isPrint(); break;
            }
        }
        pEvent->setAccepted(take);
        return true;
    }
    return QTextEdit::event(pEvent);
}

void CtTextView::keyPressEvent(QKeyEvent* pEvent)
{
    if (not _pBuffer or _signalKeyPress.emit(pEvent)) return;
    const bool ctrl = pEvent->modifiers() & Qt::ControlModifier;
    const bool alt = pEvent->modifiers() & Qt::AltModifier;
    const bool shift = pEvent->modifiers() & Qt::ShiftModifier;
    pEvent->accept();
    switch (pEvent->key()) {
        case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down:
        case Qt::Key_Home: case Qt::Key_End: case Qt::Key_PageUp: case Qt::Key_PageDown:
            if (alt) break;
            _handle_navigation(pEvent);
            return;
        case Qt::Key_Tab: case Qt::Key_Backtab:
            if (ctrl or alt) break;
            if (_can_change() and not _handle_tab(Qt::Key_Backtab == pEvent->key() or shift) and Qt::Key_Tab == pEvent->key()) insert_typed_text("\t");
            return;
        case Qt::Key_Return: case Qt::Key_Enter:
            if (ctrl or alt) break;
            if (_can_change()) _handle_return(shift);
            return;
        case Qt::Key_Backspace: case Qt::Key_Delete:
            if (alt) break;
            if (Qt::Key_Delete == pEvent->key() and shift) _pContext->clipboard_cut(*this);
            else if (_can_change()) delete_text(Qt::Key_Delete == pEvent->key(), ctrl);
            return;
        case Qt::Key_Insert:
            if (ctrl) _pContext->clipboard_copy(*this);
            else if (shift) _pContext->clipboard_paste(*this);
            else setOverwriteMode(not overwriteMode());
            return;
        case Qt::Key_Space:
            if (ctrl and not alt) {
                const CtListInfo list_info = CtList{_pContext->get_ct_config(), _pBuffer}.get_paragraph_list_info(_pBuffer->get_insert()->get_iter());
                if (list_info and CtListType::Todo == list_info.type and _pContext->page_can_change()) {
                    _pContext->text_undo_point(*this);
                    CtList{_pContext->get_ct_config(), _pBuffer}.todo_list_rotate_status(_pBuffer->get_iter_at_offset(list_info.startoffs + 3 * list_info.level));
                    _pContext->text_undo_point(*this);
                    return;
                }
            }
            break;
        default: break;
    }
    if (ctrl and not alt) {
        switch (pEvent->key()) {
            case Qt::Key_Plus: case Qt::Key_Equal: _pContext->zoom_text(true); return;
            case Qt::Key_Minus: _pContext->zoom_text(false); return;
            case Qt::Key_0: _pContext->zoom_text(std::nullopt); return;
            case Qt::Key_A: _pBuffer->select_range(_pBuffer->begin(), _pBuffer->end()); return;
            case Qt::Key_C: _pContext->clipboard_copy(*this); return;
            case Qt::Key_X: _pContext->clipboard_cut(*this); return;
            case Qt::Key_V: _pContext->clipboard_paste(*this); return;
            default: break;
        }
    }
    const QString text = pEvent->text();
    // Windows sends AltGr as Ctrl+Alt
    if (ctrl == alt and not text.isEmpty() and (text.at(0).isPrint() or text.at(0).isSurrogate() or QChar::Other_Format == text.at(0).category() or QChar::Other_PrivateUse == text.at(0).category())) {
        if (_can_change()) insert_typed_text(text);
        return;
    }
    pEvent->ignore();
}

void CtTextView::insert_typed_text(const CtString& text)
{
    if (text.empty()) return;
    _pContext->text_will_change(*this);
    _pBuffer->begin_user_action();
    CtTextIter start, end;
    if (_pBuffer->get_selection_bounds(start, end)) {
        _pBuffer->erase(start, end);
    }
    else if (overwriteMode() and not start.ends_line()) {
        (void)end.forward_char();
        _pBuffer->erase(start, end);
    }
    _pBuffer->insert_at_cursor(text);
    _pBuffer->end_user_action();
    if ("\"" == text or "'" == text) {
        if (_pContext->get_ct_config()->autoSmartQuotes) _after_quote(text.at(0));
    }
    else if (" " == text) {
        _after_space();
        _pContext->text_undo_point(*this);
    }
    else if ("\t" == text) {
        _pContext->text_undo_point(*this);
    }
    ensureCursorVisible();
}

void CtTextView::inputMethodEvent(QInputMethodEvent* pEvent)
{
    if (not _can_change()) {
        pEvent->ignore();
        return;
    }
    if (not pEvent->commitString().isEmpty() or pEvent->replacementLength() > 0) {
        // The text that is being composed is not in the document. It goes away before the final one comes in
        _clear_composition();
        if (pEvent->replacementLength() > 0) {
            _pContext->text_will_change(*this);
            const int start = std::max(0, _pBuffer->property_cursor_position() + pEvent->replacementStart());
            _pBuffer->erase(_pBuffer->get_iter_at_offset(start), _pBuffer->get_iter_at_offset(start + pEvent->replacementLength()));
            _pBuffer->place_cursor(_pBuffer->get_iter_at_offset(start));
        }
        insert_typed_text(CtString{pEvent->commitString()});
    }
    else if (not pEvent->preeditString().isEmpty() and _pBuffer->get_has_selection()) {
        _clear_composition();
        delete_text(true/*forward*/, false/*whole_word*/);
    }
    if (pEvent->preeditString().isEmpty() or textCursor().block() != _composition.block()) _clear_composition();
    if (pEvent->preeditString().isEmpty() and _pBuffer->get_has_selection()) return;
    QInputMethodEvent composing{pEvent->preeditString(), pEvent->attributes()};
    QTextEdit::inputMethodEvent(&composing);
    _composition = pEvent->preeditString().isEmpty() ? QTextCursor{} : textCursor();
}

// Qt deletes the selected text together with what is being composed, and looks for it only in the line of the cursor.
// The user may have selected everything meanwhile
void CtTextView::_clear_composition()
{
    if (_composition.isNull()) return;
    const QTextCursor cursor = textCursor();
    const bool isMoved = cursor.hasSelection() or cursor.block() != _composition.block();
    const int v = verticalScrollBar()->value();
    const int h = horizontalScrollBar()->value();
    const bool wasSyncing = _syncingCursor;
    _syncingCursor = true;
    if (isMoved) {
        _composition.clearSelection();
        setTextCursor(_composition);
    }
    QInputMethodEvent clear;
    QTextEdit::inputMethodEvent(&clear);
    if (isMoved) {
        setTextCursor(cursor);
        verticalScrollBar()->setValue(v);
        horizontalScrollBar()->setValue(h);
    }
    _syncingCursor = wasSyncing;
    _composition = QTextCursor{};
}

void CtTextView::commit_composition()
{
    const auto f_composed = [this]() {
        return _composition.isNull() ? QString{} : _composition.block().layout()->preeditAreaText();
    };
    if (f_composed().isEmpty()) return;
    // The user may have selected text meanwhile, which stays
    _pBuffer->place_cursor(_pBuffer->get_iter_at_offset(_composition.position()));
    QGuiApplication::inputMethod()->commit();
    if (const QString composed = f_composed(); not composed.isEmpty()) {
        QInputMethodEvent event;
        event.setCommitString(composed);
        inputMethodEvent(&event);
    }
}

void CtTextView::delete_text(const bool forward, const bool whole_word)
{
    _pContext->text_undo_point(*this);
    CtTextIter start, end;
    if (not _pBuffer->get_selection_bounds(start, end)) {
        if (forward) (void)(whole_word ? end.forward_word_end() : end.forward_char());
        else (void)(whole_word ? start.backward_word_start() : start.backward_char());
    }
    if (start == end) return;
    _pBuffer->begin_user_action();
    _pBuffer->erase(start, end);
    _pBuffer->end_user_action();
    _pContext->text_undo_point(*this);
    ensureCursorVisible();
}

bool CtTextView::_handle_tab(const bool backwards)
{
    _pContext->text_will_change(*this);
    CtList list{_pContext->get_ct_config(), _pBuffer};
    CtTextIter start, end;
    if (not _pBuffer->get_selection_bounds(start, end)) {
        const CtListInfo list_info = list.get_paragraph_list_info(start);
        if (not list_info or (backwards and 0 == list_info.level)) return false;
        list_change_level(start, list_info, not backwards);
        return true;
    }
    return list.selection_indent(start, end, not backwards);
}

void CtTextView::list_change_level(const CtTextIter& iter_insert, const CtListInfo& list_info, const bool level_increase)
{
    CtList{_pContext->get_ct_config(), _pBuffer}.list_change_level(iter_insert, list_info, level_increase);
}

void CtTextView::replace_text(const CtString& text, const int start_offset, const int end_offset)
{
    // Behind the old text and before what follows: the new one takes the format that both have
    _pBuffer->insert(_pBuffer->get_iter_at_offset(end_offset), text);
    _pBuffer->erase(_pBuffer->get_iter_at_offset(start_offset), _pBuffer->get_iter_at_offset(end_offset));
}

void CtTextView::_handle_return(const bool shift)
{
    _pContext->text_undo_point(*this);
    _pBuffer->begin_user_action();
    CtTextIter start, end;
    if (_pBuffer->get_selection_bounds(start, end)) {
        _pBuffer->erase(start, end);
    }
    _pBuffer->insert_at_cursor("\n");
    _pBuffer->end_user_action();
    _after_return(shift);
    _pContext->text_undo_point(*this);
    ensureCursorVisible();
}

void CtTextView::_after_quote(const char32_t quote)
{
    const CtConfig* const pConfig = _pContext->get_ct_config();
    const int offset_1 = _pBuffer->property_cursor_position() - 1;
    if (offset_1 <= 0) return;
    const auto& chars = '"' == quote ? pConfig->chars_smart_dquote : pConfig->chars_smart_squote;
    CtTextIter iter_start = _pBuffer->get_iter_at_offset(offset_1 - 1);
    int offset_0{-1};
    while (true) {
        const char32_t curr_char = iter_start.get_char();
        if (curr_char == quote) {
            const int candidate_offset = iter_start.get_offset();
            if (not iter_start.backward_char() or iter_start.get_char() == '\n' or iter_start.get_char() == ' ' or iter_start.get_char() == '\t') {
                offset_0 = candidate_offset;
            }
            break;
        }
        if ('\n' == curr_char or not iter_start.backward_char()) break;
    }
    if (offset_0 < 0) return;
    replace_text(chars[0], offset_0, offset_0 + 1);
    replace_text(chars[1], offset_1, offset_1 + 1);
}

void CtTextView::_after_return(const bool shift)
{
    CtList list{_pContext->get_ct_config(), _pBuffer};
    CtTextIter iter_insert = _pBuffer->get_insert()->get_iter();
    CtTextIter iter_start = iter_insert;
    if (shift) {
        (void)iter_start.backward_char();
        const CtListInfo list_info = list.get_paragraph_list_info(iter_start);
        if (list_info) _pBuffer->insert(iter_insert, CtString(3 * (1 + static_cast<size_t>(list_info.level)), ' '));
        return;
    }
    CtTextIter iter_end_link = iter_insert;
    (void)iter_end_link.backward_char();
    if (_apply_tag_try_link(iter_end_link, iter_insert.get_offset())) iter_insert = _pBuffer->get_insert()->get_iter();
    iter_start = iter_insert;
    if (not iter_start.backward_char() or iter_start.get_char() != '\n') return;
    if (iter_start.backward_char() and iter_start.get_char() == '\n') return; // former was an empty row
    CtListInfo list_info = list.get_paragraph_list_info(iter_start);
    if (not list_info) {
        const CtString former_line_indent = _get_former_line_indentation(iter_insert);
        if (not former_line_indent.empty()) _pBuffer->insert_at_cursor(former_line_indent);
        return; // former was not a list
    }
    // possible enter on empty list element
    const int insert_offset = iter_insert.get_offset();
    const int chars_to_startoffs = 1 + CtList::get_leading_chars_num(list_info.type, list_info.num_seq) + 3 * list_info.level;
    if (insert_offset - list_info.startoffs == chars_to_startoffs) {
        if (iter_insert.ends_line()) {
            // enter on empty list element
            CtTextIter iter_list_quit;
            if (list_info.level > 0) {
                list_change_level(iter_insert, list_info, false);
                iter_insert = _pBuffer->get_insert()->get_iter();
                iter_list_quit = _pBuffer->get_iter_at_offset(iter_insert.get_offset() - 1);
            }
            else {
                iter_list_quit = _pBuffer->get_iter_at_offset(list_info.startoffs);
            }
            const int quit_offset = iter_list_quit.get_offset();
            _pBuffer->erase(iter_list_quit, iter_insert);
            if (CtListType::Number == list_info.type and 0 == list_info.level) {
                list.renumber_following_numbered_items(_pBuffer->get_iter_at_offset(quit_offset), list_info.num_seq, list_info.num_seq + 1, list_info.level);
            }
            return;
        }
        // the list element was not empty, this list element should get a new list prefix
        iter_start = iter_insert;
        (void)iter_start.backward_chars(2);
        list_info = list.get_paragraph_list_info(iter_start);
        if (not list_info) return;
    }
    // list new element
    const CtConfig* const pConfig = _pContext->get_ct_config();
    const int curr_level = list_info.level;
    const CtString pre_spaces(static_cast<size_t>(3 * curr_level), ' ');
    if (CtListType::Bullet == list_info.type) {
        _pBuffer->insert(iter_insert, pre_spaces + pConfig->charsListbul[static_cast<size_t>(list_info.aux)] + CtConst::CHAR_SPACE);
    }
    else if (CtListType::Todo == list_info.type) {
        _pBuffer->insert(iter_insert, pre_spaces + pConfig->charsTodo[0] + CtConst::CHAR_SPACE);
    }
    else {
        const int new_num = list_info.num_seq + 1;
        _pBuffer->insert(iter_insert, pre_spaces + std::to_string(new_num) + CtString(1u, CtConst::CHARS_LISTNUM[static_cast<size_t>(list_info.aux)]) + CtConst::CHAR_SPACE);
        iter_start = _pBuffer->get_iter_at_offset(insert_offset);
        list.char_iter_forward_to_newline(iter_start);
        list.renumber_following_numbered_items(iter_start, new_num + 1, new_num, curr_level);
    }
}

void CtTextView::_after_space()
{
    const CtConfig* const pConfig = _pContext->get_ct_config();
    CtTextIter iter_insert = _pBuffer->get_insert()->get_iter();
    CtTextIter iter_end_link = iter_insert;
    (void)iter_end_link.backward_char();
    if (_apply_tag_try_link(iter_end_link, iter_insert.get_offset())) iter_insert = _pBuffer->get_insert()->get_iter();
    if (not pConfig->enableSymbolAutoreplace) return;
    // The longest one first
    struct Replacement { const char* typed; char32_t symbol; bool only_at_line_start; };
    const Replacement replacements[]{
        {"<->", CtConst::SPECIAL_CHAR_ARROW_DOUBLE[0], false},
        {"-->", CtConst::SPECIAL_CHAR_ARROW_RIGHT[0], false},
        {"<=>", CtConst::SPECIAL_CHAR_ARROW_DOUBLE2[0], false},
        {"==>", CtConst::SPECIAL_CHAR_ARROW_RIGHT2[0], false},
        {"<--", CtConst::SPECIAL_CHAR_ARROW_LEFT[0], false},
        {"<==", CtConst::SPECIAL_CHAR_ARROW_LEFT2[0], false},
        {"(tm)", CtConst::SPECIAL_CHAR_UNREGISTERED_TRADEMARK[0], false},
        {"(c)", CtConst::SPECIAL_CHAR_COPYRIGHT[0], false},
        {"(r)", CtConst::SPECIAL_CHAR_REGISTERED_TRADEMARK[0], false},
        {"<>", pConfig->charsListbul[1].at(0), true},
        {"->", pConfig->charsListbul[4].at(0), true},
        {"=>", pConfig->charsListbul[5].at(0), true},
        {"[]", pConfig->charsTodo[0].at(0), true},
        {"::", pConfig->charsListbul[2].at(0), true},
        {"*", pConfig->charsListbul[0].at(0), true},
    };
    for (const Replacement& replacement : replacements) {
        const int length = static_cast<int>(strlen(replacement.typed));
        const int start = iter_insert.get_offset() - 1 - length;
        if (start < 0) continue;
        const CtTextIter iter_start = _pBuffer->get_iter_at_offset(start);
        if (replacement.only_at_line_start and iter_start.get_line_offset() != 0) continue;
        const QString typed = _pBuffer->get_slice(iter_start, _pBuffer->get_iter_at_offset(start + length));
        if (0 != typed.compare(QLatin1String{replacement.typed}, Qt::CaseInsensitive)) continue;
        _special_char_replace(replacement.symbol, iter_start, iter_insert);
        return;
    }
}

void CtTextView::_special_char_replace(const char32_t special_char, const CtTextIter& iter_start, const CtTextIter& iter_insert)
{
    _pBuffer->erase(iter_start, iter_insert);
    _pBuffer->insert_at_cursor(CtString(1u, special_char) + CtConst::CHAR_SPACE);
}

// Returns the indentation of the former paragraph or empty string
CtString CtTextView::_get_former_line_indentation(CtTextIter iter_start) const
{
    if (not iter_start.backward_line()) return "";
    CtTextIter iter_end = iter_start;
    const char32_t first = iter_start.get_char();
    if (' ' != first and '\t' != first) return "";
    while (iter_end.get_char() == first and iter_end.forward_char()) {}
    return _pBuffer->get_text(iter_start, iter_end);
}

// Try and apply link to previous word (after space or newline)
bool CtTextView::_apply_tag_try_link(CtTextIter iter_end, int offset_cursor)
{
    char dropped_end_char = '\0';
    if (iter_end.backward_char()) {
        switch (iter_end.get_char()) {
            case ',': case ';': case '.': {
                // do not restore/drop latest char
            } break;
            case ')': case '}': {
                // do not restore/drop latest char
                dropped_end_char = static_cast<char>(iter_end.get_char());
            } break;
            case ']': {
                // we can drop only if not two subsequent ]] which is a special case
                if (iter_end.backward_char()) {
                    if (iter_end.get_char() == ']') {
                        iter_end.forward_chars(2); // restore
                    }
                    else {
                        iter_end.forward_char(); // do not restore/drop latest char
                        dropped_end_char = ']';
                    }
                }
            } break;
            default: {
                iter_end.forward_char(); // restore
            } break;
        }
    }
    // One step for the undo. The cursor stays where it is
    const auto f_link = [this, &offset_cursor](const int start, const int end, const CtString& property_value) {
        _pContext->format_change(*this, "link", [&]() {
            _pBuffer->select_range(_pBuffer->get_iter_at_offset(start), _pBuffer->get_iter_at_offset(end));
            _pContext->apply_tag_to_selection(*this, CtConst::TAG_LINK, property_value);
            if (offset_cursor != -1) _pBuffer->place_cursor(_pBuffer->get_iter_at_offset(offset_cursor));
        });
    };

    // A link that goes to something else than its text says keeps its address
    const auto f_is_other_link = [this](CtTextIter iter, const CtTextIter& end) {
        while (iter < end) {
            const std::optional<CtString> link = CtTextIterUtil::iter_get_tag_startingwith(iter, CtConst::TAG_LINK);
            const CtTextIter start = iter;
            while (iter < end and link == CtTextIterUtil::iter_get_tag_startingwith(iter, CtConst::TAG_LINK)) {
                if (not iter.forward_char()) break;
            }
            if (link and link->substr(5) != web_link(_pBuffer->get_text(start, iter))) return true;
            if (iter.is_end()) break;
        }
        return false;
    };

    bool tag_applied = false;
    CtTextIter iter_start = iter_end;
    if (iter_start.backward_char() and iter_start.get_char() == ']' and
        iter_start.backward_char() and iter_start.get_char() == ']')
    {
        int curr_state = 0;
        while (iter_start.backward_char()) {
            auto curr_char = iter_start.get_char();
            if (curr_char == '\n') {
                break; // fail
            }
            if (curr_char == '[') {
                if (curr_state == 0) {
                    curr_state = 1;
                }
                else {
                    curr_state = 2;
                    break; // success
                }
            }
            else if (1 == curr_state) {
                break; // fail
            }
        }
        if (curr_state == 2) {
            // A link to a node, when the text between the brackets is its name
            const int start_offset = iter_start.get_offset()+2;
            const int end_offset = iter_end.get_offset()-2;
            const CtString node_name = _pBuffer->get_text(_pBuffer->get_iter_at_offset(start_offset), _pBuffer->get_iter_at_offset(end_offset));
            const int64_t node_id = node_name.empty() ? 0 : _pContext->get_node_id_from_name(node_name);
            if (node_id > 0 and not f_is_other_link(iter_start, iter_end)) {
                tag_applied = true;
                _pBuffer->erase(_pBuffer->get_iter_at_offset(end_offset), _pBuffer->get_iter_at_offset(end_offset+2));
                _pBuffer->erase(_pBuffer->get_iter_at_offset(start_offset-2), _pBuffer->get_iter_at_offset(start_offset));
                if (offset_cursor != -1) {
                    offset_cursor -= 4;
                }
                f_link(start_offset-2, end_offset-2, std::string{CtConst::LINK_TYPE_NODE} + CtConst::CHAR_SPACE + std::to_string(node_id));
            }
        }
    }
    else {
        iter_start = iter_end;
        while (iter_start.backward_char()) {
            auto curr_char = iter_start.get_char();
            if (curr_char == ' ' or curr_char == '\n' or curr_char == '\r' or curr_char == '\t') {
                iter_start.forward_char();
                switch (iter_start.get_char()) {
                    case '(': case '{': case '[': {
                        iter_start.forward_char(); // drop first char
                    } break;
                    default: break; // switch
                }
                break; // while
            }
        }
        int num_chars = iter_end.get_offset() - iter_start.get_offset();
        if (num_chars > 4 and CtTextIterUtil::startswith_any(iter_start, CtConst::WEB_LINK_STARTERS)) {
            if ('\0' != dropped_end_char) {
                auto f_moreOpenThanClose = [&](const char32_t openChar, const char32_t closeChar)->bool{
                    const CtString linkStr = _pBuffer->get_text(iter_start, iter_end);
                    int numOpen{0};
                    for (const char32_t currChar : linkStr) {
                        if (currChar == openChar) ++numOpen;
                    }
                    if (numOpen > 0) {
                        int numClose{0};
                        for (const char32_t currChar : linkStr) {
                            if (currChar == closeChar) ++numClose;
                        }
                        return numOpen > numClose;
                    }
                    return false;
                };
                bool restoreClose{false};
                switch (dropped_end_char) {
                    case ')': restoreClose = f_moreOpenThanClose('(', ')'); break;
                    case ']': restoreClose = f_moreOpenThanClose('[', ']'); break;
                    case '}': restoreClose = f_moreOpenThanClose('{', '}'); break;
                    default: break;
                }
                if (restoreClose) iter_end.forward_char(); // last char was not to be dropped
            }
            if (f_is_other_link(iter_start, iter_end)) return false;
            f_link(iter_start.get_offset(), iter_end.get_offset(), web_link(_pBuffer->get_text(iter_start, iter_end)));
            tag_applied = true;
        }
    }
    return tag_applied;
}

// Moving the cursor

void CtTextView::_handle_navigation(QKeyEvent* pEvent)
{
    if (_smart_home_end(pEvent)) return;
    QTextEdit::keyPressEvent(pEvent);
    pEvent->accept();
}

// The second time that Home is pressed goes to the first character that is not a space, and End to the last one
bool CtTextView::_smart_home_end(QKeyEvent* pEvent)
{
    const bool home = Qt::Key_Home == pEvent->key();
    if ((not home and Qt::Key_End != pEvent->key()) or (pEvent->modifiers() & Qt::ControlModifier)) return false;
    QTextCursor cursor = textCursor();
    const QString text = cursor.block().text();
    const int pos = cursor.positionInBlock();
    int target{-1};
    if (home and 0 == pos) {
        target = 0;
        while (target < text.size() and text.at(target).isSpace()) ++target;
        if (target == text.size()) target = 0;
    }
    else if (not home and pos == text.size()) {
        target = static_cast<int>(text.size());
        while (target > 0 and text.at(target - 1).isSpace()) --target;
        if (0 == target) target = pos;
    }
    if (target < 0 or target == pos) return false;
    cursor.setPosition(cursor.block().position() + target, pEvent->modifiers() & Qt::ShiftModifier ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    setTextCursor(cursor);
    return true;
}

// The mouse

void CtTextView::mousePressEvent(QMouseEvent* pEvent)
{
    if (not _pBuffer) return;
    if (_primaryTimer.isActive()) _share_selection();
    const QPoint pos = pEvent->pos();
    const std::optional<CtTextIter> iterChar = get_char_at(pos);
    _pressedLink.clear();
    _pressInSelection.reset();
    _pressPos = pos;
    if (iterChar and (Qt::LeftButton == pEvent->button() or Qt::MiddleButton == pEvent->button())) {
        if (const std::optional<CtString> link = CtTextIterUtil::iter_get_tag_startingwith(*iterChar, CtConst::TAG_LINK)) {
            _pressedLink = link->substr(5);
        }
    }
    if (Qt::RightButton == pEvent->button()) {
        setFocus(Qt::MouseFocusReason);
        if (not _pBuffer->get_has_selection()) _pBuffer->place_cursor(iterChar ? *iterChar : get_iter_at(pos));
        pEvent->accept();
        return;
    }
    if (Qt::LeftButton == pEvent->button()) {
        const bool triple = pEvent->timestamp() - _doubleClickTime < static_cast<ulong>(QApplication::doubleClickInterval()) and
                            (pos - _doubleClickPos).manhattanLength() < QApplication::startDragDistance();
        if (triple) {
            _doubleClickTime = 0;
            if (_pContext->get_ct_config()->tripleClickParagraph) select_paragraph(get_iter_at(pos));
            else select_line(pos);
            pEvent->accept();
            return;
        }
        const CtTextIter iter = iterChar.value_or(get_iter_at(pos));
        if (iterChar and Qt::NoModifier == pEvent->modifiers() and iter.get_offset() >= _pBuffer->cursor().selectionStart() and iter.get_offset() < _pBuffer->cursor().selectionEnd()) {
            setFocus(Qt::MouseFocusReason);
            _pressInSelection = pos;
            pEvent->accept();
            return;
        }
        if (iterChar and CtList{_pContext->get_ct_config(), _pBuffer}.is_list_todo_beginning(*iterChar)) {
            setFocus(Qt::MouseFocusReason);
            _pBuffer->place_cursor(*iterChar);
            if (_pContext->page_can_change()) {
                _pContext->text_undo_point(*this);
                CtList{_pContext->get_ct_config(), _pBuffer}.todo_list_rotate_status(*iterChar);
                _pContext->text_undo_point(*this);
            }
            pEvent->accept();
            return;
        }
    }
    QTextEdit::mousePressEvent(pEvent);
}

void CtTextView::mouseMoveEvent(QMouseEvent* pEvent)
{
    if (_pressInSelection) {
        if ((pEvent->pos() - *_pressInSelection).manhattanLength() >= QApplication::startDragDistance()) {
            _pressInSelection.reset();
            _start_drag();
        }
        return;
    }
    if (Qt::NoButton == pEvent->buttons()) {
        _update_pointer(pEvent->pos());
        return;
    }
    QTextEdit::mouseMoveEvent(pEvent);
}

void CtTextView::mouseReleaseEvent(QMouseEvent* pEvent)
{
    if (not _pBuffer) return;
    if (_pressInSelection) {
        _pressInSelection.reset();
        _pBuffer->place_cursor(get_iter_at(pEvent->pos()));
    }
    const CtString link = _pressedLink;
    _pressedLink.clear();
    if (not link.empty() and not _pBuffer->get_has_selection() and (pEvent->pos() - _pressPos).manhattanLength() < QApplication::startDragDistance()) {
        pEvent->accept();
        // After this event, because it may open a dialog or another page
        QMetaObject::invokeMethod(this, [this, link, from_wheel = Qt::MiddleButton == pEvent->button()]() { _pContext->link_clicked(*this, link, from_wheel); }, Qt::QueuedConnection);
        if (Qt::MiddleButton == pEvent->button()) return;
    }
    QTextEdit::mouseReleaseEvent(pEvent);
}

void CtTextView::mouseDoubleClickEvent(QMouseEvent* pEvent)
{
    _pressedLink.clear();
    _pressInSelection.reset();
    if (not _pBuffer) return;
    _doubleClickTime = pEvent->timestamp();
    _doubleClickPos = pEvent->pos();
    QTextEdit::mouseDoubleClickEvent(pEvent);
    // On an empty line Qt moves the cursor without a signal
    _on_view_cursor_moved();
}

void CtTextView::contextMenuEvent(QContextMenuEvent* pEvent)
{
    pEvent->accept();
    if (not _pBuffer) return;
    if (QContextMenuEvent::Keyboard == pEvent->reason()) {
        CtTextIter start, end;
        if (_pBuffer->get_selection_bounds(start, end) and end.get_offset() - start.get_offset() == 1) {
            if (CtAnchoredWidget* pWidget = get_anchored_widget(start)) {
                _pContext->object_clicked(pWidget, Qt::RightButton, false/*double_click*/, pWidget->mapToGlobal(QPoint{0, pWidget->height()}));
                return;
            }
        }
        _pContext->text_context_menu(*this, viewport()->mapToGlobal(get_iter_rect(_pBuffer->get_insert()->get_iter()).bottomLeft()));
        return;
    }
    _pContext->text_context_menu(*this, pEvent->globalPos());
}

void CtTextView::wheelEvent(QWheelEvent* pEvent)
{
    if (pEvent->modifiers() & Qt::ControlModifier) {
        if (0 != pEvent->angleDelta().y()) _pContext->zoom_text(pEvent->angleDelta().y() > 0, pEvent->globalPosition().toPoint());
        pEvent->accept();
        return;
    }
    if (is_table_cell()) pEvent->ignore(); // the page scrolls
    else QTextEdit::wheelEvent(pEvent);
}

// Over a link or a to-do box the pointer is a hand
void CtTextView::_update_pointer(const QPoint& pos)
{
    _hoveringLinkOffset = -1;
    _toolTip.clear();
    bool hand{false};
    if (const std::optional<CtTextIter> iter = get_char_at(pos)) {
        if (CtList{_pContext->get_ct_config(), _pBuffer}.is_list_todo_beginning(*iter)) {
            hand = true;
        }
        else if (const std::optional<CtString> link = CtTextIterUtil::iter_get_tag_startingwith(*iter, CtConst::TAG_LINK)) {
            hand = true;
            _hoveringLinkOffset = iter->get_offset();
            _toolTip = _pContext->get_link_tooltip(link->substr(5));
            if (_toolTip.size() > CtConst::MAX_TOOLTIP_LINK_CHARS) _toolTip = _toolTip.substr(0, CtConst::MAX_TOOLTIP_LINK_CHARS) + "...";
        }
    }
    viewport()->setCursor(hand ? Qt::PointingHandCursor : Qt::IBeamCursor);
}

bool CtTextView::viewportEvent(QEvent* pEvent)
{
    if (QEvent::ToolTip == pEvent->type()) {
        const auto pHelp = static_cast<QHelpEvent*>(pEvent);
        if (_toolTip.empty()) QToolTip::hideText();
        else QToolTip::showText(pHelp->globalPos(), QString{_toolTip}.toHtmlEscaped(), viewport());
        return true;
    }
    const bool ret = QTextEdit::viewportEvent(pEvent);
    // The table passes what it gets to the cell: a button that the text does not use must not come back to the table
    if (is_table_cell() and dynamic_cast<QMouseEvent*>(pEvent)) pEvent->accept();
    return ret;
}

// Dragging text

void CtTextView::_start_drag()
{
    CtTextIter start, end;
    if (not _pBuffer->get_selection_bounds(start, end)) return;
    const CtTextBufferPtr pBuffer = _pBuffer;
    _pDragStart = pBuffer->create_mark(start, false/*left_gravity*/);
    _pDragEnd = pBuffer->create_mark(end, true/*left_gravity*/);
    auto pDrag = new QDrag{this};
    pDrag->setMimeData(_pContext->selection_to_mime(*this));
    _dragging = true;
    _dropDone = false;
    const bool can_move = _can_change();
    const Qt::DropAction action = pDrag->exec(can_move ? Qt::CopyAction | Qt::MoveAction : Qt::CopyAction, can_move ? Qt::MoveAction : Qt::CopyAction);
    _dragging = false;
    if (Qt::MoveAction == action and not _dropDone and pBuffer == _pBuffer) {
        // It is in another window now
        _pContext->text_undo_point(*this);
        _erase_dragged();
        _pContext->text_undo_point(*this);
    }
    _pDragStart.reset();
    _pDragEnd.reset();
}

void CtTextView::_erase_dragged()
{
    _pBuffer->erase(_pDragStart->get_iter(), _pDragEnd->get_iter());
}

void CtTextView::dragEnterEvent(QDragEnterEvent* pEvent)
{
    if (_can_change() and canInsertFromMimeData(pEvent->mimeData())) pEvent->acceptProposedAction();
    else pEvent->ignore();
}

void CtTextView::dragMoveEvent(QDragMoveEvent* pEvent)
{
    if (not _can_change() or not canInsertFromMimeData(pEvent->mimeData())) {
        pEvent->ignore();
        return;
    }
    pEvent->acceptProposedAction();
    _dropPos = get_iter_at(pEvent->position().toPoint()).get_offset();
    viewport()->update();
}

void CtTextView::dragLeaveEvent(QDragLeaveEvent*)
{
    _dropPos = -1;
    viewport()->update();
}

void CtTextView::dropEvent(QDropEvent* pEvent)
{
    _dropPos = -1;
    viewport()->update();
    if (not _pBuffer or not _pContext->page_can_change()) {
        pEvent->ignore();
        return;
    }
    const CtTextIter iter = get_iter_at(pEvent->position().toPoint());
    // The page or a cell where the text comes from. None when it is of another window
    auto pSource = dynamic_cast<CtTextView*>(pEvent->source());
    if (pSource and (not pSource->_dragging or pSource->_pContext != _pContext)) pSource = nullptr;
    if (this == pSource and iter >= _pDragStart->get_iter() and iter <= _pDragEnd->get_iter()) {
        _dropDone = true;
        pEvent->ignore();
        return;
    }
    const bool move = Qt::MoveAction == pEvent->dropAction();
    pEvent->acceptProposedAction();
    setFocus(Qt::MouseFocusReason);
    bool isAll{false};
    const auto f_drop = [&]() {
        _pBuffer->place_cursor(iter);
        isAll = _pContext->mime_dropped(*this, pEvent->mimeData());
    };
    if (pSource and move) {
        pSource->_dropDone = true;
        _pContext->text_move(*pSource, *this, [&]() {
            f_drop();
            if (isAll) pSource->_erase_dragged();
        });
    }
    else {
        _pContext->text_undo_point(*this);
        f_drop();
        _pContext->text_undo_point(*this);
    }
    // What did not arrive stays where it was
    if (not isAll) {
        pEvent->setDropAction(Qt::CopyAction);
        pEvent->accept();
    }
}

// Qt calls these three for the text that a middle click pastes
QMimeData* CtTextView::createMimeDataFromSelection() const
{
    return _pBuffer ? _pContext->selection_to_mime(const_cast<CtTextView&>(*this)) : new QMimeData;
}

bool CtTextView::canInsertFromMimeData(const QMimeData* pSource) const
{
    return pSource and (pSource->hasText() or pSource->hasUrls() or pSource->hasImage() or pSource->hasHtml());
}

void CtTextView::insertFromMimeData(const QMimeData* pSource)
{
    if (not _can_change()) return;
    // The middle button has just moved the cursor of the view, without a signal
    _pBuffer->cursor_moved_by_view(textCursor());
    _pContext->mime_dropped(*this, pSource);
}

// Drawing

void CtTextView::paintEvent(QPaintEvent* pEvent)
{
    QTextEdit::paintEvent(pEvent);
    if (_dropPos >= 0 and _pBuffer) {
        const QRect rect = get_iter_rect(_pBuffer->get_iter_at_offset(_dropPos));
        QPainter{viewport()}.fillRect(rect.left(), rect.top(), 2, rect.height(), palette().color(QPalette::Text));
    }
    if (_fPaintCorner and pEvent->region().intersects(_corner_rect())) {
        QPainter painter{viewport()};
        painter.translate(_corner_rect().topLeft());
        _fPaintCorner(painter);
    }
}

QRect CtTextView::_corner_rect() const
{
    return QRect{Qt::RightToLeft == layoutDirection() ? viewport()->width() - CORNER_SIZE : 0, 0, CORNER_SIZE, CORNER_SIZE};
}

void CtTextView::resizeEvent(QResizeEvent* pEvent)
{
    QTextEdit::resizeEvent(pEvent);
    if (not _pBuffer) return;
    _apply_margins();
    _pHost->apply_text_width(get_text_width());
    _pHost->place_widgets();
}

int CtTextView::get_text_width() const
{
    const QTextFrameFormat format = document()->rootFrame()->frameFormat();
    return viewport()->width() - static_cast<int>(format.leftMargin() + format.rightMargin());
}

void CtTextView::scrollContentsBy(const int dx, const int dy)
{
    QTextEdit::scrollContentsBy(dx, dy);
    if (_fPaintCorner) {
        // it was moved with the page
        viewport()->update(_corner_rect());
        viewport()->update(_corner_rect().translated(dx, dy));
    }
    if (_pHost) _pHost->place_widgets();
    _signalScrolled.emit();
}

void CtTextView::focusInEvent(QFocusEvent* pEvent)
{
    QTextEdit::focusInEvent(pEvent);
    _pContext->view_got_focus(*this);
}

void CtTextView::focusOutEvent(QFocusEvent* pEvent)
{
    QTextEdit::focusOutEvent(pEvent);
    // A menu and another window give the focus back
    if (Qt::PopupFocusReason == pEvent->reason() or Qt::ActiveWindowFocusReason == pEvent->reason() or Qt::MenuBarFocusReason == pEvent->reason()) return;
    _pContext->view_lost_focus(*this);
}
