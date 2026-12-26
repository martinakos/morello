/*
 * ct_widgets.cc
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


#include "ct_widgets.h"
#include "ct_image.h"
#include "ct_logging.h"
#include "ct_table.h"
#include "ct_text_iter_util.h"
#include "ct_text_view.h"
#include <QApplication>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTemporaryDir>

CtTmp::CtTmp() = default;
CtTmp::~CtTmp() = default;

fs::path CtTmp::getHiddenDirPath(const fs::path& visiblePath)
{
    auto& pDir = _mapHiddenDirs[visiblePath.string()];
    if (not pDir) pDir = std::make_unique<QTemporaryDir>();
    return fs::path{CtString{pDir->path()}.raw()};
}

fs::path CtTmp::getHiddenFilePath(const fs::path& visiblePath)
{
    return getHiddenDirPath(visiblePath) / visiblePath.filename();
}

CtAnchoredWidget::CtAnchoredWidget(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
 : QWidget{pParent}
 , _pContext{pContext}
 , _desc{desc}
{
    setCursor(Qt::ArrowCursor);
}

CtAnchoredWidget::~CtAnchoredWidget() = default;

CtWidgetDesc CtAnchoredWidget::to_widget_desc(const int charOffset) const
{
    CtWidgetDesc desc = _desc;
    desc.setProperty("char_offset", std::to_string(charOffset));
    return desc;
}

void CtAnchoredWidget::set_in_text(const CtTextBufferPtr& pBuffer, const CtChildAnchorPtr& pAnchor, CtTextView* pView)
{
    _pParentBuffer = pBuffer;
    _pAnchor = pAnchor;
    _pParentView = pView;
}

int CtAnchoredWidget::getOffset() const
{
    const CtTextBufferPtr pBuffer = get_parent_buffer();
    return pBuffer ? pBuffer->get_iter_at_child_anchor(getTextChildAnchor()).get_offset() : _desc.getCharOffset();
}

std::string CtAnchoredWidget::getJustification() const
{
    const CtTextBufferPtr pBuffer = get_parent_buffer();
    return pBuffer ? CtTextIterUtil::get_text_iter_alignment(pBuffer->get_iter_at_child_anchor(getTextChildAnchor())) : _desc.getJustification();
}

void CtAnchoredWidget::select_in_text()
{
    const CtTextBufferPtr pBuffer = get_parent_buffer();
    const CtChildAnchorPtr pAnchor = getTextChildAnchor();
    if (not pBuffer or not pAnchor or pAnchor->get_deleted()) return;
    const CtTextIter start = pBuffer->get_iter_at_child_anchor(pAnchor);
    CtTextIter end = start;
    end.forward_char();
    pBuffer->select_range(start, end);
}

void CtAnchoredWidget::setFlashHighlight(const bool on, const CtString& color/*= ""*/)
{
    _flashColor = on ? (color.empty() ? CtString{"#f9f06b"} : color) : CtString{};
    _marks_changed();
}

void CtAnchoredWidget::set_selected(const bool selected)
{
    if (selected == _selected) return;
    _selected = selected;
    _marks_changed();
}

void CtAnchoredWidget::mousePressEvent(QMouseEvent* pEvent)
{
    pEvent->accept(); // the text below must not take it
    _pContext->user_activity();
    if (_pParentView) _pParentView->setFocus(Qt::MouseFocusReason);
    select_in_text();
    _pContext->object_clicked(this, pEvent->button(), false/*double_click*/, pEvent->globalPosition().toPoint());
}

void CtAnchoredWidget::mouseDoubleClickEvent(QMouseEvent* pEvent)
{
    pEvent->accept();
    _pContext->object_clicked(this, pEvent->button(), true/*double_click*/, pEvent->globalPosition().toPoint());
}

void CtAnchoredWidget::contextMenuEvent(QContextMenuEvent* pEvent)
{
    pEvent->accept(); // the press of the button has already shown it
}

void CtAnchoredWidget::_paint_marks(QPainter& painter) const
{
    if (_selected) {
        QColor color = palette().color(QPalette::Highlight);
        color.setAlpha(90);
        painter.fillRect(rect(), color);
    }
    if (not _flashColor.empty()) {
        painter.setPen(QPen{QColor{_flashColor}, 4});
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(2, 2, -2, -2));
    }
}

void CtAnchoredWidget::_size_changed()
{
    update();
    _signalResized.emit();
}

namespace {

class CtUnknownObject : public CtAnchoredWidget
{
public:
    using CtAnchoredWidget::CtAnchoredWidget;
    QSize get_object_size() const override { return QSize{160, 40}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter{this};
        painter.setPen(palette().color(QPalette::Text));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
        painter.drawText(rect(), Qt::AlignCenter, "?");
        _paint_marks(painter);
    }
};

} // namespace

CtAnchoredWidget* create_anchored_widget(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
{
    switch (desc.type) {
        case CtAnchWidgType::ImagePng: return new CtImagePng{pContext, desc, pParent};
        case CtAnchWidgType::ImageAnchor: return new CtImageAnchor{pContext, desc, pParent};
        case CtAnchWidgType::ImageLatex: return new CtImageLatex{pContext, desc, pParent};
        case CtAnchWidgType::ImageEmbFile: return new CtImageEmbFile{pContext, desc, pParent};
        case CtAnchWidgType::TableRich: return new CtTableRich{pContext, desc, pParent};
        case CtAnchWidgType::HorizLine: return new CtHorizLine{pContext, desc, pParent};
        default: break;
    }
    return new CtUnknownObject{pContext, desc, pParent};
}

CtAnchoredWidget* get_anchored_widget(const CtTextIter& iter)
{
    const CtChildAnchorPtr pAnchor = iter.get_child_anchor();
    return pAnchor ? dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get()) : nullptr;
}

std::vector<CtAnchoredWidget*> get_anchored_widgets(const CtTextBufferPtr& pBuffer, const int start/*= 0*/, const int end/*= -1*/)
{
    std::vector<CtAnchoredWidget*> widgets;
    if (not pBuffer) return widgets;
    if (0 == start and end < 0) {
        for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
            if (auto pWidget = dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get())) widgets.push_back(pWidget);
        }
        return widgets;
    }
    const int last = end < 0 ? pBuffer->get_char_count() : end + 1;
    pBuffer->for_each_run(start, last, [&widgets](int, const CtString&, const std::map<std::string, std::string>&, const CtChildAnchorPtr& pAnchor) {
        if (auto pWidget = pAnchor ? dynamic_cast<CtAnchoredWidget*>(pAnchor->pObject.get()) : nullptr) widgets.push_back(pWidget);
    });
    return widgets;
}
