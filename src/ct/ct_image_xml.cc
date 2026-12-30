/*
 * ct_image_xml.cc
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

#include "ct_image_xml.h"
#include "ct_const.h"
#include "ct_filesystem.h"
#include "ct_i18n.h"
#include "ct_misc_utils.h"
#include <stdexcept>

CtXmlElement* CtImageXml::pixbuf_to_xml(CtXmlElement* parent, const CtPixbufPtr& pixbuf, const std::string& uri_or_path, const int char_offset, const CtString& justification)
{
    CtXmlElement* pImage = parent->add_child("encoded_png");
    pImage->set_attribute("char_offset", std::to_string(char_offset));
    pImage->set_attribute(CtConst::TAG_JUSTIFICATION, justification);
    pImage->set_attribute("link", CtConst::LINK_TYPE_WEBS + CtConst::CHAR_SPACE + uri_or_path);
    pImage->add_child_text(CtBase64::encode(pixbuf->to_png()));
    return pImage;
}

CtXmlElement* CtImageXml::image_to_xml(CtXmlElement* parent, const std::string& uri_or_path, const int char_offset, const CtString& justification,
                                       const std::function<void(const std::string&)>& f_status/*= {}*/)
{
    CtPixbufPtr pixbuf;
    switch (CtMiscUtil::get_uri_type(uri_or_path)) {
        case CtMiscUtil::URI_TYPE::WEB_URL: {
            if (f_status) f_status(std::string{_("Downloading")} + " " + uri_or_path + " ...");
            pixbuf = CtPixbuf::create_from_data(fs::download_file(uri_or_path));
            if (f_status) f_status("");
        } break;
        case CtMiscUtil::URI_TYPE::LOCAL_FILEPATH: {
            pixbuf = CtPixbuf::create_from_file(uri_or_path);
        } break;
        default: throw std::runtime_error("Could not determine type for path: " + uri_or_path);
    }
    if (not pixbuf) throw std::runtime_error("No image in " + uri_or_path);
    return pixbuf_to_xml(parent, pixbuf, uri_or_path, char_offset, justification);
}
