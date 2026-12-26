/*
 * ct_dialogs_find.cc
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
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_find_state.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_open.h"
#include <QAbstractTableModel>
#include <QButtonGroup>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTextCharFormat>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <memory>
#include <unordered_map>

namespace {

// What was written before, and at the end a line to forget it
QComboBox* history_combo(CtMaxSizedList<CtString>& history, const CtString& text)
{
    auto pCombo = new QComboBox;
    pCombo->setEditable(true);
    pCombo->setInsertPolicy(QComboBox::NoInsert);
    pCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    pCombo->setMinimumContentsLength(30);
    pCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    pCombo->setMaxVisibleItems(30);
    pCombo->setCompleter(nullptr);
    pCombo->lineEdit()->setClearButtonEnabled(true);
    for (const CtString& item : history) pCombo->addItem(item);
    if (not history.empty()) pCombo->addItem(CtString{"× "} + _("Reset"), true);
    pCombo->setCurrentIndex(-1);
    pCombo->setEditText(text);
    QObject::connect(pCombo, qOverload<int>(&QComboBox::activated), pCombo, [pCombo, &history](const int index) {
        if (not pCombo->itemData(index).toBool()) return;
        history.clear();
        pCombo->clear();
    });
    return pCombo;
}

QCheckBox* check_box(const CtString& label, const bool checked)
{
    auto pCheck = new QCheckBox{QString{label}};
    pCheck->setChecked(checked);
    return pCheck;
}

// One of several. The id of each one is its position
QButtonGroup* radio_buttons(QWidget* pParent, const std::vector<CtString>& labels, const int checked)
{
    auto pGroup = new QButtonGroup{pParent};
    for (size_t i = 0u; i < labels.size(); ++i) {
        auto pRadio = new QRadioButton{QString{labels[i]}};
        pGroup->addButton(pRadio, static_cast<int>(i));
        pRadio->setChecked(static_cast<int>(i) == checked);
    }
    return pGroup;
}

// A day and a time. Not valid when cancelled
QDateTime date_time_dialog(QWidget& parent, const CtString& title, const QDateTime& current)
{
    QDialog dialog{&parent};
    dialog.setWindowTitle(title);
    dialog.setObjectName("date_time");
    auto pLayout = new QVBoxLayout{&dialog};
    auto pCalendar = new QCalendarWidget;
    pCalendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    pCalendar->setSelectedDate(current.date());
    // The month has no colours of its own, and neither have the weekends
    QTextCharFormat plain;
    plain.setForeground(dialog.palette().color(QPalette::Text));
    for (const Qt::DayOfWeek day : {Qt::Saturday, Qt::Sunday}) pCalendar->setWeekdayTextFormat(day, plain);
    if (auto pMonth = pCalendar->findChild<QWidget*>("qt_calendar_navigationbar")) {
        QPalette colours = dialog.palette();
        colours.setColor(QPalette::Highlight, colours.color(QPalette::Base));
        colours.setColor(QPalette::HighlightedText, colours.color(QPalette::Text));
        pMonth->setPalette(colours);
        for (QToolButton* pButton : pMonth->findChildren<QToolButton*>()) pButton->setPalette(colours);
    }
    pLayout->addWidget(pCalendar);
    auto pTimeRow = new QHBoxLayout;
    const auto f_spin = [pTimeRow](const int max, const int value) {
        auto pSpin = new QSpinBox;
        pSpin->setRange(0, max);
        pSpin->setValue(value);
        pTimeRow->addWidget(pSpin);
        return pSpin;
    };
    QSpinBox* const pHour = f_spin(23, current.time().hour());
    QSpinBox* const pMinute = f_spin(59, current.time().minute());
    pLayout->addLayout(pTimeRow);
    QObject::connect(pCalendar, &QCalendarWidget::activated, &dialog, &QDialog::accept);
    if (not CtDialogs::run_ok_cancel(dialog, pLayout)) return {};
    return QDateTime{pCalendar->selectedDate(), QTime{pHour->value(), pMinute->value()}};
}

QWidget* note(const char* icon, const CtString& text)
{
    auto pWidget = new QWidget;
    auto pLayout = new QHBoxLayout{pWidget};
    pLayout->setContentsMargins(0, 0, 0, 0);
    auto pIcon = new QLabel;
    pIcon->setPixmap(CtIcons::icon(icon).pixmap(20, 20));
    pLayout->addWidget(pIcon);
    auto pLabel = new QLabel{text};
    pLabel->setTextFormat(Qt::PlainText);
    pLabel->setWordWrap(true);
    pLayout->addWidget(pLabel, 1);
    return pWidget;
}

// What was left out of the search
void add_notes(QVBoxLayout* pLayout, const CtFindState& state)
{
    if (state.skippedLocked) {
        pLayout->addWidget(note("ct_shield", _("At least one password protected area was skipped because it is locked.\nUnlock it and search again to include its content.")));
    }
    if (state.skippedExcluded) {
        pLayout->addWidget(note("ct_ghost", _("At least one node was skipped because of exclusions set in the node properties.\nIn order to clear all the exclusions, use the menu:\nSearch -> Clear All Exclusions From Search")));
    }
    if (state.skippedReadOnly) {
        pLayout->addWidget(note("ct_locked", _("At least one node was not changed because it is read only.")));
    }
}

class MatchesModel : public QAbstractTableModel
{
public:
    MatchesModel(CtActions* pActions, const std::vector<CtFindMatch>& matches, QObject* pParent)
     : QAbstractTableModel{pParent}, _pActions{pActions}, _matches{matches} {}
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : static_cast<int>(_matches.size()); }
    int columnCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : 3; }
    QVariant headerData(const int section, const Qt::Orientation orientation, const int role) const override {
        if (Qt::Horizontal != orientation or Qt::DisplayRole != role) return {};
        return QString{0 == section ? _("Node Name") : 1 == section ? _("Line") : _("Line Content")};
    }
    QVariant data(const QModelIndex& index, const int role) const override {
        if (not index.isValid() or static_cast<size_t>(index.row()) >= _matches.size()) return {};
        const CtFindMatch& match = _matches[static_cast<size_t>(index.row())];
        if (Qt::ToolTipRole == role) return QString{_names(match.node_id).second};
        if (Qt::DisplayRole != role) return {};
        if (0 == index.column()) return QString{_names(match.node_id).first};
        if (1 == index.column()) return match.line_num > 0 ? QVariant{match.line_num} : QVariant{};
        switch (match.kind) {
            case CtFindMatch::Kind::ImageText: return QString{CtString{"["} + _("Text in Images") + "] " + match.line};
            case CtFindMatch::Kind::Canvas:    return QString{CtString{"["} + _("Canvas") + "] " + match.line};
            default:                           return QString{match.line};
        }
    }
private:
    const std::pair<CtString, CtString>& _names(const int64_t nodeId) const {
        const auto it = _cache.find(nodeId);
        return it != _cache.end() ? it->second : _cache.emplace(nodeId, _pActions->find_node_names(nodeId)).first->second;
    }
    CtActions* const _pActions;
    const std::vector<CtFindMatch> _matches;
    mutable std::unordered_map<int64_t, std::pair<CtString, CtString>> _cache;
};

} // namespace

void CtDialogs::search_dialog(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state, const bool multiple_nodes, const bool replace)
{
    delete state.pSearchDialog;
    CtConfig* const pCtConfig = pCtMainWin->get_ct_config();
    auto pDialog = new QDialog{pCtMainWin};
    state.pSearchDialog = pDialog;
    pDialog->setAttribute(Qt::WA_DeleteOnClose);
    pDialog->setObjectName("search");
    pDialog->setWindowTitle(CtString{replace ? (multiple_nodes ? _("Replace in Multiple Nodes") : _("Replace in Current Node")) :
                                               (multiple_nodes ? _("Search in Multiple Nodes") : _("Search in Current Node"))});
    auto pLayout = new QVBoxLayout{pDialog};
    const auto f_group = [pLayout](const CtString& title) {
        QGroupBox* const pBox = group_box(title);
        pLayout->addWidget(pBox);
        return pBox;
    };

    QComboBox* pSearch = history_combo(pCtConfig->latestSearches, options.str_find);
    pSearch->setObjectName("search_for");
    (new QVBoxLayout{f_group(_("Search for"))})->addWidget(pSearch);
    QComboBox* pReplace{nullptr};
    if (replace) {
        pReplace = history_combo(pCtConfig->latestReplaces, ""); // always empty, so that an old one is not used by mistake
        pReplace->setObjectName("replace_with");
        (new QVBoxLayout{f_group(_("Replace with"))})->addWidget(pReplace);
    }

    QGroupBox* pOptionsBox = f_group(_("Search options"));
    auto pGrid = new QGridLayout{pOptionsBox};
    pGrid->setColumnStretch(0, 1);
    pGrid->setColumnStretch(1, 1);
    pGrid->setVerticalSpacing(1);
    int row{0};
    const auto f_line = [&]() {
        auto pLine = new QFrame;
        pLine->setFrameShape(QFrame::HLine);
        pGrid->addWidget(pLine, row++, 0, 1, 2);
    };
    QCheckBox* pMatchCase = check_box(_("Match Case"), options.match_case);
    QCheckBox* pRegExp = check_box(_("Regular Expression"), options.reg_exp);
    pRegExp->setObjectName("reg_exp");
    auto pHelp = new QToolButton;
    pHelp->setIcon(CtIcons::icon("ct_help"));
    pHelp->setToolTip(CtString{_("Online Manual")});
    pHelp->setMinimumWidth(80);
    QObject::connect(pHelp, &QToolButton::clicked, pDialog, []() { (void)CtOpen::web("https://www.pcre.org/current/doc/html/pcre2syntax.html"); });
    auto pRegExpRow = new QHBoxLayout;
    pRegExpRow->addWidget(pRegExp);
    pRegExpRow->addStretch(1);
    pRegExpRow->addWidget(pHelp);
    pGrid->addWidget(pMatchCase, row, 0);
    pGrid->addLayout(pRegExpRow, row++, 1);
    QCheckBox* pWholeWord = check_box(_("Whole Word"), options.whole_word);
    QCheckBox* pStartWord = check_box(_("Start Word"), options.start_word);
    pGrid->addWidget(pWholeWord, row, 0);
    pGrid->addWidget(pStartWord, row++, 1);
    QCheckBox* pAccents = check_box(_("Accent Insensitive"), options.accent_insensitive);
    QCheckBox* pOverride = check_box(_("Override Exclusions"), options.override_exclusions);
    pGrid->addWidget(pAccents, row, 0);
    if (multiple_nodes) pGrid->addWidget(pOverride, row, 1);
    else pOverride->setParent(pDialog), pOverride->hide();
    ++row;
    f_line();
    QButtonGroup* pWords = radio_buttons(pDialog, {_("More Words, Exact Match"), _("More Words, Disregard Order"), _("More Words, Match Any")}, options.multiple_words);
    pGrid->addWidget(pWords->button(0), row, 0, 2, 1);
    pGrid->addWidget(pWords->button(1), row++, 1);
    pGrid->addWidget(pWords->button(2), row++, 1);
    // They are only for a text that is not a regular expression
    const auto f_enable = [=](const bool reg_exp) {
        for (QAbstractButton* pButton : pWords->buttons()) pButton->setEnabled(not reg_exp);
        pWholeWord->setEnabled(not reg_exp);
        pStartWord->setEnabled(not reg_exp);
    };
    QObject::connect(pRegExp, &QCheckBox::toggled, pDialog, f_enable);
    f_enable(options.reg_exp);
    f_line();
    QButtonGroup* pDirection = radio_buttons(pDialog, {_("Forward"), _("Backward")}, options.direction_fw ? 0 : 1);
    pGrid->addWidget(pDirection->button(0), row, 0);
    pGrid->addWidget(pDirection->button(1), row++, 1);
    f_line();
    QButtonGroup* pRange = radio_buttons(pDialog, {_("All, List Matches"), _("First From Selection"), _("First in All Range")}, options.all_firstsel_firstall);
    pGrid->addWidget(pRange->button(0), row, 0, 2, 1);
    pGrid->addWidget(pRange->button(1), row++, 1);
    pGrid->addWidget(pRange->button(2), row++, 1);

    struct Filter { CtSearchOptions::time_search* pOption; QCheckBox* pCheck; std::shared_ptr<QDateTime> pTime; };
    std::vector<Filter> filters;
    QCheckBox *pContent{nullptr}, *pNames{nullptr}, *pCanvases{nullptr}, *pImages{nullptr}, *pOnlySelected{nullptr};
    if (multiple_nodes) {
        auto pTimeGrid = new QGridLayout{f_group(_("Time filter"))};
        pTimeGrid->setColumnStretch(0, 1);
        pTimeGrid->setColumnStretch(1, 1);
        pTimeGrid->setVerticalSpacing(1);
        const auto f_grid_line = [pTimeGrid]() {
            auto pLine = new QFrame;
            pLine->setFrameShape(QFrame::HLine);
            pTimeGrid->addWidget(pLine, pTimeGrid->rowCount(), 0, 1, 2);
        };
        const auto f_filter = [&](const CtString& label, CtSearchOptions::time_search& option) {
            auto pTime = std::make_shared<QDateTime>(QDateTime::fromSecsSinceEpoch(option.time));
            const auto f_text = [](const QDateTime& time) { return QLocale{}.toString(time, "dddd, d MMMM yyyy, HH:mm"); };
            auto pButton = new QPushButton{f_text(*pTime)};
            pButton->setAutoDefault(false);
            QObject::connect(pButton, &QPushButton::clicked, pDialog, [pDialog, pButton, pTime, label, f_text]() {
                const QDateTime time = date_time_dialog(*pDialog, label, *pTime);
                if (not time.isValid()) return;
                *pTime = time;
                pButton->setText(f_text(time));
            });
            QCheckBox* pCheck = check_box(label, option.on);
            const int line = pTimeGrid->rowCount();
            pTimeGrid->addWidget(pCheck, line, 0);
            pTimeGrid->addWidget(pButton, line, 1);
            filters.push_back(Filter{&option, pCheck, pTime});
        };
        f_filter(_("Node Created After"), options.ts_cre_after);
        f_filter(_("Node Created Before"), options.ts_cre_before);
        f_grid_line();
        f_filter(_("Node Modified After"), options.ts_mod_after);
        f_filter(_("Node Modified Before"), options.ts_mod_before);
        f_grid_line();

        auto pWhere = new QHBoxLayout;
        pWhere->setSpacing(8);
        pLayout->addLayout(pWhere);
        pWhere->addWidget(pContent = check_box(_("Node Content"), options.node_content));
        pWhere->addWidget(pNames = check_box(_("Node Name and Tags"), options.node_name_n_tags));
        pWhere->addWidget(pCanvases = check_box(_("Drawing Canvases"), options.drawing_canvases));
        pWhere->addWidget(pImages = check_box(_("Text in Images"), options.text_in_images));
        pWhere->addStretch();
        pLayout->addWidget(pOnlySelected = check_box(_("Only Selected Node and Subnodes"), options.only_sel_n_subnodes));
        // There is no text to replace in them
        if (replace) for (QCheckBox* pCheck : {pCanvases, pImages}) { pCheck->setChecked(false); pCheck->setEnabled(false); }
    }
    QCheckBox* pIterated = check_box(_("Show Iterated Find/Replace Dialog"), options.iterative_dialog);
    pLayout->addWidget(pIterated);
    QCheckBox* pInLinks{nullptr};
    if (replace) {
        pInLinks = check_box(_("Replace in Link Targets"), options.replace_in_link_targets);
        (new QVBoxLayout{f_group(_("Replace options"))})->addWidget(pInLinks);
    }

    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel};
    pLayout->addWidget(pButtons);
    QPushButton* pOk = pButtons->button(QDialogButtonBox::Ok);
    pOk->setDefault(true);
    const auto f_can_search = [=]() {
        pOk->setEnabled(not pSearch->currentText().isEmpty() and
                        (not pContent or pContent->isChecked() or pNames->isChecked() or pCanvases->isChecked() or pImages->isChecked()));
    };
    QObject::connect(pSearch, &QComboBox::editTextChanged, pDialog, f_can_search);
    for (QCheckBox* pCheck : {pContent, pNames, pCanvases, pImages}) if (pCheck) QObject::connect(pCheck, &QCheckBox::toggled, pDialog, f_can_search);
    f_can_search();
    QObject::connect(pButtons, &QDialogButtonBox::rejected, pDialog, &QDialog::reject);
    QObject::connect(pButtons, &QDialogButtonBox::accepted, pDialog, [=, &options, &state]() {
        // All the matches would be deleted (cherrytree #2850)
        if (pReplace and pReplace->currentText().isEmpty() and pRange->checkedId() == 0 and
            not question_dialog(_("The Replace field is empty: all found occurrences will be erased.\nDo you want to continue?"), *pDialog))
        {
            return;
        }
        options.str_find = CtString{pSearch->currentText()};
        pCtConfig->latestSearches.move_or_push_front(CtString{pSearch->currentText()});
        if (pReplace) {
            options.str_replace = CtString{pReplace->currentText()};
            if (not pReplace->currentText().isEmpty()) pCtConfig->latestReplaces.move_or_push_front(CtString{pReplace->currentText()});
            options.replace_in_link_targets = pInLinks->isChecked();
        }
        options.match_case = pMatchCase->isChecked();
        options.reg_exp = pRegExp->isChecked();
        options.accent_insensitive = pAccents->isChecked();
        options.whole_word = pWholeWord->isChecked();
        options.start_word = pStartWord->isChecked();
        options.multiple_words = pCtConfig->multipleWordsSearchType = pWords->checkedId();
        options.direction_fw = 0 == pDirection->checkedId();
        options.all_firstsel_firstall = pRange->checkedId();
        options.iterative_dialog = pIterated->isChecked();
        for (const Filter& filter : filters) *filter.pOption = {static_cast<std::time_t>(filter.pTime->toSecsSinceEpoch()), filter.pCheck->isChecked()};
        if (multiple_nodes) {
            options.override_exclusions = pOverride->isChecked();
            options.node_content = pContent->isChecked();
            options.node_name_n_tags = pNames->isChecked();
            if (not replace) {
                options.drawing_canvases = pCanvases->isChecked();
                options.text_in_images = pImages->isChecked();
            }
            options.only_sel_n_subnodes = pOnlySelected->isChecked();
            // Every node has a line with any text: only the names are wanted (cherrytree #2190)
            if (options.reg_exp and options.str_find == ".*") {
                options.node_content = false;
                options.node_name_n_tags = true;
            }
        }
        state.type = multiple_nodes ? CtFindState::Type::MultipleNodes : CtFindState::Type::SingleNode;
        state.replace = replace;
        pDialog->accept();
        // After the dialog has gone
        CtActions* const pActions = pCtMainWin->get_ct_actions();
        QMetaObject::invokeMethod(pCtMainWin, [pActions]() { pActions->find_start(); }, Qt::QueuedConnection);
    });
    QObject::connect(pDialog, &QDialog::rejected, pCtMainWin, [pCtMainWin]() { pCtMainWin->get_ct_actions()->find_clear_highlights(); });
    pSearch->lineEdit()->selectAll();
    pSearch->setFocus();
    pDialog->show();
}

void CtDialogs::no_matches_dialog(CtMainWin* pCtMainWin, const CtFindState& state, const CtString& pattern)
{
    if (get_no_gui()) {
        ctlog::info("not found: {}", pattern);
        return;
    }
    QDialog dialog{pCtMainWin};
    dialog.setObjectName("no_matches");
    dialog.setWindowTitle(CtString{"'"} + pattern + "'  -  0 " + _("Matches"));
    auto pLayout = new QVBoxLayout{&dialog};
    auto pLabel = new QLabel{CtString{str::format(str::no_markup(_("<b>The pattern '%s' was not found</b>")), pattern)}};
    pLabel->setTextFormat(Qt::PlainText);
    pLabel->setWordWrap(true);
    pLayout->addWidget(pLabel);
    add_notes(pLayout, state);
    auto pButtons = new QDialogButtonBox{QDialogButtonBox::Ok};
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    pLayout->addWidget(pButtons);
    dialog.setMinimumWidth(300);
    (void)dialog.exec();
}

void CtDialogs::match_dialog(CtMainWin* pCtMainWin, CtFindState& state)
{
    if (state.pMatchesDialog) {
        state.pMatchesDialog->raise();
        state.pMatchesDialog->activateWindow();
        return;
    }
    if (state.matches.empty()) {
        warning_dialog(_("No Previous Search Was Performed During This Session."), *pCtMainWin);
        return;
    }
    CtActions* const pActions = pCtMainWin->get_ct_actions();
    auto pDialog = new QDialog{pCtMainWin};
    state.pMatchesDialog = pDialog;
    pDialog->setAttribute(Qt::WA_DeleteOnClose);
    pDialog->setObjectName("matches");
    pDialog->setWindowTitle(CtString{"'"} + pActions->find_options().str_find + "'  -  " + std::to_string(state.matches.size()) + " " + _("Matches"));
    pDialog->resize(700, 350);
    auto pLayout = new QVBoxLayout{pDialog};
    auto pView = new QTreeView;
    pView->setRootIsDecorated(false);
    pView->setUniformRowHeights(true);
    pView->setModel(new MatchesModel{pActions, state.matches, pView});
    pView->resizeColumnToContents(0);
    pView->resizeColumnToContents(1);
    pLayout->addWidget(pView);
    add_notes(pLayout, state);
    auto pButtons = new QDialogButtonBox;
    const CtString shortcut = pCtMainWin->get_ct_menu().get_shortcut_text("toggle_show_allmatches_dlg");
    QPushButton* pHide = pButtons->addButton(CtString{shortcut.empty() ? CtString{_("Close")} : CtString{str::format(_("Hide (Restore with '%s')"), shortcut)}}, QDialogButtonBox::RejectRole);
    pHide->setIcon(CtIcons::icon("ct_close"));
    pHide->setAutoDefault(false);
    pLayout->addWidget(pButtons);
    QObject::connect(pButtons, &QDialogButtonBox::rejected, pDialog, &QDialog::reject);

    if (state.selectedRow >= 0) {
        const QModelIndex index = pView->model()->index(state.selectedRow, 0);
        pView->setCurrentIndex(index);
        pView->scrollTo(index, QAbstractItemView::PositionAtCenter);
    }
    const auto f_show = [pActions, &state](const QModelIndex& index) {
        if (not index.isValid() or static_cast<size_t>(index.row()) >= state.matches.size()) return;
        state.selectedRow = index.row();
        pActions->find_show_match(state.matches[static_cast<size_t>(index.row())]);
    };
    QObject::connect(pView->selectionModel(), &QItemSelectionModel::currentChanged, pDialog, f_show);
    // The same line again, after the page was moved
    QObject::connect(pView, &QTreeView::clicked, pDialog, f_show);
    QObject::connect(pDialog, &QDialog::rejected, pCtMainWin, [pActions]() { pActions->find_clear_highlights(); });
    pView->setFocus();
    pDialog->show();
}

void CtDialogs::iterated_find_dialog(CtMainWin* pCtMainWin, CtFindState& state)
{
    if (state.pIteratedDialog) {
        state.pIteratedDialog->show();
        state.pIteratedDialog->raise();
        return;
    }
    CtActions* const pActions = pCtMainWin->get_ct_actions();
    auto pDialog = new QDialog{pCtMainWin};
    state.pIteratedDialog = pDialog;
    pDialog->setObjectName("iterated");
    pDialog->setWindowTitle(CtString{_("Iterate Latest Find/Replace")});
    auto pLayout = new QHBoxLayout{pDialog};
    const auto f_button = [&](const char* name, const char* icon, const CtString& label, std::function<void()> f_do) {
        auto pButton = new QPushButton{CtIcons::icon(icon), QString{label}};
        pButton->setObjectName(name);
        pButton->setAutoDefault(true);
        pLayout->addWidget(pButton);
        QObject::connect(pButton, &QPushButton::clicked, pDialog, std::move(f_do));
        return pButton;
    };
    (void)f_button("close", "ct_close", _("Close"), [pDialog]() { pDialog->reject(); });
    (void)f_button("previous", "ct_find_back", _("Find Previous"), [pActions]() { pActions->find_step(true/*backwards*/); });
    QPushButton* pNext = f_button("next", "ct_find_again", _("Find Next"), [pActions]() { pActions->find_step(false/*backwards*/); });
    (void)f_button("replace", "ct_find_replace", _("Replace"), [pActions]() { pActions->replace_step(); });
    (void)f_button("undo", "ct_undo", _("Undo"), [pActions]() { pActions->requested_step_back(); });
    QObject::connect(pDialog, &QDialog::rejected, pCtMainWin, [pActions]() { pActions->find_clear_highlights(); });
    pNext->setDefault(true);
    pNext->setFocus();
    pDialog->show();
}
