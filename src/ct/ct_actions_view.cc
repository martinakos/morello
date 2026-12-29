/*
 * ct_actions_view.cc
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
#include "ct_misc_utils.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_menu.h"
#include "ct_text_view.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include <QApplication>
#include <algorithm>

void CtActions::toggle_show_hide_tree()
{
    _pCtConfig->treeVisible = not _pCtConfig->treeVisible;
    _pCtMainWin->show_hide_tree_view(_pCtConfig->treeVisible);
    if (_pCtConfig->treeVisible) _pCtMainWin->get_tree_view().setFocus();
    else _pCtMainWin->get_text_view().setFocus();
}

void CtActions::toggle_show_hide_menubar()
{
    _pCtConfig->menubarVisible = not _pCtConfig->menubarVisible;
    _pCtMainWin->show_hide_menubar(_pCtConfig->menubarVisible);
    _pCtMainWin->get_tool_strip().update_states();
    _pCtMainWin->window_title_update();
}

void CtActions::toggle_show_hide_statusbar()
{
    _pCtConfig->statusbarVisible = not _pCtConfig->statusbarVisible;
    _pCtMainWin->show_hide_statusbar(_pCtConfig->statusbarVisible);
}

void CtActions::toggle_show_hide_tree_lines()
{
    _pCtConfig->treeLinesVisible = not _pCtConfig->treeLinesVisible;
    _pCtMainWin->show_hide_tree_lines();
}

void CtActions::toggle_show_hide_timeline_panel()
{
    if (not _pCtConfig->timelineEnabled) return;
    _pCtConfig->timelinePanelVisible = not _pCtConfig->timelinePanelVisible;
    _pCtMainWin->show_hide_timeline_panel(_pCtConfig->timelinePanelVisible);
    if (_pCtConfig->timelinePanelVisible) _pCtMainWin->get_timeline_panel()->refresh_names();
}

void CtActions::toggle_focus_tree_text()
{
    if (_pCtMainWin->get_tree_view().hasFocus()) _pCtMainWin->get_text_view().setFocus();
    else _pCtMainWin->get_tree_view().setFocus();
}

void CtActions::nodes_expand_all()
{
    _pCtMainWin->get_tree_view().expandAll();
}

void CtActions::nodes_collapse_all()
{
    _pCtMainWin->get_tree_view().collapseAll();
}

void CtActions::toggle_fullscreen()
{
    if (_pCtMainWin->isFullScreen()) {
        if (_pCtConfig->winIsMaximised) _pCtMainWin->showMaximized();
        else _pCtMainWin->showNormal();
    }
    else {
        _pCtMainWin->showFullScreen();
    }
}
