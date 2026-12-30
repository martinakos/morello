/*
 * ct_pref_dlg.h
 *
 * Copyright 2009-2024 Giuseppe Penone <giuspen@gmail.com>
 * Copyright 2009-2024 Evgenii Gurianov <https://github.com/txe>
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

#include "ct_i18n.h"
#include "ct_string.h"
#include <QDialog>
#include <functional>
#include <set>
#include <string>
#include <vector>

class CtConfig;
class CtMainWin;
class CtMenu;
class QBoxLayout;
class QCheckBox;
class QGridLayout;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;

// The preferences, one page for each subject. A change is seen at once in all the windows, which can be used
// while this one is open
class CtPrefDlg : public QDialog
{
public:
    explicit CtPrefDlg(CtMainWin* pCtMainWin);

    static CtString question_reset() { return _("Are you sure to Reset to Default?"); }

    void show_page(int page);
    int get_page_count() const;

private:
    void _add_pages();
    void _add_page(const CtString& title, void (CtPrefDlg::*fill)(QVBoxLayout*));
    void _widen_for_pages();

    // ct_pref_dlg.cc
    void _page_text(QVBoxLayout* pPage);
    void _symbols(QVBoxLayout* pPage);
    void _page_tree(QVBoxLayout* pPage);
    void _page_misc(QVBoxLayout* pPage);
    void _page_timeline(QVBoxLayout* pPage);
    // ct_pref_dlg_format.cc
    void _page_format(QVBoxLayout* pPage);
    // ct_pref_dlg_menus.cc
    void _page_toolbar(QVBoxLayout* pPage);
    void _page_context_menus(QVBoxLayout* pPage);
    // ct_pref_dlg_kb_shortcuts.cc
    void _page_kb_shortcuts(QVBoxLayout* pPage);

    // What belongs together, below a title
    QVBoxLayout* _group(QBoxLayout* pPage, const CtString& title);
    QCheckBox* _check(QBoxLayout* pLayout, const CtString& text, bool& value, const std::function<void()>& after = {});
    QSpinBox* _spin(QBoxLayout* pLayout, const CtString& before, const CtString& after, int& value, int min, int max, const std::function<void()>& changed = {});
    QToolButton* _button(const char* icon, const CtString& toolTip);
    // Shows the colour that is in value, and asks for another one
    // The buttons are drawn again by _colourButtonsRefresh, for a value changed by another control
    QPushButton* _colour_button(std::string& value, const CtString& title, const std::function<void()>& after);
    void _fonts(QVBoxLayout* pPage);
    void _font_row(QGridLayout* pGrid, const char* icon, const CtString& label, CtString& font, int& resetSize, const char* defaultFont, bool* pUse = nullptr);

    void _for_each_window(const std::function<void(CtMainWin*)>& func);
    void _update_theme();
    void _theme(QVBoxLayout* pPage);
    void _theme_changed();
    // Once for each reason
    void _need_restart(const std::string& reason);

    CtMainWin* const      _pCtMainWin;
    CtMenu* const         _pCtMenu;
    CtConfig* const       _pConfig;
    QListWidget*          _pList{nullptr};
    QStackedWidget*       _pPages{nullptr};
    std::set<std::string> _restartReasons;
    std::vector<std::function<void()>> _colourButtonsRefresh;
};
