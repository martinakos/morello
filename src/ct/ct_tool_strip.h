/*
 * ct_tool_strip.h
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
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
#include "ct_table_ops.h"
#include <QFrame>
#include <QPointer>
#include <QSizeF>
#include <QTimer>
#include <QToolButton>
#include <QWidget>
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

class CtChoiceBar;
class CtConfig;
class CtAnchoredWidget;
class CtImagePng;
class CtMainWin;
class CtTableRich;
class CtTextBuffer;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QSpinBox;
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
    // It can be used when its command can, and the page allows it too
    void set_command_enabled(bool enabled);
    void set_allowed(bool allowed);
    // What it does, and below it why it cannot be used now, when there is something to say
    void set_command_tool_tip(const QString& toolTip);
    void set_why_not_allowed(const QString& reason);
    void set_label_visible(bool visible);
    bool is_label_visible() const { return _isLabelVisible; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
    // The height of a button that has its name below
    static int height_with_label(int iconSize);
    // Of a button that also does something without its menu: where a click opens the menu. It has the arrow inside
    QRect arrow_area() const;

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void enterEvent(QEnterEvent* pEvent) override;
    void initStyleOption(QStyleOptionToolButton* pOption) const override;

private:
    QRect _icon_rect() const;
    void _paint_background(QPainter& painter) const;
    void _set_over_arrow(bool isOver);
    bool _isOverArrow{false}; // the mouse is where a click opens the menu
    bool _isOn{false};
    bool _isLabelVisible{true};
    bool _isCommandEnabled{true};
    bool _isAllowed{true};
    QString _commandToolTip;
    QString _whyNotAllowed;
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
    // What only tells something goes to the end of the strip. It is the first one that closes
    void add_information(CtStripGroup* pGroup);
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
    CtStripGroup*              _pInformation{nullptr}; // one of them
    bool                       _isMeasured{false};
};

// The commands above the page: the File button, the last steps, the tabs with their buttons and the search
class CtToolStrip : public QWidget
{
    Q_OBJECT
public:
    using FillMenu = std::function<void(QMenu*)>;

    CtToolStrip(CtMainWin* pCtMainWin, const FillMenu& fUndoMenu, const FillMenu& fRedoMenu, const FillMenu& fRecentDocsMenu, const FillMenu& fZoomMenu);

    // Again from the configuration: other buttons, icon size, font or colours
    void rebuild();
    void rebuild_file_menu();
    // Shows which formats the text at the cursor has, and which parts of the window are visible
    void update_states();
    // The same, when the cursor stops for a moment
    void update_states_later();
    // The tabs of the table where the cursor is and of the selected picture, and their values. Nothing changes while the strip has the focus
    void update_context();
    // A number that was typed is saved a moment later. Now, when something else is going to happen
    void save_waiting_value();
    // Called for each command of the program, also from a menu or a shortcut
    void before_command(const std::string& commandId);

    // The tabs with the buttons that the user chooses: home, insert, nodes, view. The lists also have the one of the File button: file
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
    QToolButton*   get_logo_button() const { return _pLogo; }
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
    CtStripButton* _new_list_button(const std::string& id, const std::string* pMenuItems);
    CtStripButton* _new_menu_button(CtStripButton* pButton, const FillMenu& fFill, bool split, QMenu* pMenu = nullptr);
    void           _build_top_row(QHBoxLayout* pRow);
    CtStripPage*   _new_page(const std::string& tabId);
    void           _build_page(const std::string& tabId, const std::string& uiList);
    QComboBox*     _new_style_combo();
    void           _place_find_field();
    void           _rebuild_later();
    void           _run(const std::string& commandId, QWidget* pButton);
    void           _give_focus_back();
    void           _close_group_of(QWidget* pWidget);
    void           _colour_tabs();

    // ---- The tabs of what the cursor is on (ct_tool_strip_objects.cc)
    static bool    _is_in(const QWidget* pWidget, const QWidget* pParent);
    bool           _has_focus() const;
    int            _tab_index(const std::string& tabId) const;
    void           _show_object_tab(const std::string& tabId, const CtString& name, bool visible);
    void           _find_objects_again();
    void           _show_object_values();
    CtStripGroup*  _new_object_group(const char* icon, const CtString& title, int priority);
    CtStripButton* _new_object_button(const char* id, const char* icon, const CtString& label, const CtString& toolTip, const std::function<void()>& fClick);
    CtStripButton* _new_object_menu_button(const char* id, const char* icon, const CtString& label, const FillMenu& fFill);
    CtStripButton* _add_command(CtStripGroup* pGroup, const char* commandId);
    void           _fill_command_menu(QMenu* pMenu, const std::string& uiList);
    QSpinBox*      _new_number(const char* id, int min, int max, const CtString& toolTip, const std::function<void(int)>& fChanged);
    void           _act_on_object(QWidget* pButton, const std::function<void()>& fAct);
    void           _save_later(const QWidget* pField, const std::function<void()>& fSave);
    std::function<void()> _take_waiting_value();
    void           _set_picture(CtImagePng* pPicture);
    void           _build_table_page();
    void           _build_picture_page();
    void           _picture_size_changed(const QSpinBox* pField, int value);
    void           _save_picture_size();
    // One value of a field in the unit that the user has chosen, and in pixels
    int            _picture_field_value(bool isWidth, double pixels) const;
    double         _picture_field_pixels(bool isWidth, int value) const;
    void           _show_picture_size();
    void           _set_picture_unit();
    static QLabel* _new_information_label(const char* id);
    void           _add_information(CtStripPage* pPage, const std::vector<QLabel*>& labels);
    void           _show_information(const std::string& tabId, QLabel* pLabel, const CtString& text);
    CtString       _text_state() const;
    void           _show_picture_values();
    void           _show_text_state();
    void           _table_number_changed(const QWidget* pField, const CtTableOps::PropsChange& change, const char* description);
    void           _table_set(QWidget* pButton, const std::function<void(CtTableOps::PropsChange& change, CtTableOps::PropsChange::Scope scope)>& fChange, const char* description);

    CtMainWin* const _pCtMainWin;
    CtConfig* const  _pCtConfig;
    const FillMenu   _fUndoMenu, _fRedoMenu, _fRecentDocsMenu, _fZoomMenu;

    QWidget*        _pRoot{nullptr};
    QToolButton*    _pLogo{nullptr};
    QToolButton*    _pFile{nullptr};
    QTabBar*        _pTabBar{nullptr};
    QStackedWidget* _pPages{nullptr};
    QLineEdit*      _pFind{nullptr};
    CtStripButton*  _pFindButton{nullptr};
    std::vector<QWidget*> _goButtons; // Back, Forward and the line after them
    QComboBox*      _pStyle{nullptr};
    QLabel*         _pNodeDates{nullptr};
    std::map<std::string, CtStripPage*>                _pages;
    std::map<std::string, std::vector<CtStripButton*>> _buttons;
    bool _wasPageVisible{true};
    bool _isRebuildWaiting{false};
    QTimer _timerStates;

    // What the cursor is on. An undo may put a new object in the same place
    std::weak_ptr<CtTextBuffer> _pObjectsPage;
    QPointer<CtTableRich>       _pTable;
    int                         _tableOffset{-1};
    QPointer<CtImagePng>        _pPicture;
    int                         _pictureOffset{-1};      // in the page, or in the cell of the table
    std::pair<int, int>         _pictureCell{-1, -1};
    std::vector<std::pair<QWidget*, bool>> _objectControls; // the second is true when it only reads
    struct TableControls {
        QComboBox*     pScope{nullptr};
        QSpinBox*      pWidth{nullptr};
        QSpinBox*      pHeight{nullptr};
        QSpinBox*      pBorder{nullptr};
        QToolButton*   pBorderColor{nullptr};
        CtStripButton* pWrap{nullptr};
        QLabel*        pDates{nullptr};
        std::map<std::string, CtStripButton*> hAlign, vAlign;
    } _table;
    int                   _tableScope{0};
    struct PictureControls {
        QSpinBox*      pWidth{nullptr};
        QSpinBox*      pHeight{nullptr};
        CtStripButton* pKeepShape{nullptr};
        CtStripButton* pCrop{nullptr};
        CtStripButton* pRemoveLink{nullptr};
        CtStripButton* pReadText{nullptr};
        CtStripButton* pShowText{nullptr};
        CtChoiceBar*   pUnit{nullptr};
        QLabel*        pAbout{nullptr};
        QLabel*        pDates{nullptr};
    } _picture;
    bool                  _keepShape{true};
    double                _pictureShape{1.};             // its width divided by its height
    QSizeF                _pictureSize;                  // in pixels, also while it waits to be saved
    QTimer                _timerReadText;
    std::function<bool()> _fIsReadingText;
    std::function<void()> _fWaiting;
    const QWidget*        _pWaitingField{nullptr};
    int64_t               _waitingNodeId{0};
    QTimer                _timerValue;
};
