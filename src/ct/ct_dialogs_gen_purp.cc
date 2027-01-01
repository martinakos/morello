/*
 * ct_dialogs_gen_purp.cc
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

#include "ct_dialogs.h"
#include "ct_config.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_style.h"
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <array>
#include <functional>

namespace {

bool noGuiFlag{false};

void give_space(QMessageBox& box)
{
    if (auto pGrid = qobject_cast<QGridLayout*>(box.layout())) {
        pGrid->setContentsMargins(16, 12, 16, 6);
        pGrid->setHorizontalSpacing(16);
        pGrid->setVerticalSpacing(12);
    }
}

int show_message(const QMessageBox::Icon icon, const CtString& title, const CtString& message, QWidget& parent,
                 const QMessageBox::StandardButtons buttons, const QMessageBox::StandardButton defaultButton)
{
    QMessageBox box{icon, title, QString{}, buttons, &parent};
    box.setTextFormat(Qt::PlainText);
    box.setText(message);
    box.setTextInteractionFlags(Qt::TextSelectableByMouse);
    box.setDefaultButton(defaultButton);
    give_space(box);
    return box.exec();
}

} // namespace

void CtDialogs::set_no_gui(const bool noGui) { noGuiFlag = noGui; }
bool CtDialogs::get_no_gui() { return noGuiFlag; }

bool CtDialogs::question_dialog(const CtString& message, QWidget& parent, const bool isNoDefault/*= false*/)
{
    if (noGuiFlag) {
        ctlog::warn("question, answered no: {}", message);
        return false;
    }
    return QMessageBox::Yes == show_message(QMessageBox::Question, _("Question"), message, parent,
                                            QMessageBox::Yes | QMessageBox::No, isNoDefault ? QMessageBox::No : QMessageBox::Yes);
}

void CtDialogs::info_dialog(const CtString& message, QWidget& parent)
{
    if (noGuiFlag) ctlog::info("{}", message);
    else (void)show_message(QMessageBox::Information, _("Info"), message, parent, QMessageBox::Ok, QMessageBox::Ok);
}

void CtDialogs::warning_dialog(const CtString& message, QWidget& parent)
{
    if (noGuiFlag) ctlog::warn("{}", message);
    else (void)show_message(QMessageBox::Warning, _("Warning"), message, parent, QMessageBox::Ok, QMessageBox::Ok);
}

void CtDialogs::error_dialog(const CtString& message, QWidget& parent)
{
    if (noGuiFlag) ctlog::error("{}", message);
    else (void)show_message(QMessageBox::Critical, _("Error"), message, parent, QMessageBox::Ok, QMessageBox::Ok);
}

CtYesNoCancel CtDialogs::exit_save_dialog(QWidget& parent)
{
    if (noGuiFlag) return CtYesNoCancel::Cancel;
    QMessageBox box{QMessageBox::NoIcon, _("Warning"), QString{}, QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, &parent};
    box.setTextFormat(Qt::RichText);
    box.setText("<b>" + QString{_("The Current Document was Updated.")}.toHtmlEscaped() + "<br><br>" +
                QString{_("Do you want to Save the Changes?")}.toHtmlEscaped() + "</b>");
    box.setIconPixmap(CtIcons::pixmap("ct_warning", 48, parent.devicePixelRatioF()));
    box.setDefaultButton(QMessageBox::Save);
    box.button(QMessageBox::Discard)->setText(_("Discard"));
    give_space(box);
    switch (box.exec()) {
        case QMessageBox::Save:    return CtYesNoCancel::Yes;
        case QMessageBox::Discard: return CtYesNoCancel::No;
        default:                   return CtYesNoCancel::Cancel;
    }
}

CtYesNoCancel CtDialogs::changed_outside_dialog(QWidget& parent)
{
    if (noGuiFlag) return CtYesNoCancel::Cancel;
    QMessageBox box{QMessageBox::NoIcon, _("Warning"), _("Another program has changed the file of this document, and you have changes here that are not saved. One of the two will be lost."),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, &parent};
    box.setTextFormat(Qt::PlainText);
    box.setIconPixmap(CtIcons::pixmap("ct_warning", 48, parent.devicePixelRatioF()));
    box.button(QMessageBox::Save)->setText(_("Save My Changes"));
    box.button(QMessageBox::Discard)->setText(_("Load the File Again"));
    box.setDefaultButton(QMessageBox::Cancel);
    give_space(box);
    switch (box.exec()) {
        case QMessageBox::Save:    return CtYesNoCancel::Yes;
        case QMessageBox::Discard: return CtYesNoCancel::No;
        default:                   return CtYesNoCancel::Cancel;
    }
}

bool CtDialogs::replace_file_dialog(const fs::path& filepath, QWidget& parent)
{
    return question_dialog(str::no_markup(str::format(_("A file '%s' already exists in '%s'.\n<b>Do you want to replace it?</b>"),
                                                      fs::path_get_basename(filepath.string()), fs::path_get_dirname(filepath.string()))), parent);
}

// An eye at its end shows what is typed, in this field and in the other one
static QLineEdit* password_field(QVBoxLayout* pLayout, const CtString& name, QLineEdit* pOther = nullptr)
{
    auto pEntry = new QLineEdit;
    pEntry->setEchoMode(QLineEdit::Password);
    pEntry->setPlaceholderText(name);
    pEntry->setAccessibleName(name);
    pLayout->addWidget(pEntry);
    if (pOther) return pEntry;
    const CtStyleColours& colours = CtStyleColours::get(pEntry->palette());
    const auto f_icon = [&colours](const bool isShown) { return CtIcons::line_icon(isShown ? "strip_eye_off" : "strip_eye", "", colours.quiet, colours.accent, colours.quiet); };
    QAction* const pEye = pEntry->addAction(f_icon(false), QLineEdit::TrailingPosition);
    pEye->setObjectName("show_password");
    pEye->setCheckable(true);
    pEye->setToolTip(_("Show Password"));
    QObject::connect(pEye, &QAction::toggled, pEntry, [pEntry, pEye, f_icon](const bool on) {
        pEye->setIcon(f_icon(on));
        for (QLineEdit* pField : pEntry->window()->findChildren<QLineEdit*>()) pField->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    return pEntry;
}

void CtDialogs::fit_dialog_of_qt(QDialog& dialog)
{
    for (QWidget* const pWidget : dialog.findChildren<QWidget*>()) pWidget->ensurePolished();
    for (QGroupBox* const pBox : dialog.findChildren<QGroupBox*>()) {
        if (pBox->layout()) pBox->layout()->setContentsMargins(12, 8, 12, 12);
    }
    for (QTabWidget* const pTabs : dialog.findChildren<QTabWidget*>()) {
        for (int i = 0; i < pTabs->count(); ++i) {
            if (QLayout* const pPage = pTabs->widget(i)->layout()) {
                pPage->setContentsMargins(12, 8, 12, 12);
                pPage->setSpacing(12);
            }
        }
    }
    QLayout* const pLayout = dialog.layout();
    if (not pLayout) return;
    constexpr int margin{16};
    pLayout->setContentsMargins(margin, 12, margin, margin);
    pLayout->setSpacing(12);
    int width{0};
    // also the parts that are not shown yet
    for (const QWidget* const pPart : dialog.findChildren<QWidget*>(QString{}, Qt::FindDirectChildrenOnly)) width = std::max(width, pPart->sizeHint().width());
    dialog.setMinimumWidth(width + 2 * margin);
}

CtString CtDialogs::ask_area_password_dialog(const CtString& nodeName, QWidget& parent)
{
    if (noGuiFlag) return {};
    QDialog dialog{&parent};
    dialog.setObjectName("ask_password");
    dialog.setWindowTitle(CtString{str::format(_("Enter Password for '%s'"), nodeName)});
    dialog.setMinimumWidth(400);
    auto pLayout = new QVBoxLayout{&dialog};
    QLineEdit* const pEntry = password_field(pLayout, _("Password"));
    pEntry->setFocus();
    return run_ok_cancel(dialog, pLayout) ? CtString{pEntry->text()} : CtString{};
}

CtString CtDialogs::new_area_password_dialog(const CtString& nodeName, QWidget& parent, const bool isNewArea/*= true*/)
{
    if (noGuiFlag) return {};
    QDialog dialog{&parent};
    dialog.setObjectName("new_password");
    dialog.setWindowTitle(CtString{str::format(_("Password Protect '%s'"), nodeName)});
    constexpr int width{500};
    dialog.setMinimumWidth(width);
    auto pLayout = new QVBoxLayout{&dialog};
    QLineEdit* const pEntry1 = password_field(pLayout, _("Password"));
    QLineEdit* const pEntry2 = password_field(pLayout, _("Repeat Password"), pEntry1);
    CtString warning = CtString{_("This node and all its subnodes will be encrypted in the document.")} + "<br><b>" +
                       _("If you lose this password the content cannot be recovered.") + "</b>";
    if (isNewArea) {
        // the first save makes a backup of the file as it is now
        warning += CtString{"<br><br>"} + _("The backups of the document still have this content without encryption. After the next save, "
                                            "Morello asks whether to delete them.");
    }
    auto pWarning = new QLabel{warning};
    pWarning->setWordWrap(true);
    // only as high as its lines
    pWarning->ensurePolished();
    pWarning->setMinimumWidth(width - 32);
    pWarning->setFixedHeight(pWarning->heightForWidth(width - 32));
    pLayout->addWidget(pWarning);
    const auto f_check = [&]() {
        if (pEntry1->text().isEmpty()) error_dialog(_("The Password Fields Must be Filled."), dialog);
        else if (pEntry1->text() != pEntry2->text()) error_dialog(_("The Two Inserted Passwords Do Not Match."), dialog);
        else return true;
        return false;
    };
    pEntry1->setFocus();
    return run_ok_cancel(dialog, pLayout, _("Protect"), nullptr, f_check) ? CtString{pEntry1->text()} : CtString{};
}

QGroupBox* CtDialogs::group_box(const CtString& title, const bool framed/*= false*/)
{
    auto pBox = new QGroupBox{title};
    pBox->setFlat(not framed);
    return pBox;
}

namespace {

// What the user does in the windows that were open before a dialog does not arrive, as if the dialog was modal
class OtherWindowsWait : public QObject
{
public:
    explicit OtherWindowsWait(QDialog& dialog) : _dialog{dialog} {
        for (QWidget* pWindow : QApplication::topLevelWidgets()) {
            if (pWindow != &dialog and pWindow->isVisible()) _windows.emplace_back(pWindow);
        }
        qApp->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override {
        switch (pEvent->type()) {
            case QEvent::WindowActivate:
                // the keys are for the dialog, or for the one that it has opened
                if (_is_waiting(qobject_cast<QWidget*>(pObject))) {
                    QMetaObject::invokeMethod(&_dialog, [this]() { if (_dialog.isVisible() and not QApplication::activeModalWidget()) _dialog.activateWindow(); }, Qt::QueuedConnection);
                }
                return false;
            case QEvent::Shortcut:
                return _is_waiting(QApplication::activeWindow());
            case QEvent::Close: case QEvent::DragEnter: case QEvent::DragMove: case QEvent::Drop:
                if (not _is_window_waiting(pObject)) return false;
                pEvent->ignore();
                return true;
            case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick: case QEvent::MouseMove: case QEvent::Wheel:
            case QEvent::KeyPress: case QEvent::KeyRelease: case QEvent::ContextMenu: case QEvent::TabletPress: case QEvent::TabletMove: case QEvent::TabletRelease:
            case QEvent::TouchBegin: case QEvent::TouchUpdate: case QEvent::TouchEnd:
                return _is_window_waiting(pObject);
            default: return false;
        }
    }

private:
    bool _is_waiting(const QWidget* pWidget) const {
        return pWidget and std::any_of(_windows.begin(), _windows.end(), [pWidget](const QPointer<QWidget>& pWindow) { return pWindow == pWidget; });
    }
    // The events arrive at the window of the desktop first
    bool _is_window_waiting(const QObject* pObject) const {
        return pObject->isWindowType() and std::any_of(_windows.begin(), _windows.end(), [pObject](const QPointer<QWidget>& pWindow) { return pWindow and pWindow->windowHandle() == pObject; });
    }

    QDialog&                       _dialog;
    std::vector<QPointer<QWidget>> _windows;
};

} // namespace

int CtDialogs::exec_movable(QDialog& dialog)
{
    const OtherWindowsWait wait{dialog};
    QEventLoop loop;
    QObject::connect(&dialog, &QDialog::finished, &loop, &QEventLoop::quit);
    dialog.setModal(false);
    dialog.show();
    dialog.activateWindow();
    (void)loop.exec(QEventLoop::DialogExec);
    return dialog.result();
}

bool CtDialogs::run_ok_cancel(QDialog& dialog, QVBoxLayout* pLayout, const CtString& okName/*= {}*/, QWidget* pOther/*= nullptr*/,
                              const std::function<bool()>& fCheck/*= {}*/, const bool isMovable/*= false*/)
{
    pLayout->setContentsMargins(16, 14, 16, 14);
    pLayout->setSpacing(std::max(12, pLayout->spacing()));
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    if (not okName.empty()) pButtons->button(QDialogButtonBox::Ok)->setText(okName);
    if (pOther) {
        auto pRow = new QHBoxLayout;
        pRow->addWidget(pOther);
        pRow->addWidget(pButtons, 1);
        pLayout->addLayout(pRow);
    }
    else pLayout->addWidget(pButtons);
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, [&dialog, &fCheck]() { if (not fCheck or fCheck()) dialog.accept(); });
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    return not noGuiFlag and QDialog::Accepted == (isMovable ? exec_movable(dialog) : dialog.exec());
}

std::optional<size_t> CtDialogs::choose_item_dialog(QWidget& parent,
                                                    const CtString& title,
                                                    const std::vector<CtChooseItem>& items,
                                                    const size_t selected,
                                                    const bool as_grid/*= false*/,
                                                    const bool with_filter/*= false*/)
{
    QDialog dialog{&parent};
    dialog.setWindowTitle(title);
    dialog.resize(as_grid ? 460 : 400, 480);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pList = new QListWidget;
    if (as_grid) {
        pList->setViewMode(QListView::IconMode);
        pList->setMovement(QListView::Static);
        pList->setResizeMode(QListView::Adjust);
        pList->setIconSize(QSize{32, 32});
        pList->setGridSize(QSize{44, 44});
    }
    for (const CtChooseItem& item : items) {
        auto pItem = new QListWidgetItem{item.text, pList};
        if (not item.icon.empty()) pItem->setIcon(as_grid ? CtIcons::icon(item.icon) : CtIcons::command_icon(item.icon, item.command));
    }
    pList->setCurrentRow(static_cast<int>(std::min(selected, items.empty() ? 0u : items.size() - 1u)));
    QObject::connect(pList, &QListWidget::itemActivated, &dialog, &QDialog::accept);
    if (with_filter) {
        auto pFilter = new QLineEdit;
        pFilter->setPlaceholderText(_("Search"));
        pFilter->setClearButtonEnabled(true);
        QObject::connect(pFilter, &QLineEdit::textChanged, pList, [pList](const QString& text) {
            int first{-1};
            for (int i = 0; i < pList->count(); ++i) {
                const bool found = pList->item(i)->text().contains(text, Qt::CaseInsensitive);
                pList->item(i)->setHidden(not found);
                // What starts with the text wins, such as C over CSS for "c"
                if (found and (first < 0 or (pList->item(i)->text().startsWith(text, Qt::CaseInsensitive) and
                                             not pList->item(first)->text().startsWith(text, Qt::CaseInsensitive)))) first = i;
            }
            pList->setCurrentRow(first);
        });
        pLayout->addWidget(pFilter);
        pFilter->setFocus();
    }
    pLayout->addWidget(pList);
    if (not run_ok_cancel(dialog, pLayout) or pList->currentRow() < 0 or pList->currentItem()->isHidden()) return std::nullopt;
    return static_cast<size_t>(pList->currentRow());
}

CtString CtDialogs::emoji_dialog(QWidget& parent)
{
    QDialog dialog{&parent};
    dialog.setWindowTitle(_("Insert an Emoji"));
    dialog.resize(520, 420);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pFilter = new QLineEdit;
    pFilter->setPlaceholderText(_("Search"));
    pFilter->setClearButtonEnabled(true);
    pLayout->addWidget(pFilter);
    auto pList = new QListWidget;
    pList->setViewMode(QListView::IconMode);
    pList->setMovement(QListView::Static);
    pList->setResizeMode(QListView::Adjust);
    pList->setUniformItemSizes(true);
    pList->setGridSize(QSize{44, 44});
    QFont font = pList->font();
    font.setPointSize(20);
    pList->setFont(font);
    QFile file{":/data/emoji.txt"};
    if (file.open(QIODevice::ReadOnly)) {
        for (const QString& line : QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts)) {
            const qsizetype space = line.indexOf(' ');
            auto pItem = new QListWidgetItem{line.left(space), pList};
            pItem->setTextAlignment(Qt::AlignCenter);
            pItem->setToolTip(line.mid(space + 1));
        }
    }
    QObject::connect(pFilter, &QLineEdit::textChanged, pList, [pList](const QString& text) {
        int first{-1};
        for (int i = 0; i < pList->count(); ++i) {
            QListWidgetItem* pItem = pList->item(i);
            const bool found = pItem->toolTip().contains(text, Qt::CaseInsensitive);
            pItem->setHidden(not found);
            if (found and first < 0) first = i;
        }
        pList->setCurrentRow(first);
    });
    QObject::connect(pList, &QListWidget::itemClicked, &dialog, &QDialog::accept);
    QObject::connect(pList, &QListWidget::itemActivated, &dialog, &QDialog::accept);
    pLayout->addWidget(pList);
    pFilter->setFocus();
    if (not run_ok_cancel(dialog, pLayout) or not pList->currentItem()) return {};
    return pList->currentItem()->text();
}

namespace {

// One colour of the palette. The chosen one has a tick
class ColourSwatch : public QToolButton
{
public:
    explicit ColourSwatch(const QColor& colour) : _colour{colour}
    {
        setCheckable(true);
        setFixedSize(48, 32);
        setToolTip(colour.name());
    }
    const QColor& get_colour() const { return _colour; }

    std::function<void()> onDoubleClick;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        const bool isLight = qGray(_colour.rgb()) > 128;
        painter.setPen(underMouse() or hasFocus() ? palette().color(QPalette::Highlight) : QColor{0, 0, 0, 70});
        painter.setBrush(_colour);
        painter.drawRoundedRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        if (not isChecked()) return;
        painter.setPen(QPen{isLight ? Qt::black : Qt::white, 2.0});
        const QPointF c = QRectF{rect()}.center();
        painter.drawPolyline(QPolygonF{{c + QPointF{-6, 0}, c + QPointF{-2, 4}, c + QPointF{6, -5}}});
    }
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override
    {
        QToolButton::mouseDoubleClickEvent(pEvent);
        if (onDoubleClick) onDoubleClick();
    }

private:
    const QColor _colour;
};

constexpr int PALETTE_COLUMNS{9};

// The palette of GTK: from light to dark, for each column
constexpr std::array<const char*, 45> DEFAULT_COLOURS{
    "#99c1f1", "#8ff0a4", "#f9f06b", "#ffbe6f", "#f66151", "#dc8add", "#cdab8f", "#ffffff", "#77767b",
    "#62a0ea", "#57e389", "#f8e45c", "#ffa348", "#ed333b", "#c061cb", "#b5835a", "#f6f5f4", "#5e5c64",
    "#3584e4", "#33d17a", "#f6d32d", "#ff7800", "#e01b24", "#9141ac", "#986a44", "#deddda", "#3d3846",
    "#1c71d8", "#2ec27e", "#f5c211", "#e66100", "#c01c28", "#813d9c", "#865e3c", "#c0bfbc", "#241f31",
    "#1a5fb4", "#26a269", "#e5a50a", "#c64600", "#a51d2d", "#613583", "#63452c", "#9a9996", "#000000"};

} // namespace

CtDialogs::CtPickDlgState CtDialogs::colour_pick_dialog(CtMainWin* pCtMainWin,
                                                        const CtString& title,
                                                        CtString& ret_colour,
                                                        const bool allow_remove_colour,
                                                        QWidget* pParent/*= nullptr*/)
{
    if (noGuiFlag) return CtPickDlgState::CANCEL;
    auto& userPalette = pCtMainWin->get_ct_config()->coloursUserPalette;
    QColor chosen = to_qcolor(ret_colour);
    QDialog dialog{pParent ? pParent : pCtMainWin};
    dialog.setWindowTitle(title);
    dialog.setObjectName("colour_pick");
    auto pLayout = new QVBoxLayout{&dialog};
    pLayout->setContentsMargins(12, 12, 12, 6);
    pLayout->setSpacing(12);

    // ---- the colours: the ones of the palette, and below the ones of the user
    auto pGridWidget = new QWidget;
    auto pGrid = new QGridLayout{pGridWidget};
    pGrid->setContentsMargins(0, 0, 0, 0);
    pGrid->setSpacing(4);
    pLayout->addWidget(pGridWidget);
    auto pMore = new QPushButton{CtIcons::command_icon("ct_add"), QString{}};
    pMore->setObjectName("add");
    pMore->setToolTip(_("Add"));
    auto pLess = new QPushButton{CtIcons::command_icon("ct_remove"), QString{}};
    pLess->setObjectName("remove");
    pLess->setToolTip(_("Remove User Colour from Palette"));
    const auto f_is_of_user = [&userPalette](const QColor& colour) {
        return std::any_of(userPalette.begin(), userPalette.end(), [&](const CtColor& user) { return to_qcolor(user.to_string()) == colour; });
    };
    std::vector<ColourSwatch*> swatches;
    const auto f_choose = [&](const QColor& colour) {
        chosen = colour;
        for (ColourSwatch* pSwatch : swatches) pSwatch->setChecked(pSwatch->get_colour() == colour);
        pLess->setEnabled(f_is_of_user(colour));
    };
    const auto f_fill = [&]() {
        for (ColourSwatch* pSwatch : swatches) pSwatch->deleteLater();
        swatches.clear();
        const auto f_add = [&](const QColor& colour) {
            const int num = static_cast<int>(swatches.size());
            auto pSwatch = new ColourSwatch{colour};
            pSwatch->onDoubleClick = [&dialog]() { dialog.accept(); };
            QObject::connect(pSwatch, &QToolButton::clicked, &dialog, [&f_choose, colour]() { f_choose(colour); });
            pGrid->addWidget(pSwatch, num / PALETTE_COLUMNS, num % PALETTE_COLUMNS);
            swatches.push_back(pSwatch);
        };
        for (const char* colour : DEFAULT_COLOURS) f_add(QColor{colour});
        for (const CtColor& colour : userPalette) f_add(to_qcolor(colour.to_string()));
        f_choose(chosen);
    };
    f_fill();
    auto pMoreLess = new QHBoxLayout;
    pMoreLess->addWidget(pMore);
    pMoreLess->addWidget(pLess);
    pMoreLess->addStretch();
    pLayout->addLayout(pMoreLess);

    bool isNew{false};
    QObject::connect(pMore, &QPushButton::clicked, &dialog, [&]() {
        const QColor colour = QColorDialog::getColor(chosen, &dialog, title, QColorDialog::DontUseNativeDialog);
        if (not colour.isValid()) return;
        chosen = colour;
        isNew = true;
        dialog.accept();
    });
    QObject::connect(pLess, &QPushButton::clicked, &dialog, [&]() {
        userPalette.remove_if([&](const CtColor& user) { return to_qcolor(user.to_string()) == chosen; });
        f_fill();
        dialog.adjustSize();
    });

    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Cancel};
    pLayout->addWidget(pButtons);
    bool remove{false};
    if (allow_remove_colour) {
        QPushButton* const pRemove = pButtons->addButton(_("Remove"), QDialogButtonBox::DestructiveRole);
        pRemove->setIcon(CtIcons::command_icon("ct_remove"));
        QObject::connect(pRemove, &QPushButton::clicked, &dialog, [&]() {
            remove = true;
            dialog.reject();
        });
    }
    QPushButton* const pSelect = pButtons->addButton(_("Select"), QDialogButtonBox::AcceptRole);
    pSelect->setDefault(true);
    for (QPushButton* pButton : {pMore, pLess}) pButton->setAutoDefault(false);
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    pSelect->setFocus();

    const int result = dialog.exec();
    if (remove) return CtPickDlgState::REMOVE_COLOR;
    if (QDialog::Accepted != result or not chosen.isValid()) return CtPickDlgState::CANCEL;
    ret_colour = chosen.name();
    const bool isDefault = std::any_of(DEFAULT_COLOURS.begin(), DEFAULT_COLOURS.end(), [&](const char* colour) { return QColor{colour} == chosen; });
    if (not isDefault and (isNew or f_is_of_user(chosen))) userPalette.move_or_push_front(CtColor{ret_colour});
    return CtPickDlgState::SELECTED;
}

QLabel* CtDialogs::quiet_label(const CtString& text)
{
    auto pLabel = new QLabel{text};
    pLabel->setTextFormat(Qt::PlainText);
    pLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pLabel->setFocusPolicy(Qt::NoFocus);
    QPalette quiet = pLabel->palette();
    quiet.setColor(QPalette::WindowText, CtStyleColours::get(quiet).quiet);
    pLabel->setPalette(quiet);
    QFont font = pLabel->font();
    font.setPointSizeF(font.pointSizeF() * 0.9);
    pLabel->setFont(font);
    return pLabel;
}

CtString CtDialogs::dates_text(const int64_t tsCreation, const int64_t tsLastSave, const CtString& timestampFormat)
{
    const auto f_line = [&](const CtString& name, const int64_t time) { return name + ": " + (time > 0 ? str::time_format(timestampFormat, time) : CtString{"—"}); };
    return f_line(_("Created"), tsCreation) + "\n" + f_line(_("Modified"), tsLastSave);
}

QLabel* CtDialogs::dates_label(const int64_t tsCreation, const int64_t tsLastSave, const CtString& timestampFormat)
{
    if (tsCreation <= 0 and tsLastSave <= 0) return nullptr;
    QLabel* const pLabel = quiet_label(dates_text(tsCreation, tsLastSave, timestampFormat));
    pLabel->setObjectName("dates");
    return pLabel;
}

CtString CtDialogs::img_n_entry_dialog(QWidget& parent,
                                       const CtString& title,
                                       const CtString& entry_content,
                                       const char* icon,
                                       const CtString& timestampFormat,
                                       const int64_t tsCreation,
                                       const int64_t tsLastSave)
{
    QDialog dialog{&parent};
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(350);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pRow = new QHBoxLayout;
    auto pImage = new QLabel;
    pImage->setPixmap(CtIcons::command_pixmap(icon, 16, dialog.devicePixelRatioF()));
    auto pEntry = new QLineEdit{entry_content};
    pEntry->selectAll();
    if (*icon) pRow->addWidget(pImage);
    else delete pImage;
    pRow->addWidget(pEntry, 1);
    pLayout->addLayout(pRow);
    pEntry->setFocus();
    return run_ok_cancel(dialog, pLayout, {}, dates_label(tsCreation, tsLastSave, timestampFormat)) ? CtString{pEntry->text().trimmed()} : CtString{};
}

namespace {

QString existing_folder(const fs::path& folder)
{
    return QString::fromStdString((folder.empty() or not fs::is_directory(folder)) ? fs::get_home_dir() : folder.string());
}

QString name_filter(const CtDialogs::CtFileSelectArgs& args)
{
    if (args.filter_pattern.empty()) return {};
    QStringList patterns;
    for (const CtString& pattern : args.filter_pattern) patterns.push_back(pattern);
    return args.filter_name + " (" + CtString{patterns.join(' ')} + ")";
}

} // namespace

std::string CtDialogs::file_select_dialog(QWidget* pParentWin, const CtFileSelectArgs& args)
{
    if (noGuiFlag) return {};
    return QFileDialog::getOpenFileName(pParentWin, _("Select File"), existing_folder(args.curr_folder), name_filter(args)).toStdString();
}

std::string CtDialogs::folder_select_dialog(QWidget* pParentWin, const std::string& curr_folder)
{
    if (noGuiFlag) return {};
    return QFileDialog::getExistingDirectory(pParentWin, _("Select Folder"), existing_folder(curr_folder)).toStdString();
}

std::string CtDialogs::file_save_as_dialog(QWidget* pParentWin, const CtFileSelectArgs& args)
{
    if (noGuiFlag) return {};
    QString proposed = existing_folder(args.curr_folder);
    if (not args.curr_file_name.empty()) proposed += "/" + QString::fromStdString(args.curr_file_name.string());
    // With an extension to add, the question comes here: the window of the system does not know the whole name
    const bool confirmsHere = not args.extension.empty();
    while (true) {
        std::string filepath = QFileDialog::getSaveFileName(pParentWin, args.title.empty() ? CtString{_("Save File as")} : args.title, proposed, name_filter(args), nullptr,
            args.overwrite_confirmation and not confirmsHere ? QFileDialog::Options{} : QFileDialog::DontConfirmOverwrite).toStdString();
        if (filepath.empty() or not confirmsHere) return filepath;
        if (not QString::fromStdString(filepath).endsWith(QString::fromStdString(args.extension), Qt::CaseInsensitive)) filepath += args.extension;
        if (not fs::exists(filepath) or replace_file_dialog(filepath, *pParentWin)) return filepath;
        proposed = QString::fromStdString(filepath);
    }
}
