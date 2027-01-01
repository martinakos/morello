/*
 * ct_clipboard.cc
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

#include "ct_clipboard.h"
#include "ct_actions.h"
#include "ct_base.h"
#include "ct_buffer_converter.h"
#include "ct_command_bridge.h"
#include "ct_dialogs.h"
#include "ct_export2html.h"
#include "ct_export2txt.h"
#include "ct_image.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_parser.h"
#include "ct_screen_scale.h"
#include "ct_storage_control.h"
#include "ct_storage_xml.h"
#include "ct_text_iter_util.h"
#include "ct_status_bar.h"
#include "ct_text_view.h"
#include "ct_xml_helper.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QUrl>
#include <cmath>
#include <new>

namespace {

// Other programs understand a list better as lines with a character in front
std::string html_flatten_lists(const std::string& html)
{
    std::string out;
    out.reserve(html.size());
    int depth = 0;
    size_t i = 0;
    while (i < html.size()) {
        if (html.compare(i, 3, "<ul") == 0 || html.compare(i, 3, "<ol") == 0) {
            auto end = html.find('>', i);
            if (end != std::string::npos) {
                if (!out.empty() && out.size() >= 5 && out.compare(out.size() - 5, 5, "<br/>") != 0) {
                    out += "<br/>";
                }
                depth++;
                i = end + 1;
                continue;
            }
        }
        if (html.compare(i, 5, "</ul>") == 0 || html.compare(i, 5, "</ol>") == 0) {
            if (depth > 0) depth--;
            i += 5;
            continue;
        }
        if (depth > 0 && html.compare(i, 4, "<li>") == 0) {
            for (int d = 0; d < depth; d++) {
                out += "\xc2\xa0\xc2\xa0\xc2\xa0";
            }
            out += "\xe2\x80\xa2 ";
            i += 4;
            continue;
        }
        if (depth > 0 && html.compare(i, 5, "</li>") == 0) {
            i += 5;
            size_t next = i;
            while (next < html.size() && (html[next] == ' ' || html[next] == '\n')) next++;
            bool lastItem = (next >= html.size() ||
                             html.compare(next, 5, "</ul>") == 0 ||
                             html.compare(next, 5, "</ol>") == 0);
            if (!lastItem) {
                out += "<br/>";
            }
            continue;
        }
        out += html[i];
        i++;
    }

    // Convert leading spaces after <br/> to non-breaking spaces
    // so HTML renderers preserve the indentation
    std::string result;
    result.reserve(out.size());
    size_t j = 0;
    while (j < out.size()) {
        if (out.compare(j, 5, "<br/>") == 0) {
            result += "<br/>";
            j += 5;
            while (j < out.size() && out[j] == ' ') {
                result += "\xc2\xa0";
                j++;
            }
        }
        else {
            result += out[j];
            j++;
        }
    }
    return result;
}

CtString html_for_clipboard(const CtString& html)
{
    CtString ret{html_flatten_lists(html)};
    ret = str::replace(ret, "<th style=\"", "<th style=\"font-weight:normal;font-family:sans-serif;");
    return str::replace(ret, "<td style=\"", "<td style=\"font-family:sans-serif;");
}

QByteArray to_bytes(const std::string& text)
{
    return QByteArray{text.data(), static_cast<qsizetype>(text.size())};
}

CtString from_bytes(const QByteArray& bytes)
{
    std::string text = bytes.toStdString();
    CtStrUtil::convert_if_not_utf8(text, false/*sanitise*/);
    return CtString{text};
}

const char* const ORIENTATION{"clip_orientation"};

CtString table_to_xml(const CtWidgetDesc& table, const char* orientation)
{
    CtXmlDocument doc;
    CtXmlElement* pRoot = doc.create_root_node("root");
    CtXmlHelper::object_to_xml(pRoot, table, CtFileOffset{0});
    if (orientation) {
        if (auto pTable = static_cast<CtXmlElement*>(pRoot->get_first_child("table"))) pTable->set_attribute(ORIENTATION, orientation);
    }
    return doc.write_to_string();
}

std::optional<CtWidgetDesc> table_from_xml(const CtString& xml, std::string& orientation)
{
    CtXmlParser parser;
    if (not CtXmlHelper::safe_parse_memory(parser, xml)) return std::nullopt;
    auto pTable = static_cast<CtXmlElement*>(parser.get_document()->get_root_node()->get_first_child("table"));
    if (not pTable) return std::nullopt;
    orientation = pTable->get_attribute_value(ORIENTATION);
    CtXmlDocument doc;
    static_cast<CtXmlElement*>(doc.create_root_node("node")->import_node(pTable))->set_attribute("char_offset", "0");
    const CtNodeContent content = CtStorageXmlHelper::content_from_xml(doc.get_root_node());
    for (const CtContentElement& element : content.getElements()) {
        if (element.isWidget() and CtAnchWidgType::TableRich == element.widget.type) return element.widget;
    }
    return std::nullopt;
}

} // namespace

// ---- Copy

QMimeData* CtClipboard::selection_to_mime(const CtTextBufferPtr& pBuffer, const CtTextIter& start, const CtTextIter& end, const bool plain_text/*= false*/)
{
    auto pMime = new QMimeData;
    CtExport2Txt export2txt{_pCtMainWin};
    const CtNodeContent content = buildContentFromBuffer(pBuffer, start.get_offset(), end.get_offset());
    const auto& elements = content.getElements();
    const CtWidgetDesc* pAlone = 1u == elements.size() and elements.front().isWidget() ? &elements.front().widget : nullptr;
    if (plain_text) {
        pMime->setText(export2txt.selection_export_to_txt(pBuffer, start.get_offset(), end.get_offset(), true/*check_link_target*/));
        return pMime;
    }
    if (pAlone and CtAnchWidgType::TableRich == pAlone->type) {
        pMime->setData(CtConst::TARGET_CTD_TABLE, to_bytes(table_to_xml(*pAlone, nullptr)));
        pMime->setHtml(html_for_clipboard(CtExport2Html{_pCtMainWin}.table_export_to_html(*pAlone)));
        pMime->setText(CtExport2Txt::get_table_plain(*pAlone));
        return pMime;
    }
    pMime->setData(CtConst::TARGET_CTD_RICH_TEXT, to_bytes(CtStorageXmlHelper::clip_to_xml(content)));
    if (pAlone and CtAnchWidgType::ImagePng == pAlone->type) {
        // Only the picture, as for a screenshot: a web page would take the HTML before it
        if (const CtPixbufPtr pixbuf = CtImagePng::export_pixbuf_of(*pAlone)) pMime->setImageData(pixbuf->image());
        return pMime;
    }
    if (pAlone and CtAnchWidgType::ImageLatex == pAlone->type) {
        if (const CtPixbufPtr pixbuf = CtImageLatex::get_latex_image(_pCtMainWin->get_ct_config(), pAlone->getContent())) pMime->setImageData(pixbuf->image());
    }
    pMime->setText(export2txt.selection_export_to_txt(pBuffer, start.get_offset(), end.get_offset(), true/*check_link_target*/));
    pMime->setHtml(html_for_clipboard(CtExport2Html{_pCtMainWin}.selection_export_to_html(pBuffer, start, end)));
    return pMime;
}

void CtClipboard::copy(CtTextView& view, const bool plain_text/*= false*/)
{
    const CtTextBufferPtr pBuffer = view.get_buffer();
    CtTextIter start, end;
    if (not pBuffer or not pBuffer->get_selection_bounds(start, end)) return;
    QGuiApplication::clipboard()->setMimeData(selection_to_mime(pBuffer, start, end, plain_text));
}

void CtClipboard::cut(CtTextView& view, const bool plain_text/*= false*/)
{
    const CtTextBufferPtr pBuffer = view.get_buffer();
    if (not pBuffer or not pBuffer->get_has_selection()) return;
    copy(view, plain_text);
    if (not _pCtMainWin->page_can_change()) return;
    _pCtMainWin->text_change(view, CtMainWin::TextChange::Cut, "Cut", [&pBuffer]() { (void)pBuffer->erase_selection(); });
    view.setFocus();
}

void CtClipboard::table_part_to_clipboard(const CtWidgetDesc& part, const bool is_column)
{
    auto pMime = new QMimeData;
    pMime->setData(CtConst::TARGET_CTD_TABLE, to_bytes(table_to_xml(part, is_column ? "col" : "row")));
    pMime->setHtml(html_for_clipboard(CtExport2Html{_pCtMainWin}.table_export_to_html(part)));
    pMime->setText(CtExport2Txt::get_table_plain(part));
    QGuiApplication::clipboard()->setMimeData(pMime);
}

std::optional<CtWidgetDesc> CtClipboard::table_part_from_clipboard(const bool is_column)
{
    const QMimeData* pMime = QGuiApplication::clipboard()->mimeData();
    if (not pMime or not pMime->hasFormat(CtConst::TARGET_CTD_TABLE)) return std::nullopt;
    std::string orientation;
    const std::optional<CtWidgetDesc> part = table_from_xml(from_bytes(pMime->data(CtConst::TARGET_CTD_TABLE)), orientation);
    if (not orientation.empty() and ("col" == orientation) != is_column) return std::nullopt;
    return part;
}

void CtClipboard::node_link_to_clipboard(const CtTreeIter& node)
{
    CtNodeContent content;
    content.append(node.get_node_name(), {{CtConst::TAG_LINK, "node " + std::to_string(node.get_node_id())}});
    auto pMime = new QMimeData;
    pMime->setData(CtConst::TARGET_CTD_RICH_TEXT, to_bytes(CtStorageXmlHelper::clip_to_xml(content)));
    pMime->setText(CtString{_pCtMainWin->get_ct_storage()->get_file_path().string()} + " - " +
        CtString{CtMiscUtil::get_node_hierarchical_name(node, " / ", false/*for_filename*/)});
    QGuiApplication::clipboard()->setMimeData(pMime);
}

void CtClipboard::anchor_link_to_clipboard(const CtTreeIter& node, const CtString& anchor_name)
{
    CtNodeContent content;
    content.append(anchor_name, {{CtConst::TAG_LINK, "node " + std::to_string(node.get_node_id()) + " " + anchor_name.raw()}});
    auto pMime = new QMimeData;
    pMime->setData(CtConst::TARGET_CTD_RICH_TEXT, to_bytes(CtStorageXmlHelper::clip_to_xml(content)));
    pMime->setText(CtString{_pCtMainWin->get_ct_storage()->get_file_path().string()} + " - " +
        CtString{CtMiscUtil::get_node_hierarchical_name(node, " / ", false/*for_filename*/)} + " - " + anchor_name);
    QGuiApplication::clipboard()->setMimeData(pMime);
}

// ---- Paste

void CtClipboard::paste(CtTextView& view, const bool plain_text/*= false*/)
{
    paste_mime(view, QGuiApplication::clipboard()->mimeData(), plain_text);
}

bool CtClipboard::paste_mime(CtTextView& view, const QMimeData* pMime, const bool plain_text/*= false*/)
{
    const CtTextBufferPtr pBuffer = view.get_buffer();
    if (not pBuffer or not pMime or not _pCtMainWin->page_can_change()) return false;
    std::optional<CtNodeContent> pasted;
    try { pasted = _content_from_mime(pMime, view, plain_text); }
    catch (const std::bad_alloc&) {
        // Afterwards, as below
        QMetaObject::invokeMethod(_pCtMainWin, [pCtMainWin = _pCtMainWin]() {
            CtDialogs::error_dialog(_("There is not enough memory for this image"), *pCtMainWin);
        }, Qt::QueuedConnection);
        return false;
    }
    if (not pasted) {
        ctlog::debug("nothing to paste, formats: {}", CtString{pMime->formats().join(", ")});
        return false;
    }
    // The objects take the alignment of the cell. In a page they start on the left, and there are no tables in cells
    CtNodeContent content;
    bool plain{true};
    CtAnchWidgType leftOut{CtAnchWidgType::None};
    for (const CtContentElement& element : pasted->getElements()) {
        if (element.isTextSpan()) {
            if (not element.textSpan.attributes.empty()) plain = false;
            content.append(element.textSpan.text, element.textSpan.attributes);
            continue;
        }
        plain = false;
        CtWidgetDesc desc = element.widget;
        if (view.is_table_cell()) {
            if (CtAnchWidgType::TableRich == desc.type or CtAnchWidgType::HorizLine == desc.type) {
                if (CtAnchWidgType::TableRich != leftOut) leftOut = desc.type;
                continue;
            }
            desc.properties.erase(CtConst::TAG_JUSTIFICATION);
        }
        else {
            desc.setProperty(CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_LEFT);
        }
        content.append(desc);
    }
    const bool isAll = CtAnchWidgType::None == leftOut;
    if (not isAll) {
        // Afterwards: a drop is in the middle of a step, and another program may wait for its end
        const bool isTable = CtAnchWidgType::TableRich == leftOut;
        QMetaObject::invokeMethod(_pCtMainWin, [pCtMainWin = _pCtMainWin, isTable]() {
            CtDialogs::info_dialog(isTable ? _("Inserting a Table inside a Rich Table Cell is not supported.")
                                           : _("Inserting a Horizontal Line inside a Table Cell is not supported."), *pCtMainWin);
        }, Qt::QueuedConnection);
    }
    if (0u == content.length()) return false;
    _pCtMainWin->text_change(view, plain ? CtMainWin::TextChange::PastePlain : CtMainWin::TextChange::Paste, "Paste clipboard", [&]() {
        (void)pBuffer->erase_selection();
        const int end = insertContent(pBuffer, pBuffer->get_insert()->get_iter().get_offset(), content);
        pBuffer->place_cursor(pBuffer->get_iter_at_offset(end));
    });
    view.scroll_to(pBuffer->get_insert()->get_iter());
    return isAll;
}

std::optional<CtNodeContent> CtClipboard::_content_from_mime(const QMimeData* pMime, const CtTextView& view, const bool plain_text)
{
    const auto f_text = [&](const bool with_links) -> std::optional<CtNodeContent> {
        const CtString text = str::sanitize_bad_symbols(str::replace(CtString{pMime->text()}, "\r\n", "\n"));
        if (text.empty()) return std::nullopt;
        return _content_from_text(text, with_links);
    };
    if (plain_text and pMime->hasText()) return f_text(false/*with_links*/);

    if (pMime->hasFormat(CtConst::TARGET_CTD_RICH_TEXT)) {
        try {
            return CtStorageXmlHelper::clip_from_xml(from_bytes(pMime->data(CtConst::TARGET_CTD_RICH_TEXT)));
        }
        catch (const std::exception& ex) {
            ctlog::warn("{}: {}", __FUNCTION__, ex.what());
        }
    }
    if (pMime->hasFormat(CtConst::TARGET_CTD_TABLE)) {
        std::string orientation;
        if (const std::optional<CtWidgetDesc> table = table_from_xml(from_bytes(pMime->data(CtConst::TARGET_CTD_TABLE)), orientation)) {
            CtNodeContent content;
            content.append(*table);
            return content;
        }
    }
    const QImage image = pMime->hasImage() ? qvariant_cast<QImage>(pMime->imageData()) : QImage{};
    const CtPixbufPtr pixbuf = image.isNull() ? CtPixbufPtr{} : CtPixbuf::create(image);
    if (pMime->hasHtml()) {
        const CtString html = str::sanitize_bad_symbols(CtString{pMime->html()});
        if (not html.empty()) {
            try {
                CtHtml2Xml parser{_pCtMainWin->get_ct_config(), ""/*image_referrer*/, true/*use_image_origin_as_referrer*/};
                parser.set_status_func([this](const std::string& text) { _pCtMainWin->get_status_bar().update_status(CtString{text}); });
                if (pixbuf) parser.set_fallback_pixbuf(pixbuf);
                parser.feed(html);
                CtNodeContent content = CtStorageXmlHelper::clip_from_xml(parser.to_string());
                if (content.length() > 0u) return content;
            }
            catch (const std::exception& ex) {
                ctlog::warn("{}: {}", __FUNCTION__, ex.what());
            }
            if (std::optional<CtNodeContent> content = f_text(false/*with_links*/)) return content;
        }
    }
    if (pMime->hasUrls()) {
        std::vector<CtString> uris;
        for (const QUrl& url : pMime->urls()) uris.push_back(CtString{url.isLocalFile() ? url.toLocalFile() : url.toString()});
        if (not uris.empty()) return _content_from_uris(uris);
    }
    if (pixbuf) {
        // As big on the screen as it was, whatever the scale of the screen and the zoom of the text
        const double scale = CtScreenScale::of_captures(view) * _pCtMainWin->get_rt_zoom_scale_factor();
        CtWidgetDesc desc = CtImagePng::make_desc(pixbuf);
        if (std::abs(scale - 1.) > 0.001) {
            desc.setProperty("display_width", std::to_string(std::max(1, qRound(pixbuf->get_width() / scale))));
            desc.setProperty("display_height", std::to_string(std::max(1, qRound(pixbuf->get_height() / scale))));
        }
        CtNodeContent content;
        content.append(desc);
        return content;
    }
    return pMime->hasText() ? f_text(true/*with_links*/) : std::nullopt;
}

CtNodeContent CtClipboard::_content_from_text(const CtString& text, const bool with_links)
{
    CtNodeContent content;
    content.append(text);
    if (not with_links) return content;
    const auto web_links = CtStrUtil::get_web_links_offsets(text);
    for (const auto& [start, end] : web_links) {
        CtString url = text.substr(start, end - start);
        if (not str::startswith_url(url.c_str())) url = "http://" + url;
        (void)content.applyFormat(static_cast<int>(start), static_cast<int>(end - start), CtConst::TAG_LINK, "webs " + url.raw());
    }
    if (web_links.empty() and text.find(CtConst::CHAR_NEWLINE) == CtString::npos) {
        std::string link;
        if (fs::is_directory(text.raw())) link = "fold " + CtBase64::encode(text);
        else if (fs::is_regular_file(text.raw())) link = "file " + CtBase64::encode(text);
        if (not link.empty()) (void)content.applyFormat(0, static_cast<int>(text.size()), CtConst::TAG_LINK, link);
    }
    return content;
}

CtNodeContent CtClipboard::_content_from_uris(const std::vector<CtString>& uris)
{
    CtNodeContent content;
    bool needs_newline{false};
    const auto f_newline = [&]() {
        if (needs_newline) content.append(CtConst::CHAR_NEWLINE);
        needs_newline = true;
    };
    for (const CtString& uri : uris) {
        if (uri.empty()) continue;
        if (str::startswith_any(uri, CtConst::WEB_LINK_STARTERS)) {
            f_newline();
            content.append(uri, {{CtConst::TAG_LINK, "webs " + uri.raw()}});
            continue;
        }
        const std::string file_path = uri;
        if (fs::is_file_image(file_path)) {
            if (const CtPixbufPtr pixbuf = CtPixbuf::create_from_file(file_path)) {
                content.append(CtImagePng::make_desc(pixbuf));
                content.append(str::repeat(CtConst::CHAR_SPACE, 3));
                needs_newline = true;
                continue;
            }
        }
        if (fs::is_directory(file_path)) {
            f_newline();
            content.append(uri, {{CtConst::TAG_LINK, "fold " + CtBase64::encode(file_path)}});
        }
        else if (fs::is_regular_file(file_path)) {
            if (const std::optional<CtWidgetDesc> desc = _pCtMainWin->get_ct_actions()->embfile_desc_from_path(file_path)) {
                f_newline();
                content.append(*desc);
            }
        }
        else {
            ctlog::debug("not dir or file");
        }
    }
    return content;
}
