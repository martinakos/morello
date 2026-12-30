/*
 * ct_export2pdf.h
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

#include "ct_cairo.h"
#include "ct_drawing_types.h"
#include "ct_filesystem.h"
#include "ct_text_buffer.h"
#include "ct_treestore.h"
#include "ct_types.h"
#include <QPageLayout>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class CtConfig;
class CtMainWin;

// The size of the paper and its margins, for the printer and for the PDF files
namespace CtPageSetup {
QPageLayout load();
bool save(const QPageLayout& layout);
} // namespace CtPageSetup

// A picture of an export, in points. It is read from the document only when its page is written
struct CtPrintPicture
{
    double width{0};
    double height{0};
    CtString label;                      // over the picture
    std::string link;                    // attributes of the link tag of Cairo
    std::function<QImage()> f_image;
};

// Some text with pictures and links inside it, laid out by Pango. All sizes are in points
class CtPrintText
{
public:
    CtPrintText(const CtConfig* pCtConfig, PangoContext* pContext);
    ~CtPrintText();
    CtPrintText(const CtPrintText&) = delete;
    CtPrintText& operator=(const CtPrintText&) = delete;

    void add_text(const CtString& text, const std::map<std::string, std::string>& attributes, const std::string& link = "");
    void add_picture(const CtPrintPicture& picture);
    void add_dest(const std::string& name) { _dests.push_back({_text.size(), name}); }
    void set_bold();                     // all of it
    void set_big_title();

    // Pictures wider or taller than the limits are made smaller. A negative width does not wrap.
    // True when a picture was reduced
    bool lay_out(double width, double max_picture_width, double max_picture_height, const std::string& alignment);

    struct Line { double x, y, width, height, baseline; int start, end; };
    const std::vector<Line>& lines() const { return _lines; }
    double width() const;
    double height() const { return _lines.empty() ? 0.0 : _lines.back().y + _lines.back().height; }

    // y is the top of the line. The links work only in a PDF
    void draw_line(CtCairo& cr, size_t line, double x, double y, const std::set<std::string>* pLinkTargets) const;
    void draw(CtCairo& cr, double x, double y, const std::set<std::string>* pLinkTargets) const;

private:
    struct Link { size_t start, end; std::string attributes; };
    struct Dest { size_t pos; std::string name; };
    struct Picture { size_t pos; CtPrintPicture picture; double scale, label_height; std::shared_ptr<CtPangoLayout> pLabel; };
    void _add_attribute(PangoAttribute* pAttribute, size_t start, size_t end);
    void _set_font(const CtString& font, int resetSize);

    const CtConfig* const _pCtConfig;
    PangoContext* const _pContext;
    std::string _text;
    PangoAttrList* _pAttributes;
    std::vector<Link> _links;
    std::vector<Dest> _dests;
    std::vector<Picture> _pictures;
    std::vector<Line> _lines;
    CtPangoLayout _layout;
};

// The pages of an export, for a PDF file and for a printer
class CtPrintPages
{
public:
    CtPrintPages(CtMainWin* pCtMainWin, const QPageLayout& pageLayout);
    ~CtPrintPages();

    // Without a selection, sel_end is negative
    void add_node(const CtTreeIter& tree_iter, bool include_node_name, int sel_start = 0, int sel_end = -1);
    void add_contents(const std::vector<CtTreeIter>& top_nodes);
    void add_space();
    void new_page();

    int  size() const { return static_cast<int>(_pages.size()); }
    bool pictures_reduced() const { return _picturesReduced; }
    QSizeF paper_size() const { return _paper; }           // in points
    // pLinkTargets is null when the links are not wanted
    void draw_page(CtCairo& cr, int page) const { _draw_page(cr, page, nullptr); }
    // Throws std::runtime_error
    void write_pdf(const fs::path& filepath) const;

private:
    using DrawFunc = std::function<void(CtCairo& cr, const std::set<std::string>* pLinkTargets)>;
    void _draw_page(CtCairo& cr, int page, const std::set<std::string>* pLinkTargets) const;
    // f_draw gets the top of its place
    void _place(double height, const std::function<DrawFunc(double y)>& f_draw);
    void _add_text(const std::shared_ptr<CtPrintText>& pText, double indent, const std::string& alignment);
    void _add_buffer(const CtTextBufferPtr& pBuffer, int start, int end, int64_t node_id, const std::string& first_dest);
    void _add_table(const CtWidgetDesc& table, double indent, const std::string& alignment);
    void _add_canvas(const CtDrawingCanvas& canvas);
    void _add_rule(double indent);
    void _add_dest(CtPrintText& text, const std::string& name);
    CtPrintPicture _picture_of(const CtWidgetDesc& desc) const;

    CtMainWin* const _pCtMainWin;
    const CtConfig* const _pCtConfig;
    PangoContext* _pContext;
    QSizeF _paper;
    QRectF _area;                        // inside the margins
    std::vector<std::vector<DrawFunc>> _pages{1};
    double _y{0};                        // where the next line starts
    std::set<std::string> _linkTargets;
    bool _picturesReduced{false};
};

class CtExport2Pdf
{
public:
    explicit CtExport2Pdf(CtMainWin* pCtMainWin) : _pCtMainWin{pCtMainWin} {}

    // An empty path is for the printer, that the user chooses. They throw std::runtime_error
    void node_export_print(const fs::path& pdf_filepath, const CtTreeIter& tree_iter, const CtExportOptions& options, int sel_start, int sel_end);
    void node_and_subnodes_export_print(const fs::path& pdf_filepath, const CtTreeIter& tree_iter, const CtExportOptions& options);
    void tree_export_print(const fs::path& pdf_filepath, const CtExportOptions& options);

private:
    void _nodes_export_print(const fs::path& pdf_filepath, const std::vector<CtTreeIter>& top_nodes, const CtExportOptions& options);
    void _finish(const fs::path& pdf_filepath, const std::function<void(CtPrintPages& pages)>& f_add);

    CtMainWin* const _pCtMainWin;
};
