/*
 * ct_image_xml.h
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

#include "ct_pixbuf.h"
#include "ct_xml.h"
#include <functional>
#include <string>

namespace CtImageXml {

// uri_or_path is only for the link of the image
CtXmlElement* pixbuf_to_xml(CtXmlElement* parent, const CtPixbufPtr& pixbuf, const std::string& uri_or_path, int char_offset, const CtString& justification);

// Reads or downloads an image. Throws std::runtime_error when there is none
CtXmlElement* image_to_xml(CtXmlElement* parent, const std::string& uri_or_path, int char_offset, const CtString& justification,
                           const std::function<void(const std::string&)>& f_status = {});

} // namespace CtImageXml
