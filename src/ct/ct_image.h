/*
 * ct_image.h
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

#include "ct_const.h"
#include "ct_pixbuf.h"
#include "ct_widgets.h"
#include <array>
#include <vector>

// An object that is a picture
class CtImage : public CtAnchoredWidget
{
public:
    using CtAnchoredWidget::CtAnchoredWidget;

    QSize get_object_size() const override;
    void apply_zoom(double scaleFactor) override;

    // The picture as it is saved
    virtual CtPixbufPtr get_orig_pixbuf() const = 0;
    // The size without the zoom of the text
    virtual QSize get_display_size() const = 0;
    // Where the picture is, below the line of text
    QRect get_picture_rect() const;

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void hideEvent(QHideEvent* pEvent) override;
    // A line of text over the picture
    virtual CtString _label() const { return {}; }
    virtual void _paint_over(QPainter& /*painter*/) const {}
    virtual bool _is_selection_shown() const { return true; }
    void _picture_changed();
    // The picture as it is on the page
    virtual QImage _shown_image(const QImage& image) const { return image; }

    double _zoomFactor{1.0};
private:
    int _label_height() const;
    QFont _label_font() const;
    mutable QPixmap _scaled;
};

class CtImagePng : public CtImage
{
public:
    CtImagePng(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);

    // Throws std::bad_alloc when there is no memory for the picture or for the work with its data
    static CtWidgetDesc make_desc(const CtPixbufPtr& pixbuf, const CtString& link = "", const std::string& justification = CtConst::TAG_PROP_VAL_LEFT);
    // The page, the steps to undo and the timeline make copies of the data of a picture. Without room for them the
    // program would end in the middle of the change: this throws std::bad_alloc before it
    static void check_memory_for(size_t dataSize);
    // The size of the picture of a description, without reading all of it
    static QSize size_of(const CtWidgetDesc& desc);
    static CtPixbufPtr pixbuf_of(const CtWidgetDesc& desc);          // as it is saved
    static QSize display_size_of(const CtWidgetDesc& desc);
    // The size that the user gave it. Empty when there is none, or a damaged one
    static QSize stored_display_size_of(const CtWidgetDesc& desc);
    // For other programs: as it is saved, with at most two pixels for each one of its display size
    static CtPixbufPtr export_pixbuf_of(const CtWidgetDesc& desc);
    // The same, as a PNG file. Empty when it cannot be read
    static std::string export_png_of(const CtWidgetDesc& desc, QSize& size);

    CtPixbufPtr get_orig_pixbuf() const override;
    QSize get_display_size() const override { return _displaySize; }
    void set_display_size(int w, int h);
    QSize get_orig_size() const { return _origSize; }

    CtString get_link() const { return _desc.getLink(); }
    CtString get_ocr_text() const { return _desc.getProperty("ocr_text"); }
    void set_ocr_text(const CtString& ocrText);
    std::string get_ocr_boxes() const { return _desc.getProperty("ocr_boxes"); }
    void set_ocr_boxes(const std::string& ocrBoxes);
    void highlight_ocr_match(int matchStart, int matchEnd);
    void clear_ocr_highlight();
    int get_highlight_display_y() const;      // -1 when there is no highlight

protected:
    void hideEvent(QHideEvent* pEvent) override;
    CtString _label() const override { return get_link().empty() ? "" : "▲"; }
    void _paint_over(QPainter& painter) const override;
    bool _is_selection_shown() const override;
    void _marks_changed() override;

private:
    void _link_changed();

    mutable CtPixbufPtr _rOrigPixbuf;
    QSize _origSize;
    QSize _displaySize;
    std::vector<std::array<double, 8>> _highlightRects;
    int _ocrImgW{0};
    int _ocrImgH{0};
};

class CtImageAnchor : public CtImage
{
public:
    CtImageAnchor(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);

    static CtWidgetDesc make_desc(const CtString& anchorName, const std::string& justification = CtConst::TAG_PROP_VAL_LEFT);

    CtPixbufPtr get_orig_pixbuf() const override;
    QSize get_display_size() const override;

    CtString get_anchor_name() const { return _desc.getAnchorName(); }
    // CherryTree puts these beside the headings, to fold them. They are not drawn, and stay in the file
    bool is_of_heading() const;

protected:
    void paintEvent(QPaintEvent* pEvent) override;
};

class CtImageLatex : public CtImage
{
public:
    CtImageLatex(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);

    static const std::string LatexSpecialFilename;
    static const CtString LatexTextDefault;
    static const int PrintZoom;

    static CtWidgetDesc make_desc(const CtString& latexText, const std::string& justification = CtConst::TAG_PROP_VAL_LEFT);
    static void ensureRenderingBinariesTested();
    static CtString getRenderingErrorMessage(const CtString* pLatexText = nullptr);
    static bool isLatexTextSafe(const CtString& latexText);
    // The first error in the log file of latex, empty when there is none
    static std::string getErrorFromLog(const std::string& latexLog);
    static CtPixbufPtr get_latex_image(const CtConfig* pCtConfig, const CtString& latexText, int zoom = 1);

    CtPixbufPtr get_orig_pixbuf() const override { return _rPixbuf; }
    QSize get_display_size() const override { return _rPixbuf ? QSize{_rPixbuf->get_width(), _rPixbuf->get_height()} : QSize{48, 48}; }
    CtString get_latex_text() const { return _desc.getContent(); }
    void set_latex_text(const CtString& latexText);

protected:
    QImage _shown_image(const QImage& image) const override;

private:
    CtPixbufPtr _rPixbuf;
    static bool _renderingBinariesTested;
    static bool _renderingBinariesLatexOk;
    static bool _renderingBinariesDviPngOk;
};

class CtImageEmbFile : public CtImage
{
public:
    CtImageEmbFile(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);

    static CtWidgetDesc make_desc(const fs::path& fileName, const std::string& rawBlob, time_t timeSeconds, const std::string& justification = CtConst::TAG_PROP_VAL_LEFT);
    static fs::path sanitize_filename(const fs::path& fileName);

    CtPixbufPtr get_orig_pixbuf() const override;
    QSize get_display_size() const override;

    fs::path    get_file_name() const { return sanitize_filename(_desc.getFileName()); }
    std::string get_raw_blob() const;
    time_t      get_time() const { return static_cast<time_t>(_desc.getFileTime()); }

protected:
    CtString _label() const override { return get_file_name().string(); }
private:
    void _update_tooltip();
};

class CtHorizLine : public CtAnchoredWidget
{
public:
    CtHorizLine(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent);

    static CtWidgetDesc make_desc(const std::string& justification = CtConst::TAG_PROP_VAL_LEFT);

    QSize get_object_size() const override { return QSize{_width, 14}; }
    void apply_text_width(int textWidth) override;

protected:
    void paintEvent(QPaintEvent* pEvent) override;
private:
    int _width{100};
};
