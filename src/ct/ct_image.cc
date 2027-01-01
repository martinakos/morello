/*
 * ct_image.cc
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


#include "ct_image.h"
#include "ct_icons.h"
#include "ct_image_crop.h"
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
#include <new>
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

QRect CtImage::get_picture_rect() const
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
    const QRect target = get_picture_rect();
    const qreal ratio = devicePixelRatioF();
    const QSize pixels = QSizeF{target.width() * ratio, target.height() * ratio}.toSize();
    if (_scaled.size() != pixels) {
        _scaled = QPixmap{};
        if (const CtPixbufPtr pixbuf = get_orig_pixbuf()) {
            const QImage image = _shown_image(pixbuf->image());
            _scaled = QPixmap::fromImage(image.size() == pixels ? image : CtPixbuf::scaled(image, pixels));
        }
        // It cannot be read, or there is no memory to make it smaller
        if (_scaled.isNull()) {
            _scaled = CtIcons::pixmap("ct_warning", std::clamp(std::min(pixels.width(), pixels.height()), 16, 1024)).scaled(pixels.boundedTo(QSize{4096, 4096}), Qt::KeepAspectRatio);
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
    if (_is_selection_shown()) _paint_marks(painter);
}

void CtImage::hideEvent(QHideEvent* pEvent)
{
    _scaled = QPixmap{}; // it is made again when the page scrolls back to it
    CtAnchoredWidget::hideEvent(pEvent);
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
    const QSize stored = stored_display_size_of(desc);
    _displaySize = stored.isEmpty() ? _origSize : stored;
    _link_changed();
}

/*static*/void CtImagePng::check_memory_for(const size_t dataSize)
{
    constexpr size_t NUM_COPIES{20};
    QByteArray room;
    room.reserve(static_cast<qsizetype>(NUM_COPIES * dataSize));
}

/*static*/CtWidgetDesc CtImagePng::make_desc(const CtPixbufPtr& pixbuf, const CtString& link/*= ""*/, const std::string& justification/*= left*/)
{
    CtWidgetDesc desc = new_desc(CtAnchWidgType::ImagePng, justification);
    desc.setProperty("link", link);
    if (not pixbuf) {
        desc.contentData = "";
        return desc;
    }
    const std::string png = pixbuf->to_png();
    if (png.empty()) throw std::bad_alloc{};
    desc.contentData = CtBase64::encode(png);
    check_memory_for(desc.contentData.size());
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
    try { return CtPixbuf::create_from_data(CtBase64::decode(desc.getContent())); }
    catch (const std::bad_alloc&) { return CtPixbufPtr{}; }
}

/*static*/QSize CtImagePng::stored_display_size_of(const CtWidgetDesc& desc)
{
    const QSize size{CtStrUtil::stoi_or_default(desc.getProperty("display_width"), 0), CtStrUtil::stoi_or_default(desc.getProperty("display_height"), 0)};
    return size.width() > CtWidgetDesc::MAX_SIZE or size.height() > CtWidgetDesc::MAX_SIZE ? QSize{} : size;
}

/*static*/QSize CtImagePng::display_size_of(const CtWidgetDesc& desc)
{
    const QSize size = stored_display_size_of(desc);
    return size.isEmpty() ? size_of(desc) : size;
}

/*static*/CtPixbufPtr CtImagePng::export_pixbuf_of(const CtWidgetDesc& desc)
{
    const CtPixbufPtr pixbuf = pixbuf_of(desc);
    if (not pixbuf) return pixbuf;
    const QSize size{pixbuf->get_width(), pixbuf->get_height()};
    const QSize limited = size.boundedTo(2 * display_size_of(desc));
    return limited == size ? pixbuf : pixbuf->scale_simple(limited.width(), limited.height());
}

/*static*/std::string CtImagePng::export_png_of(const CtWidgetDesc& desc, QSize& size)
{
    size = size_of(desc);
    if (size == size.boundedTo(2 * display_size_of(desc))) {
        // The file as it is in the document: making it again takes much longer. A whole one ends with an IEND block
        std::string content = CtBase64::decode(desc.getContent());
        if (content.size() > 24u and 0 == content.compare(1, 3, "PNG") and 0 == content.compare(content.size() - 8u, 4, "IEND")) return content;
    }
    const CtPixbufPtr pixbuf = export_pixbuf_of(desc);
    if (not pixbuf) return {};
    size = QSize{pixbuf->get_width(), pixbuf->get_height()};
    return pixbuf->to_png();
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
    const QRect target = get_picture_rect();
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

bool CtImagePng::_is_selection_shown() const { return not CtImageCrop::of(this); }

void CtImagePng::_marks_changed()
{
    CtImage::_marks_changed();
    // something else on the page is used now
    if (CtImageCrop* const pCrop = get_selected() ? nullptr : CtImageCrop::of(this)) pCrop->cancel();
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
    const QRect target = get_picture_rect();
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
    if (is_of_heading()) return;
    setCursor(Qt::PointingHandCursor);
    setToolTip(get_anchor_name());
}

/*static*/CtWidgetDesc CtImageAnchor::make_desc(const CtString& anchorName, const std::string& justification/*= left*/)
{
    CtWidgetDesc desc = new_desc(CtAnchWidgType::ImageAnchor, justification);
    desc.setProperty("anchor", anchorName);
    return desc;
}

bool CtImageAnchor::is_of_heading() const
{
    return 0 != CtStrUtil::is_header_anchor_name(get_anchor_name());
}

CtPixbufPtr CtImageAnchor::get_orig_pixbuf() const
{
    return CtIcons::pixbuf("ct_anchor", CtConfig::anchorSize);
}

QSize CtImageAnchor::get_display_size() const
{
    return is_of_heading() ? QSize{1, 1} : QSize{CtConfig::anchorSize, CtConfig::anchorSize};
}

void CtImageAnchor::paintEvent(QPaintEvent*)
{
    if (is_of_heading()) return;
    QPainter painter{this};
    CtIcons::icon("ct_anchor").paint(&painter, get_picture_rect());
    _paint_marks(painter);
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
    desc.contentData = latexText.raw();
    return desc;
}

void CtImageLatex::set_latex_text(const CtString& latexText)
{
    if (latexText != get_latex_text()) _desc.contentData = latexText.raw();
    _rPixbuf = get_latex_image(_pContext->get_ct_config(), latexText);
    setToolTip(QString{latexText}.toHtmlEscaped().replace('\n', "<br>"));
    _picture_changed();
}

// Black on white: on a dark page it is light on dark
QImage CtImageLatex::_shown_image(const QImage& image) const
{
    const CtConfig& config = *_pContext->get_ct_config();
    if (not config.is_dark()) return image;
    const CtColor text{config.get_colour(CtThemeColour::PageText)};
    const CtColor background{config.get_colour(CtThemeColour::PageBackground)};
    QImage shown = image.convertToFormat(QImage::Format_ARGB32);
    QRgb last{0}, lastShown{0}; // the most of them are the same as the one before
    for (int y = 0; y < shown.height(); ++y) {
        auto pLine = reinterpret_cast<QRgb*>(shown.scanLine(y));
        for (int x = 0; x < shown.width(); ++x) {
            if (pLine[x] != last or (0 == x and 0 == y)) {
                last = pLine[x];
                const CtColor turned = CtTheme::turned(CtColor{qRed(last) / 255.0, qGreen(last) / 255.0, qBlue(last) / 255.0}, text, background);
                lastShown = qRgba(qRound(turned.get_red() * 255), qRound(turned.get_green() * 255), qRound(turned.get_blue() * 255), qAlpha(last));
            }
            pLine[x] = lastShown;
        }
    }
    return shown;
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
        // The other errors have a part of the formula
        const std::string error = fs::is_regular_file(base + "log") ? getErrorFromLog(fs::file_get_contents(base + "log")) : "";
        const size_t end = error.find("' not found");
        ctlog::error("!! LaTeX: {}", std::string::npos == end ? "error in a formula" : error.substr(0, end + 11));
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
    desc.contentData = CtBase64::encode(rawBlob);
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

std::string CtImageEmbFile::get_raw_blob() const
{
    return CtBase64::decode(_desc.getContent());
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
