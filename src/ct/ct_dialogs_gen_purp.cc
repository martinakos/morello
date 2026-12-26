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
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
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

CtString CtDialogs::ask_area_password_dialog(const CtString& nodeName, QWidget& parent)
{
    if (noGuiFlag) return {};
    QDialog dialog{&parent};
    dialog.setWindowTitle(CtString{str::format(_("Enter Password for '%s'"), nodeName)});
    auto pLayout = new QVBoxLayout{&dialog};
    auto pEntry = new QLineEdit;
    pEntry->setEchoMode(QLineEdit::Password);
    pEntry->setClearButtonEnabled(true);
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
    dialog.setMinimumWidth(480);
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

QGroupBox* CtDialogs::group_box(const CtString& title, const bool framed/*= false*/)
{
    auto pBox = new QGroupBox{title};
    pBox->setFlat(not framed);
    return pBox;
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
    auto pMore = new QPushButton{CtIcons::icon("ct_add"), QString{}};
    pMore->setObjectName("add");
    pMore->setToolTip(_("Add"));
    auto pLess = new QPushButton{CtIcons::icon("ct_remove"), QString{}};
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
        pRemove->setIcon(CtIcons::icon("ct_remove"));
        QObject::connect(pRemove, &QPushButton::clicked, &dialog, [&]() {
            remove = true;
            dialog.reject();
        });
    }
    QPushButton* const pSelect = pButtons->addButton(_("Select"), QDialogButtonBox::AcceptRole);
    pSelect->setIcon(CtIcons::icon("ct_painting"));
    pSelect->setDefault(true);
    QPalette green = pSelect->palette();
    green.setColor(QPalette::Button, QColor{0x12, 0xa4, 0x28});
    green.setColor(QPalette::ButtonText, Qt::white);
    pSelect->setPalette(green);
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

void CtDialogs::append_widget_timestamps(QVBoxLayout* pLayout, const int64_t tsCreation, const int64_t tsLastSave, const CtString& timestampFormat)
{
    auto pFrame = new QFrame;
    pFrame->setFrameShape(QFrame::StyledPanel);
    auto pGrid = new QGridLayout{pFrame};
    pGrid->setContentsMargins(4, 2, 4, 2);
    pGrid->setHorizontalSpacing(6);
    pGrid->setVerticalSpacing(2);
    pGrid->setColumnStretch(1, 1);
    int row{0};
    const auto f_add = [&](const CtString& label, const int64_t timestamp) {
        pGrid->addWidget(new QLabel{label + _(": ")}, row, 0);
        pGrid->addWidget(new QLabel{timestamp > 0 ? QString{str::time_format(timestampFormat, timestamp)} : QString{"—"}}, row++, 1);
    };
    f_add(_("Created"), tsCreation);
    f_add(_("Modified"), tsLastSave);
    pLayout->addWidget(pFrame);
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
    pImage->setPixmap(CtIcons::pixmap(icon, 16, dialog.devicePixelRatioF()));
    auto pEntry = new QLineEdit{entry_content};
    pEntry->selectAll();
    if (*icon) pRow->addWidget(pImage);
    else delete pImage;
    pRow->addWidget(pEntry, 1);
    pLayout->addLayout(pRow);
    if (not timestampFormat.empty()) append_widget_timestamps(pLayout, tsCreation, tsLastSave, timestampFormat);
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
