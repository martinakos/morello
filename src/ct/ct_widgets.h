/*
 * ct_widgets.h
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

#include "ct_filesystem.h"
#include "ct_page_context.h"
#include <QWidget>
#include <map>
#include <memory>

class QTemporaryDir;

// Folders for temporary files, deleted at the end
class CtTmp
{
public:
    CtTmp();
    ~CtTmp();
    fs::path getHiddenDirPath(const fs::path& visiblePath);
    fs::path getHiddenFilePath(const fs::path& visiblePath);

private:
    std::map<std::string, std::unique_ptr<QTemporaryDir>> _mapHiddenDirs;
};

// An object that is shown inside the text: an image, a table... Its data is in a CtWidgetDesc.
// It lives while a view shows the text
class CtAnchoredWidget : public QWidget, public CtEmbeddedObject
{
public:
    CtAnchoredWidget(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);
    ~CtAnchoredWidget() override;

    CtAnchWidgType get_type() const { return _desc.type; }
    CtWidgetDesc to_widget_desc(int charOffset) const override;

    // Shows other data, for example after an undo. False if a new widget has to be made
    virtual bool set_desc(const CtWidgetDesc& /*desc*/) { return false; }
    // The size it needs, with the zoom of the text
    virtual QSize get_object_size() const = 0;
    virtual void apply_zoom(double /*scaleFactor*/) {}
    virtual void apply_text_width(int /*textWidth*/) {}
    // The text of a cell, when it is a table
    virtual CtTextBufferPtr get_cell_buffer(size_t /*row*/, size_t /*col*/) const { return {}; }

    void set_in_text(const CtTextBufferPtr& pBuffer, const CtChildAnchorPtr& pAnchor, CtTextView* pView);
    CtTextBufferPtr get_parent_buffer() const { return _pParentBuffer.lock(); }
    CtChildAnchorPtr getTextChildAnchor() const { return _pAnchor.lock(); }
    CtTextView* get_parent_view() const { return _pParentView; }
    int getOffset() const;
    // Selects it in the text
    void select_in_text();

    int64_t getTsCreation() const { return _desc.getTsCreation(); }
    int64_t getTsLastSave() const { return _desc.getTsLastSave(); }
    void setTsCreation(const int64_t ts) { _desc.setProperty("ts_creation", std::to_string(ts)); }
    void setTsLastSave(const int64_t ts) { _desc.setProperty("ts_lastsave", std::to_string(ts)); }
    // It is inside the selected text
    void set_selected(bool selected);
    bool get_selected() const { return _selected; }

    CtSignal<void()>& signal_resized() { return _signalResized; }

protected:
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;
    void contextMenuEvent(QContextMenuEvent* pEvent) override;
    // Over what the object draws
    void _paint_marks(QPainter& painter) const;
    void _size_changed();
    // It is selected, or not any more
    virtual void _marks_changed() { update(); }

    CtPageContext* const _pContext;
    CtWidgetDesc _desc;
    std::weak_ptr<CtTextBuffer> _pParentBuffer;
    std::weak_ptr<CtChildAnchor> _pAnchor;   // it is the one that owns this object
    CtTextView* _pParentView{nullptr};
    CtSignal<void()> _signalResized;

private:
    bool _selected{false};
};

// The widget for an object. For what this version does not know, a box that keeps its data
CtAnchoredWidget* create_anchored_widget(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);

// The widget at a position of the text, when there is one
CtAnchoredWidget* get_anchored_widget(const CtTextIter& iter);
// The widgets between two offsets, both included
std::vector<CtAnchoredWidget*> get_anchored_widgets(const CtTextBufferPtr& pBuffer, int start = 0, int end = -1);
