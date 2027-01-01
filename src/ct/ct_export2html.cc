/*
 * ct_export2html.cc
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

#include "ct_export2html.h"
#include "ct_cairo.h"
#include "ct_drawing.h"
#include "ct_base.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_image.h"
#include "ct_list.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_storage_control.h"
#include "ct_table_ops.h"
#include "ct_text_iter_util.h"
#include <QSaveFile>

namespace {

const char* const HTML_HEADER = R"HTML(<!doctype html>
<html>
<head>
  <meta http-equiv="content-type" content="text/html; charset=utf-8">
  <title>%s</title>
  <meta name="generator" content="Morello">
  <link rel="stylesheet" href="res/styles5.css" type="text/css" />
%s</head>
<body>
)HTML"; // after <body> should not be any whitespaces
const char* const HTML_FOOTER = R"HTML(
</body>
</html>
)HTML";
const char* const HTML_HEADER_CLIPBOARD = R"HTML(<!doctype html>
<html>
<head>
  <meta http-equiv="content-type" content="text/html; charset=utf-8">
</head>
<body><div style="font-family:sans-serif">
)HTML";
const char* const HTML_FOOTER_CLIPBOARD = R"HTML(
</div></body>
</html>
)HTML";

// A file of the exports. A copy in the folder of the configuration, that the user can change, comes first
void copy_shared_file(const char* name, const fs::path& to_dir)
{
    const fs::path config_filepath = fs::get_cherrytree_configdir() / name;
    if (not fs::is_regular_file(config_filepath)) {
        (void)fs::mkdir_with_parents(fs::get_cherrytree_configdir().string());
        (void)fs::copy_file(fs::get_cherrytree_datadir() / "data" / name, config_filepath);
    }
    if (not fs::copy_file(config_filepath, to_dir / name)) {
        throw std::runtime_error(str::format(_("Write to %s Failed"), (to_dir / name).string()));
    }
}

} // namespace

CtExport2Html::CtExport2Html(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
 , _pCtConfig{pCtMainWin->get_ct_config()}
{
}

fs::path CtExport2Html::prepare_html_folder(const fs::path& dir_place, const fs::path& new_folder, const bool export_overwrite)
{
    _export_dir = dir_place / fs::prepare_export_folder(dir_place, new_folder, export_overwrite);
    _images_dir = _export_dir / "images";
    _embed_dir = _export_dir / "EmbeddedFiles";
    _res_dir = _export_dir / "res";
    for (const fs::path& dir : {_export_dir, _images_dir, _embed_dir, _res_dir}) {
        if (not fs::mkdir_with_parents(dir.string())) throw std::runtime_error(str::format(_("Write to %s Failed"), dir.string()));
    }
    copy_shared_file("styles5.css", _res_dir);
    copy_shared_file("script3.js", _res_dir);
    return _export_dir;
}

void CtExport2Html::show_progress(const size_t numNodes)
{
    _numNodes = numNodes;
    if (not _pCtMainWin->no_gui()) _busy.emplace(_pCtMainWin, CtBusyWindow::s_exportAfter, false/*withKeyboard*/);
}

void CtExport2Html::_step()
{
    if (not _busy) return;
    const CtString text = _("Export To HTML") + CtString{": "} + std::to_string(_numDone) + " / " + std::to_string(_numNodes);
    if (not _busy->step(_numDone, _numNodes, text)) throw CtExportStopped{};
}

void CtExport2Html::_write_file(const fs::path& filepath, const CtString& html_text) const
{
    if (not fs::file_set_contents(filepath.string(), html_text)) {
        throw std::runtime_error(str::format(_("Write to %s Failed"), filepath.string()));
    }
}

CtString CtExport2Html::_get_page_html(const CtTreeIter& tree_iter, const int sel_start, const int sel_end, const bool single_file)
{
    _step();
    const CtTextBufferPtr pTextBuffer = tree_iter.get_node_text_buffer();
    if (not pTextBuffer) throw std::runtime_error(str::format(_("Failed to retrieve the content of the node '%s'"), tree_iter.get_node_name()));
    const int start = std::max(0, sel_start);
    const int end = sel_end < 0 ? pTextBuffer->get_char_count() : sel_end;
    Page page{&tree_iter, single_file};
    const std::vector<CtString> node_lines = str::split(_get_text_html(pTextBuffer, start, end, page), "\n");
    std::vector<bool> rtl_for_lines = CtStrUtil::get_rtl_for_lines(pTextBuffer->get_text(pTextBuffer->get_iter_at_offset(start), pTextBuffer->get_iter_at_offset(end)));
    rtl_for_lines.resize(std::max(rtl_for_lines.size(), node_lines.size()), false);
    CtString html_text;
    for (size_t i = 0; i < node_lines.size(); ++i) {
        if (i + 1u < node_lines.size() or not node_lines[i].empty()) html_text += _wrap_html_line(node_lines[i], rtl_for_lines[i]);
    }
    // The canvases float over the page, they are not a part of the selected text
    if (sel_end < 0) html_text += _get_canvases_html(tree_iter, page);
    ++_numDone;
    return html_text;
}

void CtExport2Html::node_export_to_html(const CtTreeIter& tree_iter,
                                        const CtExportOptions& options,
                                        const CtString& index,
                                        const int sel_start,
                                        const int sel_end)
{
    CtString html_text = str::format(HTML_HEADER, str::xml_escape(tree_iter.get_node_name()), _get_doc_css());
    html_text += "<div class='page'>";
    if (options.include_node_name) html_text += "<h1 class='title'>" + str::xml_escape(tree_iter.get_node_name()) + "</h1><br/>";
    html_text += _get_page_html(tree_iter, sel_start, sel_end, false/*single_file*/);
    if (not index.empty() and not options.index_in_page) {
        html_text += "<p align=\"center\"><img src=\"images/home.svg\" height=\"22\" width=\"22\">" +
            CtConst::CHAR_SPACE + CtConst::CHAR_SPACE + "<a href=\"index.html\">" + _("Index") + "</a></p>";
    }
    html_text += "</div>"; // div class='page'
    html_text += HTML_FOOTER;
    _write_file(_export_dir / _get_html_filename(tree_iter).raw(), html_text);
}

void CtExport2Html::nodes_all_export_to_multiple_html(const bool all_tree, const CtExportOptions& options)
{
    (void)fs::file_set_contents((_images_dir / "home.svg").string(), CtIcons::export_svg("ct_home"));

    CtString tree_links_text = // dont' use R"HTML, it gives unnecessary " "
          "<div class='tree'>\n"
          "<p>\n"
          "<strong>Index</strong></br>\n"
          "<button onclick='expandAllSubtrees()'>Expand All</button> <button onclick='collapseAllSubtrees()'>Collapse All</button>\n"
          "</p>\n"
          "<ul class='outermost'>\n";
    const CtTreeIter first_iter = all_tree ? _pCtMainWin->get_tree_store().get_ct_iter_first() : _pCtMainWin->curr_tree_iter();
    for (CtTreeIter tree_iter = first_iter; tree_iter; ++tree_iter) {
        _tree_links_text_iter(tree_iter, tree_links_text, options.index_in_page);
        if (not all_tree) break;
    }
    tree_links_text += "</ul>\n";
    tree_links_text += "</div>\n";

    // create index html page
    CtString html_text = str::format(HTML_HEADER, str::xml_escape(_pCtMainWin->get_ct_storage()->get_file_name().string()), _get_doc_css());
    if (options.index_in_page) {
        html_text += "<div class='two-panels'>\n<div class='tree-panel'>\n";
        html_text += tree_links_text;
        html_text += "</div>\n";
        html_text += "<div class='page-panel'><iframe src='' id='page_frame'></iframe></div>";
        html_text += "</div>"; // two-panels
    }
    else {
        html_text += "<div class='page'>" + tree_links_text + "</div>";
    }
    html_text += "<script src='res/script3.js'></script>\n";
    html_text += HTML_FOOTER;
    _write_file(_export_dir / "index.html", html_text);

    const std::function<void(const CtTreeIter&)> f_node = [&](const CtTreeIter& tree_iter) {
        node_export_to_html(tree_iter, options, tree_links_text, -1, -1);
        for (CtTreeIter child = tree_iter.first_child(); child; ++child) f_node(child);
    };
    for (CtTreeIter tree_iter = first_iter; tree_iter; ++tree_iter) {
        f_node(tree_iter);
        if (not all_tree) break;
    }
}

void CtExport2Html::nodes_all_export_to_single_html(const bool all_tree, const CtExportOptions&)
{
    const std::string filepath = (_export_dir / "index.html").string();
    QSaveFile file{QString::fromStdString(filepath)};
    const auto f_write = [&](const CtString& text) {
        const std::string& raw = text;
        if (file.write(raw.data(), static_cast<qint64>(raw.size())) != static_cast<qint64>(raw.size())) {
            throw std::runtime_error(str::format(_("Write to %s Failed"), filepath));
        }
    };
    if (not file.open(QIODevice::WriteOnly)) throw std::runtime_error(str::format(_("Write to %s Failed"), filepath));
    f_write(str::format(HTML_HEADER, str::xml_escape(_pCtMainWin->get_ct_storage()->get_file_name().string()), _get_doc_css()));

    const std::function<void(const CtTreeIter&, const int)> f_node = [&](const CtTreeIter& tree_iter, const int node_level) {
        CtString html_text = "<div class='page'>";
        html_text += "<a name=\"" + _get_html_filename(tree_iter) + "\"></a>";
        html_text += "<h1 class='title level-" + std::to_string(node_level) + "'>" + str::xml_escape(tree_iter.get_node_name()) + "</h1><br/>";
        html_text += _get_page_html(tree_iter, -1, -1, true/*single_file*/);
        html_text += "</div>"; // div class='page'
        f_write(html_text);
        for (CtTreeIter child = tree_iter.first_child(); child; ++child) f_node(child, node_level + 1);
    };
    CtTreeIter tree_iter = all_tree ? _pCtMainWin->get_tree_store().get_ct_iter_first() : _pCtMainWin->curr_tree_iter();
    for (; tree_iter; ++tree_iter) {
        f_node(tree_iter, 1);
        if (not all_tree) break;
    }
    f_write(HTML_FOOTER);
    if (not file.flush() or not file.commit()) throw std::runtime_error(str::format(_("Write to %s Failed"), filepath));
}

CtString CtExport2Html::_get_node_icon_html(const CtTreeIter& tree_iter)
{
    const std::string icon_name = tree_iter.get_node_icon();
    if (icon_name.empty()) return {};
    const std::string filename = "icon_" + icon_name + ".png";
    // The icons are inside the program: each one is written once
    if (_exported_icon_names.insert(icon_name).second) {
        const CtPixbufPtr pixbuf = CtIcons::export_pixbuf(icon_name, _pCtMainWin->get_tree_store().get_tree_icon_size());
        if (not pixbuf or not pixbuf->save((_images_dir / filename).string())) {
            ctlog::warn("html export: node icon {} not exported", icon_name);
            return {};
        }
    }
    return "<img src='images/" + CtString{filename} + "' class='ct-node-icon' alt=''/> ";
}

void CtExport2Html::_tree_links_text_iter(const CtTreeIter& tree_iter, CtString& tree_links_text, const bool index_in_page)
{
    const CtString href = str::replace(_get_html_filename(tree_iter), "'", "\\'");
    const CtString node_name = _get_node_icon_html(tree_iter) + str::xml_escape(tree_iter.get_node_name());
    const CtString link = index_in_page ?
        "<a href='#' onclick=\"changeFrame('" + href + "')\">" + node_name + "</a>" :
        "<a href='" + href + "'>" + node_name + "</a>";
    CtTreeIter child = tree_iter.first_child();
    if (not child) {
        tree_links_text += "<li class='leaf'>" + link + "</li>\n";
        return;
    }
    tree_links_text += "<li><button onclick='toggleSubTree(this)'>-</button> " + link + "</li>";
    tree_links_text += "<ul class='subtree'>\n";
    for (; child; ++child) _tree_links_text_iter(child, tree_links_text, index_in_page);
    tree_links_text += "</ul>\n";
}

CtString CtExport2Html::selection_export_to_html(const CtTextBufferPtr& text_buffer, const CtTextIter& start_iter, const CtTextIter& end_iter)
{
    Page page;
    CtString html_text = _get_text_html(text_buffer, start_iter.get_offset(), end_iter.get_offset(), page);
    // <br/> for the ends of the lines: the lists would be broken by a <p> for each line
    while (not html_text.empty() and str::endswith(html_text, "\n")) html_text = html_text.substr(0, html_text.size() - 1);
    return HTML_HEADER_CLIPBOARD + str::replace(html_text, "\n", "<br/>") + HTML_FOOTER_CLIPBOARD;
}

CtString CtExport2Html::table_export_to_html(const CtWidgetDesc& table)
{
    Page page;
    return HTML_HEADER_CLIPBOARD + _get_table_html(table, page) + HTML_FOOTER_CLIPBOARD;
}

/*static*/std::string CtExport2Html::_heading_name(const int64_t node_id, const CtHeading& heading)
{
    return "node-" + std::to_string(node_id) + "-" + heading.export_name();
}

CtString CtExport2Html::_get_text_html(const CtTextBufferPtr& pBuffer, const int start, const int end, Page& page)
{
    CtString html_text;
    int from{start};
    // The links to the headings need a place to go to
    std::vector<CtHeading> headings;
    if (page.pNode and pBuffer == page.pNode->get_node_text_buffer()) headings = CtHeadings::of_page(pBuffer);
    auto itHeading = headings.begin();
    const auto f_headings_until = [&](const int offset) {
        for (; itHeading != headings.end() and itHeading->offset <= offset; ++itHeading) {
            if (itHeading->offset < start) continue;
            html_text += html_process_slot(_pCtConfig, _pCtMainWin, from, itHeading->offset, pBuffer, page.single_file);
            html_text += "<a name=\"" + _heading_name(page.pNode->get_node_id(), *itHeading) + "\"></a>";
            from = itHeading->offset;
        }
    };
    for (const CtWidgetDesc& desc : get_objects(pBuffer, start, end)) {
        _step();
        f_headings_until(desc.getCharOffset());
        html_text += html_process_slot(_pCtConfig, _pCtMainWin, from, desc.getCharOffset(), pBuffer, page.single_file);
        html_text += _get_object_html(desc, page);
        from = desc.getCharOffset() + 1;
    }
    f_headings_until(end - 1);
    return html_text + html_process_slot(_pCtConfig, _pCtMainWin, from, end, pBuffer, page.single_file);
}

CtString CtExport2Html::_get_object_html(const CtWidgetDesc& desc, Page& page)
{
    switch (desc.type) {
        case CtAnchWidgType::HorizLine:    return "<hr/>";
        case CtAnchWidgType::ImageAnchor:  return "<a name=\"" + str::xml_escape(desc.getAnchorName()) + "\"></a>";
        case CtAnchWidgType::ImageEmbFile: if (page.pNode) return _get_embfile_html(desc, *page.pNode); [[fallthrough]];
        case CtAnchWidgType::ImagePng:
        case CtAnchWidgType::ImageLatex:   return _get_image_html(desc, page);
        case CtAnchWidgType::TableRich:    return _get_table_html(desc, page);
        default:                           return {};
    }
}

CtString CtExport2Html::_get_embfile_html(const CtWidgetDesc& desc, const CtTreeIter& tree_iter)
{
    const std::string file_name = CtImageEmbFile::sanitize_filename(desc.getFileName()).string();
    const std::string node_id = std::to_string(tree_iter.get_node_id()) + "-";
    const std::string allowed_name = fs::allowed_filename(file_name);
    std::string name = node_id + allowed_name;
    // Another file with this name stays. Some file systems take "A" and "a" for the same
    for (int num = 2; not _embfile_names.insert(CtString{name}.lowercase().raw()).second; ++num) name = node_id + std::to_string(num) + "-" + allowed_name;
    if (not fs::file_set_contents((_embed_dir / name).string(), CtBase64::decode(desc.getContent()))) {
        throw std::runtime_error(str::format(_("Write to %s Failed"), (_embed_dir / name).string()));
    }
    const CtString justification = desc.getProperty(CtConst::TAG_JUSTIFICATION);
    const CtString style = CtConst::TAG_PROP_VAL_CENTER == justification ? "margin-left:auto;margin-right:auto" :
        (CtConst::TAG_PROP_VAL_RIGHT == justification ? "margin-left:auto" : "display:inline-table");
    CtString href{name};
    for (const auto& [character, encoded] : {std::pair{"%", "%25"}, std::pair{"#", "%23"}, std::pair{"?", "%3F"}}) href = str::replace(href, character, encoded);
    return "<table style=\"" + style + "\"><tr><td><a href=\"EmbeddedFiles/" + str::xml_escape(href) + "\">Linked file: " +
        str::xml_escape(file_name) + " </a></td></tr></table>";
}

CtString CtExport2Html::_get_image_html(const CtWidgetDesc& desc, Page& page)
{
    std::string png;
    CtString size;
    if (CtAnchWidgType::ImagePng != desc.type) {
        const CtPixbufPtr pixbuf = CtAnchWidgType::ImageLatex == desc.type ? CtImageLatex::get_latex_image(_pCtConfig, desc.getContent()) :
            CtPixbuf::create(CtIcons::file_icon(desc.getFileName()).pixmap(QSize{CtConfig::embfileIconSize, CtConfig::embfileIconSize}).toImage());
        if (pixbuf) png = pixbuf->to_png();
    }
    else {
        QSize ofPicture;
        png = CtImagePng::export_png_of(desc, ofPicture);
        const QSize shown = CtImagePng::display_size_of(desc);
        if (shown != ofPicture) {
            size = " width=\"" + std::to_string(shown.width()) + "\" height=\"" + std::to_string(shown.height()) + "\"";
        }
    }
    if (png.empty()) return {};
    CtString image_html;
    if (page.pNode) {
        ++page.images_count;
        const std::string image_name = std::to_string(page.pNode->get_node_id()) + "-" + std::to_string(page.images_count) + ".png";
        if (not fs::file_set_contents((_images_dir / image_name).string(), png)) {
            throw std::runtime_error(str::format(_("Write to %s Failed"), (_images_dir / image_name).string()));
        }
        const CtString src = "images/" + image_name;
        image_html = "<img src=\"" + src + "\" alt=\"" + src + "\"" + size + " />";
    }
    else {
        image_html = "<img src=\"data:image/png;base64," + CtBase64::encode(png) + "\"" + size + " />";
    }
    const CtString link = CtAnchWidgType::ImagePng == desc.type ? CtString{desc.getLink()} : CtString{};
    if (not link.empty()) {
        image_html = "<a href=\"" + str::xml_escape(_get_href_from_link_prop_val(_pCtMainWin, link, page.single_file)) + "\">" + image_html + "</a>";
    }
    return image_html;
}

// The canvases have no place in the text: their pictures go at the end of the page
CtString CtExport2Html::_get_canvases_html(const CtTreeIter& tree_iter, Page& page)
{
    CtString html;
    int num{0};
    for (const CtDrawingCanvas& canvas : tree_iter.get_drawing_canvases()) {
        ++num;
        if (canvas.width <= 0.0 or canvas.height <= 0.0) continue;
        QImage image{qCeil(canvas.width), qCeil(canvas.height), QImage::Format_ARGB32_Premultiplied};
        if (image.isNull()) continue;
        image.fill(Qt::transparent);
        {
            CtCairo cairo{image};
            CtDrawingOverlay::render_for_export(cairo, canvas, 0.0, 0.0, 1.0);
        }
        CtString src;
        if (page.pNode) {
            const std::string image_name = std::to_string(tree_iter.get_node_id()) + "-canvas-" + std::to_string(num) + ".png";
            if (not image.save(CtString{(_images_dir / image_name).string()}, "PNG")) {
                throw std::runtime_error(str::format(_("Write to %s Failed"), (_images_dir / image_name).string()));
            }
            src = "images/" + image_name;
        }
        else {
            src = "data:image/png;base64," + CtBase64::encode(CtPixbuf::create(image)->to_png());
        }
        const CtString name = canvas.name.empty() ? CtString{"drawing"} : CtString{str::xml_escape(canvas.name)};
        html += "<div><img src=\"" + src + "\" alt=\"" + name + "\" /></div>\n";
    }
    return html;
}

// A line with an object that is a block, such as a table, does not go in a <p>: the browser
// closes the paragraph at the start of the block. The alignment comes as a comment, because
// it does nothing on a <span>
/*static*/CtString CtExport2Html::_wrap_html_line(CtString line, const bool is_rtl)
{
    CtString style;
    for (const char* align : {"center", "right", "justify"}) {
        const CtString marker = CtString{"<!--ct-align-"} + align + "-->";
        if (line.find(marker) == CtString::npos) continue;
        if (style.empty()) style = CtString{" style=\"text-align: "} + align + ";\"";
        line = str::replace(line, marker, "");
    }
    bool has_block{false};
    for (const char* block : {"<table", "<div", "<hr", "<ul", "<ol", "<pre"}) {
        if (line.find(block) != CtString::npos) has_block = true;
    }
    const CtString tag = has_block ? "div" : "p";
    return "<" + tag + (is_rtl ? " dir=\"rtl\"" : "") + style + ">" + line + "</" + tag + ">";
}

// The exported pages have the fonts and the colours of the program. The sizes are the ones
// without zoom, and the selectors win over an older copy of the stylesheet
CtString CtExport2Html::_get_doc_css() const
{
    const auto f_size = [](const CtString& fontStr, const int resetSize) {
        return resetSize > 0 ? resetSize : CtFontUtil::get_font_size(fontStr);
    };
    const auto f_hex = [](const CtColor& color) { return CtRgbUtil::rgb_to_string_24(color); };
    const CtConfig* cfg = _pCtConfig;
    const bool msDedicated = cfg->msDedicatedFont and not cfg->monospaceFont.empty();
    const int rtSize = f_size(cfg->rtFont, cfg->rtResetFontSize);
    const CtString msFamily = msDedicated ? CtFontUtil::get_font_family(cfg->monospaceFont) : CtString{CtTextTagTable::monospace_family()};
    const int msSize = msDedicated ? f_size(cfg->monospaceFont, cfg->msResetFontSize) : rtSize;
    const std::string pageBg = f_hex(cfg->get_document_bg_color());
    const std::string pageFg = f_hex(cfg->get_document_fg_color());

    // a page in the browser is always a light one
    const auto f_colour = [cfg](const CtThemeColour colour) { return cfg->get_colour(colour, false/*isDark*/); };

    CtString css = "  <style type=\"text/css\">\n";
    css += "    body, div.page { font-family: \"" + CtFontUtil::get_font_family(cfg->rtFont) +
           "\", sans-serif; font-size: " + std::to_string(rtSize) + "pt;"
           " color: " + pageFg + "; background-color: " + pageBg + "; }\n";
    css += "    div.page code { font-family: \"" + msFamily +
           "\", monospace; font-size: " + std::to_string(msSize) + "pt;"
           " border: none; padding: 0;";
    // The colours go together: the default one of the text is for a dark background
    if (not cfg->monospaceBg.empty()) {
        css += " background-color: " + cfg->monospaceBg + ";";
        if (not cfg->monospaceFg.empty()) css += " color: " + cfg->monospaceFg + ";";
    }
    else {
        css += " background-color: transparent;";
    }
    css += " }\n";
    // Each line is a <p>, and the browser would leave an empty line between two of them
    css += "    div.page p { margin: 0; }\n";
    // The spaces at the start of a line are the indentation of code
    css += "    div.page p, div.page td, div.page th { white-space: pre-wrap; }\n";
    css += "    div.page h1.title { color: " + f_colour(CtThemeColour::TreeText) + "; background: " + f_colour(CtThemeColour::TreeBackground) + "; }\n";
    css += "    .tree, .tree-panel { color: " + f_colour(CtThemeColour::TreeText) + "; background: " + f_colour(CtThemeColour::TreeBackground) + "; }\n";
    css += "    .page-panel, .page-panel iframe { background: " + pageBg + "; }\n";
    css += "    .tree li:hover { color: " + f_colour(CtThemeColour::TreeSelectedText) + "; background: " + f_colour(CtThemeColour::TreeSelectedBackground) + "; }\n";
    css += "    img.ct-node-icon { vertical-align: text-bottom; border: none; }\n";
    css += "  </style>\n";
    return css;
}

CtString CtExport2Html::_get_table_html(const CtWidgetDesc& table, Page& page)
{
    const CtTableStyle style = CtTableStyle::fromWidgetDesc(table);
    const size_t numRows = CtTableOps::num_rows(table);
    const size_t numCols = CtTableOps::num_cols(table);

    // Only what is different from the default look
    const bool hasCustomBorder = style.borderWidth != 1 or style.borderColor != "#000000";
    const bool hasCustomCellBorder = not style.cellBorderWidths.empty() or not style.cellBorderColors.empty();
    std::string tableStyle;
    if (hasCustomBorder and style.borderWidth > 0) {
        tableStyle += "border: " + std::to_string(style.borderWidth) + "px solid " + style.borderColor + "; ";
    }
    if (hasCustomBorder or hasCustomCellBorder or not style.tableBgColor.empty() or not style.cellBgColors.empty()) {
        tableStyle += "border-collapse: collapse; "; // the cells do not have two borders between them
    }
    if (not style.tableBgColor.empty()) tableStyle += "background-color: " + style.tableBgColor + "; ";

    CtString table_html = "<table class=\"table\"";
    if (not tableStyle.empty()) table_html += " style=\"" + tableStyle + "\"";
    table_html += ">";
    if (numCols > 0) {
        table_html += "<colgroup>";
        for (const int width : CtTableOps::col_widths(table)) {
            if (width > 0) table_html += "<col style=\"width: " + std::to_string(width) + "px;\"/>";
            else table_html += "<col/>";
        }
        table_html += "</colgroup>";
    }

    const CtTextBufferPtr pBuffer = _pCtMainWin->get_new_text_buffer();
    for (size_t row = 0; row < numRows; ++row) {
        const int rowMinHeight = get_row_min_height(style, row);
        if (rowMinHeight > 0) table_html += "<tr style=\"height: " + std::to_string(rowMinHeight) + "px;\">";
        else table_html += "<tr>";
        for (size_t col = 0; col < numCols; ++col) {
            CtString content;
            if (col < table.richTableData[row].size()) {
                buildBufferFromCell(table.richTableData[row][col], pBuffer);
                content = str::replace(_get_text_html(pBuffer, 0, pBuffer->get_char_count(), page), "\n", "<br/>");
                while (str::endswith(content, "<br/>")) content = content.substr(0, content.size() - 5);
            }
            if (content.empty()) content = " "; // otherwise the cells are squashed

            std::string cellStyle;
            if (hasCustomBorder or hasCustomCellBorder) {
                const auto itWidth = style.cellBorderWidths.find({row, col});
                const auto itColor = style.cellBorderColors.find({row, col});
                const int width = style.cellBorderWidths.end() != itWidth ? itWidth->second : style.borderWidth;
                if (width > 0) {
                    cellStyle += "border: " + std::to_string(width) + "px solid " +
                        (style.cellBorderColors.end() != itColor ? itColor->second : style.borderColor) + "; ";
                }
                else {
                    cellStyle += "border: none; ";
                }
            }
            // The browsers have a grey header, centred cells and text in the middle: the program does not
            const std::string bgColor = get_cell_bg_color(style, row, col);
            if (not bgColor.empty()) cellStyle += "background-color: " + bgColor + "; ";
            else if (0u == row) cellStyle += "background-color: transparent; ";
            cellStyle += "text-align: " + get_cell_halign(style, row, col) + "; ";
            cellStyle += "vertical-align: " + get_cell_valign(style, row, col) + "; ";
            if (not get_cell_wrap(style, row, col, CtConfig::tableLineWrapping)) cellStyle += "white-space: pre; ";
            const CtString tag = 0u == row and numRows > 1u ? "th" : "td"; // the old code boxes have only one row
            table_html += "<" + tag + " style=\"" + cellStyle + "\">" + content + "</" + tag + ">";
        }
        table_html += "</tr>";
    }
    return table_html + "</table>";
}

/*static*/int CtExport2Html::_html_process_list_info_change(CtString& curr_html_text,
                                                            std::list<CtListType>& nested_list_types,
                                                            CtListInfo* pListInfoFrom,
                                                            const CtListInfo* pListInfoTo)
{
    if (*pListInfoFrom == *pListInfoTo) {
        return 0;
    }
    int ret_forward_start{0};
    // The box of a to-do item stays in the text, as it says if the item is done
    const int leading_chars = 3*pListInfoTo->level + (CtListType::Todo == pListInfoTo->type ? 0 : CtList::get_leading_chars_num(pListInfoTo->type, pListInfoTo->num_seq));
    // With its number: otherwise the browser counts from 1 in each list
    const CtString li_start = CtListType::Number == pListInfoTo->type ? "<li value=\"" + CtString{std::to_string(pListInfoTo->num_seq)} + "\">" : CtConst::TAG_LI_START;
    auto f_increase_level_ol = [&](){
        curr_html_text += (CtConst::TAG_OL_START + li_start);
        nested_list_types.push_back(pListInfoTo->type);
        ret_forward_start = leading_chars;
    };
    auto f_increase_level_ul = [&](){
        curr_html_text += (CtConst::TAG_UL_START + CtConst::TAG_LI_START);
        nested_list_types.push_back(pListInfoTo->type);
        ret_forward_start = leading_chars;
    };
    auto f_new_li = [&](){
        const bool to_number = CtListType::Number == pListInfoTo->type;
        if (not nested_list_types.empty() and to_number != (CtListType::Number == nested_list_types.back())) {
            // numbers and bullets on the same level are two lists
            curr_html_text += CtConst::TAG_LI_END + (to_number ? CtConst::TAG_UL_END : CtConst::TAG_OL_END);
            nested_list_types.pop_back();
            if (to_number) f_increase_level_ol();
            else f_increase_level_ul();
            return;
        }
        curr_html_text += (CtConst::TAG_LI_END + li_start);
        ret_forward_start = leading_chars;
    };
    auto f_same_li_new_line = [&](){
        ret_forward_start = 3*(pListInfoTo->level + 1) - 1;
    };
    auto f_decrease_level_to_current = [&](){
        int delta_levels = pListInfoFrom->level - pListInfoTo->level;
        while (delta_levels-- > 0 and nested_list_types.size() > 0) {
            const CtListType leaf_type = nested_list_types.back();
            nested_list_types.pop_back();
            curr_html_text += (CtConst::TAG_LI_END +
                (CtListType::Number == leaf_type ? CtConst::TAG_OL_END : CtConst::TAG_UL_END));
        }
    };
    if (/*FROM*/CtListType::None == pListInfoFrom->type) {
        if (/*TO*/CtListType::None == pListInfoTo->type) {
            ctlog::debug("list change from none to none");
        }
        else if (/*TO*/CtListType::Number == pListInfoTo->type) {
            f_increase_level_ol();
        }
        else {
            // TO CtListType::Bullet, CtListType::Todo
            f_increase_level_ul();
        }
    }
    else if (/*FROM*/CtListType::Number == pListInfoFrom->type) {
        if (/*TO*/CtListType::None == pListInfoTo->type) {
            f_decrease_level_to_current();
        }
        else if (/*TO*/CtListType::Number == pListInfoTo->type) {
            if (pListInfoTo->level == pListInfoFrom->level) {
                if (pListInfoTo->startoffs == pListInfoFrom->startoffs and
                    pListInfoTo->count_nl > pListInfoFrom->count_nl)
                {
                    // continuation of the list item on a new line
                    f_same_li_new_line();
                }
                else {
                    // a new list item
                    f_new_li();
                }
            }
            else if (pListInfoTo->level > pListInfoFrom->level) {
                for (int i = 0; i < (pListInfoTo->level - pListInfoFrom->level); ++i) {
                    f_increase_level_ol();
                }
            }
            else {
                f_decrease_level_to_current();
                f_new_li();
            }
        }
        else {
            // TO != TYPE CtListType::Bullet, CtListType::Todo
            if (pListInfoTo->level == pListInfoFrom->level) {
                ctlog::debug("?? unexp same level != type");
                f_new_li();
            }
            else if (pListInfoTo->level > pListInfoFrom->level) {
                for (int i = 0; i < (pListInfoTo->level - pListInfoFrom->level); ++i) {
                    f_increase_level_ul();
                }
            }
            else {
                f_decrease_level_to_current();
                f_new_li();
            }
        }
    }
    else {
        // FROM CtListType::Bullet, CtListType::Todo
        if (/*TO*/CtListType::None == pListInfoTo->type) {
            f_decrease_level_to_current();
        }
        else if (/*TO != type*/CtListType::Number == pListInfoTo->type) {
            if (pListInfoTo->level == pListInfoFrom->level) {
                ctlog::debug("?? unexp same level != type");
                f_new_li();
            }
            else if (pListInfoTo->level > pListInfoFrom->level) {
                for (int i = 0; i < (pListInfoTo->level - pListInfoFrom->level); ++i) {
                    f_increase_level_ol();
                }
            }
            else {
                f_decrease_level_to_current();
                f_new_li();
            }
        }
        else {
            // TO CtListType::Bullet, CtListType::Todo
            if (pListInfoTo->level == pListInfoFrom->level) {
                if (pListInfoTo->startoffs == pListInfoFrom->startoffs and
                    pListInfoTo->count_nl > pListInfoFrom->count_nl)
                {
                    // continuation of the list item on a new line
                    f_same_li_new_line();
                }
                else {
                    // a new list item
                    f_new_li();
                }
            }
            else if (pListInfoTo->level > pListInfoFrom->level) {
                for (int i = 0; i < (pListInfoTo->level - pListInfoFrom->level); ++i) {
                    f_increase_level_ul();
                }
            }
            else {
                f_decrease_level_to_current();
                f_new_li();
            }
        }
    }
    *pListInfoFrom = *pListInfoTo;
    return ret_forward_start;
}

/*static*/CtString CtExport2Html::html_process_slot(const CtConfig* const pCtConfig,
                                                    CtMainWin* const pCtMainWin,
                                                    const int start_offset,
                                                    const int end_offset,
                                                    const CtTextBufferPtr& curr_buffer,
                                                    const bool single_file)
{
    CtString curr_html_text;
    CtListInfo curr_list_info;
    std::list<CtListType> nested_list_types;
    int chars_to_skip{0};    // of the spaces and the bullet, that <li> replaces
    bool skip_newlines{false};
    CtTextIterUtil::SerializeFunc f_html_serialise = [&](CtTextIter& start_iter,
                                                         CtTextIter& curr_iter,
                                                         CtCurrAttributesMap& curr_attributes,
                                                         CtListInfo* pCurrListInfo)
    {
        CtString list_html_tags;
        const bool other_item = curr_list_info != *pCurrListInfo;
        const int forward_start = _html_process_list_info_change(list_html_tags, nested_list_types, &curr_list_info, pCurrListInfo);
        if (list_html_tags.size() > 0) curr_html_text += list_html_tags;
        if (other_item) {
            chars_to_skip = forward_start;
            skip_newlines = *pCurrListInfo;
        }
        // This run may end before the bullet does, when they have different formats. The next run goes on from there
        while (skip_newlines and start_iter < curr_iter) {
            if ('\n' == start_iter.get_char()) (void)start_iter.forward_char();
            else skip_newlines = false;
        }
        for (; chars_to_skip > 0 and start_iter < curr_iter; --chars_to_skip) (void)start_iter.forward_char();
        const CtString html_slot = _html_text_serialize(pCtMainWin, start_iter, curr_iter, curr_attributes, single_file);
        curr_html_text += html_slot;
    };
    CtTextIterUtil::generic_process_slot(pCtConfig, start_offset, end_offset, curr_buffer, f_html_serialise, true/*list_info*/);

    for (auto header : {CtConst::TAG_PROP_VAL_H1, CtConst::TAG_PROP_VAL_H2, CtConst::TAG_PROP_VAL_H3,
                        CtConst::TAG_PROP_VAL_H4, CtConst::TAG_PROP_VAL_H5, CtConst::TAG_PROP_VAL_H6})
    {
        curr_html_text = str::replace(curr_html_text, "</" + CtString{header} + "><" + CtString{header} + " >", CtString{});
    }
    CtListInfo list_info_none;
    (void)_html_process_list_info_change(curr_html_text, nested_list_types, &curr_list_info, &list_info_none);

    return curr_html_text;
}

/*static*/CtString CtExport2Html::_html_text_serialize(CtMainWin* const pCtMainWin,
                                                       const CtTextIter& start_iter,
                                                       const CtTextIter& end_iter,
                                                       const CtCurrAttributesMap& curr_attributes,
                                                       const bool single_file)
{
    CtString html_attrs;
    bool superscript_active{false};
    bool subscript_active{false};
    bool monospace_active{false};
    bool bold_active{false};
    bool italic_active{false};
    CtString hN_active;
    CtString href;
    CtString link_style; // of a table of contents
    // Paragraph alignment cannot be applied to an inline span, so it is carried
    // out on a marker class and moved onto the enclosing <p> by the wrapper.
    CtString justify_marker;
    for (auto tag_property : CtConst::TAG_PROPERTIES) {
        if (curr_attributes.at(tag_property).empty()) {
            continue;
        }
        CtString property_value = curr_attributes.at(tag_property);
        if (tag_property == CtConst::TAG_WEIGHT) {
            // font-weight:bolder
            // tag_property = "font-weight"
            // property_value = "bolder"
            bold_active = true;
            continue;
        }
        else if (tag_property == CtConst::TAG_FOREGROUND) {
            // color:#FFFF00
            tag_property = "color";
            CtString color_no_white = CtRgbUtil::rgb_to_no_white(property_value);
            property_value = CtRgbUtil::get_rgb24str_from_str_any(color_no_white);
        }
        else if (tag_property == CtConst::TAG_BACKGROUND) {
            // background-color:#FFFF00
            tag_property = "background-color";
            property_value = CtRgbUtil::get_rgb24str_from_str_any(property_value);
        }
        else if (tag_property == CtConst::TAG_STYLE) {
            // font-style:italic
            // tag_property = "font-style"
            // property_value = cons.TAG_PROP_ITALIC
            italic_active = true;
            continue;
        }
        else if (tag_property == CtConst::TAG_UNDERLINE) {
            if (CtConst::TAG_PROP_VAL_NONE == property_value) {
                link_style = "text-decoration:none;";
                continue;
            }
            // text-decoration:underline
            tag_property = "text-decoration";
            property_value = CtConst::TAG_UNDERLINE;
        }
        else if (tag_property == CtConst::TAG_STRIKETHROUGH) {
            // text-decoration:line-through
            tag_property = "text-decoration";
            property_value = "line-through";
        }
        else if (tag_property == CtConst::TAG_SCALE) {
            if (property_value == CtConst::TAG_PROP_VAL_SUP) {
                superscript_active = true;
                continue;
            }
            else if (property_value == CtConst::TAG_PROP_VAL_SUB) {
                subscript_active = true;
                continue;
            }
            else {
                // font-size:xx-large/x-large/x-small
                tag_property = "font-size";
                if (property_value == CtConst::TAG_PROP_VAL_SMALL) {
                    property_value = "x-small";
                }
                else if (property_value == CtConst::TAG_PROP_VAL_H1 or
                         property_value == CtConst::TAG_PROP_VAL_H2 or
                         property_value == CtConst::TAG_PROP_VAL_H3 or
                         property_value == CtConst::TAG_PROP_VAL_H4 or
                         property_value == CtConst::TAG_PROP_VAL_H5 or
                         property_value == CtConst::TAG_PROP_VAL_H6)
                {
                    // TODO apply user defined scalable tag properies
                    hN_active = property_value;
                }
            }
        }
        else if (tag_property == CtConst::TAG_FAMILY) {
            monospace_active = true;
            continue;
        }
        else if (tag_property == CtConst::TAG_JUSTIFICATION) {
            // Paragraph alignment: text-align does nothing on an inline span, so
            // it cannot be emitted here. Mark the run instead and let the
            // paragraph wrapper move it onto the enclosing <p>.
            if (CtConst::TAG_PROP_VAL_CENTER == property_value) justify_marker = "ct-align-center";
            else if (CtConst::TAG_PROP_VAL_RIGHT == property_value) justify_marker = "ct-align-right";
            else if (CtConst::TAG_PROP_VAL_FILL == property_value) justify_marker = "ct-align-justify";
            continue;
        }
        else if (tag_property == CtConst::TAG_INVISIBLE) {
            // not a CSS property; emitting it produced a bogus "invisible:...;"
            continue;
        }
        else if (tag_property == CtConst::TAG_LINK) {
            // <a href="http://www.example.com/">link-text goes here</a>
            if (pCtMainWin) {
                href = _get_href_from_link_prop_val(pCtMainWin, property_value, single_file);
            }
            continue;
        }
        html_attrs += CtString{tag_property.data()} + ":" + property_value + ";";
    }

    // split by \n to support RTL lines
    CtString html_text;
    std::vector<CtString> lines = str::split(start_iter.get_buffer()->get_text(start_iter, end_iter), "\n");
    const size_t lastIdx = lines.size() - 1;
    for (size_t i = 0; i < lines.size(); ++i) {
        CtString tagged_text = str::xml_escape(lines[i]);

        if (not hN_active.empty()) {
            tagged_text = CtString{"<"} + hN_active + ">" + tagged_text + CtString{"</"} + hN_active + ">";
        }
        else if (not href.empty()) {
            tagged_text = "<a href=\"" + href + "\"" + (link_style.empty() ? CtString{} : " style=\"" + link_style + "\"") + ">" + tagged_text + "</a>";
        }
        else if (not html_attrs.empty()) {
            if (html_attrs.find("x-small") != CtString::npos) {
                tagged_text = "<small>" + tagged_text + "</small>";
            }
            else {
                tagged_text = "<span style=\"" + html_attrs + "\">" + tagged_text + "</span>";
            }
        }
        if (superscript_active) tagged_text = "<sup>" + tagged_text + "</sup>";
        if (subscript_active) tagged_text = "<sub>" + tagged_text + "</sub>";
        if (monospace_active) tagged_text = "<code>" + tagged_text + "</code>";
        if (bold_active) tagged_text = "<strong>" + tagged_text + "</strong>";
        if (italic_active) tagged_text = "<em>" + tagged_text + "</em>";
        if (not justify_marker.empty() and not tagged_text.empty()) {
            // A comment, not a span: it cannot affect rendering, and the wrapper
            // strips it once the alignment has been moved onto the paragraph.
            tagged_text = "<!--" + justify_marker + "-->" + tagged_text;
        }
        html_text += tagged_text;

        // add '\n' between lines
        if (i < lastIdx) {
            html_text += CtConst::CHAR_NEWLINE;
        }
    }
    return html_text;
}

/*static*/std::string CtExport2Html::_get_href_from_link_prop_val(CtMainWin* const pCtMainWin, const CtString& link_prop_val, const bool single_file)
{
    const CtLinkEntry link_entry = CtMiscUtil::get_link_entry_from_property(link_prop_val);
    const auto f_doc_dir = [pCtMainWin]() { return pCtMainWin->get_ct_storage()->get_file_path().parent_path().string(); };
    switch (link_entry.type) {
        case CtLinkType::Webs: return link_entry.webs;
        case CtLinkType::File: return "file://" + link_process_filepath(link_entry.file, f_doc_dir(), true/*forHtml*/);
        case CtLinkType::Fold: return "file://" + link_process_folderpath(link_entry.fold, f_doc_dir(), true/*forHtml*/);
        case CtLinkType::Node: {
            const CtTreeIter node = pCtMainWin->get_tree_store().get_node_from_node_id(link_entry.node_id);
            if (not node) return "";
            const std::string file_name = _get_html_filename(node);
            const std::optional<CtHeading> heading = CtHeadings::find(node.get_node_text_buffer(), link_entry.anch);
            const std::string anchor = heading ? _heading_name(link_entry.node_id, *heading) : link_entry.anch.raw();
            // in a single file the name of the file of a page is an anchor
            if (single_file) return "#" + (anchor.empty() ? file_name : anchor);
            return anchor.empty() ? file_name : file_name + "#" + anchor;
        }
        default: return "";
    }
}

std::string CtExport2Html::link_process_filepath(const std::string& filepath_raw, const std::string& relative_to, const bool forHtml)
{
    fs::path filepath = filepath_raw;
    fs::path abs_filepath = fs::canonical(filepath, relative_to);
    if (not fs::is_regular_file(filepath) && fs::is_regular_file(abs_filepath))
        filepath = abs_filepath;
    return forHtml ? filepath.string_unix() : filepath.string();
}

std::string CtExport2Html::link_process_folderpath(const std::string& folderpath_raw, const std::string& relative_to, const bool forHtml)
{
    fs::path folderpath = folderpath_raw;
    fs::path abs_folderpath = fs::canonical(folderpath, relative_to);
    if (not fs::is_directory(folderpath) && fs::is_directory(abs_folderpath))
        folderpath = abs_folderpath;
    return forHtml ? folderpath.string_unix() : folderpath.string();
}

// Get the HTML page filename given the tree iter
/*static*/CtString CtExport2Html::_get_html_filename(const CtTreeIter& tree_iter)
{
    const CtString name = CtMiscUtil::get_node_hierarchical_name(tree_iter, "--"/*separator*/,
        true/*for_filename*/, true/*root_to_leaf*/, true/*trail_node_id*/, ".html"/*trailer*/);
    return str::replace(name, "#", "~");
}
