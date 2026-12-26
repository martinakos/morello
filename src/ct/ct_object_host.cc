/*
 * ct_object_host.cc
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


#include "ct_object_host.h"
#include "ct_buffer_converter.h"
#include "ct_logging.h"
#include "ct_text_view.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QScrollBar>
#include <QTextLayout>
#include <algorithm>

CtObjectHost::CtObjectHost(CtTextView* pView, CtPageContext* pContext)
 : QObject{pView}
 , _pView{pView}
 , _pContext{pContext}
{
}

CtObjectHost::~CtObjectHost()
{
    set_buffer({});
}

void CtObjectHost::set_buffer(const CtTextBufferPtr& pBuffer)
{
    _connInsert.disconnect();
    for (const auto& conn : _connsLayout) disconnect(conn);
    _connsLayout.clear();
    if (_pBuffer) {
        for (const CtChildAnchorPtr& pAnchor : _pBuffer->get_child_anchors()) _drop_widget(pAnchor);
        _pBuffer->document()->documentLayout()->unregisterHandler(CtTextBuffer::OBJECT_TYPE, this);
    }
    _shown.clear();
    _pBuffer = pBuffer;
    if (not _pBuffer) return;

    QTextDocument* const pDoc = _pBuffer->document();
    // The sizes must be known before the text is laid out with this object
    for (const CtChildAnchorPtr& pAnchor : _pBuffer->get_child_anchors()) _make_widget(pAnchor);
    pDoc->documentLayout()->registerHandler(CtTextBuffer::OBJECT_TYPE, this);
    if (not _shown.empty() or not _pBuffer->get_child_anchors().empty()) pDoc->markContentsDirty(0, pDoc->characterCount());
    _connInsert = _pBuffer->signal_insert_child_anchor().connect([this](const CtTextIter&, const CtChildAnchorPtr& pAnchor) {
        _make_widget(pAnchor);
        _pBuffer->child_anchor_resized(pAnchor);
        schedule_placing();
    });
    _connsLayout.push_back(connect(pDoc->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this]() { schedule_placing(); }));
}

// Out of their text, and deleted when Qt goes back to its event loop
static std::vector<std::pair<const CtPageContext*, QPointer<CtAnchoredWidget>>> removedWidgets;

void delete_removed_widgets(const CtPageContext* pContext)
{
    // deleting one can add the ones in its cells, so the search starts again each time
    const auto f_next = [pContext]() {
        return std::find_if(removedWidgets.begin(), removedWidgets.end(), [pContext](const auto& removed) { return removed.first == pContext; });
    };
    for (auto it = f_next(); it != removedWidgets.end(); it = f_next()) {
        const QPointer<CtAnchoredWidget> pWidget = it->second;
        removedWidgets.erase(it);
        delete pWidget.data();
    }
}

void CtObjectHost::_make_widget(const CtChildAnchorPtr& pAnchor)
{
    if (pAnchor->pObject) return;
    CtAnchoredWidget* pWidget{nullptr};
    try {
        pWidget = create_anchored_widget(_pContext, pAnchor->desc, _pView->viewport());
    }
    catch (const std::exception& e) {
        ctlog::error("{}: {}", __FUNCTION__, e.what());
        return;
    }
    pWidget->hide();
    pWidget->set_in_text(_pBuffer, pAnchor, _pView);
    pWidget->apply_zoom(_zoomFactor);
    if (_textWidth > 0) pWidget->apply_text_width(_textWidth);
    pAnchor->size = pWidget->get_object_size();
    // It may be deleted by a click on itself, so not at once
    pAnchor->pObject = std::shared_ptr<CtEmbeddedObject>(pWidget, [pContext = _pContext, pGuard = QPointer<CtAnchoredWidget>{pWidget}](CtEmbeddedObject*) {
        if (not pGuard) return;
        pGuard->hide();
        pGuard->setParent(nullptr);
        pGuard->deleteLater();
        removedWidgets.erase(std::remove_if(removedWidgets.begin(), removedWidgets.end(), [](const auto& removed) { return not removed.second; }), removedWidgets.end());
        removedWidgets.emplace_back(pContext, pGuard);
    });
    const std::weak_ptr<CtChildAnchor> pWeak = pAnchor;
    pWidget->signal_resized().connect([this, pWeak]() {
        if (const CtChildAnchorPtr pLocked = pWeak.lock()) _widget_resized(pLocked);
    });
}

void CtObjectHost::_drop_widget(const CtChildAnchorPtr& pAnchor)
{
    if (not pAnchor->pObject) return;
    pAnchor->desc = pAnchor->widget_desc(pAnchor->desc.getCharOffset());
    if (auto pWidget = dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get())) pWidget->signal_resized().clear();
    pAnchor->pObject.reset();
}

void CtObjectHost::_widget_resized(const CtChildAnchorPtr& pAnchor)
{
    auto pWidget = dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get());
    if (not pWidget or not _pBuffer or pAnchor->get_deleted()) return;
    const QSizeF size = pWidget->get_object_size();
    if (size != pAnchor->size) {
        pAnchor->size = size;
        _pBuffer->child_anchor_resized(pAnchor);
        // An object that grows while the user writes in it must not be cut
        if (not _inBatch and pWidget->isVisible()) place_widgets();
    }
    schedule_placing();
}

void CtObjectHost::set_object_desc(const CtChildAnchorPtr& pAnchor, const CtWidgetDesc& desc)
{
    auto pWidget = dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get());
    if (pWidget and pWidget->set_desc(desc)) return;
    if (pWidget) _drop_widget(pAnchor);
    pAnchor->desc = desc;
    _make_widget(pAnchor);
    _pBuffer->child_anchor_resized(pAnchor);
    schedule_placing();
}

void CtObjectHost::schedule_placing()
{
    if (_scheduled) return;
    _scheduled = true;
    QMetaObject::invokeMethod(this, [this]() {
        _scheduled = false;
        place_widgets();
    }, Qt::QueuedConnection);
}

void CtObjectHost::apply_zoom(const double scaleFactor)
{
    _zoomFactor = scaleFactor;
    if (not _pBuffer) return;
    _inBatch = true;
    for (CtAnchoredWidget* pWidget : get_anchored_widgets(_pBuffer)) pWidget->apply_zoom(scaleFactor);
    _inBatch = false;
}

void CtObjectHost::apply_text_width(const int textWidth)
{
    if (textWidth == _textWidth) return;
    _textWidth = textWidth;
    if (not _pBuffer) return;
    _inBatch = true;
    for (CtAnchoredWidget* pWidget : get_anchored_widgets(_pBuffer)) pWidget->apply_text_width(textWidth);
    _inBatch = false;
}

QSizeF CtObjectHost::intrinsicSize(QTextDocument*, int, const QTextFormat& format)
{
    const CtChildAnchorPtr pAnchor = _pBuffer ? _pBuffer->anchor_by_id(format.intProperty(CtTextBuffer::PROP_ANCHOR_ID)) : CtChildAnchorPtr{};
    return pAnchor ? pAnchor->size : QSizeF{16, 16};
}

static QRectF object_rect(const QTextBlock& block, const QPointF& blockPos, const int offset, const QSizeF& size)
{
    const QTextLayout* const pLayout = block.layout();
    const int inBlock = offset - block.position();
    const QTextLine line = pLayout ? pLayout->lineForTextPosition(inBlock) : QTextLine{};
    if (not line.isValid()) return {};
    const qreal x = std::min(line.cursorToX(inBlock), line.cursorToX(inBlock + 1));
    return QRectF{QPointF{blockPos.x() + x, blockPos.y() + line.y() + line.ascent() - size.height()}, size};
}

QRect CtObjectHost::anchor_rect(const CtTextIter& iter) const
{
    const CtChildAnchorPtr pAnchor = iter.get_child_anchor();
    if (not _pBuffer or not pAnchor) return {};
    const QTextBlock block = _pBuffer->document()->findBlock(iter.get_offset());
    const QPointF blockPos = _pBuffer->document()->documentLayout()->blockBoundingRect(block).topLeft();
    return object_rect(block, blockPos, iter.get_offset(), pAnchor->size).translated(-_pView->scroll_offset()).toRect();
}

void CtObjectHost::place_widgets()
{
    if (not _pBuffer or _placing) return;
    _placing = true;
    QTextDocument* const pDoc = _pBuffer->document();
    QAbstractTextDocumentLayout* const pLayout = pDoc->documentLayout();
    const QPointF scroll = _pView->scroll_offset();
    const int bottom = _pView->viewport()->height();
    const int selStart = _pBuffer->cursor().selectionStart();
    const int selEnd = _pBuffer->cursor().selectionEnd();

    // An object can be taller than the view, so the search starts at the paragraph of the top edge
    int pos = std::max(0, pLayout->hitTest(QPointF{0, scroll.y()}, Qt::FuzzyHit));
    QTextBlock block = pDoc->findBlock(pos);
    while (block.previous().isValid() and pLayout->blockBoundingRect(block).top() > scroll.y()) block = block.previous();
    std::vector<QPointer<CtAnchoredWidget>> shown;
    for (; block.isValid(); block = block.next()) {
        if (not block.isVisible()) continue;
        const QRectF blockRect = pLayout->blockBoundingRect(block);
        if (blockRect.top() - scroll.y() > bottom) break;
        if (not block.text().contains(QChar::ObjectReplacementCharacter)) continue;
        for (auto it = block.begin(); not it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const int id = fragment.charFormat().intProperty(CtTextBuffer::PROP_ANCHOR_ID);
            if (id <= 0) continue;
            const CtChildAnchorPtr pAnchor = _pBuffer->anchor_by_id(id);
            auto pWidget = pAnchor ? dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get()) : nullptr;
            if (not pWidget) continue;
            const int offset = fragment.position();
            const QRect rect = object_rect(block, blockRect.topLeft(), offset, pAnchor->size).translated(-scroll).toRect();
            if (rect.bottom() < 0 or rect.top() > bottom) continue;
            if (pWidget->geometry() != rect) pWidget->setGeometry(rect);
            pWidget->set_selected(offset >= selStart and offset < selEnd);
            if (pWidget->isHidden()) pWidget->show();
            shown.push_back(pWidget);
        }
    }
    for (const auto& pWidget : _shown) {
        if (pWidget and std::find(shown.begin(), shown.end(), pWidget) == shown.end()) {
            // A widget that is being used stays, out of sight
            if (pWidget->isAncestorOf(QApplication::focusWidget())) {
                pWidget->move(pWidget->x(), pWidget->y() < 0 ? -pWidget->height() - 10 : bottom + 10);
                shown.push_back(pWidget);
            }
            else {
                pWidget->hide();
            }
        }
    }
    _shown = std::move(shown);
    _placing = false;
}

void change_object(const CtChildAnchorPtr& pAnchor, const CtWidgetDesc& desc)
{
    auto pWidget = dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get());
    if (pWidget and pWidget->get_parent_view()) pWidget->get_parent_view()->get_object_host()->set_object_desc(pAnchor, desc);
    else pAnchor->desc = desc;
}

bool update_only_objects(const CtTextBufferPtr& pBuffer, const CtNodeContent& current, const CtNodeContent& content)
{
    const auto& oldElements = current.getElements();
    const auto& newElements = content.getElements();
    if (oldElements.size() != newElements.size()) return false;
    std::vector<std::pair<int, const CtWidgetDesc*>> changes;
    int offset{0};
    for (size_t i = 0; i < newElements.size(); ++i) {
        const CtContentElement& oldElem = oldElements[i];
        const CtContentElement& newElem = newElements[i];
        if (oldElem.type != newElem.type) return false;
        if (newElem.isTextSpan()) {
            if (not (oldElem.textSpan == newElem.textSpan)) return false;
        }
        else {
            if (oldElem.widget.type != newElem.widget.type or oldElem.widget.getJustification() != newElem.widget.getJustification()) return false;
            if (not isSameObject(oldElem.widget, newElem.widget)) changes.emplace_back(offset, &newElem.widget);
        }
        offset += static_cast<int>(newElem.length());
    }
    for (const auto& [pos, pDesc] : changes) {
        if (const CtChildAnchorPtr pAnchor = pBuffer->get_iter_at_offset(pos).get_child_anchor()) change_object(pAnchor, *pDesc);
    }
    return true;
}
