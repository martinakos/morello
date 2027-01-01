/*
 * ct_dialogs_find.cc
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

#include "ct_actions.h"
#include "ct_config.h"
#include "ct_dialog_widgets.h"
#include "ct_dialogs.h"
#include "ct_find_state.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include "ct_open.h"
#include "ct_style.h"
#include <QAbstractItemModel>
#include <QApplication>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWindow>
#include <optional>

namespace {

constexpr int SEARCH_AGAIN_DELAY{300}; // milliseconds after a click on an option, for several clicks together
constexpr int ROW_HEIGHT{28};
constexpr int SELECT_ALL_MARGIN{20}; // to be over the ticks of the nodes

// What was written before, and at the end a line to forget it
QComboBox* history_combo(CtMaxSizedList<CtString>& history)
{
    auto pCombo = new QComboBox;
    pCombo->setEditable(true);
    pCombo->setInsertPolicy(QComboBox::NoInsert);
    pCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    pCombo->setMinimumContentsLength(30);
    pCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    pCombo->setMaxVisibleItems(30);
    pCombo->setCompleter(nullptr);
    QObject::connect(pCombo, qOverload<int>(&QComboBox::activated), pCombo, [pCombo, &history](const int index) {
        if (not pCombo->itemData(index).toBool()) return;
        history.clear();
        pCombo->clear();
    });
    return pCombo;
}

void fill_history(QComboBox* pCombo, const CtMaxSizedList<CtString>& history, const CtString& text)
{
    const QSignalBlocker blocker{pCombo};
    pCombo->clear();
    for (const CtString& item : history) pCombo->addItem(item);
    if (not history.empty()) pCombo->addItem(CtString{"× "} + _("Reset"), true);
    pCombo->setCurrentIndex(-1);
    pCombo->setEditText(text);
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
    pIcon->setPixmap(CtIcons::command_icon(icon).pixmap(20, 20));
    pLayout->addWidget(pIcon);
    auto pLabel = new QLabel{text};
    pLabel->setTextFormat(Qt::PlainText);
    pLabel->setWordWrap(true);
    pLayout->addWidget(pLabel, 1);
    return pWidget;
}

// ---- The matches of each node

class MatchesModel : public QAbstractItemModel
{
public:
    enum Role { MatchRole = Qt::UserRole, NoteRole }; // a CtFindMatch of a row, and the text beside a name

    MatchesModel(CtMainWin* pCtMainWin, const std::vector<CtFindMatch>& matches, QObject* pParent)
     : QAbstractItemModel{pParent}, _pCtMainWin{pCtMainWin}, _matches{matches} {}

    // The matches are new
    void reset(const bool ticked) {
        beginResetModel();
        _ticked.assign(_matches.size(), ticked);
        _isEmpty = false;
        _make_groups();
        endResetModel();
    }
    // Only these ones of before are left
    void keep(const std::vector<size_t>& kept) {
        beginResetModel();
        std::vector<bool> ticked;
        for (const size_t i : kept) ticked.push_back(i < _ticked.size() and _ticked[i]);
        _ticked = std::move(ticked);
        _make_groups();
        endResetModel();
    }
    // The ticks of all the matches. The view has to be painted again
    void set_all_ticked(const bool on) {
        _ticked.assign(_matches.size(), on);
        if (not _groups.empty()) Q_EMIT dataChanged(index(0, 0), index(static_cast<int>(_groups.size()) - 1, 0));
    }
    // They are of another search
    void clear() {
        beginResetModel();
        _isEmpty = true;
        _make_groups();
        endResetModel();
    }
    // With ticks, and only what can be replaced
    void set_replace(const bool on, const bool inLinks) {
        if (on == _isReplace and inLinks == _inLinks) return;
        beginResetModel();
        _isReplace = on;
        _inLinks = inLinks;
        _make_groups();
        endResetModel();
    }
    bool is_replace() const { return _isReplace; }
    // How many can be replaced, and which ones have a tick
    size_t num_replaceable() const {
        size_t ret{0u};
        for (const Group& group : _groups) if (not group.isReadOnly) ret += group.rows.size();
        return ret;
    }
    std::vector<size_t> get_ticked() const {
        std::vector<size_t> ret;
        for (const Group& group : _groups) {
            if (not group.isReadOnly) std::copy_if(group.rows.begin(), group.rows.end(), std::back_inserter(ret), [this](const size_t i) { return _ticked[i]; });
        }
        return ret;
    }
    const CtFindMatch* get_match(const QModelIndex& index) const {
        return index.isValid() and index.internalId() > 0u ? &_matches[_groups[index.internalId() - 1u].rows[static_cast<size_t>(index.row())]] : nullptr;
    }

    QModelIndex index(const int row, const int column, const QModelIndex& parent = {}) const override {
        if (0 != column or row < 0 or row >= rowCount(parent)) return {};
        return createIndex(row, column, parent.isValid() ? static_cast<quintptr>(parent.row()) + 1u : quintptr{0u});
    }
    QModelIndex parent(const QModelIndex& index) const override {
        return index.isValid() and index.internalId() > 0u ? createIndex(static_cast<int>(index.internalId()) - 1, 0, quintptr{0u}) : QModelIndex{};
    }
    int rowCount(const QModelIndex& parent = {}) const override {
        if (not parent.isValid()) return static_cast<int>(_groups.size());
        return 0u == parent.internalId() ? static_cast<int>(_groups[static_cast<size_t>(parent.row())].rows.size()) : 0;
    }
    int columnCount(const QModelIndex& = {}) const override { return 1; }
    Qt::ItemFlags flags(const QModelIndex& index) const override {
        Qt::ItemFlags ret = QAbstractItemModel::flags(index);
        if (_isReplace and index.isValid() and not _group(index).isReadOnly) ret |= Qt::ItemIsUserCheckable;
        return ret;
    }
    QVariant data(const QModelIndex& index, const int role) const override {
        if (not index.isValid()) return {};
        const Group& group = _group(index);
        if (Qt::ToolTipRole == role) return QString{group.path};
        if (Qt::CheckStateRole == role) {
            if (not _isReplace or group.isReadOnly) return {};
            if (index.internalId() > 0u) return _ticked[group.rows[static_cast<size_t>(index.row())]] ? Qt::Checked : Qt::Unchecked;
            const auto num = static_cast<size_t>(std::count_if(group.rows.begin(), group.rows.end(), [this](const size_t i) { return _ticked[i]; }));
            return 0u == num ? Qt::Unchecked : num == group.rows.size() ? Qt::Checked : Qt::PartiallyChecked;
        }
        if (const CtFindMatch* const pMatch = get_match(index)) {
            if (Qt::DisplayRole == role) return QString{pMatch->line};
            if (NoteRole != role) return {};
            switch (pMatch->kind) {
                case CtFindMatch::Kind::Name:      return QString{_("Name")};
                case CtFindMatch::Kind::Tags:      return QString{_("Tags")};
                case CtFindMatch::Kind::ImageText: return QString{_("Text in Images")};
                case CtFindMatch::Kind::Canvas:    return QString{_("Canvas")};
                default:                           return pMatch->line_num > 0 ? QString::number(pMatch->line_num) : QString{};
            }
        }
        if (Qt::DisplayRole == role) return QString{group.name};
        if (Qt::DecorationRole == role) return group.icon;
        if (NoteRole == role) return _isReplace and group.isReadOnly ? QString{_("Read only: it stays as it is")} : QString::number(group.rows.size());
        return {};
    }
    bool setData(const QModelIndex& index, const QVariant& value, const int role) override {
        if (Qt::CheckStateRole != role or not (flags(index) & Qt::ItemIsUserCheckable)) return false;
        const Group& group = _group(index);
        const bool on = Qt::Unchecked != value.toInt();
        if (index.internalId() > 0u) {
            _ticked[group.rows[static_cast<size_t>(index.row())]] = on;
            Q_EMIT dataChanged(index, index);
            Q_EMIT dataChanged(index.parent(), index.parent());
        }
        else {
            for (const size_t i : group.rows) _ticked[i] = on;
            Q_EMIT dataChanged(index, index);
            Q_EMIT dataChanged(this->index(0, 0, index), this->index(static_cast<int>(group.rows.size()) - 1, 0, index));
        }
        return true;
    }

private:
    struct Group {
        CtString            name;
        CtString            path;
        QIcon               icon;
        bool                isReadOnly{false};
        std::vector<size_t> rows; // places in the list of the matches
    };
    const Group& _group(const QModelIndex& index) const { return _groups[index.internalId() > 0u ? index.internalId() - 1u : static_cast<size_t>(index.row())]; }
    bool _can_be_replaced(const CtFindMatch& match) const {
        switch (match.kind) {
            case CtFindMatch::Kind::Text:
            case CtFindMatch::Kind::Name:      return true;
            case CtFindMatch::Kind::LinkTarget:
            case CtFindMatch::Kind::ImageLink: return _inLinks;
            default:                           return false;
        }
    }
    void _make_groups() {
        _groups.clear();
        if (_isEmpty) return;
        int64_t nodeId{-1};
        for (size_t i = 0u; i < _matches.size(); ++i) {
            if (_isReplace and not _can_be_replaced(_matches[i])) continue;
            if (_groups.empty() or _matches[i].node_id != nodeId) {
                nodeId = _matches[i].node_id;
                Group group;
                if (const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId)) {
                    group.name = treeIter.get_node_name();
                    group.path = CtMiscUtil::get_node_hierarchical_name(treeIter, "  /  ", false/*for_filename*/, true/*root_to_leaf*/);
                    group.icon = CtIcons::icon(treeIter.get_node_icon());
                    group.isReadOnly = treeIter.get_node_read_only();
                }
                _groups.push_back(std::move(group));
            }
            _groups.back().rows.push_back(i);
        }
    }
    CtMainWin* const                _pCtMainWin;
    const std::vector<CtFindMatch>& _matches;
    std::vector<bool>               _ticked;
    std::vector<Group>              _groups;
    bool                            _isEmpty{true};
    bool                            _isReplace{false};
    bool                            _inLinks{false};
};

// A name with what is beside it, or a line with the match marked in it, and with the new text when it is replaced
class MatchDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    // The new text of a match
    std::function<CtString(const CtFindMatch&)> fNewText;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override {
        return QSize{100, std::max(ROW_HEIGHT, option.fontMetrics.height() + 8)};
    }
    void paint(QPainter* pPainter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem row = option;
        initStyleOption(&row, index);
        const QStyle* const pStyle = row.widget ? row.widget->style() : QApplication::style();
        QRect place = pStyle->subElementRect(QStyle::SE_ItemViewItemText, &row, row.widget).adjusted(3, 0, 0, 0);
        const bool isRtl = Qt::RightToLeft == row.direction;
        if (isRtl) place.setLeft(row.rect.left() + 8);
        else place.setRight(row.rect.right() - 8);
        row.text.clear();
        pStyle->drawControl(QStyle::CE_ItemViewItem, &row, pPainter, row.widget);

        const CtStyleColours& colours = CtStyleColours::get(row.palette);
        const bool isDark = row.palette.color(QPalette::Base).lightness() < 128;
        const QString note = index.data(MatchesModel::NoteRole).toString();
        const auto pModel = static_cast<const MatchesModel*>(index.model());
        const CtFindMatch* const pMatch = pModel->get_match(index);
        std::vector<Part> parts;
        if (not pMatch) {
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            QTextCharFormat quiet;
            quiet.setForeground(colours.quiet);
            parts = {{index.data().toString(), bold}, {"   " + note, quiet}};
        }
        else {
            const int noteWidth = row.fontMetrics.horizontalAdvance(note);
            pPainter->setPen(colours.quiet);
            pPainter->setFont(row.font);
            pPainter->drawText(place, static_cast<int>(isRtl ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter | Qt::TextSingleLine, note);
            if (isRtl) place.setLeft(place.left() + noteWidth + 14);
            else place.setRight(place.right() - noteWidth - 14);
            const QString line = pMatch->line;
            // the match can be seen also when it is far from the start
            const QString before = row.fontMetrics.elidedText(line.left(pMatch->line_start), Qt::ElideLeft, place.width() / 2);
            const QString found = line.mid(pMatch->line_start, pMatch->line_end - pMatch->line_start);
            const QString after = line.mid(pMatch->line_end);
            const bool isReplaced = pModel->is_replace() and Qt::Checked == index.data(Qt::CheckStateRole).toInt();
            QTextCharFormat mark;
            if (isReplaced) {
                mark.setFontStrikeOut(true);
                mark.setForeground(colours.quiet);
                QTextCharFormat added;
                added.setFontWeight(QFont::Bold);
                added.setForeground(colours.accent);
                // a thin space, for the end of the old text to be seen
                const bool isName = CtFindMatch::Kind::Name == pMatch->kind; // all of it is replaced at once
                const CtString newText = fNewText(*pMatch);
                if (isName) parts = {{line, mark}, {newText.empty() ? QString{} : QString{QChar{0x2009}}, {}}, {newText, added}};
                else parts = {{before, {}}, {found, mark}, {newText.empty() ? QString{} : QString{QChar{0x2009}}, {}}, {newText, added}, {after, {}}};
            }
            else {
                mark.setFontWeight(QFont::Bold);
                mark.setBackground(isDark ? QColor{0xff6b5518} : QColor{0xffffe9a8});
                parts = {{before, {}}, {found, mark}, {after, {}}};
            }
        }
        _draw(pPainter, place, row, parts, colours.text);
    }

private:
    struct Part { QString text; QTextCharFormat format; };
    static void _draw(QPainter* pPainter, const QRect& place, const QStyleOptionViewItem& row, const std::vector<Part>& parts, const QColor& colour) {
        QString text;
        QList<QTextLayout::FormatRange> formats;
        for (const Part& part : parts) {
            QString shown = part.text;
            shown.replace('\n', ' ');
            formats.append({static_cast<int>(text.size()), static_cast<int>(shown.size()), part.format});
            text += shown;
        }
        QTextOption option;
        option.setWrapMode(QTextOption::NoWrap);
        option.setTextDirection(row.direction);
        const auto f_layout = [&](QTextLayout& layout) {
            layout.setTextOption(option);
            layout.setFormats(formats);
            layout.beginLayout();
            QTextLine line = layout.createLine();
            line.setLineWidth(place.width());
            layout.endLayout();
            return line;
        };
        QTextLayout layout{text, row.font};
        QTextLine line = f_layout(layout);
        if (line.isValid() and line.naturalTextWidth() > place.width()) {
            // one position of the text for each formatted part, so it is cut after the last letter with room
            const int room = place.width() - row.fontMetrics.horizontalAdvance(QChar{0x2026});
            int end = static_cast<int>(text.size());
            while (end > 0 and std::abs(line.cursorToX(end) - line.cursorToX(0)) > room) end -= std::max(1, (end - 1) / 60);
            text = text.left(end) + QChar{0x2026};
            QTextLayout cut{text, row.font};
            line = f_layout(cut);
            pPainter->setPen(colour);
            cut.draw(pPainter, QPointF(place.x(), place.y() + (place.height() - line.height()) / 2.), {}, place);
            return;
        }
        pPainter->setPen(colour);
        layout.draw(pPainter, QPointF(place.x(), place.y() + (place.height() - line.height()) / 2.), {}, place);
    }
};

// ---- The window

// Before the window is shown. GNOME does not maximize the windows that say they are dialogs, so on X11 this one says
// that it is a normal one. It is still in front of the main window
void let_maximize(QDialog& dialog)
{
    dialog.setWindowFlag(Qt::WindowMaximizeButtonHint);
    dialog.setWindowFlag(Qt::WindowMinimizeButtonHint); // GNOME shows both buttons
    if (QGuiApplication::platformName() != "xcb") return;
    (void)dialog.winId(); // makes the window of the system
    dialog.windowHandle()->destroy();
    dialog.windowHandle()->setProperty("_q_xcb_wm_window_type", 1/*normal*/); // Qt reads it when it makes the window
    dialog.windowHandle()->create();
}

class SearchDialog : public QDialog
{
public:
    SearchDialog(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state);

    // For a new search with the options
    void start(const bool replace);
    // After a search
    void show_matches();
    // Without a search: its nodes are of a document that is closed
    void forget();
    void keep(const std::vector<size_t>& kept);
    void done(int result) override;

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override;
    bool event(QEvent* pEvent) override;
    void hideEvent(QHideEvent* pEvent) override;

private:
    enum Scope { AllNodes, WithSubnodes, ThisNode };
    enum When { AnyTime, After, Before, Between };
    // When a node was created, or modified
    struct Dates {
        QWidget*     pRow{nullptr};
        QComboBox*   pWhen{nullptr};
        QPushButton* pAfter{nullptr};
        QPushButton* pBefore{nullptr};
        QDateTime    after;
        QDateTime    before;
    };
    QWidget* _make_filters();
    void     _colour_filters();
    void     _make_shortcuts();
    Dates    _make_dates(const CtString& name, const char* id);
    static void _show_dates(const Dates& dates);
    void     _load_options();
    void     _save_options();
    bool     _can_search() const;
    bool     _can_replace() const { return not _finder or _finder->can_replace(); } // what was found
    int      _num_filters() const;
    void     _search();
    void     _replace();
    // An option was changed: the matches are the ones of before, until the next search
    void     _option_changed(const bool searchAgain);
    void     _set_replace(const bool on);
    void     _update();
    void     _show_notes();
    // Also when it is minimized, and maximized when it was closed so
    void     _show_window();

    CtMainWin* const _pCtMainWin;
    CtSearchOptions& _options;
    CtFindState&     _state;
    QComboBox*       _pFind;
    QComboBox*       _pWith;
    QWidget*         _pWithRow;
    CtToggleButton*  _pMatchCase;
    CtToggleButton*  _pWholeWord;
    CtToggleButton*  _pRegExp;
    QToolButton*     _pRegExpHelp;
    CtChoiceBar*     _pScope;
    CtToggleButton*  _pReplaceMode;
    CtToggleButton*  _pFiltersButton;
    QWidget*         _pFilters{nullptr};
    QCheckBox*       _pContent;
    QCheckBox*       _pNames;
    QCheckBox*       _pCanvases;
    QCheckBox*       _pImages;
    QCheckBox*       _pStartWord;
    QCheckBox*       _pAccents;
    QCheckBox*       _pOverride;
    QCheckBox*       _pInLinks;
    CtChoiceBar*     _pWords;
    Dates            _created;
    Dates            _modified;
    QTreeView*       _pView;
    MatchesModel*    _pModel;
    QVBoxLayout*     _pNotes;
    QLabel*          _pCount;
    QCheckBox*       _pSelectAll;
    QPushButton*     _pSearchButton;
    QPushButton*     _pReplaceButton;
    std::vector<std::pair<QShortcut*, std::string>> _shortcuts; // and the command of each one
    QTimer           _searchAgain;
    CtString         _replaced;           // what the last replace did, until the next search
    bool             _hasSearched{false}; // the list is of a search of this window
    bool             _isOutdated{false};
    bool             _isLoading{false};
    bool             _wasMaximized{false}; // when it was closed
    bool             _isToBePlaced{false}; // opened maximized: GNOME has no other place for it than a corner
    std::optional<CtFinder> _finder;      // of the list
};

SearchDialog::SearchDialog(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state)
 : QDialog{pCtMainWin}
 , _pCtMainWin{pCtMainWin}
 , _options{options}
 , _state{state}
{
    CtConfig* const pCtConfig = pCtMainWin->get_ct_config();
    setObjectName("search");
    setWindowTitle(_("Search"));
    auto pLayout = new QVBoxLayout{this};
    pLayout->setContentsMargins(16, 14, 16, 14);
    pLayout->setSpacing(10);

    // ---- the text, with its buttons inside the field
    auto pFindRow = new QHBoxLayout;
    _pFind = history_combo(pCtConfig->latestSearches);
    _pFind->setObjectName("search_for");
    _pFind->lineEdit()->setPlaceholderText(_("Search for"));
    _pFind->installEventFilter(this); // it has the focus, and not its field
    auto pInField = new QHBoxLayout{_pFind->lineEdit()};
    pInField->setContentsMargins(0, 0, 0, 0);
    pInField->setSpacing(1);
    pInField->addStretch(1);
    int width{0};
    const auto f_in_field = [&](const CtString& name, const CtString& toolTip, const char* id) {
        auto pButton = new CtToggleButton{name, ""};
        pButton->setObjectName(id);
        pButton->setToolTip(toolTip);
        pButton->setAccessibleName(toolTip);
        pButton->setCursor(Qt::ArrowCursor);
        pInField->addWidget(pButton);
        width += pButton->sizeHint().width() + 1;
        connect(pButton, &QToolButton::toggled, this, [this]() { _option_changed(true/*searchAgain*/); });
        return pButton;
    };
    _pMatchCase = f_in_field("Aa", _("Match Case"), "match_case");
    _pWholeWord = f_in_field("ab", _("Whole Word"), "whole_word");
    QFont underlined = _pWholeWord->font();
    underlined.setUnderline(true);
    _pWholeWord->setFont(underlined);
    _pRegExp = f_in_field(".*", _("Regular Expression"), "reg_exp");
    _pFind->lineEdit()->setTextMargins(isRightToLeft() ? width : 0, 0, isRightToLeft() ? 0 : width, 0);
    _pRegExpHelp = new QToolButton;
    _pRegExpHelp->setAutoRaise(true);
    _pRegExpHelp->setIcon(CtIcons::command_icon("ct_help"));
    _pRegExpHelp->setToolTip(CtString{_("Regular Expression")} + ": " + _("Online Manual"));
    connect(_pRegExpHelp, &QToolButton::clicked, this, []() { (void)CtOpen::web("https://www.pcre.org/current/doc/html/pcre2syntax.html"); });
    _pSearchButton = new QPushButton{_("Search")};
    _pSearchButton->setObjectName("search_button");
    _pSearchButton->setAutoDefault(false);
    pFindRow->addWidget(_pFind, 1);
    pFindRow->addWidget(_pRegExpHelp);
    pFindRow->addWidget(_pSearchButton);
    pLayout->addLayout(pFindRow);

    // ---- the new text
    _pWithRow = new QWidget;
    auto pWithLayout = new QHBoxLayout{_pWithRow};
    pWithLayout->setContentsMargins(0, 0, 0, 0);
    pWithLayout->setSpacing(12);
    _pWith = history_combo(pCtConfig->latestReplaces);
    _pWith->setObjectName("replace_with");
    _pWith->lineEdit()->setPlaceholderText(_("Replace with"));
    _pWith->lineEdit()->setClearButtonEnabled(true);
    _pWith->installEventFilter(this);
    _pInLinks = new QCheckBox{_("Replace in Link Targets")};
    _pInLinks->setObjectName("in_links");
    pWithLayout->addWidget(_pWith, 1);
    pWithLayout->addWidget(_pInLinks);
    pLayout->addWidget(_pWithRow);

    // ---- where, and the buttons that open the rest
    auto pScopeRow = new QHBoxLayout;
    _pScope = new CtChoiceBar{{_("All Nodes"), _("With Subnodes"), _("This Node")}, AllNodes};
    _pScope->setObjectName("scope");
    _pScope->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    _pReplaceMode = new CtToggleButton{_("Replace"), "strip_replace"};
    _pReplaceMode->setObjectName("replace_mode");
    _pFiltersButton = new CtToggleButton{_("Filters"), "strip_filters"};
    _pFiltersButton->setObjectName("filters_button");
    pScopeRow->addWidget(_pScope);
    pScopeRow->addStretch(1);
    pScopeRow->addWidget(_pReplaceMode);
    pScopeRow->addWidget(_pFiltersButton);
    pLayout->addLayout(pScopeRow);
    pLayout->addWidget(_pFilters = _make_filters());
    _colour_filters();

    // ---- the matches, and above them one tick for all
    auto pMatches = new QVBoxLayout;
    pMatches->setSpacing(4);
    _pSelectAll = new QCheckBox{_("Select All")};
    _pSelectAll->setObjectName("select_all");
    connect(_pSelectAll, &QCheckBox::clicked, this, [this]() {
        _pModel->set_all_ticked(_pModel->get_ticked().size() < _pModel->num_replaceable());
        _pView->viewport()->update();
        _update();
    });
    auto pSelectRow = new QHBoxLayout;
    pSelectRow->setContentsMargins(SELECT_ALL_MARGIN, 0, SELECT_ALL_MARGIN, 0);
    pSelectRow->addWidget(_pSelectAll);
    pMatches->addLayout(pSelectRow);
    _pView = new QTreeView;
    _pView->setObjectName("matches");
    _pView->setHeaderHidden(true);
    _pView->setUniformRowHeights(true);
    _pView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    _pView->setMinimumHeight(150);
    _pModel = new MatchesModel{pCtMainWin, state.matches, _pView};
    _pView->setModel(_pModel);
    auto pDelegate = new MatchDelegate{_pView};
    pDelegate->fNewText = [this](const CtFindMatch& match) -> CtString {
        const CtString with{_pWith->currentText()};
        if (not _finder) return with;
        return CtFindMatch::Kind::Name == match.kind ? _finder->replace_in_text(match.line, with) : _finder->replacement(match.line, match.line_start, match.line_end, with);
    };
    _pView->setItemDelegate(pDelegate);
    pMatches->addWidget(_pView, 1);
    pLayout->addLayout(pMatches, 1);
    _pNotes = new QVBoxLayout;
    pLayout->addLayout(_pNotes);

    auto pButtons = new QHBoxLayout;
    _pCount = new QLabel;
    _pCount->setObjectName("count");
    _pCount->setTextFormat(Qt::PlainText);
    _pCount->setWordWrap(true);
    auto pClose = new QPushButton{_("Close")};
    pClose->setObjectName("close");
    pClose->setAutoDefault(false);
    _pReplaceButton = new QPushButton;
    _pReplaceButton->setObjectName("replace_button");
    _pReplaceButton->setAutoDefault(false);
    _pReplaceButton->setProperty(MAIN_BUTTON_PROPERTY, true);
    pButtons->addWidget(_pCount, 1);
    pButtons->addWidget(pClose);
    pButtons->addWidget(_pReplaceButton);
    pLayout->addLayout(pButtons);
    resize(720, 620);
    let_maximize(*this);

    _make_shortcuts();

    // ---- what they do
    _searchAgain.setSingleShot(true);
    _searchAgain.setInterval(SEARCH_AGAIN_DELAY);
    connect(&_searchAgain, &QTimer::timeout, this, [this]() { _search(); });
    connect(_pFind, &QComboBox::editTextChanged, this, [this]() { _option_changed(false/*searchAgain*/); });
    connect(_pSearchButton, &QPushButton::clicked, this, [this]() { _search(); });
    connect(_pWith, &QComboBox::editTextChanged, this, [this]() { _pView->viewport()->update(); });
    connect(_pInLinks, &QCheckBox::toggled, this, [this]() { _set_replace(_pReplaceMode->isChecked()); });
    _pScope->signal_chosen().connect([this](const int) { _option_changed(true/*searchAgain*/); });
    connect(_pReplaceMode, &QToolButton::toggled, this, [this](const bool on) {
        _set_replace(on);
        (on ? _pWith : _pFind)->setFocus();
    });
    connect(_pFiltersButton, &QToolButton::toggled, _pFilters, &QWidget::setVisible);
    connect(_pReplaceButton, &QPushButton::clicked, this, [this]() { _replace(); });
    connect(pClose, &QPushButton::clicked, this, &QDialog::reject);
    connect(_pModel, &QAbstractItemModel::dataChanged, this, [this]() { _update(); });
    const auto f_show = [this](const QModelIndex& index) {
        if (const CtFindMatch* const pMatch = _pModel->get_match(index)) _pCtMainWin->get_ct_actions()->find_show_match(*pMatch);
    };
    connect(_pView->selectionModel(), &QItemSelectionModel::currentChanged, this, f_show);
    // The same line again, after the page was moved
    connect(_pView, &QTreeView::clicked, this, f_show);
}

// The ones that open this window do the same inside of it, with the text that is in the field
void SearchDialog::_make_shortcuts()
{
    for (const auto& [command, scope, isReplace] : {std::tuple{"find_in_node", ThisNode, false}, std::tuple{"find_in_allnodes", AllNodes, false},
                                                    std::tuple{"replace_in_node", ThisNode, true}, std::tuple{"replace_in_allnodes", AllNodes, true}}) {
        auto pShortcut = new QShortcut{this};
        connect(pShortcut, &QShortcut::activated, this, [this, scope = scope, isReplace = isReplace]() {
            if (scope != _pScope->get_chosen()) {
                _pScope->set_chosen(scope);
                _option_changed(true/*searchAgain*/);
            }
            _pReplaceMode->setChecked(isReplace);
            QComboBox* const pField = isReplace and _hasSearched ? _pWith : _pFind;
            pField->setFocus();
            pField->lineEdit()->selectAll();
        });
        _shortcuts.emplace_back(pShortcut, command);
    }
}

void SearchDialog::_colour_filters()
{
    QPalette colours; // only this one, for the others to follow the theme
    colours.setColor(QPalette::Window, CtStyleColours::get(palette()).side);
    _pFilters->setPalette(colours);
}

QWidget* SearchDialog::_make_filters()
{
    auto pBox = new QFrame;
    pBox->setObjectName("filters");
    pBox->setAutoFillBackground(true);
    auto pGrid = new QGridLayout{pBox};
    pGrid->setContentsMargins(14, 10, 14, 12);
    pGrid->setHorizontalSpacing(26);
    pGrid->setVerticalSpacing(4);
    pGrid->setColumnStretch(2, 1);
    const auto f_title = [&](const CtString& title, const int row, const int column) {
        auto pTitle = new QLabel{title};
        QFont font = pTitle->font();
        font.setBold(true);
        pTitle->setFont(font);
        pGrid->addWidget(pTitle, row, column);
    };
    const auto f_check = [&](const CtString& name, const char* id, const int row, const int column) {
        auto pCheck = new QCheckBox{name};
        pCheck->setObjectName(id);
        pGrid->addWidget(pCheck, row, column);
        connect(pCheck, &QCheckBox::toggled, this, [this]() { _option_changed(true/*searchAgain*/); });
        return pCheck;
    };
    f_title(_("Look in"), 0, 0);
    _pContent = f_check(_("Page Text"), "node_content", 1, 0);
    _pNames = f_check(_("Node Name and Tags"), "node_names", 2, 0);
    _pCanvases = f_check(_("Drawing Canvases"), "canvases", 3, 0);
    _pImages = f_check(_("Text in Images"), "image_texts", 4, 0);
    f_title(_("Search options"), 0, 1);
    _pStartWord = f_check(_("Start Word"), "start_word", 1, 1);
    _pAccents = f_check(_("Accent Insensitive"), "accents", 2, 1);
    _pOverride = f_check(_("Override Exclusions"), "override", 3, 1);
    f_title(_("Several Words"), 0, 2);
    _pWords = new CtChoiceBar{{_("Exact Phrase"), _("All Words"), _("Any Word")}, 0};
    _pWords->setObjectName("words");
    _pWords->signal_chosen().connect([this](const int) { _option_changed(true/*searchAgain*/); });
    pGrid->addWidget(_pWords, 1, 2, 2, 1);
    pGrid->setRowMinimumHeight(5, 4);
    _created = _make_dates(_("Created"), "created");
    _modified = _make_dates(_("Modified"), "modified");
    pGrid->addWidget(_created.pRow, 6, 0, 1, 3);
    pGrid->addWidget(_modified.pRow, 7, 0, 1, 3);
    return pBox;
}

SearchDialog::Dates SearchDialog::_make_dates(const CtString& name, const char* id)
{
    Dates dates;
    dates.pRow = new QWidget;
    auto pRow = new QHBoxLayout{dates.pRow};
    pRow->setContentsMargins(0, 0, 0, 0);
    auto pLabel = new QLabel{name};
    pLabel->setMinimumWidth(std::max(fontMetrics().horizontalAdvance(QString{_("Created")}), fontMetrics().horizontalAdvance(QString{_("Modified")})) + 8);
    dates.pWhen = new QComboBox;
    dates.pWhen->setObjectName(id);
    for (const CtString& when : {_("Any Time"), _("After"), _("Before"), _("Between")}) dates.pWhen->addItem(when);
    pLabel->setBuddy(dates.pWhen);
    pRow->addWidget(pLabel);
    pRow->addWidget(dates.pWhen);
    const auto f_button = [&]() {
        auto pButton = new QPushButton;
        pButton->setAutoDefault(false);
        pRow->addWidget(pButton);
        return pButton;
    };
    dates.pAfter = f_button();
    dates.pBefore = f_button();
    pRow->addStretch(1);
    Dates* const pDates = "created" == std::string_view{id} ? &_created : &_modified; // where it goes
    connect(dates.pWhen, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, pDates]() {
        if (_isLoading) return;
        _show_dates(*pDates);
        _option_changed(true/*searchAgain*/);
    });
    for (const auto& [pButton, isAfter] : {std::pair{dates.pAfter, true}, std::pair{dates.pBefore, false}}) {
        connect(pButton, &QPushButton::clicked, this, [this, pDates, name, isAfter = isAfter]() {
            QDateTime& time = isAfter ? pDates->after : pDates->before;
            const QDateTime chosen = date_time_dialog(*this, name + ": " + (isAfter ? _("After") : _("Before")), time);
            if (not chosen.isValid()) return;
            time = chosen;
            _show_dates(*pDates);
            _option_changed(true/*searchAgain*/);
        });
    }
    return dates;
}

/*static*/ void SearchDialog::_show_dates(const Dates& dates)
{
    const int when = dates.pWhen->currentIndex();
    dates.pAfter->setText(QLocale{}.toString(dates.after, QLocale::ShortFormat));
    dates.pBefore->setText(QLocale{}.toString(dates.before, QLocale::ShortFormat));
    dates.pAfter->setVisible(After == when or Between == when);
    dates.pBefore->setVisible(Before == when or Between == when);
}

void SearchDialog::_load_options()
{
    _isLoading = true;
    CtConfig* const pCtConfig = _pCtMainWin->get_ct_config();
    fill_history(_pFind, pCtConfig->latestSearches, _options.str_find);
    _pMatchCase->setChecked(_options.match_case);
    _pWholeWord->setChecked(_options.whole_word);
    _pRegExp->setChecked(_options.reg_exp);
    _pScope->set_chosen(CtFindState::Type::SingleNode == _state.type ? ThisNode : _options.only_sel_n_subnodes ? WithSubnodes : AllNodes);
    _pContent->setChecked(_options.node_content);
    _pNames->setChecked(_options.node_name_n_tags);
    _pCanvases->setChecked(_options.drawing_canvases);
    _pImages->setChecked(_options.text_in_images);
    _pStartWord->setChecked(_options.start_word);
    _pAccents->setChecked(_options.accent_insensitive);
    _pOverride->setChecked(_options.override_exclusions);
    _pInLinks->setChecked(_options.replace_in_link_targets);
    _pWords->set_chosen(_options.multiple_words);
    const std::time_t now = std::time(nullptr);
    const auto f_dates = [now](Dates& dates, const CtSearchOptions::time_search& after, const CtSearchOptions::time_search& before) {
        dates.after = QDateTime::fromSecsSinceEpoch(after.time > 0 ? after.time : now - 24*60*60);
        dates.before = QDateTime::fromSecsSinceEpoch(before.time > 0 ? before.time : now);
        dates.pWhen->setCurrentIndex(after.on ? (before.on ? Between : After) : before.on ? Before : AnyTime);
        _show_dates(dates);
    };
    f_dates(_created, _options.ts_cre_after, _options.ts_cre_before);
    f_dates(_modified, _options.ts_mod_after, _options.ts_mod_before);
    _isLoading = false;
}

void SearchDialog::_save_options()
{
    _options.str_find = CtString{_pFind->currentText()};
    _options.match_case = _pMatchCase->isChecked();
    _options.whole_word = _pWholeWord->isChecked();
    _options.reg_exp = _pRegExp->isChecked();
    _state.type = ThisNode == _pScope->get_chosen() ? CtFindState::Type::SingleNode : CtFindState::Type::MultipleNodes;
    _options.only_sel_n_subnodes = WithSubnodes == _pScope->get_chosen();
    _options.node_content = _pContent->isChecked();
    _options.node_name_n_tags = _pNames->isChecked();
    _options.drawing_canvases = _pCanvases->isChecked();
    _options.text_in_images = _pImages->isChecked();
    _options.start_word = _pStartWord->isChecked();
    _options.accent_insensitive = _pAccents->isChecked();
    _options.override_exclusions = _pOverride->isChecked();
    _options.replace_in_link_targets = _pInLinks->isChecked();
    _options.multiple_words = _pCtMainWin->get_ct_config()->multipleWordsSearchType = _pWords->get_chosen();
    const auto f_dates = [](const Dates& dates, CtSearchOptions::time_search& after, CtSearchOptions::time_search& before) {
        const int when = dates.pWhen->currentIndex();
        after = {static_cast<std::time_t>(dates.after.toSecsSinceEpoch()), After == when or Between == when};
        before = {static_cast<std::time_t>(dates.before.toSecsSinceEpoch()), Before == when or Between == when};
    };
    f_dates(_created, _options.ts_cre_after, _options.ts_cre_before);
    f_dates(_modified, _options.ts_mod_after, _options.ts_mod_before);
    // Every node has a line with any text: only the names are wanted (cherrytree #2190)
    if (_options.reg_exp and _options.str_find == ".*" and ThisNode != _pScope->get_chosen()) {
        _options.node_content = false;
        _options.node_name_n_tags = true;
    }
}

bool SearchDialog::_can_search() const
{
    return not _pFind->currentText().isEmpty() and
           (_pContent->isChecked() or _pNames->isChecked() or _pCanvases->isChecked() or _pImages->isChecked());
}

// The ones that are not as at the start, for the user to see that there are some when they are closed
int SearchDialog::_num_filters() const
{
    const bool isEverywhere = _pContent->isChecked() and _pNames->isChecked() and _pCanvases->isChecked() and _pImages->isChecked();
    const bool inSeveral = ThisNode != _pScope->get_chosen();
    int ret{0};
    for (const bool isSet : {not isEverywhere, _pStartWord->isChecked(), _pAccents->isChecked(), inSeveral and _pOverride->isChecked(), _pWords->get_chosen() > 0,
                             inSeveral and _created.pWhen->currentIndex() > 0, inSeveral and _modified.pWhen->currentIndex() > 0}) {
        if (isSet) ++ret;
    }
    return ret;
}

void SearchDialog::start(const bool replace)
{
    _searchAgain.stop();
    _load_options();
    // the list stays when it is of the same search
    const CtSearchOptions& listed = _state.lastOptions;
    const bool isSame = _hasSearched and _state.type == _state.lastType and
                        listed.str_find == _options.str_find and listed.only_sel_n_subnodes == _options.only_sel_n_subnodes and listed.node_content == _options.node_content and
                        listed.node_name_n_tags == _options.node_name_n_tags;
    _isOutdated = false;
    if (not isSame) {
        _hasSearched = false;
        _replaced.clear();
        _pModel->clear();
        _show_notes();
    }
    {
        const QSignalBlocker blocker{_pReplaceMode};
        _pReplaceMode->setChecked(replace);
    }
    // always empty, so that an old one is not used by mistake
    fill_history(_pWith, _pCtMainWin->get_ct_config()->latestReplaces, "");
    _set_replace(replace);
    _pFiltersButton->setChecked(_num_filters() > 0);
    _pFilters->setVisible(_pFiltersButton->isChecked());
    for (const auto& [pShortcut, command] : _shortcuts) { // the user can change them
        if (const CtMenuAction* const pAction = _pCtMainWin->get_ct_menu().find_action(command)) {
            pShortcut->setKey(CtMenu::shortcut_to_qt(pAction->get_shortcut(_pCtMainWin->get_ct_config())));
        }
    }
    _show_window();
    raise();
    activateWindow();
    _pFind->setFocus();
    _pFind->lineEdit()->selectAll();
}

void SearchDialog::_show_window()
{
    Qt::WindowStates states = windowState() & ~Qt::WindowMinimized;
    _isToBePlaced = _wasMaximized;
    if (_wasMaximized) states |= Qt::WindowMaximized;
    _wasMaximized = false;
    setWindowState(states);
    show();
}

void SearchDialog::done(const int result)
{
    _wasMaximized = isMaximized();
    const QRect normal = normalGeometry();
    QDialog::done(result);
    if (not _wasMaximized) return;
    // else the size of the whole screen would be its normal size the next time
    setWindowState(Qt::WindowNoState);
    setGeometry(normal);
}

void SearchDialog::show_matches()
{
    _searchAgain.stop();
    if (not isVisible()) {
        _load_options();
        const QSignalBlocker blocker{_pReplaceMode};
        _pReplaceMode->setChecked(false);
        _pFiltersButton->setChecked(_num_filters() > 0);
        _pFilters->setVisible(_pFiltersButton->isChecked());
    }
    else if (CtString{_pFind->currentText()}.raw() != _options.str_find) _load_options(); // from the field of the tool strip
    _hasSearched = true;
    _isOutdated = false;
    try {
        _finder.emplace(_state.lastOptions, _state.lastOptions.str_find);
    }
    catch (const CtError&) {
        _finder.reset();
    }
    _pModel->reset(_replaced.empty()/*ticked*/);
    _set_replace(_pReplaceMode->isChecked());
    _show_notes();
    if (not isVisible() or isMinimized()) {
        _show_window();
        activateWindow();
    }
    raise();
    if (not _state.matches.empty() and not _pReplaceMode->isChecked()) _pView->setFocus();
}

void SearchDialog::forget()
{
    _searchAgain.stop();
    _hasSearched = false;
    _isOutdated = false;
    _replaced.clear();
    _pModel->clear();
    _show_notes();
    _update();
}

void SearchDialog::keep(const std::vector<size_t>& kept)
{
    _pModel->keep(kept);
    _pView->expandAll();
    _show_notes();
    _update();
}

void SearchDialog::_search()
{
    _searchAgain.stop();
    if (not _can_search()) return;
    _save_options();
    _pCtMainWin->get_ct_config()->latestSearches.move_or_push_front(CtString{_pFind->currentText()});
    _replaced.clear();
    _pCtMainWin->get_ct_actions()->find_start();
}

void SearchDialog::_replace()
{
    const std::vector<size_t> ticked = _pModel->get_ticked();
    if (ticked.empty() or _isOutdated) return;
    // All the matches would be deleted (cherrytree #2850)
    const CtString with{_pWith->currentText()};
    if (with.empty() and not CtDialogs::question_dialog(_("The Replace field is empty: all found occurrences will be erased.\nDo you want to continue?"), *this)) return;
    if (not with.empty()) _pCtMainWin->get_ct_config()->latestReplaces.move_or_push_front(with);
    _options.str_replace = with;
    CtActions* const pActions = _pCtMainWin->get_ct_actions();
    const std::optional<size_t> num = pActions->find_replace(ticked, with);
    if (num) _replaced = CtString{str::format(_("Replaced: %s. One Undo takes all of it back."), *num)};
    else CtDialogs::info_dialog(_("The pages have changed since the search, and nothing was replaced.\nThe list is new: check it, and press the button again."), *this);
    // What is left, with the same options. After a replace without ticks: the user has not chosen it
    _options = _state.lastOptions;
    _state.type = _state.lastType;
    pActions->find_start();
}

void SearchDialog::_option_changed(const bool searchAgain)
{
    if (_isLoading) return;
    _isOutdated = _hasSearched;
    if (searchAgain and _hasSearched and _can_search()) _searchAgain.start();
    _update();
}

void SearchDialog::_set_replace(const bool on)
{
    _pWithRow->setVisible(on);
    // there is no text to replace in them
    _pCanvases->setEnabled(not on);
    _pImages->setEnabled(not on);
    _pModel->set_replace(on and _can_replace(), _pInLinks->isChecked());
    _pView->expandAll();
    _update();
}

void SearchDialog::_update()
{
    const bool isReplace = _pReplaceMode->isChecked();
    const bool isRegExp = _pRegExp->isChecked();
    const bool inSeveral = ThisNode != _pScope->get_chosen();
    // They are only for a text that is not a regular expression
    _pWholeWord->setEnabled(not isRegExp);
    _pStartWord->setEnabled(not isRegExp);
    _pWords->setEnabled(not isRegExp);
    _pRegExpHelp->setVisible(isRegExp);
    _pOverride->setEnabled(inSeveral);
    _created.pRow->setEnabled(inSeveral);
    _modified.pRow->setEnabled(inSeveral);
    const int numFilters = _num_filters();
    _pFiltersButton->setText(CtString{_("Filters")} + (numFilters > 0 ? " (" + std::to_string(numFilters) + ")" : std::string{}));
    _pFiltersButton->updateGeometry();
    _pSearchButton->setEnabled(_can_search());

    const bool canReplace = isReplace and _can_replace();
    const size_t numTicked = canReplace ? _pModel->get_ticked().size() : 0u;
    const size_t numReplaceable = canReplace ? _pModel->num_replaceable() : 0u;
    _pSelectAll->setVisible(canReplace);
    _pSelectAll->setEnabled(_hasSearched and not _isOutdated and numReplaceable > 0u);
    _pSelectAll->setCheckState(0u == numTicked ? Qt::Unchecked : numTicked < numReplaceable ? Qt::PartiallyChecked : Qt::Checked);
    _pReplaceButton->setVisible(isReplace);
    _pReplaceButton->setEnabled(_hasSearched and not _isOutdated and numTicked > 0u);
    _pReplaceButton->setText(0u == numTicked ? CtString{_("Replace")} : 1u == numTicked ? CtString{_("Replace 1 Match")} : CtString{str::format(_("Replace %s Matches"), numTicked)});
    // the button of the next step is the one with colour
    _pSearchButton->setProperty(MAIN_BUTTON_PROPERTY, not _pReplaceButton->isEnabled());
    _pSearchButton->update();
    _pView->setEnabled(_hasSearched and not _isOutdated);

    CtString text;
    if (not _hasSearched) text = "";
    else if (_isOutdated) text = _searchAgain.isActive() ? CtString{"…"} : CtString{_("Press Enter to search")};
    else if (not _replaced.empty()) text = _replaced;
    else if (_state.matches.empty()) text = CtString{str::format(_("The pattern '%s' was not found"), CtString{_state.lastOptions.str_find})};
    else if (isReplace and not canReplace) text = _("All Words finds whole lines, and they cannot be replaced. Choose Any Word or Exact Phrase.");
    else if (isReplace) text = CtString{str::format(_("Ticked: %s of %s"), numTicked, _pModel->num_replaceable())};
    else text = CtString{_("Matches")} + ": " + std::to_string(_state.matches.size()) + "   " + _("Nodes") + ": " + std::to_string(_pModel->rowCount());
    _pCount->setText(text);
}

// What was left out of the search
void SearchDialog::_show_notes()
{
    while (QLayoutItem* const pItem = _pNotes->takeAt(0)) {
        delete pItem->widget();
        delete pItem;
    }
    if (not _hasSearched) return;
    if (_state.skippedLocked) {
        _pNotes->addWidget(note("ct_shield", _("At least one password protected area was skipped because it is locked.\nUnlock it and search again to include its content.")));
    }
    if (_state.skippedExcluded) {
        _pNotes->addWidget(note("ct_ghost", CtString{_("At least one node was skipped because of exclusions set in the node properties.")} + "\n" +
                                            _("Filters") + " > " + _("Override Exclusions")));
    }
}

bool SearchDialog::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (QEvent::KeyPress == pEvent->type()) {
        const int key = static_cast<QKeyEvent*>(pEvent)->key();
        if (Qt::Key_Return == key or Qt::Key_Enter == key) {
            // in the field of the new text only when there is something to search: a new list has all its ticks again
            if (pObject == _pFind or not _hasSearched or _isOutdated) _search();
            return true;
        }
    }
    return QDialog::eventFilter(pObject, pEvent);
}

bool SearchDialog::event(QEvent* pEvent)
{
    if (QEvent::PaletteChange == pEvent->type() and _pFilters) {
        _colour_filters();
        _pRegExpHelp->setIcon(CtIcons::command_icon("ct_help"));
    }
    // The style gives a window the least width for its title, and then the layout does not make it wider for the filters
    if (QEvent::LayoutRequest == pEvent->type()) setMinimumWidth(std::max(minimumWidth(), layout()->totalMinimumSize().width()));
    if (QEvent::WindowStateChange == pEvent->type() and _isToBePlaced and Qt::WindowNoState == windowState() and isVisible()) {
        _isToBePlaced = false;
        QTimer::singleShot(0, this, [this]() { move(_pCtMainWin->frameGeometry().center() - QRect{QPoint{0, 0}, frameSize()}.center()); });
    }
    return QDialog::event(pEvent);
}

void SearchDialog::hideEvent(QHideEvent* pEvent)
{
    _searchAgain.stop();
    if (not pEvent->spontaneous()) _pCtMainWin->get_ct_actions()->find_clear_highlights();
    QDialog::hideEvent(pEvent);
}

SearchDialog* search_window(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state)
{
    if (not state.pDialog) state.pDialog = new SearchDialog{pCtMainWin, options, state};
    return static_cast<SearchDialog*>(state.pDialog.data());
}

} // namespace

void CtDialogs::search_dialog(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state, const bool replace)
{
    search_window(pCtMainWin, options, state)->start(replace);
}

void CtDialogs::search_dialog_forget(CtFindState& state)
{
    if (state.pDialog) static_cast<SearchDialog*>(state.pDialog.data())->forget();
}

void CtDialogs::search_dialog_matches_kept(CtFindState& state, const std::vector<size_t>& kept)
{
    if (state.pDialog) static_cast<SearchDialog*>(state.pDialog.data())->keep(kept);
}

void CtDialogs::search_dialog_matches(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state)
{
    search_window(pCtMainWin, options, state)->show_matches();
}
