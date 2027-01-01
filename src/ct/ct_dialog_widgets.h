/*
 * ct_dialog_widgets.h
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

#include "ct_signal.h"
#include "ct_types.h"
#include <QToolButton>
#include <QLineEdit>
#include <QMenu>
#include <set>
#include <vector>

class QButtonGroup;

// A button that stays on, with the look of the ones of the tool strip
class CtToggleButton : public QToolButton
{
    Q_OBJECT
public:
    // icon: a line icon, such as "strip_filters". Empty: only the name. An empty name: only the icon
    CtToggleButton(const CtString& name, const std::string& icon, bool inChoiceBar = false);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void changeEvent(QEvent* pEvent) override;

private:
    void _make_icon();
    const std::string _icon;
    const bool        _inChoiceBar;
};

// The list of a button that shows one of its values: each one has its middle below the middle of the button
class CtValuesMenu : public QMenu
{
    Q_OBJECT
public:
    // isAbove: it opens upwards, also when there is room below the button
    CtValuesMenu(QWidget* pButton, bool isAbove);

protected:
    void showEvent(QShowEvent* pEvent) override;

private:
    const bool _isAbove;
};

// The words that are given to a node. Each one is in a box with a button to remove it, and the next one is written after them
class CtTagsField : public QWidget
{
    Q_OBJECT
public:
    // known: the tags to choose from
    CtTagsField(const CtString& tags, const std::set<CtString>& known);

    // With a space between them, as they are saved
    CtString   get_tags() const;
    QLineEdit* get_entry() const { return _pEntry; }
    void       add_tag(const QString& tag);
    void       remove_tag(int index);

    bool  hasHeightForWidth() const override { return true; }
    int   heightForWidth(int width) const override { return _place(width, false/*move*/); }
    QSize sizeHint() const override { return QSize{300, heightForWidth(std::max(300, width()))}; }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;

private:
    int  _place(int width, bool move) const; // the height
    void _tags_changed();
    void _show_known();

    const CtString               _original;
    const std::set<CtString>     _known;
    std::vector<QString>         _tags;
    std::vector<QWidget*>        _boxes;
    QLineEdit*                   _pEntry;
    QToolButton*                 _pList;
};

// Names in a row, and one of them is chosen. The arrow keys choose another one
class CtChoiceBar : public QWidget
{
    Q_OBJECT
public:
    // A vertical one is small, and its buttons share the height that it is given
    CtChoiceBar(const std::vector<CtString>& names, int chosen, Qt::Orientation orientation = Qt::Horizontal);

    int  get_chosen() const;
    // It does not emit the signal
    void set_chosen(int chosen);
    CtToggleButton* get_button(int index) const;
    // By the user
    CtSignal<void(int)>& signal_chosen() { return _signalChosen; }

protected:
    void paintEvent(QPaintEvent* pEvent) override;

private:
    QButtonGroup*       _pGroup;
    CtSignal<void(int)> _signalChosen;
};
