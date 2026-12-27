/*
 * ct_tool_strip.h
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

#pragma once

#include "ct_string.h"
#include <QFrame>
#include <QPointer>
#include <QTimer>
#include <QToolButton>
#include <QWidget>
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

class CtConfig;
class CtMainWin;
class QComboBox;
class QHBoxLayout;
class QLineEdit;
class QMenu;
class QStackedWidget;
class QTabBar;

// A button of the tool strip: an icon with its name below, or only the icon
class CtStripButton : public QToolButton
{
    Q_OBJECT
public:
    CtStripButton(const QIcon& icon, const CtString& label, int iconSize);

    // Shown as pressed: the text at the cursor has this format, the panel is visible...
    void set_on(bool on);
    bool is_on() const { return _isOn; }
    void set_label_visible(bool visible);
    bool is_label_visible() const { return _isLabelVisible; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
    // The height of a button that has its name below
    static int height_with_label(int iconSize);

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void initStyleOption(QStyleOptionToolButton* pOption) const override;

private:
    bool _isOn{false};
    bool _isLabelVisible{true};
};

// Some controls that belong together. They have three widths: with the names, only the icons, and one
// button that opens them in a small window
class CtStripGroup : public QWidget
{
    Q_OBJECT
public:
    enum class State { Labels, Icons, Closed };

    // The group that is left when there is not much room keeps its size longer when its priority is lower
    CtStripGroup(const QIcon& icon, const CtString& title, int iconSize, int priority);

    void  add_button(CtStripButton* pButton);
    void  add_widget(QWidget* pWidget);
    bool  is_empty() const { return _widgets.empty(); }
    int   get_priority() const { return _priority; }
    State get_state() const { return _state; }
    void  set_state(State state);
    // The widths of the controls themselves, not the ones that the layouts remember
    void  measure();
    int   width_of(State state) const { return _widths.at(static_cast<size_t>(state)); }
    void  open_popup();
    void  close_popup();
    QFrame* get_popup() const { return _pPopup; }
    CtStripButton* get_closed_button() const { return _pButton; }

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    void _show_labels(bool visible);

    const int                   _priority;
    QWidget*                    _pBody;
    QHBoxLayout*                _pBox;
    CtStripButton*              _pButton;
    std::vector<QWidget*>       _widgets;
    std::vector<CtStripButton*> _buttons;
    State                       _state{State::Labels};
    std::array<int, 3>          _widths{0, 0, 0};
    QPointer<QFrame>            _pPopup;
};

// What a tab shows. Its groups get the widths that fit in the window
class CtStripPage : public QWidget
{
    Q_OBJECT
public:
    explicit CtStripPage(int height);

    // Groups without controls must not be added
    void add_group(CtStripGroup* pGroup);
    const std::vector<CtStripGroup*>& get_groups() const { return _groups; }
    // After the controls, the font or the texts change
    void measure_again();
    QSize sizeHint() const override { return QSize{1, height()}; }
    QSize minimumSizeHint() const override { return QSize{1, height()}; }

protected:
    void resizeEvent(QResizeEvent* pEvent) override;

private:
    int  _width_of(const std::vector<CtStripGroup::State>& states) const;
    void _fit(int width);

    QHBoxLayout*               _pLayout;
    std::vector<CtStripGroup*> _groups;
    bool                       _isMeasured{false};
};

// The commands above the page: the File button, the last steps, the tabs with their buttons and the search
class CtToolStrip : public QWidget
{
    Q_OBJECT
public:
    using FillMenu = std::function<void(QMenu*)>;

    CtToolStrip(CtMainWin* pCtMainWin, const FillMenu& fUndoMenu, const FillMenu& fRedoMenu, const FillMenu& fRecentDocsMenu);

    // Again from the configuration: other buttons, icon size, font or colours
    void rebuild();
    void rebuild_file_menu();
    // Shows which formats the text at the cursor has, and which parts of the window are visible
    void update_states();
    // The same, when the cursor stops for a moment
    void update_states_later();

    // The tabs with the buttons that the user chooses: home, insert, nodes, view
    struct Tab { std::string id; CtString name; };
    static std::vector<Tab> get_tabs();
    static std::string*     get_ui_list(CtConfig* pCtConfig, const std::string& tabId);
    static const char*      get_default_ui_list(const std::string& tabId);
    // The short name of a command for its button
    static CtString         get_label(const std::string& commandId, const std::string& menuName);
    static constexpr std::array<int, 4> ICON_SIZES{16, 20, 24, 32}; // pixels

    std::string    get_current_tab() const;
    void           set_current_tab(const std::string& tabId);
    CtStripPage*   get_page(const std::string& tabId) const;
    // The first button of a command, null when it has none
    CtStripButton* get_button(const std::string& commandId) const;
    QTabBar*       get_tab_bar() const { return _pTabBar; }
    QLineEdit*     get_find_field() const { return _pFind; }
    QToolButton*   get_file_button() const { return _pFile; }
    // Only the tabs are shown while the buttons are hidden
    bool           is_page_visible() const;
    void           set_page_visible(bool visible);

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    bool event(QEvent* pEvent) override;
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    QIcon          _icon(const std::string& commandId, const std::string& image) const;
    CtStripButton* _new_button(const std::string& commandId, bool withLabel = true);
    CtStripButton* _new_menu_button(CtStripButton* pButton, const FillMenu& fFill, bool split);
    void           _build_top_row(QHBoxLayout* pRow);
    CtStripPage*   _new_page(const std::string& tabId);
    void           _build_page(const std::string& tabId, const std::string& uiList);
    QComboBox*     _new_style_combo();
    void           _place_find_field();
    void           _rebuild_later();
    void           _run(const std::string& commandId, QWidget* pButton);
    void           _give_focus_back();

    CtMainWin* const _pCtMainWin;
    CtConfig* const  _pCtConfig;
    const FillMenu   _fUndoMenu, _fRedoMenu, _fRecentDocsMenu;

    QWidget*        _pRoot{nullptr};
    QToolButton*    _pFile{nullptr};
    QTabBar*        _pTabBar{nullptr};
    QStackedWidget* _pPages{nullptr};
    QLineEdit*      _pFind{nullptr};
    CtStripButton*  _pFindButton{nullptr};
    QComboBox*      _pStyle{nullptr};
    std::map<std::string, CtStripPage*>                _pages;
    std::map<std::string, std::vector<CtStripButton*>> _buttons;
    bool _wasPageVisible{true};
    bool _isRebuildWaiting{false};
    QTimer _timerStates;
};
