/*
 * ct_screen_page.h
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

#include "ct_page_context.h"
#include "ct_text_buffer.h"
#include "ct_treestore.h"
#include <QRectF>
#include <memory>

class CtMainWin;
class CtTextView;

// A page as the window shows it now, in a view that is not on the screen. The drawing canvases float over the text, and
// only this tells which text is below them
class CtScreenPage
{
public:
    CtScreenPage(CtMainWin* pCtMainWin, const CtTreeIter& tree_iter);
    ~CtScreenPage();

    // What the text, or the object, between two offsets of a line of the document takes. All is in pixels without zoom, as
    // the places of the canvases. isOneLine: it was not wrapped
    struct Place { QRectF rect; bool isOneLine{true}; };
    Place place_of_text(int start, int end) const;
    QRectF rect_of_row(int tableOffset, size_t row) const;
    // Where the text starts, at the left and at the top
    double margin() const;
    // Points for each pixel of the text
    double text_scale() const;

private:
    QRectF _without_zoom(const QRectF& rect) const { return QRectF{rect.topLeft() / _zoom, rect.size() / _zoom}; }

    // with the zoom of the window: without it the lines could end at other words
    const double                   _zoom;
    std::unique_ptr<CtPageContext> _uContext;
    CtTextBufferPtr                _pBuffer;
    std::unique_ptr<CtTextView>    _uView;
};
