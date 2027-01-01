/*
 * ct_actions.cc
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

#include "ct_actions.h"
#include "ct_misc_utils.h"
#include "ct_text_view.h"
#include "ct_dialogs.h"

CtActions::CtActions(CtMainWin* pCtMainWin)
 : _pCtMainWin{pCtMainWin}
 , _pCtConfig{pCtMainWin->get_ct_config()}
{
}

CtActions::~CtActions() = default;

bool CtActions::_is_there_selected_node_or_error()
{
    if (_pCtMainWin->curr_tree_iter()) return true;
    CtDialogs::warning_dialog(_("No Node is Selected"), *_pCtMainWin);
    return false;
}

bool CtActions::_is_tree_not_empty_or_error()
{
    if (not _pCtMainWin->get_tree_store().empty()) return true;
    CtDialogs::error_dialog(_("The Tree is Empty!"), *_pCtMainWin);
    return false;
}

bool CtActions::_is_there_document_or_error()
{
    return _pCtMainWin->has_document() or _is_tree_not_empty_or_error();
}

bool CtActions::_is_curr_node_not_read_only_or_error()
{
    if (not _pCtMainWin->page_is_read_only()) return true;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    const bool isLocked = treeIter and _pCtMainWin->get_protected_areas().is_locked(treeIter.get_node_id());
    CtDialogs::error_dialog(isLocked ? _("This Password Protected Area is Locked.") : _("The Selected Node is Read Only."), *_pCtMainWin);
    return false;
}

bool CtActions::_is_there_text_selection_or_error()
{
    if (not _is_there_selected_node_or_error()) return false;
    if (_active_view().get_buffer()->get_has_selection()) return true;
    CtDialogs::error_dialog(_("No Text is Selected."), *_pCtMainWin);
    return false;
}

