/*
 * ct_screen_page.cc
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

#include "ct_screen_page.h"
#include "ct_buffer_converter.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_object_host.h"
#include "ct_table.h"
#include "ct_text_view.h"
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <algorithm>

CtScreenPage::CtScreenPage(CtMainWin* pCtMainWin, const CtTreeIter& tree_iter)
 : _zoom{pCtMainWin->get_rt_zoom_scale_factor()}
{
    CtConfig* const pConfig = pCtMainWin->get_ct_config();
    _uContext = std::make_unique<CtPageContext>(pConfig, CtTextTagTable::create(pConfig));
    _uContext->apply_fonts();
    _pBuffer = _uContext->get_new_text_buffer();
    (void)insertContent(_pBuffer, 0, buildContentFromBuffer(tree_iter.get_node_text_buffer()));
    _uView = std::make_unique<CtTextView>(_uContext.get());
    _uView->setAttribute(Qt::WA_DontShowOnScreen);
    // the lines end where they end in the window
    const CtTextView& shown = pCtMainWin->get_text_view();
    _uView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    _uView->resize(std::max(200, shown.viewport()->width()) + _uView->width() - _uView->viewport()->width(), 600);
    _uView->set_line_wrap(tree_iter.get_node_line_wrap());
    _uView->set_buffer(_pBuffer);
    _uView->get_object_host()->apply_zoom(_zoom);
    _uView->show();
    _uView->finish_layout();
}

CtScreenPage::~CtScreenPage()
{
    _uView->set_buffer(CtTextBufferPtr{});
}

CtScreenPage::Place CtScreenPage::place_of_text(const int start, const int end) const
{
    const QTextDocument* const pDoc = _uView->document();
    const QTextBlock block = pDoc->findBlock(start);
    const QRectF rect = pDoc->documentLayout()->blockBoundingRect(block);
    const auto f_line = [&block](const int offset) { return block.layout() ? block.layout()->lineForTextPosition(offset - block.position()) : QTextLine{}; };
    const QTextLine first = f_line(start), last = f_line(std::max(start, end - 1));
    if (not first.isValid() or not last.isValid()) return Place{_without_zoom(rect), true};
    const double top = rect.top() + first.y(), bottom = rect.top() + last.y() + last.height();
    if (first.lineNumber() != last.lineNumber()) return Place{_without_zoom(QRectF{QPointF{rect.left() + first.naturalTextRect().left(), top}, QPointF{rect.right(), bottom}}), false};
    const double a = first.cursorToX(start - block.position()), b = first.cursorToX(end - block.position());
    return Place{_without_zoom(QRectF{QPointF{rect.left() + std::min(a, b), top}, QPointF{rect.left() + std::max(a, b), bottom}}), true};
}

QRectF CtScreenPage::rect_of_row(const int tableOffset, const size_t row) const
{
    const CtTextIter iter = _pBuffer->get_iter_at_offset(tableOffset);
    const QRectF all = QRectF{_uView->get_object_host()->anchor_rect(iter)}.translated(_uView->scroll_offset());
    const auto pTable = dynamic_cast<const CtTableRich*>(get_anchored_widget(iter));
    if (not pTable or row >= pTable->get_num_rows()) return _without_zoom(all);
    const auto f_top = [&](const size_t n) { return all.top() + pTable->get_cell_view(n, 0)->mapTo(pTable, QPoint{0, 0}).y(); };
    const double top = 0u == row ? all.top() : f_top(row);
    const double bottom = row + 1u < pTable->get_num_rows() ? f_top(row + 1u) : all.bottom();
    return _without_zoom(QRectF{QPointF{all.left(), top}, QPointF{all.right(), bottom}});
}

double CtScreenPage::margin() const { return _uView->document()->documentMargin() / _zoom; }

double CtScreenPage::text_scale() const { return 72.0 / std::max(1, _uView->logicalDpiY()); }
