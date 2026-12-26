/*
 * ct_dialogs_gen_purp.cc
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

#include "ct_dialogs.h"
#include "ct_config.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

bool noGuiFlag{false};

int show_message(const QMessageBox::Icon icon, const CtString& title, const CtString& message, QWidget& parent,
                 const QMessageBox::StandardButtons buttons, const QMessageBox::StandardButton defaultButton)
{
    QMessageBox box{icon, title, QString{}, buttons, &parent};
    box.setTextFormat(Qt::PlainText);
    box.setText(message);
    box.setTextInteractionFlags(Qt::TextSelectableByMouse);
    box.setDefaultButton(defaultButton);
    return box.exec();
}

} // namespace

void CtDialogs::set_no_gui(const bool noGui) { noGuiFlag = noGui; }
bool CtDialogs::get_no_gui() { return noGuiFlag; }

bool CtDialogs::question_dialog(const CtString& message, QWidget& parent)
{
    if (noGuiFlag) {
        ctlog::warn("question, answered no: {}", message);
        return false;
    }
    return QMessageBox::Yes == show_message(QMessageBox::Question, _("Question"), message, parent,
                                            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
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
    switch (show_message(QMessageBox::Warning, _("Warning"),
                         CtString{_("The Current Document was Updated.")} + "\n\n" + _("Do you want to Save the Changes?"),
                         parent, QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save)) {
        case QMessageBox::Save:    return CtYesNoCancel::Yes;
        case QMessageBox::Discard: return CtYesNoCancel::No;
        default:                   return CtYesNoCancel::Cancel;
    }
}

CtString CtDialogs::ask_area_password_dialog(const CtString& nodeName, QWidget& parent)
{
    if (noGuiFlag) return {};
    QDialog dialog{&parent};
    dialog.setWindowTitle(CtString{str::format(_("Enter Password for '%s'"), nodeName)});
    auto pLayout = new QVBoxLayout{&dialog};
    auto pEntry = new QLineEdit;
    pEntry->setEchoMode(QLineEdit::Password);
    pEntry->setMinimumWidth(350);
    auto pCheckShow = new QCheckBox{_("Show Password")};
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel};
    pLayout->addWidget(pEntry);
    pLayout->addWidget(pCheckShow);
    pLayout->addWidget(pButtons);
    QObject::connect(pCheckShow, &QCheckBox::toggled, pEntry, [pEntry](const bool on) { pEntry->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password); });
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    pEntry->setFocus();
    return QDialog::Accepted == dialog.exec() ? CtString{pEntry->text()} : CtString{};
}

CtString CtDialogs::new_area_password_dialog(const CtString& nodeName, QWidget& parent)
{
    if (noGuiFlag) return {};
    QDialog dialog{&parent};
    dialog.setWindowTitle(CtString{str::format(_("Password Protect '%s'"), nodeName)});
    dialog.setMinimumWidth(400);
    auto pLayout = new QVBoxLayout{&dialog};
    auto pEntry1 = new QLineEdit;
    pEntry1->setEchoMode(QLineEdit::Password);
    pEntry1->setPlaceholderText(_("Password"));
    auto pEntry2 = new QLineEdit;
    pEntry2->setEchoMode(QLineEdit::Password);
    pEntry2->setPlaceholderText(_("Repeat Password"));
    auto pCheckShow = new QCheckBox{_("Show Password")};
    auto pWarning = new QLabel{CtString{"<b>"} + _("This node and all its subnodes will be encrypted in the document.") + "</b><br>" +
                               _("If you lose this password the content cannot be recovered.")};
    pWarning->setWordWrap(true);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel};
    for (QWidget* pWidget : std::initializer_list<QWidget*>{pEntry1, pEntry2, pCheckShow, pWarning, pButtons}) pLayout->addWidget(pWidget);
    QObject::connect(pCheckShow, &QCheckBox::toggled, &dialog, [pEntry1, pEntry2](const bool on) {
        for (QLineEdit* pEntry : {pEntry1, pEntry2}) pEntry->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, [&]() {
        if (pEntry1->text().isEmpty()) error_dialog(_("The Password Fields Must be Filled."), dialog);
        else if (pEntry1->text() != pEntry2->text()) error_dialog(_("The Two Inserted Passwords Do Not Match."), dialog);
        else dialog.accept();
    });
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    pEntry1->setFocus();
    return QDialog::Accepted == dialog.exec() ? CtString{pEntry1->text()} : CtString{};
}

bool CtDialogs::run_ok_cancel(QDialog& dialog, QVBoxLayout* pLayout)
{
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    pLayout->addWidget(pButtons);
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    return not noGuiFlag and QDialog::Accepted == dialog.exec();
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
        if (not item.icon.empty()) pItem->setIcon(CtIcons::icon(item.icon));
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

CtDialogs::CtPickDlgState CtDialogs::colour_pick_dialog(CtMainWin* pCtMainWin,
                                                        const CtString& title,
                                                        CtString& ret_colour,
                                                        const bool allow_remove_colour,
                                                        QWidget* pParent/*= nullptr*/)
{
    if (noGuiFlag) return CtPickDlgState::CANCEL;
    auto& userPalette = pCtMainWin->get_ct_config()->coloursUserPalette;
    int customIdx{0};
    for (const CtColor& color : userPalette) {
        if (customIdx >= QColorDialog::customCount()) break;
        QColorDialog::setCustomColor(customIdx++, to_qcolor(color.to_string()));
    }
    QColorDialog dialog{to_qcolor(ret_colour), pParent ? pParent : pCtMainWin};
    dialog.setWindowTitle(title);
    dialog.setOption(QColorDialog::DontUseNativeDialog);
    bool remove{false};
    if (allow_remove_colour) {
        if (auto pButtons = dialog.findChild<QDialogButtonBox*>()) {
            QPushButton* pRemove = pButtons->addButton(_("Remove"), QDialogButtonBox::ActionRole);
            pRemove->setIcon(CtIcons::icon("ct_remove"));
            QObject::connect(pRemove, &QPushButton::clicked, &dialog, [&]() {
                remove = true;
                dialog.reject();
            });
        }
    }
    const int result = dialog.exec();
    if (remove) return CtPickDlgState::REMOVE_COLOR;
    if (QDialog::Accepted != result) return CtPickDlgState::CANCEL;
    ret_colour = dialog.selectedColor().name();
    userPalette.move_or_push_front(CtColor{ret_colour});
    return CtPickDlgState::SELECTED;
}

void CtDialogs::append_widget_timestamps(QVBoxLayout* pLayout, const int64_t tsCreation, const int64_t tsLastSave, const CtString& timestampFormat)
{
    auto f_add = [&](const CtString& label, const int64_t timestamp) {
        if (timestamp > 0) pLayout->addWidget(new QLabel{label + _(": ") + str::time_format(timestampFormat, timestamp)});
    };
    f_add(_("Created"), tsCreation);
    f_add(_("Modified"), tsLastSave);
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
    pImage->setPixmap(CtIcons::pixmap(icon, 24, dialog.devicePixelRatioF()));
    auto pEntry = new QLineEdit{entry_content};
    pRow->addWidget(pImage);
    pRow->addWidget(pEntry);
    pLayout->addLayout(pRow);
    append_widget_timestamps(pLayout, tsCreation, tsLastSave, timestampFormat);
    pEntry->setFocus();
    return run_ok_cancel(dialog, pLayout) ? CtString{pEntry->text().trimmed()} : CtString{};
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
    return QFileDialog::getSaveFileName(pParentWin, _("Save File as"), proposed, name_filter(args), nullptr,
                                        args.overwrite_confirmation ? QFileDialog::Options{} : QFileDialog::DontConfirmOverwrite).toStdString();
}
