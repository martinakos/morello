/*
 * ct_tool_strip_objects.cc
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

#include "ct_tool_strip.h"
#include "ct_actions.h"
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_dialog_widgets.h"
#include "ct_image.h"
#include "ct_image_crop.h"
#include "ct_logging.h"
#include "ct_main_win.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_ocr.h"
#include "ct_style.h"
#include "ct_table.h"
#include "ct_text_view.h"
#include <QApplication>
#include <QComboBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QSpinBox>
#include <QTabBar>
#include <cmath>
#include <optional>

namespace {

using PropsChange = CtTableOps::PropsChange;
using Scope = CtTableOps::PropsChange::Scope;

constexpr int ROW_SPACING{2};         // between the two rows of small controls
constexpr int SMALL_ICON_SIZE{16};

const char* const TAB_TABLE{"table"};
const char* const TAB_PICTURE{"picture"};

// These only read the page
bool is_for_reading(const std::string& commandId)
{
    return vec::exists(std::vector<std::string>{"copy_rich", "copy_plain", "table_copy", "table_row_copy", "table_column_copy", "table_export", "img_copy", "img_save", "fmt_clone"}, commandId);
}

// In a page that is read only these cannot be used
bool changes_the_page(const std::string& commandId)
{
    for (const char* prefix : {"cut_", "paste_", "case_", "fmt_", "handle_", "insert_", "table_", "img_"}) {
        if (str::startswith(commandId, prefix)) return not is_for_reading(commandId);
    }
    return false;
}

// A number that is saved while it is typed. The keys of the commands go to the commands
class NumberField : public QSpinBox
{
public:
    std::function<void(bool isConfirmed)> onEnd; // Enter or Escape
    std::function<void()> onFocusOut;

    // The value is then in tenths of one per cent
    void set_percentage(const bool on) {
        const QSignalBlocker blocker{this};
        _isPercentage = on;
        setSingleStep(on ? 10 : 1);
        setSuffix(on ? "%" : "");
    }

protected:
    QString textFromValue(const int value) const override {
        return _isPercentage ? _number_locale().toString(value / 10., 'f', 0 == value % 10 ? 0 : 1) : QSpinBox::textFromValue(value);
    }
    int valueFromText(const QString& text) const override {
        return _isPercentage ? static_cast<int>(std::lround(_percentage_of(text).value_or(0.) * 10.)) : QSpinBox::valueFromText(text);
    }
    QValidator::State validate(QString& text, int& pos) const override {
        if (not _isPercentage) return QSpinBox::validate(text, pos);
        const std::optional<double> percentage = _percentage_of(text);
        if (not percentage) return QString{text}.remove('%').trimmed().isEmpty() ? QValidator::Intermediate : QValidator::Invalid;
        const double value = std::round(*percentage * 10.);
        return value > maximum() or value < 0. ? QValidator::Invalid : value < minimum() ? QValidator::Intermediate : QValidator::Acceptable;
    }
    bool event(QEvent* pEvent) override {
        if (QEvent::ShortcutOverride == pEvent->type()) {
            const auto pKey = static_cast<QKeyEvent*>(pEvent);
            const bool isWithModifier = pKey->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
            const bool isOfField = pKey->matches(QKeySequence::Copy) or pKey->matches(QKeySequence::Cut) or
                                   pKey->matches(QKeySequence::Paste) or pKey->matches(QKeySequence::SelectAll);
            if (isWithModifier and not isOfField) {
                pEvent->ignore();
                return false;
            }
        }
        return QSpinBox::event(pEvent);
    }
    void keyPressEvent(QKeyEvent* pEvent) override {
        const bool isEnter = Qt::Key_Return == pEvent->key() or Qt::Key_Enter == pEvent->key();
        if (not isEnter and Qt::Key_Escape != pEvent->key()) {
            QSpinBox::keyPressEvent(pEvent);
            return;
        }
        pEvent->accept();
        if (isEnter) interpretText();
        onEnd(isEnter);
    }
    void focusInEvent(QFocusEvent* pEvent) override {
        QSpinBox::focusInEvent(pEvent);
        // after the click has placed the cursor: what is typed takes the place of the number
        if (Qt::MouseFocusReason == pEvent->reason()) QMetaObject::invokeMethod(this, [this]() { selectAll(); }, Qt::QueuedConnection);
    }
    void focusOutEvent(QFocusEvent* pEvent) override {
        QSpinBox::focusOutEvent(pEvent);
        onFocusOut();
    }
    void wheelEvent(QWheelEvent* pEvent) override {
        // the mouse may only be passing by
        if (hasFocus()) QSpinBox::wheelEvent(pEvent);
        else pEvent->ignore();
    }
    // Tab goes round the numbers of the tab
    bool focusNextPrevChild(const bool next) override {
        const QWidget* pPage = this;
        while (pPage and not qobject_cast<const CtStripPage*>(pPage)) pPage = pPage->parentWidget();
        if (not pPage) return false;
        QList<QSpinBox*> fields = pPage->findChildren<QSpinBox*>();
        fields.removeIf([](const QSpinBox* pField) { return not pField->isVisible() or not pField->isEnabled(); });
        const qsizetype index = fields.indexOf(this);
        if (index < 0 or fields.size() < 2) return false;
        QSpinBox* const pNext = fields.at((index + (next ? 1 : fields.size() - 1)) % fields.size());
        pNext->setFocus(Qt::TabFocusReason);
        pNext->selectAll();
        return true;
    }

private:
    QLocale _number_locale() const {
        QLocale numbers = locale();
        numbers.setNumberOptions(QLocale::OmitGroupSeparator);
        return numbers;
    }
    // with a point or with a comma, in all languages
    std::optional<double> _percentage_of(QString text) const {
        bool ok{false};
        const double value = text.remove('%').trimmed().replace(_number_locale().decimalPoint(), ".").replace(',', '.').toDouble(&ok);
        return ok and std::isfinite(value) ? std::optional<double>{value} : std::nullopt;
    }

    bool _isPercentage{false};
};

// Shows a colour, and opens the window to choose another one
class ColourField : public QToolButton
{
public:
    explicit ColourField(const char* id) {
        setObjectName(id);
        setFocusPolicy(Qt::NoFocus);
    }
    void set_colour(const QColor& colour) {
        if (colour == _colour) return;
        _colour = colour;
        update();
    }
    QColor get_colour() const { return _colour; }

protected:
    void paintEvent(QPaintEvent*) override {
        const CtStyleColours& colours = CtStyleColours::get(palette());
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(isEnabled() and underMouse() ? colours.accent : colours.fieldLine);
        painter.setBrush(colours.field);
        painter.drawRoundedRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5), 4., 4.);
        if (not isEnabled()) painter.setOpacity(0.4);
        painter.setPen(colours.line);
        painter.setBrush(_colour);
        painter.drawRoundedRect(QRectF{rect()}.adjusted(4.5, 4.5, -4.5, -4.5), 2., 2.);
    }

private:
    QColor _colour{Qt::black};
};

// The space of a button with its name, for two rows of small controls
int small_height(const int iconSize)
{
    return (CtStripButton::height_with_label(iconSize) - ROW_SPACING) / 2;
}

QWidget* two_rows(const std::vector<std::vector<QWidget*>>& rows, const int height, const int spacing)
{
    auto pWidget = new QWidget;
    auto pGrid = new QGridLayout{pWidget};
    pGrid->setContentsMargins(3, 0, 3, 0);
    pGrid->setHorizontalSpacing(spacing);
    pGrid->setVerticalSpacing(ROW_SPACING);
    for (size_t row = 0; row < rows.size(); ++row) {
        for (size_t col = 0; col < rows[row].size(); ++col) {
            rows[row][col]->setFixedHeight(height);
            pGrid->addWidget(rows[row][col], static_cast<int>(row), static_cast<int>(col));
        }
    }
    return pWidget;
}

QLabel* field_label(const CtString& text)
{
    auto pLabel = new QLabel{text};
    pLabel->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    return pLabel;
}

void set_number(QSpinBox* pField, const int value)
{
    if (value == pField->value()) return;
    const QSignalBlocker blocker{pField};
    pField->setValue(value);
    if (pField->hasFocus()) pField->selectAll();
}

// The picture that is selected on its own
CtImagePng* selected_picture(const CtTextView* pView)
{
    CtTextIter start, end;
    if (not pView or not pView->get_buffer() or not pView->get_buffer()->get_selection_bounds(start, end) or 1 != end.get_offset() - start.get_offset()) return nullptr;
    return dynamic_cast<CtImagePng*>(get_anchored_widget(start));
}

} // namespace

// ---- Which tabs there are

/*static*/ bool CtToolStrip::_is_in(const QWidget* pWidget, const QWidget* pParent)
{
    // also in the small window of a group, or in the list of a combo box
    while (pWidget and pWidget != pParent) pWidget = pWidget->parentWidget();
    return pWidget;
}

bool CtToolStrip::_has_focus() const
{
    return _is_in(QApplication::focusWidget(), this);
}

int CtToolStrip::_tab_index(const std::string& tabId) const
{
    for (int i = 0; i < _pTabBar->count(); ++i) {
        if (_pTabBar->tabData(i).toString().toStdString() == tabId) return i;
    }
    return -1;
}

void CtToolStrip::_show_object_tab(const std::string& tabId, const CtString& name, const bool visible)
{
    const int index = _tab_index(tabId);
    if (visible == (index >= 0)) return;
    if (visible) {
        // the table is always before the picture
        const int place = TAB_TABLE == tabId and _tab_index(TAB_PICTURE) >= 0 ? _tab_index(TAB_PICTURE) : _pTabBar->count();
        _pTabBar->setTabData(_pTabBar->insertTab(place, name), QString::fromStdString(tabId));
    }
    else {
        if (index == _pTabBar->currentIndex()) set_current_tab(get_tabs().front().id);
        _pTabBar->removeTab(index);
    }
    _colour_tabs();
    _place_find_field();
}

void CtToolStrip::update_context()
{
    const CtTextBufferPtr pPage = _pCtMainWin->curr_buffer();
    QWidget* const pFocus = QApplication::focusWidget();
    // A menu, another window and the strip itself do not change what the cursor is on
    const bool isInWindow = pFocus and pFocus->window() == _pCtMainWin and not _has_focus();
    if (isInWindow or pPage != _pObjectsPage.lock()) {
        auto pView = isInWindow ? dynamic_cast<CtTextView*>(pFocus) : nullptr;
        auto pTable = pView and pView->is_table_cell() ? dynamic_cast<CtTableRich*>(pView->parentWidget()) : nullptr;
        if (pTable and pTable->get_parent_buffer() != pPage) pTable = nullptr;
        _pObjectsPage = pPage;
        _pTable = pTable;
        _tableOffset = pTable ? pTable->getOffset() : -1;
        const bool isInPage = pTable or pView == &_pCtMainWin->get_text_view();
        _set_picture(isInPage ? selected_picture(pView) : nullptr);
        _pictureCell = pTable ? std::make_pair(static_cast<int>(pTable->current_row()), static_cast<int>(pTable->current_column())) : std::make_pair(-1, -1);
    }
    else _find_objects_again();
    _show_object_tab(TAB_TABLE, _("Table"), _pTable);
    _show_object_tab(TAB_PICTURE, _("Picture"), _pPicture);
    _show_object_values();
}

// After an undo that has made them again
void CtToolStrip::_find_objects_again()
{
    const CtTextBufferPtr pPage = _pObjectsPage.lock();
    if (not pPage) return;
    if (_tableOffset >= 0 and not _pTable) {
        _pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pPage->get_iter_at_offset(_tableOffset)));
        if (not _pTable) _tableOffset = -1;
    }
    if (_pictureOffset >= 0 and not _pPicture) {
        const auto [row, col] = _pictureCell;
        const CtTextBufferPtr pBuffer = row < 0 ? pPage : _pTable ? _pTable->get_cell_buffer(static_cast<size_t>(row), static_cast<size_t>(col)) : CtTextBufferPtr{};
        _set_picture(pBuffer ? dynamic_cast<CtImagePng*>(get_anchored_widget(pBuffer->get_iter_at_offset(_pictureOffset))) : nullptr);
    }
}

void CtToolStrip::_set_picture(CtImagePng* pPicture)
{
    _pictureOffset = pPicture ? pPicture->getOffset() : -1;
    if (pPicture == _pPicture) return;
    if (_pPicture and _picture.pShowText and _picture.pShowText->is_on()) _pPicture->clear_ocr_highlight();
    if (_picture.pShowText) _picture.pShowText->set_on(false);
    _pPicture = pPicture;
    _fIsReadingText = nullptr;
    _timerReadText.stop();
}

// To the cell or the page where it was before the strip took it
void CtToolStrip::_give_focus_back()
{
    if (not _has_focus()) return;
    _find_objects_again();
    if (_pTable) _pTable->grab_focus();
    else _pCtMainWin->get_text_view().setFocus();
    // a cell selects nothing while it does not have the focus
    if (_pPicture) _pPicture->select_in_text();
}

// ---- Numbers that wait to be saved

void CtToolStrip::_save_later(const QWidget* pField, const std::function<void()>& fSave)
{
    if (pField != _pWaitingField) save_waiting_value();
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    if (not treeIter) return;
    _pWaitingField = pField;
    _waitingNodeId = treeIter.get_node_id();
    _fWaiting = fSave;
    _timerValue.start();
    // Save is disabled while nothing has changed, and it must work at once
    _pCtMainWin->get_ct_menu().set_sensitive("ct_save", true);
}

std::function<void()> CtToolStrip::_take_waiting_value()
{
    _timerValue.stop();
    _pWaitingField = nullptr;
    std::function<void()> fSave;
    std::swap(fSave, _fWaiting);
    return fSave;
}

void CtToolStrip::save_waiting_value()
{
    const std::function<void()> fSave = _take_waiting_value();
    if (not fSave) return;
    const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
    if (not treeIter or treeIter.get_node_id() != _waitingNodeId) {
        ctlog::warn("{}: another page", __FUNCTION__);
        return;
    }
    fSave();
    _pCtMainWin->get_ct_menu().set_sensitive("ct_save", _pCtMainWin->get_file_save_needed());
    // Another cell may have the focus already: what is typed there has to be a step
    auto pView = dynamic_cast<CtTextView*>(QApplication::focusWidget());
    if (pView and pView->is_table_cell() and pView->window() == _pCtMainWin) _pCtMainWin->view_got_focus(*pView);
    update_states_later();
}

void CtToolStrip::before_command(const std::string& commandId)
{
    save_waiting_value();
    // these do not need the cursor, and more numbers may follow
    const bool isWithField = "act_undo" == commandId or "act_redo" == commandId or "ct_save" == commandId;
    if (not isWithField and _has_focus()) {
        _give_focus_back();
        if (_pTable) _pCtMainWin->get_ct_actions()->curr_table_anchor = _pTable;
        if (_pPicture) _pCtMainWin->get_ct_actions()->curr_image_anchor = _pPicture;
    }
    update_states_later();
}

// ---- Controls

CtStripGroup* CtToolStrip::_new_object_group(const char* icon, const CtString& title, const int priority)
{
    return new CtStripGroup{_icon(icon, ""), title, _pCtConfig->toolStripIconSize, priority};
}

CtStripButton* CtToolStrip::_new_object_button(const char* id, const char* icon, const CtString& label, const CtString& toolTip, const std::function<void()>& fClick)
{
    auto pButton = new CtStripButton{_icon(icon, ""), label, _pCtConfig->toolStripIconSize};
    pButton->setObjectName(id);
    pButton->setToolTip(toolTip);
    if (fClick) connect(pButton, &QToolButton::clicked, this, fClick);
    _objectControls.emplace_back(pButton, false);
    return pButton;
}

CtStripButton* CtToolStrip::_new_object_menu_button(const char* id, const char* icon, const CtString& label, const FillMenu& fFill)
{
    CtStripButton* const pButton = _new_object_button(id, icon, label, label, nullptr);
    return _new_menu_button(pButton, fFill, false/*split*/);
}

CtStripButton* CtToolStrip::_add_command(CtStripGroup* pGroup, const char* commandId)
{
    CtStripButton* const pButton = _new_button(commandId);
    if (not pButton) return nullptr;
    pGroup->add_button(pButton);
    _objectControls.emplace_back(pButton, is_for_reading(commandId));
    return pButton;
}

// The entries of the menu of a button. When the page cannot change, the ones that change it cannot be used
void CtToolStrip::_fill_command_menu(QMenu* pMenu, const std::string& uiList)
{
    const bool canChange = not _pCtMainWin->page_is_read_only();
    CtMenu& ctMenu = _pCtMainWin->get_ct_menu();
    CtMenu::for_each_ui_item(uiList, [&](const std::string& item, const std::string* pSubItems) {
        if (pSubItems) {
            QMenu* const pSubMenu = ctMenu.new_submenu(pMenu, item);
            _fill_command_menu(pSubMenu, *pSubItems);
            if (pSubMenu->isEmpty()) delete pSubMenu;
            else pMenu->addMenu(pSubMenu);
            return;
        }
        if ("separator" == item) {
            pMenu->addSeparator();
            return;
        }
        if (str::startswith(item, CtMenu::MOVE_TO_PARENT)) {
            QAction* const pEntry = pMenu->addAction(CtIcons::command_icon("ct_go-jump"), CtMenu::escape_mnemonic(CtMenu::move_to_parent_text(item)));
            connect(pEntry, &QAction::triggered, this, [this, item, pButton = pMenu->parentWidget()]() { _act_on_object(pButton, [this, item]() { _pCtMainWin->get_ct_menu().move_to_parent(item); }); });
            return;
        }
        const CtMenuAction* const pCommand = ctMenu.find_action(item);
        if (not pCommand or not pCommand->pAction) return;
        QString text = CtMenu::mnemonic_to_qt(pCommand->name);
        const CtString shortcut = ctMenu.get_shortcut_text(item);
        if (not shortcut.empty()) text += "\t" + shortcut;
        QAction* const pEntry = pMenu->addAction(CtIcons::command_icon(pCommand->image, item), text);
        pEntry->setObjectName(QString::fromStdString(item));
        pEntry->setEnabled(pCommand->pAction->isEnabled() and (canChange or not changes_the_page(item)));
        connect(pEntry, &QAction::triggered, this, [this, item, pButton = pMenu->parentWidget()]() { _run(item, pButton); });
    });
}

QSpinBox* CtToolStrip::_new_number(const char* id, const int min, const int max, const CtString& toolTip, const std::function<void(int)>& fChanged)
{
    auto pField = new NumberField;
    pField->setObjectName(id);
    pField->setRange(min, max);
    pField->setFocusPolicy(Qt::ClickFocus);
    pField->setToolTip(toolTip);
    pField->setAccessibleName(toolTip);
    connect(pField, qOverload<int>(&QSpinBox::valueChanged), this, fChanged);
    pField->onEnd = [this, pField](const bool isConfirmed) {
        if (isConfirmed) save_waiting_value();
        else if (_take_waiting_value()) _pCtMainWin->get_ct_menu().set_sensitive("ct_save", _pCtMainWin->get_file_save_needed());
        _close_group_of(pField);
        _give_focus_back();
        update_states();
    };
    pField->onFocusOut = [this]() {
        // A click may be on the object that is going to change, and it has to arrive first
        if (dynamic_cast<CtTextView*>(QApplication::focusWidget())) QMetaObject::invokeMethod(this, [this]() { save_waiting_value(); }, Qt::QueuedConnection);
        else save_waiting_value();
    };
    _objectControls.emplace_back(pField, false);
    return pField;
}

void CtToolStrip::_act_on_object(QWidget* pButton, const std::function<void()>& fAct)
{
    save_waiting_value();
    _close_group_of(pButton);
    _give_focus_back();
    update_context(); // the cursor may have moved a moment ago
    if (_pTable) _pCtMainWin->get_ct_actions()->curr_table_anchor = _pTable;
    if (_pPicture) _pCtMainWin->get_ct_actions()->curr_image_anchor = _pPicture;
    const QPointer<CtToolStrip> pThis{this}; // the command may close the window
    fAct();
    if (pThis) update_states();
}

// ---- Table

void CtToolStrip::_table_number_changed(const QWidget* pField, const PropsChange& change, const char* description)
{
    _find_objects_again(); // an undo a moment ago
    if (not _pTable) return;
    _save_later(pField, [this, pTable = _pTable, row = _pTable->current_row(), col = _pTable->current_column(), change, description]() {
        if (not pTable) return;
        pTable->set_current_row_column(row, col);
        _pCtMainWin->get_ct_actions()->curr_table_anchor = pTable;
        _pCtMainWin->get_ct_actions()->table_set_props(change, description, true/*keep_focus*/);
    });
}

void CtToolStrip::_table_set(QWidget* pButton, const std::function<void(PropsChange&, Scope)>& fChange, const char* description)
{
    _act_on_object(pButton, [this, &fChange, description]() {
        if (not _pTable) return;
        PropsChange change;
        fChange(change, static_cast<Scope>(_tableScope));
        _pCtMainWin->get_ct_actions()->table_set_props(change, description, false/*keep_focus*/);
    });
}

void CtToolStrip::_build_table_page()
{
    CtStripPage* const pPage = _new_page(TAB_TABLE);
    const int rowHeight = small_height(_pCtConfig->toolStripIconSize);

    CtStripGroup* pGroup = _new_object_group("table_row_add", _("Rows"), 2);
    (void)_add_command(pGroup, "table_row_add");
    (void)_add_command(pGroup, "table_column_add");
    const auto f_menu = [this, &pGroup](const char* id, const char* icon, const CtString& label, const char* commands) {
        CtStripButton* const pButton = _new_object_menu_button(id, icon, label, [this, commands](QMenu* pMenu) { _fill_command_menu(pMenu, commands); });
        _objectControls.back().second = true; // it has a command to copy, or its entries are disabled
        pGroup->add_button(pButton);
    };
    f_menu("strip_table_row", "strip_row", _("Row"), "table_row_cut,table_row_copy,table_row_paste,separator,table_row_up,table_row_down,separator,table_row_delete");
    f_menu("strip_table_column", "strip_column", _("Column"),
           "table_column_cut,table_column_copy,table_column_paste,separator,table_column_left,table_column_right,separator,table_column_delete");
    pPage->add_group(pGroup);

    pGroup = _new_object_group("strip_width", _("Size"), 1);
    _table.pScope = new QComboBox;
    _table.pScope->setObjectName("strip_table_scope");
    _table.pScope->setFocusPolicy(Qt::NoFocus);
    _table.pScope->setToolTip(_("The cells that change"));
    for (const auto& [name, scope] : std::vector<std::pair<CtString, Scope>>{{_("Cell"), Scope::Cell}, {_("Row"), Scope::Row}, {_("Column"), Scope::Column}, {_("Table"), Scope::Table}}) {
        _table.pScope->addItem(name, static_cast<int>(scope));
    }
    _table.pScope->setCurrentIndex(std::max(0, _table.pScope->findData(_tableScope)));
    _tableScope = _table.pScope->currentData().toInt();
    connect(_table.pScope, &QComboBox::activated, this, [this]() {
        save_waiting_value();
        _tableScope = _table.pScope->currentData().toInt();
    });
    _objectControls.emplace_back(_table.pScope, false);
    pGroup->add_widget(two_rows({{field_label(_("Apply to:"))}, {_table.pScope}}, rowHeight, 6));
    // A width is of a column or of the table, and a height is of a row or of the table
    _table.pWidth = _new_number("strip_table_width", 1, 10000, _("Column Width"), [this](const int value) {
        PropsChange change;
        change.colWidthScope = Scope::Table == static_cast<Scope>(_tableScope) ? Scope::Table : Scope::Column;
        change.colWidth = value;
        _table_number_changed(_table.pWidth, change, "Column width");
    });
    _table.pHeight = _new_number("strip_table_height", 0, 2000, _("Row Height"), [this](const int value) {
        PropsChange change;
        change.rowHeightScope = Scope::Table == static_cast<Scope>(_tableScope) ? Scope::Table : Scope::Row;
        change.rowHeight = value;
        _table_number_changed(_table.pHeight, change, "Row height");
    });
    pGroup->add_widget(two_rows({{field_label(_("Width")), _table.pWidth}, {field_label(_("Height")), _table.pHeight}}, rowHeight, 6));
    pPage->add_group(pGroup);

    pGroup = _new_object_group("strip_middle", _("Align"), 3);
    const auto f_align = [&](const char* icon, const CtString& name, const char* value, const bool isHorizontal) {
        CtStripButton* const pButton = _new_object_button((std::string{"strip_table_"} + value).c_str(), icon, name, name, nullptr);
        pButton->set_label_visible(false);
        pButton->setIconSize(QSize{SMALL_ICON_SIZE, SMALL_ICON_SIZE});
        connect(pButton, &QToolButton::clicked, this, [this, pButton, value, isHorizontal]() {
            _table_set(pButton, [value, isHorizontal](PropsChange& change, const Scope scope) {
                (isHorizontal ? change.hAlignScope : change.vAlignScope) = scope;
                (isHorizontal ? change.hAlign : change.vAlign) = value;
            }, "Align cells");
        });
        (isHorizontal ? _table.hAlign : _table.vAlign)[value] = pButton;
        return pButton;
    };
    pGroup->add_widget(two_rows({{f_align("ct_justify-left", _("Left"), "left", true), f_align("ct_justify-center", _("Center"), "center", true), f_align("ct_justify-right", _("Right"), "right", true)},
                                 {f_align("strip_top", _("Top"), "top", false), f_align("strip_middle", _("Middle"), "middle", false), f_align("strip_bottom", _("Bottom"), "bottom", false)}},
                                rowHeight, 1));
    _table.pWrap = _new_object_button("strip_table_wrap", "ct_wrap", _("Wrap"), _("Wrap text"), nullptr);
    connect(_table.pWrap, &QToolButton::clicked, this, [this]() {
        const bool wrap = not _table.pWrap->is_on();
        _table_set(_table.pWrap, [wrap](PropsChange& change, const Scope scope) {
            change.wrapScope = scope;
            change.wrap = wrap;
        }, "Wrap text of cells");
    });
    pGroup->add_button(_table.pWrap);
    pPage->add_group(pGroup);

    pGroup = _new_object_group("strip_border", _("Border"), 4);
    _table.pBorder = _new_number("strip_table_border", 0, 10, _("Border Width"), [this](const int value) {
        PropsChange change;
        change.borderWidthScope = static_cast<Scope>(_tableScope);
        change.borderWidth = value;
        _table_number_changed(_table.pBorder, change, "Border width");
    });
    auto pBorderColor = new ColourField{"strip_table_border_color"};
    pBorderColor->setToolTip(_("Border Color"));
    pBorderColor->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(pBorderColor, &QToolButton::clicked, this, [this, pBorderColor]() {
        CtString colour{pBorderColor->get_colour().name()};
        _close_group_of(pBorderColor);
        if (CtDialogs::CtPickDlgState::SELECTED != CtDialogs::colour_pick_dialog(_pCtMainWin, _("Border Color"), colour, false/*allow_remove_colour*/)) return;
        _table_set(pBorderColor, [&colour](PropsChange& change, const Scope scope) {
            change.borderColorScope = scope;
            change.borderColor = colour;
        }, "Border color");
    });
    _table.pBorderColor = pBorderColor;
    _objectControls.emplace_back(pBorderColor, false);
    pGroup->add_widget(two_rows({{field_label(_("Border")), _table.pBorder}, {field_label(_("Color")), pBorderColor}}, rowHeight, 6));
    CtStripButton* const pFill = _new_object_menu_button("strip_table_fill", "strip_fill", _("Fill"), nullptr);
    pFill->setToolTip(_("Background Color"));
    const auto f_fill = [this, pFill](const CtString& colour) {
        _table_set(pFill, [&colour](PropsChange& change, const Scope scope) {
            change.bgScope = scope;
            change.bgColor = colour;
        }, colour.empty() ? "Remove color of cells" : "Color of cells");
    };
    QMenu* const pFillMenu = pFill->menu();
    pFillMenu->addAction(CtIcons::command_icon("ct_color_bg"), CtMenu::escape_mnemonic(_("Background Color") + CtString{"..."}), this, [this, f_fill]() {
        if (not _pTable) return;
        CtString colour = get_cell_bg_color(_pTable->getTableStyle(), _pTable->current_row(), _pTable->current_column());
        if (CtDialogs::CtPickDlgState::SELECTED == CtDialogs::colour_pick_dialog(_pCtMainWin, _("Background Color"), colour, false/*allow_remove_colour*/)) f_fill(colour);
    })->setObjectName("strip_table_fill_choose");
    pFillMenu->addAction(CtIcons::command_icon("ct_clear"), _("No Fill"), this, [f_fill]() { f_fill(""); })->setObjectName("strip_table_fill_none");
    pGroup->add_button(pFill);
    pPage->add_group(pGroup);

    pGroup = _new_object_group("strip_table", _("Table"), 5);
    f_menu("strip_table_sort", "strip_sort", _("Sort"), "table_rows_sort_ascending,table_rows_sort_descending");
    CtStripButton* const pMore = _new_object_menu_button("strip_table_more", "strip_table", _("Table"), [this](QMenu* pMenu) {
        _fill_command_menu(pMenu, "table_cut,table_copy,table_export,separator,table_delete");
    });
    _objectControls.back().second = true; // it has commands that only read
    pGroup->add_button(pMore);
    pPage->add_group(pGroup);

    _table.pDates = _new_information_label("strip_table_dates");
    _add_information(pPage, {_table.pDates});
}

// ---- Picture

void CtToolStrip::_picture_size_changed(const QSpinBox* pField, const int value)
{
    if (not _pPicture) {
        _find_objects_again(); // an undo a moment ago
        if (not _pPicture) return;
        _show_picture_values();
    }
    const bool isWidth = pField == _picture.pWidth;
    const double pixels = _picture_field_pixels(isWidth, value);
    if (isWidth) _pictureSize.setWidth(pixels);
    else _pictureSize.setHeight(pixels);
    if (_keepShape) {
        const double other = isWidth ? pixels / _pictureShape : pixels * _pictureShape;
        if (isWidth) _pictureSize.setHeight(other);
        else _pictureSize.setWidth(other);
        QSpinBox* const pOther = isWidth ? _picture.pHeight : _picture.pWidth;
        const QSignalBlocker blocker{pOther};
        pOther->setValue(_picture_field_value(not isWidth, other));
    }
    // the two fields are one value
    _save_later(_picture.pWidth, [this, pPicture = _pPicture, size = _pictureSize.toSize().expandedTo(QSize{1, 1})]() {
        if (not pPicture) return;
        CtActions* const pActions = _pCtMainWin->get_ct_actions();
        pActions->curr_image_anchor = pPicture;
        pActions->image_set_size(size);
        // the page has a new object for it
        if (pActions->curr_image_anchor) _set_picture(pActions->curr_image_anchor);
        CtCommandBridge* const pBridge = _pCtMainWin->get_command_bridge();
        if (_has_focus() and pBridge->isTrackingRichCell()) pBridge->endWidgetEdit();
    });
}

int CtToolStrip::_picture_field_value(const bool isWidth, const double pixels) const
{
    if (_pCtConfig->imageSizeUnitPixels) return qRound(pixels);
    const QSize orig = _pPicture->get_orig_size();
    return qRound(1000. * pixels / std::max(1, isWidth ? orig.width() : orig.height()));
}

double CtToolStrip::_picture_field_pixels(const bool isWidth, const int value) const
{
    if (_pCtConfig->imageSizeUnitPixels) return value;
    const QSize orig = _pPicture->get_orig_size();
    return value / 1000. * (isWidth ? orig.width() : orig.height());
}

void CtToolStrip::_set_picture_unit()
{
    for (QSpinBox* pSpin : {_picture.pWidth, _picture.pHeight}) {
        auto pField = static_cast<NumberField*>(pSpin);
        // room for both units: the buttons beside it do not move
        for (const bool isPercentage : {_pCtConfig->imageSizeUnitPixels, not _pCtConfig->imageSizeUnitPixels}) {
            pField->set_percentage(isPercentage);
            pField->setMinimumWidth(std::max(pField->minimumWidth(), pField->sizeHint().width()));
        }
    }
}

void CtToolStrip::_build_picture_page()
{
    CtStripPage* const pPage = _new_page(TAB_PICTURE);
    CtActions* const pActions = _pCtMainWin->get_ct_actions();

    CtStripGroup* pGroup = _new_object_group("strip_width", _("Size"), 1);
    _picture.pWidth = _new_number("strip_picture_width", 1, 10000, _("Width"), [this](const int value) { _picture_size_changed(_picture.pWidth, value); });
    _picture.pHeight = _new_number("strip_picture_height", 1, 10000, _("Height"), [this](const int value) { _picture_size_changed(_picture.pHeight, value); });
    pGroup->add_widget(two_rows({{field_label(_("Width")), _picture.pWidth}, {field_label(_("Height")), _picture.pHeight}}, small_height(_pCtConfig->toolStripIconSize), 6));
    _set_picture_unit();
    _picture.pUnit = new CtChoiceBar{{CtString{"px"}, CtString{"%"}}, _pCtConfig->imageSizeUnitPixels ? 0 : 1, Qt::Vertical};
    _picture.pUnit->setFixedHeight(2 * small_height(_pCtConfig->toolStripIconSize) + ROW_SPACING); // as the two fields
    _picture.pUnit->setObjectName("strip_picture_unit");
    for (const auto& [index, name] : {std::pair{0, _("Pixels")}, std::pair{1, _("Percentage")}}) {
        CtToggleButton* const pButton = _picture.pUnit->get_button(index);
        pButton->setFocusPolicy(Qt::NoFocus); // a number may be typed after it
        pButton->setToolTip(name);
        pButton->setAccessibleName(name);
    }
    _picture.pUnit->signal_chosen().connect([this](const int chosen) {
        save_waiting_value();
        _find_objects_again();
        _pCtConfig->imageSizeUnitPixels = 0 == chosen;
        _set_picture_unit();
        if (_pPicture) _show_picture_size();
    });
    _objectControls.emplace_back(_picture.pUnit, true); // it changes nothing on the page
    pGroup->add_widget(_picture.pUnit);
    _picture.pKeepShape = _new_object_button("strip_picture_keep_shape", "ct_locked", _("Keep Shape"), _("Lock aspect ratio"), [this]() {
        _keepShape = not _keepShape;
        _picture.pKeepShape->set_on(_keepShape);
    });
    _picture.pKeepShape->set_on(_keepShape);
    pGroup->add_button(_picture.pKeepShape);
    pPage->add_group(pGroup);

    pGroup = _new_object_group("strip_turn_right", _("Turn"), 2);
    const auto f_turn = [&](const char* id, const char* icon, const CtString& label, const CtString& toolTip, const std::function<void()>& fTurn) {
        CtStripButton* const pButton = _new_object_button(id, icon, label, toolTip, nullptr);
        connect(pButton, &QToolButton::clicked, this, [this, pButton, fTurn]() { _act_on_object(pButton, [this, &fTurn]() { if (_pPicture) fTurn(); }); });
        pGroup->add_button(pButton);
        return pButton;
    };
    (void)f_turn("strip_picture_left", "strip_turn_left", _("Rotate Left"), _("Rotate Left"), [pActions]() { pActions->image_turn(false/*clockwise*/); });
    (void)f_turn("strip_picture_right", "strip_turn_right", _("Rotate Right"), _("Rotate Right"), [pActions]() { pActions->image_turn(true/*clockwise*/); });
    (void)f_turn("strip_picture_across", "strip_flip_across", _("Flip Across"), _("Flip Horizontally"), [pActions]() { pActions->image_flip(true/*horizontal*/); });
    (void)f_turn("strip_picture_down", "strip_flip_down", _("Flip Down"), _("Flip Vertically"), [pActions]() { pActions->image_flip(false/*horizontal*/); });
    _picture.pCrop = f_turn("strip_picture_crop", "strip_crop", _("Crop"), _("Crop"), [pActions]() { pActions->image_crop(); });
    pPage->add_group(pGroup);

    pGroup = _new_object_group("strip_link", _("Link"), 3);
    (void)_add_command(pGroup, "img_link_edit");
    _picture.pRemoveLink = _add_command(pGroup, "img_link_dismiss");
    pPage->add_group(pGroup);

    // Only when the program was built to read the text of pictures
    if (_pCtMainWin->get_ct_menu().find_action("img_ocr")) {
        pGroup = _new_object_group("strip_text", _("Text"), 4);
        _picture.pReadText = _add_command(pGroup, "img_ocr");
        connect(_picture.pReadText, &QToolButton::clicked, this, [this]() {
            // another thread reads it
            const CtOcrScan* const pScan = _pCtMainWin->get_ocr_scan();
            const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
            if (not pScan or not _pPicture or not treeIter) return;
            _fIsReadingText = [pScan, nodeId = treeIter.get_node_id(), content = _pPicture->to_widget_desc(0).getContent()]() { return pScan->is_pending(nodeId, content); };
            _timerReadText.start();
            _show_text_state();
        });
        _picture.pShowText = _new_object_button("strip_picture_show_text", "ct_find_sel", _("Highlight Text"), _("Show OCR Text"), [this]() {
            if (not _pPicture) return;
            const bool show = not _picture.pShowText->is_on();
            if (show) _pPicture->highlight_ocr_match(0, static_cast<int>(_pPicture->get_ocr_text().size()));
            else _pPicture->clear_ocr_highlight();
            _picture.pShowText->set_on(show);
        });
        pGroup->add_button(_picture.pShowText);
        pPage->add_group(pGroup);
    }

    pGroup = _new_object_group("strip_image", _("Picture"), 5);
    for (const char* commandId : {"img_save", "img_cut", "img_copy", "img_del"}) (void)_add_command(pGroup, commandId);
    pPage->add_group(pGroup);

    _picture.pAbout = _new_information_label("strip_picture_about");
    _picture.pDates = _new_information_label("strip_picture_dates");
    _add_information(pPage, {_picture.pAbout, _picture.pDates});
}

// ---- What is known about an object, at the end of the strip

/*static*/ QLabel* CtToolStrip::_new_information_label(const char* id)
{
    QLabel* const pLabel = CtDialogs::quiet_label({});
    pLabel->setObjectName(id);
    pLabel->setTextInteractionFlags(Qt::NoTextInteraction);
    pLabel->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    return pLabel;
}

void CtToolStrip::_add_information(CtStripPage* pPage, const std::vector<QLabel*>& labels)
{
    CtStripGroup* const pGroup = _new_object_group("strip_info", _("Information"), 0);
    auto pWidget = new QWidget;
    auto pLayout = new QHBoxLayout{pWidget};
    pLayout->setContentsMargins(6, 0, 6, 0);
    pLayout->setSpacing(20);
    for (QLabel* pLabel : labels) pLayout->addWidget(pLabel);
    pGroup->add_widget(pWidget);
    pPage->add_information(pGroup);
}

void CtToolStrip::_show_information(const std::string& tabId, QLabel* pLabel, const CtString& text)
{
    if (pLabel->text() == text) return;
    pLabel->setText(text);
    if (CtStripPage* const pPage = get_page(tabId)) pPage->measure_again();
}

CtString CtToolStrip::_text_state() const
{
    if (_fIsReadingText and _fIsReadingText()) return _("Scanning...");
    if (_pPicture and not _pPicture->get_ocr_text().empty()) return _("Scanned");
    return _pPicture and not _pPicture->get_ocr_boxes().empty() ? _("No text found") : _("Not scanned");
}

void CtToolStrip::_show_text_state()
{
    const CtString original = _pPicture ? CtString{QString{"%1: %2 × %3"}.arg(_("Original Size")).arg(_pPicture->get_orig_size().width()).arg(_pPicture->get_orig_size().height())} : CtString{};
    _show_information(TAB_PICTURE, _picture.pAbout, _picture.pReadText ? original + "\n" + _("OCR") + ": " + _text_state() : original);
    if (not _picture.pReadText) return;
    const bool isReading = _fIsReadingText and _fIsReadingText();
    if (not isReading) {
        _fIsReadingText = nullptr;
        _timerReadText.stop();
    }
    const bool canChange = not _pCtMainWin->page_is_read_only();
    const bool hasText = _pPicture and not _pPicture->get_ocr_text().empty();
    _picture.pReadText->set_allowed(canChange and not isReading);
    _picture.pShowText->set_allowed(canChange and hasText and not isReading);
    const CtMenuAction* const pCommand = _pCtMainWin->get_ct_menu().find_action("img_ocr");
    _picture.pReadText->setToolTip(QString{"%1\n%2: %3"}.arg(pCommand->pAction->toolTip(), _("OCR"), _text_state()));
}

void CtToolStrip::_show_picture_values()
{
    if (not _fWaiting) {
        _pictureSize = _pPicture->get_display_size();
        const QSize size = _pPicture->get_display_size(), orig = _pPicture->get_orig_size();
        // The shape of the picture itself, when it was not changed: the sizes on the screen are rounded
        const auto f_shape = [](const QSize& of) { return static_cast<double>(of.width()) / std::max(1, of.height()); };
        const bool isAsOrig = std::abs(size.width() - size.height() * f_shape(orig)) <= std::max(1., f_shape(orig));
        _pictureShape = isAsOrig ? f_shape(orig) : f_shape(size);
    }
    _picture.pRemoveLink->set_allowed(not _pCtMainWin->page_is_read_only() and not _pPicture->get_link().empty());
    _picture.pCrop->set_on(CtImageCrop::of(_pPicture));
    _show_text_state();
    _show_information(TAB_PICTURE, _picture.pDates, CtDialogs::dates_text(_pPicture->getTsCreation(), _pPicture->getTsLastSave(), _pCtConfig->timestampFormat));
}

void CtToolStrip::_show_picture_size()
{
    // not under the fingers of who is typing
    if (_fWaiting) return;
    const QSize size = _pPicture->get_display_size();
    set_number(_picture.pWidth, _picture_field_value(true/*isWidth*/, size.width()));
    set_number(_picture.pHeight, _picture_field_value(false/*isWidth*/, size.height()));
}

// ---- What the controls show

void CtToolStrip::_show_object_values()
{
    const bool canChange = not _pCtMainWin->page_is_read_only();
    for (const auto& [pControl, isForReading] : _objectControls) {
        if (auto pButton = qobject_cast<CtStripButton*>(pControl)) pButton->set_allowed(canChange or isForReading);
        else pControl->setEnabled(canChange);
    }
    const auto f_number = [this](QSpinBox* pField, const int value) {
        // not under the fingers of who is typing
        if (not _fWaiting) set_number(pField, value);
    };
    if (_pPicture) {
        _show_picture_size();
        _show_picture_values();
    }
    if (_pTable) {
        const CtTableStyle& style = _pTable->getTableStyle();
        const size_t row = _pTable->current_row(), col = _pTable->current_column();
        f_number(_table.pWidth, _pTable->get_col_width(col));
        f_number(_table.pHeight, get_row_min_height(style, row));
        f_number(_table.pBorder, CtTableOps::cell_border_width(style, row, col));
        static_cast<ColourField*>(_table.pBorderColor)->set_colour(QColor{QString::fromStdString(CtTableOps::cell_border_color(style, row, col))});
        const std::string hAlign = get_cell_halign(style, row, col), vAlign = get_cell_valign(style, row, col);
        for (const auto& [value, pButton] : _table.hAlign) pButton->set_on(value == hAlign);
        for (const auto& [value, pButton] : _table.vAlign) pButton->set_on(value == vAlign);
        _show_information(TAB_TABLE, _table.pDates, CtDialogs::dates_text(_pTable->getTsCreation(), _pTable->getTsLastSave(), _pCtConfig->timestampFormat));
        _table.pWrap->set_on(get_cell_wrap(style, row, col, CtConfig::tableLineWrapping));
    }
}
