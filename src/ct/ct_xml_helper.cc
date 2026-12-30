/*
 * ct_xml_helper.cc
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

#include "ct_xml_helper.h"
#include "ct_const.h"
#include "ct_filesystem.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_table_style.h"

static CtXmlElement* _add_rich_table(CtXmlElement* parent,
                                     const int char_offset,
                                     const CtString& justification,
                                     const int defaultWidth,
                                     const CtString& colWidths)
{
    CtXmlElement* pTable = parent->add_child("table");
    pTable->set_attribute("char_offset", std::to_string(char_offset));
    pTable->set_attribute(CtConst::TAG_JUSTIFICATION, justification);
    pTable->set_attribute("col_min", std::to_string(defaultWidth));
    pTable->set_attribute("col_max", std::to_string(defaultWidth));
    pTable->set_attribute("col_widths", colWidths);
    pTable->set_attribute("is_rich", "1");
    return pTable;
}

void CtXmlHelper::table_to_xml(CtXmlElement* parent,
                               const std::vector<std::vector<CtString>>& rows,
                               const int char_offset,
                               const CtString& justification,
                               const int defaultWidth,
                               const CtString& colWidths)
{
    if (rows.empty()) return;
    CtXmlElement* pTable = _add_rich_table(parent, char_offset, justification, defaultWidth, colWidths);
    auto row_to_xml = [&](const std::vector<CtString>& row) {
        CtXmlElement* pRow = pTable->add_child("row");
        for (const CtString& cell : row) {
            pRow->add_child("cell")->add_child("rich_text")->add_child_text(cell);
        }
    };
    // the header is the last one in the file
    for (size_t i = 1; i < rows.size(); ++i) row_to_xml(rows[i]);
    row_to_xml(rows.front());
}

void CtXmlHelper::code_to_xml(CtXmlElement* parent,
                              const CtString& code,
                              const int char_offset,
                              const CtString& justification,
                              const int width)
{
    CtXmlElement* pTable = _add_rich_table(parent, char_offset, justification, width, std::to_string(width));
    CtXmlElement* pText = pTable->add_child("row")->add_child("cell")->add_child("rich_text");
    pText->set_attribute(CtConst::TAG_FAMILY, CtConst::TAG_PROP_VAL_MONOSPACE);
    pText->add_child_text(code);
}

static void _set_if_there(CtXmlElement* pElement, const CtWidgetDesc& desc, const char* name)
{
    const std::string value = desc.getProperty(name);
    if (not value.empty()) pElement->set_attribute(name, value);
}

static void _set_times(CtXmlElement* pElement, const CtWidgetDesc& desc)
{
    if (0 != desc.getTsCreation()) pElement->set_attribute("ts_creation", std::to_string(desc.getTsCreation()));
    if (0 != desc.getTsLastSave()) pElement->set_attribute("ts_lastsave", std::to_string(desc.getTsLastSave()));
}

static void _span_to_xml(CtXmlElement* parent, const CtTextSpan& span)
{
    CtXmlElement* pText = parent->add_child("rich_text");
    for (const auto& [name, value] : span.attributes) {
        if (not value.empty()) pText->set_attribute(name, value);
    }
    pText->add_child_text(span.text);
}

void CtXmlHelper::rich_table_to_xml(CtXmlElement* pTable, const CtWidgetDesc& desc)
{
    CtWidgetDesc style;
    CtTableStyle::fromWidgetDesc(desc).toWidgetDesc(style);
    for (const auto& [name, value] : style.properties) pTable->set_attribute(name, value);
    if (desc.richTableData.empty()) return;
    auto row_to_xml = [pTable](const std::vector<CtCellContent>& row) {
        CtXmlElement* pRow = pTable->add_child("row");
        for (const CtCellContent& cell : row) {
            CtXmlElement* pCell = pRow->add_child("cell");
            if (cell.textSpans.empty() and cell.embeddedWidgets.empty()) {
                pCell->add_child("rich_text");
                continue;
            }
            for (const CtTextSpan& span : cell.spansBetweenObjects()) _span_to_xml(pCell, span);
            std::vector<int> offsets;
            for (const CtWidgetDesc& object : cell.embeddedWidgets) offsets.push_back(object.getCharOffset());
            std::vector<int*> pOffsets;
            for (int& offset : offsets) pOffsets.push_back(&offset);
            CtXmlOffsets::to_file(cell.getPlainText(), pOffsets);
            for (size_t i = 0; i < offsets.size(); ++i) object_to_xml(pCell, cell.embeddedWidgets[i], CtFileOffset{offsets[i]});
        }
    };
    // the header is the last one in the file
    for (size_t i = 1; i < desc.richTableData.size(); ++i) row_to_xml(desc.richTableData[i]);
    row_to_xml(desc.richTableData.front());
}

void CtXmlHelper::object_to_xml(CtXmlElement* parent, const CtWidgetDesc& desc, const CtFileOffset offset)
{
    const bool isTable = CtAnchWidgType::TableRich == desc.type;
    CtXmlElement* pElement = parent->add_child(isTable ? "table" : "encoded_png");
    pElement->set_attribute("char_offset", std::to_string(offset.value));
    pElement->set_attribute(CtConst::TAG_JUSTIFICATION, desc.getJustification());
    switch (desc.type) {
        case CtAnchWidgType::TableRich:
            pElement->set_attribute("col_min", std::to_string(desc.getColWidthDefault()));
            pElement->set_attribute("col_max", std::to_string(desc.getColWidthDefault()));
            pElement->set_attribute("col_widths", desc.getColWidthsStr());
            pElement->set_attribute("is_rich", "1");
            _set_times(pElement, desc);
            rich_table_to_xml(pElement, desc);
            break;
        case CtAnchWidgType::ImagePng:
            pElement->set_attribute("link", desc.getLink());
            _set_times(pElement, desc);
            for (const char* name : {"ocr_text", "ocr_boxes", "display_width", "display_height"}) _set_if_there(pElement, desc, name);
            pElement->add_child_text(desc.getContent());
            break;
        case CtAnchWidgType::ImageAnchor:
            pElement->set_attribute("anchor", desc.getAnchorName());
            _set_if_there(pElement, desc, "state");
            _set_times(pElement, desc);
            break;
        case CtAnchWidgType::ImageLatex:
        case CtAnchWidgType::ImageEmbFile:
        case CtAnchWidgType::HorizLine:
            pElement->set_attribute("filename", desc.getFileName());
            _set_if_there(pElement, desc, "time");
            _set_times(pElement, desc);
            if (CtAnchWidgType::HorizLine != desc.type) pElement->add_child_text(desc.getContent());
            break;
        default:
            ctlog::error("!! {} type {}", __FUNCTION__, static_cast<int>(desc.type));
    }
}

void CtXmlHelper::content_to_xml(CtXmlElement* parent, const CtNodeContent& content, const bool with_objects/*= true*/)
{
    // the text around an object that has the same format is one piece
    CtTextSpan span;
    bool pending{false};
    for (const CtContentElement& elem : content.getElements()) {
        if (not elem.isTextSpan()) continue;
        if (pending and span.attributes == elem.textSpan.attributes) {
            span.text += elem.textSpan.text;
            continue;
        }
        if (pending) _span_to_xml(parent, span);
        span = elem.textSpan;
        pending = true;
    }
    if (pending) _span_to_xml(parent, span);
    if (not with_objects) return;
    int offset{0};  // in characters
    for (const CtContentElement& elem : content.getElements()) {
        if (elem.isWidget()) {
            object_to_xml(parent, elem.widget, CtFileOffset{offset});
            ++offset;
        }
        else offset += CtOffset::num_chars(elem.textSpan.text);
    }
}

void CtXmlHelper::horizontal_line_to_xml(CtXmlElement* parent, const int char_offset)
{
    CtXmlElement* pLine = parent->add_child("encoded_png");
    pLine->set_attribute("char_offset", std::to_string(char_offset));
    pLine->set_attribute(CtConst::TAG_JUSTIFICATION, CtConst::TAG_PROP_VAL_LEFT);
    pLine->set_attribute("filename", CtConst::HORIZ_LINE_FILENAME);
}

bool CtXmlHelper::safe_parse_memory(CtXmlParser& parser, const CtString& xml_content)
{
    try {
        parser.parse_memory(xml_content);
    }
    catch (CtXmlError& e) {
        ctlog::error("{} [1] {}", __FUNCTION__, e.what());
        try {
            parser.parse_memory(str::sanitize_bad_symbols(xml_content.raw()));
        }
        catch (CtXmlError& e2) {
            ctlog::error("{} [2] {}", __FUNCTION__, e2.what());
            return false;
        }
    }
    return parser.get_document() and parser.get_document()->get_root_node();
}

void CtXmlHelper::drawing_canvases_to_xml(CtXmlElement* p_node_node,
                                           const std::vector<CtDrawingCanvas>& canvases)
{
    if (canvases.empty()) return;
    auto* p_dc = p_node_node->add_child("drawing_canvases");
    for (const auto& canvas : canvases) {
        auto* p_canvas = p_dc->add_child("canvas");
        p_canvas->set_attribute("x", std::to_string(canvas.x));
        p_canvas->set_attribute("y", std::to_string(canvas.y));
        p_canvas->set_attribute("width", std::to_string(canvas.width));
        p_canvas->set_attribute("height", std::to_string(canvas.height));
        p_canvas->set_attribute("corner_radius", std::to_string(canvas.cornerRadius));
        if (!canvas.name.empty()) {
            p_canvas->set_attribute("name", canvas.name);
        }
        p_canvas->set_attribute("bg_color", canvas.bgColor);
        p_canvas->set_attribute("bg_opacity", std::to_string(canvas.bgOpacity));
        if (canvas.showBorderWhenInactive) {
            p_canvas->set_attribute("show_border_inactive", "1");
        }
        if (canvas.tsCreation != 0) p_canvas->set_attribute("ts_creation", std::to_string(canvas.tsCreation));
        if (canvas.tsLastSave != 0) p_canvas->set_attribute("ts_lastsave", std::to_string(canvas.tsLastSave));
        for (const auto& stroke : canvas.strokes) {
            auto* p_stroke = p_canvas->add_child("stroke");
            p_stroke->set_attribute("color", stroke.color);
            if (stroke.fillColor != "#ffffff") {
                p_stroke->set_attribute("fill_color", stroke.fillColor);
            }
            p_stroke->set_attribute("width", std::to_string(stroke.lineWidth));
            p_stroke->set_attribute("opacity", std::to_string(stroke.opacity));
            if (stroke.type != CtDrawingElementType::Freehand) {
                p_stroke->set_attribute("type", std::to_string(static_cast<int>(stroke.type)));
            }
            if (stroke.lineStyle != CtDrawingLineStyle::Solid) {
                p_stroke->set_attribute("line_style", std::to_string(static_cast<int>(stroke.lineStyle)));
            }
            if (stroke.filled) {
                p_stroke->set_attribute("filled", "1");
            }
            if (std::abs(stroke.rotation) > 1e-6) {
                p_stroke->set_attribute("rotation", std::to_string(stroke.rotation));
            }
            if (stroke.arrowHead != CtDrawingArrowHead::None) {
                p_stroke->set_attribute("arrow_head", std::to_string(static_cast<int>(stroke.arrowHead)));
                p_stroke->set_attribute("arrow_style", std::to_string(static_cast<int>(stroke.arrowStyle)));
            }
            if (!stroke.textContent.empty()) {
                p_stroke->set_attribute("text", stroke.textContent);
            }
            if (stroke.type == CtDrawingElementType::Text) {
                p_stroke->set_attribute("font_family", stroke.fontFamily);
                p_stroke->set_attribute("font_size", std::to_string(stroke.fontSize));
                if (!stroke.fontTransform.isIdentity()) {
                    p_stroke->set_attribute("font_tf_a", std::to_string(stroke.fontTransform.a));
                    p_stroke->set_attribute("font_tf_b", std::to_string(stroke.fontTransform.b));
                    p_stroke->set_attribute("font_tf_c", std::to_string(stroke.fontTransform.c));
                    p_stroke->set_attribute("font_tf_d", std::to_string(stroke.fontTransform.d));
                }
            }
            std::string pointsStr;
            for (size_t i = 0; i < stroke.points.size(); ++i) {
                if (i > 0) pointsStr += ";";
                pointsStr += std::to_string(stroke.points[i].x) + "," +
                             std::to_string(stroke.points[i].y);
            }
            p_stroke->add_child_text(pointsStr);
        }
    }
}

std::vector<CtDrawingCanvas> CtXmlHelper::drawing_canvases_from_xml(const CtXmlElement* p_node_node)
{
    std::vector<CtDrawingCanvas> canvases;
    for (auto* child : p_node_node->get_children("drawing_canvases")) {
        auto* dcElem = dynamic_cast<const CtXmlElement*>(child);
        if (!dcElem) continue;
        for (auto* canvasChild : dcElem->get_children("canvas")) {
            auto* canvasElem = dynamic_cast<const CtXmlElement*>(canvasChild);
            if (!canvasElem) continue;
            CtDrawingCanvas canvas;
            canvas.x = std::stod(canvasElem->get_attribute_value("x"));
            canvas.y = std::stod(canvasElem->get_attribute_value("y"));
            canvas.width = std::stod(canvasElem->get_attribute_value("width"));
            canvas.height = std::stod(canvasElem->get_attribute_value("height"));
            auto crStr = canvasElem->get_attribute_value("corner_radius");
            if (!crStr.empty()) canvas.cornerRadius = std::stod(crStr);
            auto nameStr = canvasElem->get_attribute_value("name");
            if (!nameStr.empty()) canvas.name = nameStr;
            auto bgColorStr = canvasElem->get_attribute_value("bg_color");
            if (!bgColorStr.empty()) canvas.bgColor = bgColorStr;
            auto bgOpStr = canvasElem->get_attribute_value("bg_opacity");
            if (!bgOpStr.empty()) canvas.bgOpacity = std::stod(bgOpStr);
            auto showBorderStr = canvasElem->get_attribute_value("show_border_inactive");
            if (!showBorderStr.empty()) canvas.showBorderWhenInactive = (showBorderStr == "1");
            auto tsCrStr = canvasElem->get_attribute_value("ts_creation");
            if (!tsCrStr.empty()) canvas.tsCreation = std::stoll(tsCrStr);
            auto tsLsStr = canvasElem->get_attribute_value("ts_lastsave");
            if (!tsLsStr.empty()) canvas.tsLastSave = std::stoll(tsLsStr);
            for (auto* strokeChild : canvasElem->get_children("stroke")) {
                auto* strokeElem = dynamic_cast<const CtXmlElement*>(strokeChild);
                if (!strokeElem) continue;
                CtDrawingStroke stroke;
                stroke.color = strokeElem->get_attribute_value("color");
                auto fillColorStr = strokeElem->get_attribute_value("fill_color");
                if (!fillColorStr.empty()) stroke.fillColor = fillColorStr;
                auto wStr = strokeElem->get_attribute_value("width");
                if (!wStr.empty()) stroke.lineWidth = std::stod(wStr);
                auto oStr = strokeElem->get_attribute_value("opacity");
                if (!oStr.empty()) stroke.opacity = std::stod(oStr);
                auto typeStr = strokeElem->get_attribute_value("type");
                if (!typeStr.empty()) stroke.type = static_cast<CtDrawingElementType>(std::stoi(typeStr));
                auto lineStyleStr = strokeElem->get_attribute_value("line_style");
                if (!lineStyleStr.empty()) stroke.lineStyle = static_cast<CtDrawingLineStyle>(std::stoi(lineStyleStr));
                auto filledStr = strokeElem->get_attribute_value("filled");
                if (!filledStr.empty()) stroke.filled = (filledStr == "1");
                auto rotationStr = strokeElem->get_attribute_value("rotation");
                if (!rotationStr.empty()) stroke.rotation = std::stod(rotationStr);
                auto arrowHeadStr = strokeElem->get_attribute_value("arrow_head");
                if (!arrowHeadStr.empty()) stroke.arrowHead = static_cast<CtDrawingArrowHead>(std::stoi(arrowHeadStr));
                auto arrowStyleStr = strokeElem->get_attribute_value("arrow_style");
                if (!arrowStyleStr.empty()) stroke.arrowStyle = static_cast<CtDrawingArrowStyle>(std::stoi(arrowStyleStr));
                auto textStr = strokeElem->get_attribute_value("text");
                if (!textStr.empty()) stroke.textContent = textStr;
                auto fontFamStr = strokeElem->get_attribute_value("font_family");
                if (!fontFamStr.empty()) stroke.fontFamily = fontFamStr;
                auto fontSzStr = strokeElem->get_attribute_value("font_size");
                if (!fontSzStr.empty()) stroke.fontSize = std::stod(fontSzStr);
                auto ftA = strokeElem->get_attribute_value("font_tf_a");
                if (!ftA.empty()) stroke.fontTransform.a = std::stod(ftA);
                auto ftB = strokeElem->get_attribute_value("font_tf_b");
                if (!ftB.empty()) stroke.fontTransform.b = std::stod(ftB);
                auto ftC = strokeElem->get_attribute_value("font_tf_c");
                if (!ftC.empty()) stroke.fontTransform.c = std::stod(ftC);
                auto ftD = strokeElem->get_attribute_value("font_tf_d");
                if (!ftD.empty()) stroke.fontTransform.d = std::stod(ftD);
                // parse points from text content
                auto* textNode = strokeElem->get_child_text();
                if (textNode) {
                    std::string content = textNode->get_content();
                    size_t pos = 0;
                    while (pos < content.size()) {
                        size_t commaPos = content.find(',', pos);
                        if (commaPos == std::string::npos) break;
                        size_t semiPos = content.find(';', commaPos);
                        if (semiPos == std::string::npos) semiPos = content.size();
                        double px = std::stod(content.substr(pos, commaPos - pos));
                        double py = std::stod(content.substr(commaPos + 1, semiPos - commaPos - 1));
                        stroke.points.push_back({px, py});
                        pos = semiPos + 1;
                    }
                }
                canvas.strokes.push_back(std::move(stroke));
            }
            canvases.push_back(std::move(canvas));
        }
    }
    return canvases;
}
