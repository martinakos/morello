/*
 * ct_actions_others.cc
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

#include "ct_actions.h"
#include "ct_dialogs.h"
#include "ct_misc_utils.h"
#include "ct_text_view.h"

namespace {

bool is_anchor(const CtWidgetDesc& desc, const CtString& name)
{
    return CtAnchWidgType::ImageAnchor == desc.type and name == desc.getAnchorName();
}

bool table_has_anchor(const CtWidgetDesc& desc, const CtString& name)
{
    for (const auto& row : desc.richTableData) {
        for (const CtCellContent& cell : row) {
            for (const CtWidgetDesc& embedded : cell.embeddedWidgets) {
                if (is_anchor(embedded, name)) return true;
            }
        }
    }
    return false;
}

} // namespace

void CtActions::current_node_scroll_to_anchor(const CtString& anchor_name)
{
    if (not _is_there_selected_node_or_error()) return;
    CtTextView& view = _pCtMainWin->get_text_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    for (const CtChildAnchorPtr& pAnchor : pBuffer->get_child_anchors()) {
        const CtWidgetDesc desc = pAnchor->widget_desc(0);
        if (not is_anchor(desc, anchor_name) and not table_has_anchor(desc, anchor_name)) continue;
        CtTextIter iter = pBuffer->get_iter_at_child_anchor(pAnchor);
        iter.forward_char();
        pBuffer->place_cursor(iter);
        view.scroll_to(iter);
        view.setFocus();
        return;
    }
    CtDialogs::warning_dialog(str::format(_("No Anchor Named '%s' Found."), anchor_name), *_pCtMainWin);
}
