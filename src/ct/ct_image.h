/*
 * ct_image.h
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
    // For an export: the display size, that never depends on the zoom of the text
    CtPixbufPtr get_export_pixbuf() const;
    bool save(const fs::path& filepath) const;

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void hideEvent(QHideEvent* pEvent) override;
    // A line of text over the picture
    virtual CtString _label() const { return {}; }
    QRect _picture_rect() const;
    virtual void _paint_over(QPainter& /*painter*/) const {}
    void _picture_changed();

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

    static CtWidgetDesc make_desc(const CtPixbufPtr& pixbuf, const CtString& link = "", const std::string& justification = CtConst::TAG_PROP_VAL_LEFT);
    // The size of the picture of a description, without reading all of it
    static QSize size_of(const CtWidgetDesc& desc);
    static CtPixbufPtr pixbuf_of(const CtWidgetDesc& desc);          // as it is saved
    static CtPixbufPtr display_pixbuf_of(const CtWidgetDesc& desc);  // with its display size

    CtPixbufPtr get_orig_pixbuf() const override;
    QSize get_display_size() const override { return _displaySize; }
    void set_orig_pixbuf(const CtPixbufPtr& pixbuf);
    void set_display_size(int w, int h);

    std::string get_raw_blob() const;
    CtString get_link() const { return _desc.getLink(); }
    void set_link(const CtString& link);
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

    static CtWidgetDesc make_desc(const CtString& anchorName, CtAnchorExpCollState expCollState = CtAnchorExpCollState::None, const std::string& justification = CtConst::TAG_PROP_VAL_LEFT);

    CtPixbufPtr get_orig_pixbuf() const override;
    QSize get_display_size() const override;

    CtString get_anchor_name() const { return _desc.getAnchorName(); }
    void set_anchor_name(const CtString& name);
    CtAnchorExpCollState get_exp_coll_state() const;
    // Shows or hides the text that goes from this heading to the next one
    void toggle_exp_coll_state();

protected:
    void mousePressEvent(QMouseEvent* pEvent) override;
    void paintEvent(QPaintEvent* pEvent) override;
private:
    std::string _icon_name() const;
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
    CtPixbufPtr get_image_for_print() const { return get_latex_image(_pContext->get_ct_config(), get_latex_text(), PrintZoom); }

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
    void        set_file_name(const fs::path& path);
    std::string get_raw_blob() const;
    void        set_raw_blob(const std::string& rawBlob);
    time_t      get_time() const { return static_cast<time_t>(_desc.getFileTime()); }
    void        set_time(time_t time);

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
