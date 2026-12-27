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
    _show_menubar_or_tool_strip(_pCtConfig->menubarVisible, _pCtConfig->toolStripVisible);
    _pCtMainWin->window_title_update();
}

void CtActions::toggle_show_hide_tool_strip()
{
    _pCtConfig->toolStripVisible = not _pCtConfig->toolStripVisible;
    _show_menubar_or_tool_strip(_pCtConfig->toolStripVisible, _pCtConfig->menubarVisible);
}

// The one that is not hidden is the way back for who does not know the shortcut
void CtActions::_show_menubar_or_tool_strip(const bool changedIsVisible, bool& rOtherIsVisible)
{
    if (not changedIsVisible) rOtherIsVisible = true;
    _pCtMainWin->show_hide_menubar(_pCtConfig->menubarVisible);
    _pCtMainWin->show_hide_tool_strip(_pCtConfig->toolStripVisible);
    _pCtMainWin->get_tool_strip().update_states();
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

void CtActions::_toolbar_icons_size(const int change)
{
    const auto& sizes = CtToolStrip::ICON_SIZES;
    const auto it = std::find(sizes.begin(), sizes.end(), _pCtConfig->toolStripIconSize);
    const auto index = (it != sizes.end() ? it - sizes.begin() : 1) + change;
    if (index >= static_cast<std::ptrdiff_t>(sizes.size())) {
        CtDialogs::info_dialog(_("The Size of the Toolbar Icons is already at the Maximum Value."), *_pCtMainWin);
        return;
    }
    if (index < 0) {
        CtDialogs::info_dialog(_("The Size of the Toolbar Icons is already at the Minimum Value."), *_pCtMainWin);
        return;
    }
    _pCtConfig->toolStripIconSize = sizes.at(static_cast<size_t>(index));
    _pCtMainWin->apply_for_each_window([](CtMainWin* pWin) { pWin->menu_rebuild_tool_strip(); });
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
