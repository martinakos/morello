/*
 * ct_actions_edit.cc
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
#include "ct_command_bridge.h"

void CtActions::requested_step_back()
{
    if (not _pCtMainWin->curr_tree_iter() or not _is_curr_node_not_read_only_or_error()) return;
    CtCommandBridge* pBridge = _pCtMainWin->get_command_bridge();
    if (not pBridge->canUndo()) return;
    pBridge->undo();
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
}

void CtActions::requested_step_ahead()
{
    if (not _pCtMainWin->curr_tree_iter() or not _is_curr_node_not_read_only_or_error()) return;
    CtCommandBridge* pBridge = _pCtMainWin->get_command_bridge();
    if (not pBridge->canRedo()) return;
    pBridge->redo();
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
}
