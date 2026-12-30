/*
 * ct_object_host.h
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

#include "ct_text_buffer.h"
#include "ct_widgets.h"
#include <QObject>
#include <QPointer>
#include <QTextObjectInterface>
#include <vector>

class CtTextView;

// Puts the objects of a text over their places in a view. Qt only keeps an empty place for them
// in the text: the widgets are children of the viewport, and are moved when the text moves
class CtObjectHost : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)
public:
    explicit CtObjectHost(CtTextView* pView, CtPageContext* pContext);
    ~CtObjectHost() override;

    // Makes the widgets of the text, or takes them away. Their data stays in the text
    void set_buffer(const CtTextBufferPtr& pBuffer);
    void apply_zoom(double scaleFactor);
    void apply_text_width(int textWidth);
    // Moves the widgets that can be seen to their places, and hides the others
    void place_widgets();
    // The same, when the events that are waiting have been handled
    void schedule_placing();
    // Shows other data in the place of an object
    void set_object_desc(const CtChildAnchorPtr& pAnchor, const CtWidgetDesc& desc);
    QRect anchor_rect(const CtTextIter& iter) const; // in the viewport

    QSizeF intrinsicSize(QTextDocument* pDoc, int posInDocument, const QTextFormat& format) override;
    void drawObject(QPainter*, const QRectF&, QTextDocument*, int, const QTextFormat&) override {}

private:
    void _make_widget(const CtChildAnchorPtr& pAnchor);
    void _drop_widget(const CtChildAnchorPtr& pAnchor);
    void _widget_resized(const CtChildAnchorPtr& pAnchor);

    CtTextView* const _pView;
    CtPageContext* const _pContext;
    CtTextBufferPtr _pBuffer;
    CtConnection _connInsert;
    std::vector<QMetaObject::Connection> _connsLayout;
    std::vector<QPointer<CtAnchoredWidget>> _shown;
    double _zoomFactor{1.0};
    int _textWidth{0};
    bool _inBatch{false};
    bool _placing{false};
    bool _scheduled{false};
};

// The widgets that are not in a text any more must not outlive their window
void delete_removed_widgets(const CtPageContext* pContext);

// Gives other data to an object of a text, that may be on the screen or not
void change_object(const CtChildAnchorPtr& pAnchor, const CtWidgetDesc& desc);
// True if the only difference between the text, whose content is current, and this content were the data of some objects,
// that are up to date now: nothing was built again
bool update_only_objects(const CtTextBufferPtr& pBuffer, const CtNodeContent& current, const CtNodeContent& content);
