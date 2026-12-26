/*
 * ct_image.cc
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


#include "ct_image.h"
#include "ct_icons.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_text_iter_util.h"
#include <QBuffer>
#include <QDateTime>
#include <QImageReader>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <map>
#include <regex>
#include <sstream>

QFont CtImage::_label_font() const
{
    QFont font = _pContext->get_text_tag_table()->get_base_font();
    font.setPointSizeF(std::max(1.0, font.pointSizeF() * 0.83));
    font.setBold(true);
    return font;
}

int CtImage::_label_height() const
{
    return _label().empty() ? 0 : QFontMetrics{_label_font()}.height();
}

QSize CtImage::get_object_size() const
{
    const QSize display = get_display_size();
    QSize size{std::max(1, static_cast<int>(display.width() * _zoomFactor)), std::max(1, static_cast<int>(display.height() * _zoomFactor))};
    const CtString label = _label();
    if (not label.empty()) {
        const QFontMetrics metrics{_label_font()};
        size = QSize{std::max(size.width(), metrics.horizontalAdvance(label) + 2), size.height() + metrics.height()};
    }
    return size;
}

QRect CtImage::_picture_rect() const
{
    const QSize display = get_display_size();
    const int w = std::max(1, static_cast<int>(display.width() * _zoomFactor));
    const int h = std::max(1, static_cast<int>(display.height() * _zoomFactor));
    return QRect{(width() - w) / 2, _label_height(), w, h};
}

void CtImage::apply_zoom(const double scaleFactor)
{
    if (std::abs(scaleFactor - _zoomFactor) < 0.0001) return;
    _zoomFactor = scaleFactor;
    _picture_changed();
}

void CtImage::_picture_changed()
{
    _scaled = QPixmap{};
    _size_changed();
}

void CtImage::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    const QRect target = _picture_rect();
    const qreal ratio = devicePixelRatioF();
    const QSize pixels = QSizeF{target.width() * ratio, target.height() * ratio}.toSize();
    if (_scaled.size() != pixels) {
        if (const CtPixbufPtr pixbuf = get_orig_pixbuf()) {
            const QImage& image = pixbuf->image();
            _scaled = QPixmap::fromImage(image.size() == pixels ? image : image.scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        }
        else {
            _scaled = CtIcons::pixmap("ct_warning", std::max(16, std::min(pixels.width(), pixels.height()))).scaled(pixels, Qt::KeepAspectRatio);
        }
        _scaled.setDevicePixelRatio(ratio);
    }
    painter.drawPixmap(target.topLeft(), _scaled);
    _paint_over(painter);
    const CtString label = _label();
    if (not label.empty()) {
        painter.setFont(_label_font());
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(QRect{0, 0, width(), _label_height()}, Qt::AlignLeft | Qt::AlignVCenter, label);
    }
    _paint_marks(painter);
}

void CtImage::hideEvent(QHideEvent* pEvent)
{
    _scaled = QPixmap{}; // it is made again when the page scrolls back to it
    CtAnchoredWidget::hideEvent(pEvent);
}

CtPixbufPtr CtImage::get_export_pixbuf() const
{
    const CtPixbufPtr pixbuf = get_orig_pixbuf();
    const QSize size = get_display_size();
    if (not pixbuf or (size.width() == pixbuf->get_width() and size.height() == pixbuf->get_height())) return pixbuf;
    return pixbuf->scale_simple(size.width(), size.height());
}

bool CtImage::save(const fs::path& filepath) const
{
    const CtPixbufPtr pixbuf = get_orig_pixbuf();
    return pixbuf and pixbuf->save(filepath.string());
}

static void set_content(CtWidgetDesc& desc, const std::string& content)
{
    desc.contentData = content;
    desc.setProperty("_content", content);
}

static CtWidgetDesc new_desc(const CtAnchWidgType type, const std::string& justification)
{
    CtWidgetDesc desc{type};
    desc.setProperty("char_offset", "0");
    desc.setProperty(CtConst::TAG_JUSTIFICATION, justification);
    const std::string now = std::to_string(std::time(nullptr));
    desc.setProperty("ts_creation", now);
    desc.setProperty("ts_lastsave", now);
    return desc;
}

// CtImagePng

CtImagePng::CtImagePng(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
 : CtImage{pContext, desc, pParent}
 , _origSize{size_of(desc)}
{
    const int w = CtStrUtil::stoi_or_default(desc.getProperty("display_width"), 0);
    const int h = CtStrUtil::stoi_or_default(desc.getProperty("display_height"), 0);
    _displaySize = w > 0 and h > 0 ? QSize{w, h} : _origSize;
    _link_changed();
}

/*static*/CtWidgetDesc CtImagePng::make_desc(const CtPixbufPtr& pixbuf, const CtString& link/*= ""*/, const std::string& justification/*= left*/)
{
    CtWidgetDesc desc = new_desc(CtAnchWidgType::ImagePng, justification);
    desc.setProperty("link", link);
    set_content(desc, CtBase64::encode(pixbuf ? pixbuf->to_png() : std::string{}));
    return desc;
}

/*static*/QSize CtImagePng::size_of(const CtWidgetDesc& desc)
{
    const std::string content = desc.getContent();
    // A PNG file has its size in the first 24 bytes
    const std::string start = CtBase64::decode(content.substr(0, 64));
    if (start.size() >= 24 and 0 == start.compare(1, 3, "PNG") and 0 == start.compare(12, 4, "IHDR")) {
        auto f_int = [&start](const size_t pos) {
            int value{0};
            for (size_t i = pos; i < pos + 4; ++i) value = value << 8 | static_cast<uint8_t>(start[i]);
            return value;
        };
        const QSize size{f_int(16), f_int(20)};
        if (size.width() > 0 and size.height() > 0) return size;
    }
    const CtPixbufPtr pixbuf = pixbuf_of(desc);
    return pixbuf ? QSize{pixbuf->get_width(), pixbuf->get_height()} : QSize{48, 48};
}

/*static*/CtPixbufPtr CtImagePng::pixbuf_of(const CtWidgetDesc& desc)
{
    return CtPixbuf::create_from_data(CtBase64::decode(desc.getContent()));
}

/*static*/CtPixbufPtr CtImagePng::display_pixbuf_of(const CtWidgetDesc& desc)
{
    const CtPixbufPtr pixbuf = pixbuf_of(desc);
    const int w = CtStrUtil::stoi_or_default(desc.getProperty("display_width"), 0);
    const int h = CtStrUtil::stoi_or_default(desc.getProperty("display_height"), 0);
    if (not pixbuf or w <= 0 or h <= 0 or (w == pixbuf->get_width() and h == pixbuf->get_height())) return pixbuf;
    return pixbuf->scale_simple(w, h);
}

CtPixbufPtr CtImagePng::get_orig_pixbuf() const
{
    if (not _rOrigPixbuf) _rOrigPixbuf = pixbuf_of(_desc);
    return _rOrigPixbuf;
}

void CtImagePng::hideEvent(QHideEvent* pEvent)
{
    _rOrigPixbuf.reset();
    CtImage::hideEvent(pEvent);
}

void CtImagePng::set_orig_pixbuf(const CtPixbufPtr& pixbuf)
{
    if (not pixbuf) return;
    set_content(_desc, CtBase64::encode(pixbuf->to_png()));
    _rOrigPixbuf = pixbuf;
    _origSize = QSize{pixbuf->get_width(), pixbuf->get_height()};
    set_display_size(_origSize.width(), _origSize.height());
}

void CtImagePng::set_display_size(const int w, const int h)
{
    _displaySize = QSize{std::max(1, w), std::max(1, h)};
    if (_displaySize == _origSize) {
        _desc.properties.erase("display_width");
        _desc.properties.erase("display_height");
    }
    else {
        _desc.setProperty("display_width", std::to_string(_displaySize.width()));
        _desc.setProperty("display_height", std::to_string(_displaySize.height()));
    }
    _picture_changed();
}

std::string CtImagePng::get_raw_blob() const
{
    return CtBase64::decode(_desc.getContent());
}

void CtImagePng::set_link(const CtString& link)
{
    _desc.setProperty("link", link);
    _link_changed();
    _size_changed();
}

void CtImagePng::_link_changed()
{
    const CtString link = get_link();
    setCursor(link.empty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
    setToolTip(link.empty() ? CtString{} : _pContext->get_link_tooltip(link));
}

void CtImagePng::set_ocr_text(const CtString& ocrText)
{
    if (ocrText.empty()) _desc.properties.erase("ocr_text");
    else _desc.setProperty("ocr_text", ocrText);
}

void CtImagePng::set_ocr_boxes(const std::string& ocrBoxes)
{
    if (ocrBoxes.empty()) _desc.properties.erase("ocr_boxes");
    else _desc.setProperty("ocr_boxes", ocrBoxes);
}

void CtImagePng::_paint_over(QPainter& painter) const
{
    if (_highlightRects.empty() or _ocrImgW <= 0 or _ocrImgH <= 0) return;
    const QRect target = _picture_rect();
    const double scaleX = static_cast<double>(target.width()) / _ocrImgW;
    const double scaleY = static_cast<double>(target.height()) / _ocrImgH;
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen{QColor::fromRgbF(1.0f, 0.0f, 0.0f, 0.8f), 2.0});
    painter.setBrush(QColor::fromRgbF(1.0f, 0.8f, 0.0f, 0.35f));
    for (const auto& pts : _highlightRects) {
        QPolygonF polygon;
        for (size_t i = 0; i < 8; i += 2) polygon << QPointF{target.x() + pts[i] * scaleX, target.y() + pts[i + 1] * scaleY};
        painter.drawPolygon(polygon);
    }
}

void CtImagePng::highlight_ocr_match(const int matchStart, const int matchEnd)
{
    _highlightRects.clear();
    std::istringstream ss{get_ocr_boxes()};
    std::string token;
    std::getline(ss, token, ';');
    const std::vector<int> size = CtStrUtil::gstring_split_to_int(token.c_str(), ",");
    if (size.size() < 2) return;
    _ocrImgW = size[0];
    _ocrImgH = size[1];
    while (std::getline(ss, token, ';')) {
        const std::vector<int> nums = CtStrUtil::gstring_split_to_int(token.c_str(), ",");
        if (nums.size() != 10) continue;
        if (matchStart < nums[1] and matchEnd > nums[0]) { // start and end of the line in the text
            std::array<double, 8> pts;
            for (size_t i = 0; i < 8; ++i) pts[i] = nums[i + 2];
            _highlightRects.push_back(pts);
        }
    }
    update();
}

int CtImagePng::get_highlight_display_y() const
{
    if (_highlightRects.empty() or _ocrImgH <= 0) return -1;
    const QRect target = _picture_rect();
    const auto& pts = _highlightRects.front();
    return target.y() + static_cast<int>((pts[1] + pts[3] + pts[5] + pts[7]) / 4.0 * target.height() / _ocrImgH);
}

void CtImagePng::clear_ocr_highlight()
{
    _highlightRects.clear();
    update();
}

// CtImageAnchor

CtImageAnchor::CtImageAnchor(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
 : CtImage{pContext, desc, pParent}
{
    setCursor(Qt::PointingHandCursor);
    setToolTip(get_anchor_name());
}

/*static*/CtWidgetDesc CtImageAnchor::make_desc(const CtString& anchorName, const CtAnchorExpCollState expCollState/*= None*/, const std::string& justification/*= left*/)
{
    CtWidgetDesc desc = new_desc(CtAnchWidgType::ImageAnchor, justification);
    desc.setProperty("anchor", anchorName);
    if (CtAnchorExpCollState::Collapsed == expCollState) desc.setProperty("state", "coll");
    return desc;
}

void CtImageAnchor::set_anchor_name(const CtString& name)
{
    _desc.setProperty("anchor", name);
    setToolTip(name);
    update();
}

CtAnchorExpCollState CtImageAnchor::get_exp_coll_state() const
{
    if (0 == CtStrUtil::is_header_anchor_name(get_anchor_name())) return CtAnchorExpCollState::None;
    return "coll" == _desc.getAnchorState() ? CtAnchorExpCollState::Collapsed : CtAnchorExpCollState::Expanded;
}

std::string CtImageAnchor::_icon_name() const
{
    switch (get_exp_coll_state()) {
        case CtAnchorExpCollState::Collapsed: return "ct_arrow-left";
        case CtAnchorExpCollState::Expanded: return "ct_arrow-down";
        default: return "ct_anchor";
    }
}

CtPixbufPtr CtImageAnchor::get_orig_pixbuf() const
{
    return CtIcons::pixbuf(_icon_name(), CtConfig::anchorSize);
}

QSize CtImageAnchor::get_display_size() const
{
    return QSize{CtConfig::anchorSize, CtConfig::anchorSize};
}

void CtImageAnchor::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    CtIcons::icon(_icon_name()).paint(&painter, _picture_rect());
    _paint_marks(painter);
}

void CtImageAnchor::mousePressEvent(QMouseEvent* pEvent)
{
    CtAnchoredWidget::mousePressEvent(pEvent);
    if (Qt::LeftButton == pEvent->button() and CtAnchorExpCollState::None != get_exp_coll_state()) toggle_exp_coll_state();
}

// The lines after the heading, until the next heading of the same level or of a higher one
static bool heading_section(const CtTextBufferPtr& pBuffer, const CtTextIter& iterAnchor, const int headerNum, CtTextIter& start, CtTextIter& end)
{
    start = iterAnchor;
    if (not start.ends_line()) (void)start.forward_to_line_end();
    if (not start.forward_char()) return false;
    end = pBuffer->end();
    const CtTextTagTablePtr& pTagTable = pBuffer->get_tag_table();
    for (int num = headerNum; num > 0; --num) {
        const CtTextTagPtr pTagHeading = pTagTable->lookup(pTagTable->name_exist_or_create(CtConst::TAG_SCALE, "h" + std::to_string(num)));
        CtTextIter next{start};
        if (not next.has_tag(pTagHeading)) (void)next.forward_to_tag_toggle(pTagHeading);
        if (next < end) end = next;
    }
    return start < end;
}

void CtImageAnchor::toggle_exp_coll_state()
{
    const CtTextBufferPtr pTextBuffer = get_parent_buffer();
    const int headerNum = CtStrUtil::is_header_anchor_name(get_anchor_name());
    if (not pTextBuffer or 0 == headerNum) return;
    const CtTextTagTablePtr& pTagTable = pTextBuffer->get_tag_table();
    auto f_tag = [&pTagTable](const int num) {
        return pTagTable->lookup(pTagTable->name_exist_or_create(CtConst::TAG_INVISIBLE, "h" + std::to_string(num)));
    };
    CtTextIter start, end;
    const bool has_section = heading_section(pTextBuffer, pTextBuffer->get_iter_at_child_anchor(getTextChildAnchor()), headerNum, start, end);
    if (CtAnchorExpCollState::Expanded == get_exp_coll_state()) {
        if (has_section) pTextBuffer->apply_tag(f_tag(headerNum), start, end);
        _desc.setProperty("state", "coll");
    }
    else {
        if (has_section) {
            pTextBuffer->remove_tag(f_tag(headerNum), start, end);
            // A file only keeps one of the headings that hide a line. The ones inside this one hide theirs again
            for (CtAnchoredWidget* pWidget : get_anchored_widgets(pTextBuffer, start.get_offset(), end.get_offset())) {
                auto pInner = dynamic_cast<CtImageAnchor*>(pWidget);
                if (not pInner or CtAnchorExpCollState::Collapsed != pInner->get_exp_coll_state()) continue;
                const int innerNum = CtStrUtil::is_header_anchor_name(pInner->get_anchor_name());
                CtTextIter innerStart, innerEnd;
                if (innerNum > headerNum and heading_section(pTextBuffer, pTextBuffer->get_iter_at_child_anchor(pInner->getTextChildAnchor()), innerNum, innerStart, innerEnd)) {
                    pTextBuffer->apply_tag(f_tag(innerNum), innerStart, innerEnd);
                }
            }
        }
        _desc.properties.erase("state");
    }
    update();
    _pContext->object_changed(this);
}

// CtImageLatex

/*static*/const int CtImageLatex::PrintZoom{4};
/*static*/const std::string CtImageLatex::LatexSpecialFilename{CtConst::LATEX_FILENAME};
/*static*/const CtString CtImageLatex::LatexTextDefault{"\\documentclass{article}\n"
                                                             "\\pagestyle{empty}\n"
                                                             "\\usepackage{amsmath}\n"
                                                             "\\begin{document}\n"
                                                             "\\begin{align*}\n"
                                                             "f(x) &= x^2\\\\\n"
                                                             "g(x) &= \\frac{1}{x}\\\\\n"
                                                             "F(x) &= \\int^a_b \\frac{1}{3}x^3\n"
                                                             "\\end{align*}\n"
                                                             "\\end{document}"};
/*static*/bool CtImageLatex::_renderingBinariesTested{false};
/*static*/bool CtImageLatex::_renderingBinariesLatexOk{true};
/*static*/bool CtImageLatex::_renderingBinariesDviPngOk{true};

CtImageLatex::CtImageLatex(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
 : CtImage{pContext, desc, pParent}
{
    set_latex_text(desc.getContent());
}

/*static*/CtWidgetDesc CtImageLatex::make_desc(const CtString& latexText, const std::string& justification/*= left*/)
{
    CtWidgetDesc desc = new_desc(CtAnchWidgType::ImageLatex, justification);
    desc.setProperty("filename", LatexSpecialFilename);
    set_content(desc, latexText);
    return desc;
}

void CtImageLatex::set_latex_text(const CtString& latexText)
{
    if (latexText != get_latex_text()) set_content(_desc, latexText);
    _rPixbuf = get_latex_image(_pContext->get_ct_config(), latexText);
    setToolTip(QString{latexText}.toHtmlEscaped().replace('\n', "<br>"));
    _picture_changed();
}

/*static*/bool CtImageLatex::isLatexTextSafe(const CtString& latexText)
{
    // https://github.com/giuspen/cherrytree/issues/2846
    // Block LaTeX commands that allow arbitrary file-system reads/writes.
    // The -safer flag passed to latex is not reliable across all TeX distributions;
    // this in-process check is also not a substitute for an OS-level sandbox.
    // Macro expansion can construct blocked commands, so expansion primitives and
    // file-I/O primitives must be rejected as well as their literal command names.

    // Commands that are always dangerous in this context:
    //   \verbatiminput  - reads a file verbatim (verbatim package)
    //   \VerbatimInput  - reads a file verbatim (fancyvrb package)
    //   \lstinputlisting - reads a file (listings package)
    //   \CatchFileDef   - reads a file into a macro (catchfile package)
    //   \openin         - TeX primitive: opens a file handle for reading
    //   \openout        - TeX primitive: opens a file handle for writing
    static const std::regex re_blocked{
        R"(\\(?:verbatiminput|VerbatimInput|lstinputlisting|CatchFileDef|openin|openout|closein|closeout|newread|newwrite|read|readline|write|immediate|csname|endcsname|expandafter|noexpand|lowercase|uppercase|catcode|makeatletter|makeatother|let|def|gdef|xdef|edef|meaning|scantokens|@@input|@@include)\b)"
    };

    // \input and \include accept both braced and unbraced filenames.
    static const std::regex re_input_blocked{
        R"(\\(?:input|include|InputIfFileExists)\b)"
    };

    const std::string text{latexText};
    if (text.find("^^") != std::string::npos) {
        ctlog::warn("LaTeX content blocked: contains TeX character notation");
        return false;
    }
    if (std::regex_search(text, re_blocked)) {
        ctlog::warn("LaTeX content blocked: contains dangerous file I/O command");
        return false;
    }
    if (std::regex_search(text, re_input_blocked)) {
        ctlog::warn("LaTeX content blocked: file input/include command");
        return false;
    }
    return true;
}

/*static*/std::string CtImageLatex::getErrorFromLog(const std::string& latexLog)
{
    std::string error;
    std::istringstream stream{latexLog};
    for (std::string line; std::getline(stream, line);) {
        line = str::trim(line);
        if (error.empty()) {
            if (str::startswith(line, "! ")) error = line.substr(2);
        }
        else if (str::startswith(line, "l.")) {
            return error + " (" + line + ")"; // the line of the source
        }
    }
    return error;
}

// The full path when the program has its own copy
static QString latex_program(const char* name)
{
    const std::string folder = fs::get_latex_dvipng_bin_dir();
#if defined(_WIN32)
    const std::string file = std::string{name} + ".exe";
#else
    const std::string file{name};
#endif
    return CtString{folder.empty() ? file : (fs::path{folder} / file).string()};
}

static bool run_latex_program(const char* name, const QStringList& args, const QString& folder = "")
{
    QProcess process;
    if (not folder.isEmpty()) process.setWorkingDirectory(folder);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start(latex_program(name), args);
    if (not process.waitForStarted()) return false;
    if (not process.waitForFinished(60000)) {
        ctlog::error("!! {} takes too long", name);
        process.kill();
        process.waitForFinished();
        return false;
    }
    return QProcess::NormalExit == process.exitStatus() and 0 == process.exitCode();
}

/*static*/CtPixbufPtr CtImageLatex::get_latex_image(const CtConfig* pCtConfig, const CtString& latexText, const int zoom/*= 1*/)
{
    // Every time that a page is shown it asks for its formulas
    static std::map<std::pair<std::string, int>, CtPixbufPtr> s_images;
    const int dpi = zoom * pCtConfig->latexSizeDpi;
    const auto key = std::make_pair(latexText.raw(), dpi);
    const auto it = s_images.find(key);
    if (it != s_images.end()) return it->second;

    ensureRenderingBinariesTested();
    if (not _renderingBinariesLatexOk or not _renderingBinariesDviPngOk or not isLatexTextSafe(latexText)) {
        return CtIcons::pixbuf("ct_warning", 48);
    }
    QTemporaryDir folder;
    const fs::path tex = fs::path{CtString{folder.path()}.raw()} / "formula.tex";
    fs::file_set_contents(tex.string(), latexText);
    const std::string base = (tex.parent_path() / "formula.").string();
    // https://github.com/giuspen/cherrytree/issues/2846
    // TeX itself also refuses other files, in case a macro gets past isLatexTextSafe
    QStringList args{"--interaction=batchmode", "-no-shell-escape", "--cnf-line=openin_any=p", "--cnf-line=openout_any=p", "-output-directory=."};
#if defined(_WIN32)
    const std::string binDir = fs::get_latex_dvipng_bin_dir();
    if (not binDir.empty()) args << CtString{"--cnf-line=TEXFORMATS=" + binDir};
#endif
    args << "formula.tex";
    if (not run_latex_program("latex", args, folder.path()) or not fs::is_regular_file(base + "dvi")) {
        const std::string error = fs::is_regular_file(base + "log") ? getErrorFromLog(fs::file_get_contents(base + "log")) : "";
        if (not error.empty()) ctlog::error("!! LaTeX: {}", error);
        return s_images[key] = CtIcons::pixbuf("ct_bug", 48);
    }
    if (not run_latex_program("dvipng", {"-q", "-T", "tight", "-D", QString::number(dpi), "formula.dvi", "-o", "formula.png"}, folder.path())
        or not fs::is_regular_file(base + "png"))
    {
        _renderingBinariesDviPngOk = false;
        return CtIcons::pixbuf("ct_warning", 48);
    }
    const CtPixbufPtr pixbuf = CtPixbuf::create_from_file(base + "png");
    if (s_images.size() > 500) s_images.clear();
    return s_images[key] = pixbuf ? pixbuf : CtIcons::pixbuf("ct_warning", 48);
}

/*static*/void CtImageLatex::ensureRenderingBinariesTested()
{
    if (_renderingBinariesTested) return;
    _renderingBinariesTested = true;
    _renderingBinariesLatexOk = run_latex_program("latex", {"--version"});
    _renderingBinariesDviPngOk = run_latex_program("dvipng", {"--version"});
}

/*static*/CtString CtImageLatex::getRenderingErrorMessage(const CtString* pLatexText)
{
    if (pLatexText and not isLatexTextSafe(*pLatexText)) {
        return CtString{"<b><span style=\"color:red\">"} +
               _("LaTeX rendering was blocked for security reasons") +
               CtString{"</span></b>\n"} +
               CtString{"* "} +
               _("The source contains file I/O commands that can access local files") +
               CtString{"\n* "} +
               _("Remove commands such as \\verbatiminput, \\openin, \\openout and unsafe \\input/\\include paths") +
               CtString{"\n"};
    }
    if (not _renderingBinariesLatexOk and not _renderingBinariesDviPngOk) {
        return CtString{"<b><span style=\"color:red\">"} + _("Could not access the executables 'latex' and 'dvipng'") + CtString{"</span></b>\n"} +
               CtString{"* "} + _("For example, on Ubuntu the packages to install are:") +
               CtString{"\n  <tt>$sudo apt install texlive-latex-base</tt>\n  <tt>$sudo apt install dvipng</tt>\n"} +
               CtString{"* "} + _("For example, on macOS the packages to install are:") +
               CtString{"\n  <tt>$brew install --cask basictex</tt>\n  <tt>$sudo tlmgr update --self</tt>\n  <tt>$sudo tlmgr install dvipng</tt>\n"};
    }
    if (not _renderingBinariesLatexOk) {
        return CtString{"<b><span style=\"color:red\">"} + _("Could not access the executable 'latex'") + CtString{"</span></b>\n"} +
               CtString{"* "} + _("For example, on Ubuntu the packages to install are:") +
               CtString{"\n  <tt>$sudo apt install texlive-latex-base</tt>\n"} +
               CtString{"* "} + _("For example, on macOS the packages to install are:") +
               CtString{"\n  <tt>$brew install --cask basictex</tt>\n  <tt>$sudo tlmgr update --self</tt>\n  <tt>$sudo tlmgr install dvipng</tt>\n"};
    }
    if (not _renderingBinariesDviPngOk) {
        return CtString{"<b><span style=\"color:red\">"} + _("Could not access the executable 'dvipng'") + CtString{"</span></b>\n"} +
               CtString{"* "} + _("For example, on Ubuntu the packages to install are:") +
               CtString{"\n  <tt>$sudo apt install dvipng</tt>\n"} +
               CtString{"* "} + _("For example, on macOS the packages to install are:") +
               CtString{"\n  <tt>$brew install --cask basictex</tt>\n  <tt>$sudo tlmgr update --self</tt>\n  <tt>$sudo tlmgr install dvipng</tt>\n"};
    }
    return "";
}

// CtImageEmbFile

/*static*/fs::path CtImageEmbFile::sanitize_filename(const fs::path& fileName)
{
    std::string raw = fileName.string();
    if (raw.empty()) {
        return fs::path{"embedded_file"};
    }
    // Truncate at null byte if any
    auto null_pos = raw.find('\0');
    if (null_pos != std::string::npos) {
        raw = raw.substr(0, null_pos);
    }
    // Normalize backslashes to slashes so traversal prevention works across all OSes
    for (char& c : raw) {
        if (c == '\\') {
            c = '/';
        }
    }
    // Strip trailing slashes
    while (raw.size() > 1 && raw.back() == '/') {
        raw.pop_back();
    }
    // Extract basename
    std::string base = fs::path_get_basename(raw);
    // If separator or colon remained in basename, strip up to last separator or colon
    auto sep_pos = base.find_last_of("/\\:");
    if (sep_pos != std::string::npos) {
        base = base.substr(sep_pos + 1);
    }
    // Disallow special tokens like ., .., ~, empty, or bare separators
    if (base.empty() || base == "." || base == ".." || base == "~"
        || base == "/" || base == "\\") {
        return fs::path{"embedded_file"};
    }
    return fs::path{base};
}

CtImageEmbFile::CtImageEmbFile(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
 : CtImage{pContext, desc, pParent}
{
    _update_tooltip();
}

/*static*/CtWidgetDesc CtImageEmbFile::make_desc(const fs::path& fileName, const std::string& rawBlob, const time_t timeSeconds, const std::string& justification/*= left*/)
{
    CtWidgetDesc desc = new_desc(CtAnchWidgType::ImageEmbFile, justification);
    desc.setProperty("filename", sanitize_filename(fileName).string());
    desc.setProperty("time", std::to_string(timeSeconds));
    set_content(desc, CtBase64::encode(rawBlob));
    return desc;
}

CtPixbufPtr CtImageEmbFile::get_orig_pixbuf() const
{
    const int size = CtConfig::embfileIconSize;
    return CtPixbuf::create(CtIcons::file_icon(get_file_name().string()).pixmap(QSize{size, size}).toImage());
}

QSize CtImageEmbFile::get_display_size() const
{
    return QSize{CtConfig::embfileIconSize, CtConfig::embfileIconSize};
}

void CtImageEmbFile::set_file_name(const fs::path& path)
{
    _desc.setProperty("filename", sanitize_filename(path).string());
    _update_tooltip();
    _picture_changed();
}

std::string CtImageEmbFile::get_raw_blob() const
{
    return CtBase64::decode(_desc.getContent());
}

void CtImageEmbFile::set_raw_blob(const std::string& rawBlob)
{
    set_content(_desc, CtBase64::encode(rawBlob));
    _update_tooltip();
}

void CtImageEmbFile::set_time(const time_t time)
{
    _desc.setProperty("time", std::to_string(time));
    _update_tooltip();
}

void CtImageEmbFile::_update_tooltip()
{
    CtString tooltip{get_file_name().string()};
    const std::string content = _desc.getContent();
    size_t bytes = content.size() / 4 * 3;
    for (size_t i = 1; i <= 2 and i <= content.size() and '=' == content[content.size() - i]; ++i) --bytes;
    if (bytes > 0) {
        const double kbytes = static_cast<double>(bytes) / 1024;
        const std::string size = kbytes > 1024 ? CtString{QString::number(kbytes / 1024, 'f', 1) + " MB"} : CtString{QString::number(kbytes, 'f', 1) + " KB"};
        tooltip += "\n" + ct_format("{} ({} Bytes)", size, bytes) + "\n" +
                   str::time_format(_pContext->get_ct_config()->timestampFormat, get_time());
    }
    setToolTip(tooltip);
}

// CtHorizLine

CtHorizLine::CtHorizLine(CtPageContext* pContext, const CtWidgetDesc& desc, QWidget* pParent)
 : CtAnchoredWidget{pContext, desc, pParent}
{
}

/*static*/CtWidgetDesc CtHorizLine::make_desc(const std::string& justification/*= left*/)
{
    CtWidgetDesc desc = new_desc(CtAnchWidgType::HorizLine, justification);
    desc.setProperty("filename", CtConst::HORIZ_LINE_FILENAME);
    return desc;
}

void CtHorizLine::apply_text_width(const int textWidth)
{
    if (textWidth <= 0 or textWidth == _width) return;
    _width = textWidth;
    _size_changed();
}

void CtHorizLine::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    painter.fillRect(0, height() / 2 - 1, width(), 2, palette().color(QPalette::Text));
    _paint_marks(painter);
}
