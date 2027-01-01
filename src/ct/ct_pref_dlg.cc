/*
 * ct_pref_dlg.cc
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

#include "ct_pref_dlg.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_misc_utils.h"
#include "ct_open.h"
#include "ct_protected_area.h"
#include "ct_spell.h"
#include "ct_storage_control.h"
#include "ct_timeline_panel.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int GROUP_SPACING{1};

// The name of a page in the middle, and a bar beside the one that is shown
class PageNameDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* pPainter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        pPainter->save();
        pPainter->setPen(option.palette.color(QPalette::WindowText));
        pPainter->drawText(option.rect, Qt::AlignCenter, index.data().toString());
        if (option.state & QStyle::State_Selected) {
            pPainter->fillRect(QRect{option.rect.right() - 2, option.rect.y() + 4, 3, option.rect.height() - 8}, option.palette.color(QPalette::Highlight));
        }
        pPainter->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        return QSize{option.fontMetrics.horizontalAdvance(index.data().toString()) + 24, 44};
    }
};

} // namespace

CtPrefDlg::CtPrefDlg(CtMainWin* pCtMainWin)
 : QDialog{pCtMainWin}
 , _pCtMainWin{pCtMainWin}
 , _pCtMenu{&pCtMainWin->get_ct_menu()}
 , _pConfig{pCtMainWin->get_ct_config()}
{
    setWindowTitle(_("Preferences"));
    resize(790, 820);
    _pList = new QListWidget;
    _pList->setObjectName("pages");
    _pList->setFrameShape(QFrame::NoFrame);
    _pList->setItemDelegate(new PageNameDelegate{_pList});
    _pList->viewport()->setBackgroundRole(QPalette::Window);
    _pPages = new QStackedWidget;

    _add_pages();
    _pList->setFixedWidth(_pList->sizeHintForColumn(0));
    connect(_pList, &QListWidget::currentRowChanged, _pPages, &QStackedWidget::setCurrentIndex);
    _pList->setCurrentRow(0);

    auto pLayout = new QVBoxLayout{this};
    auto pFrame = new QFrame;
    pFrame->setFrameShape(QFrame::StyledPanel);
    auto pRow = new QHBoxLayout{pFrame};
    pRow->setContentsMargins(1, 1, 1, 1);
    pRow->setSpacing(0);
    auto pLine = new QFrame;
    pLine->setFrameShape(QFrame::VLine);
    pLine->setFixedWidth(1);
    pRow->addWidget(_pList);
    pRow->addWidget(pLine);
    pRow->addWidget(_pPages, 1);
    pLayout->addWidget(pFrame, 1);
    auto pClose = new QPushButton{_("Close")};
    pClose->setObjectName("close");
    pClose->setAutoDefault(false); // the main colour is for what does something
    connect(pClose, &QPushButton::clicked, this, &QDialog::accept);
    pLayout->addWidget(pClose, 0, Qt::AlignRight);
    _widen_for_pages();
}

// The texts of some languages are longer: as wide as the widest page needs, for the pages not to scroll sideways
void CtPrefDlg::_widen_for_pages()
{
    const QSize around = minimumSizeHint() - _pPages->minimumSizeHint();
    int widest{0};
    for (int i = 0; i < _pPages->count(); ++i) {
        const QSize content = static_cast<QScrollArea*>(_pPages->widget(i))->widget()->minimumSizeHint();
        const bool scrollsDown = content.height() > height() - around.height();
        widest = std::max(widest, content.width() + (scrollsDown ? style()->pixelMetric(QStyle::PM_ScrollBarExtent) : 0));
    }
    const int needed = std::min(widest + around.width(), screen()->availableGeometry().width());
    if (needed > width()) resize(needed, height());
}

void CtPrefDlg::show_page(const int page) { _pList->setCurrentRow(page); }
int CtPrefDlg::get_page_count() const { return _pPages->count(); }

void CtPrefDlg::_add_pages()
{
    _add_page(_("General"),            &CtPrefDlg::_page_misc);
    _add_page(_("Text"),               &CtPrefDlg::_page_text);
    _add_page(_("Format"),             &CtPrefDlg::_page_format);
    _add_page(_("Node Tree"),          &CtPrefDlg::_page_tree);
    _add_page(_("Timeline"),           &CtPrefDlg::_page_timeline);
    _add_page(_("Toolbar"),            &CtPrefDlg::_page_toolbar);
    _add_page(_("Context Menus"),      &CtPrefDlg::_page_context_menus);
    _add_page(_("Keyboard Shortcuts"), &CtPrefDlg::_page_kb_shortcuts);
}

void CtPrefDlg::_add_page(const CtString& title, void (CtPrefDlg::*fill)(QVBoxLayout*))
{
    new QListWidgetItem{title, _pList};
    auto pContent = new QWidget;
    auto pPage = new QVBoxLayout{pContent};
    pPage->setContentsMargins(6, 3, 1, 3);
    (this->*fill)(pPage);
    // The rows are close to each other, unlike what is in a row
    for (QHBoxLayout* pRow : pContent->findChildren<QHBoxLayout*>()) {
        if (GROUP_SPACING == pRow->spacing()) pRow->setSpacing(4);
    }
    auto pScroll = new QScrollArea;
    pScroll->setObjectName("page_" + QString::number(_pPages->count()));
    pScroll->setWidgetResizable(true);
    pScroll->setFrameShape(QFrame::NoFrame);
    pScroll->setWidget(pContent);
    // as white as the fields
    QPalette colours = palette();
    colours.setColor(QPalette::Window, colours.color(QPalette::Active, QPalette::Base));
    pScroll->setPalette(colours);
    _pPages->addWidget(pScroll);
}

QVBoxLayout* CtPrefDlg::_group(QBoxLayout* pPage, const CtString& title)
{
    QGroupBox* const pGroup = CtDialogs::group_box(title);
    pGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    pPage->addWidget(pGroup);
    auto pLayout = new QVBoxLayout{pGroup};
    pLayout->setContentsMargins(6, 0, 6, 6);
    pLayout->setSpacing(GROUP_SPACING);
    return pLayout;
}

QCheckBox* CtPrefDlg::_check(QBoxLayout* pLayout, const CtString& text, bool& value, const std::function<void()>& after/*= {}*/)
{
    auto pCheck = new QCheckBox{text};
    pCheck->setChecked(value);
    connect(pCheck, &QCheckBox::toggled, this, [&value, after](const bool on) {
        value = on;
        if (after) after();
    });
    pLayout->addWidget(pCheck);
    return pCheck;
}

QSpinBox* CtPrefDlg::_spin(QBoxLayout* pLayout, const CtString& before, const CtString& after, int& value, const int min, const int max,
                           const std::function<void()>& changed/*= {}*/)
{
    auto pRow = new QHBoxLayout;
    auto pSpin = new QSpinBox;
    pSpin->setRange(min, max);
    pSpin->setValue(value);
    connect(pSpin, &QSpinBox::valueChanged, this, [&value, changed](const int newValue) {
        value = newValue;
        if (changed) changed();
    });
    if (not before.empty()) pRow->addWidget(new QLabel{before});
    pRow->addWidget(pSpin);
    if (not after.empty()) pRow->addWidget(new QLabel{after});
    pRow->addStretch();
    pLayout->addLayout(pRow);
    return pSpin;
}

QToolButton* CtPrefDlg::_button(const char* icon, const CtString& toolTip)
{
    auto pButton = new QToolButton;
    pButton->setIcon(CtIcons::command_icon(icon));
    pButton->setIconSize(QSize{16, 16});
    pButton->setFixedWidth(36);
    pButton->setToolTip(toolTip);
    return pButton;
}

QPushButton* CtPrefDlg::_colour_button(std::string& value, const CtString& title, const std::function<void()>& after)
{
    auto pButton = new QPushButton;
    pButton->setToolTip(title);
    pButton->setAutoDefault(false);
    pButton->setIconSize(QSize{30, 18});
    const auto f_show = [pButton, &value]() {
        QPixmap pixmap{30, 18};
        const QColor colour = to_qcolor(value);
        pixmap.fill(colour.isValid() ? colour : QColor{Qt::transparent});
        QPainter painter{&pixmap};
        painter.setPen(QColor{0, 0, 0, 70});
        painter.drawRect(pixmap.rect().adjusted(0, 0, -1, -1));
        painter.end();
        pButton->setIcon(QIcon{pixmap});
    };
    f_show();
    connect(pButton, &QPushButton::clicked, this, [this, &value, title, after, f_show]() {
        CtString colour{value};
        if (CtDialogs::CtPickDlgState::SELECTED != CtDialogs::colour_pick_dialog(_pCtMainWin, title, colour, false/*allow_remove_colour*/, this)) return;
        value = colour;
        f_show();
        after();
    });
    _colourButtonsRefresh.push_back(f_show);
    return pButton;
}

void CtPrefDlg::_for_each_window(const std::function<void(CtMainWin*)>& func)
{
    _pCtMainWin->apply_for_each_window(func);
}

void CtPrefDlg::_update_theme()
{
    _for_each_window([](CtMainWin* pWin) { pWin->update_theme(); });
}

void CtPrefDlg::_theme(QVBoxLayout* pPage)
{
    QVBoxLayout* pGroup = _group(pPage, _("Theme"));
    auto pRow = new QHBoxLayout;
    for (const bool isDark : {false, true}) {
        auto pRadio = new QRadioButton{isDark ? _("Dark") : _("Light")};
        pRadio->setObjectName(isDark ? "theme_dark" : "theme_light");
        pRadio->setChecked(isDark == _pConfig->is_dark());
        connect(pRadio, &QRadioButton::toggled, this, [this, isDark](const bool on) {
            if (not on) return;
            _pConfig->set_dark(isDark);
            // the pages are made again, also the one of this button
            QTimer::singleShot(0, this, &CtPrefDlg::_theme_changed);
        });
        pRow->addWidget(pRadio);
    }
    pRow->addStretch();
    pGroup->addLayout(pRow);
    _check(pGroup, _("Page Border"), _pConfig->pageBorder, [this]() { _update_theme(); })->setObjectName("page_border");
}

void CtPrefDlg::_theme_changed()
{
    _for_each_window([](CtMainWin* pWin) { pWin->theme_changed(); });
    // Their icons and colours are the ones of the theme before
    const int current = _pList->currentRow();
    const bool hadFocus = _pPages->isAncestorOf(focusWidget());
    _colourButtonsRefresh.clear();
    _pList->clear();
    while (QWidget* pPage = _pPages->widget(0)) {
        _pPages->removeWidget(pPage);
        delete pPage;
    }
    _add_pages();
    _pList->setCurrentRow(current);
    if (not hadFocus) return;
    if (auto pRadio = findChild<QRadioButton*>(_pConfig->is_dark() ? "theme_dark" : "theme_light")) pRadio->setFocus();
}

void CtPrefDlg::_need_restart(const std::string& reason)
{
    if (_restartReasons.insert(reason).second) {
        CtDialogs::info_dialog(_("This Change will have Effect Only After Restarting Morello."), *this);
    }
}

void CtPrefDlg::_page_text(QVBoxLayout* pPage)
{
    QVBoxLayout* pSpell = _group(pPage, _("Spell Check"));
    auto pLanguage = new QComboBox;
    pLanguage->setObjectName("spell_language");
    for (const CtSpell::Language& language : CtSpell::languages()) {
        pLanguage->addItem(language.name, QString::fromStdString(language.code));
    }
    // One that is not installed gives way to another country of the same language
    const QString configured = QString::fromStdString(_pConfig->spellCheckLang);
    int current = pLanguage->findData(configured);
    if (current < 0) current = pLanguage->findData(configured.left(2), Qt::UserRole, Qt::MatchStartsWith);
    pLanguage->setCurrentIndex(std::max(0, current));
    pLanguage->setEnabled(_pConfig->enableSpellCheck);
    const auto f_spell = [this, pLanguage]() {
        if (pLanguage->currentIndex() >= 0) _pConfig->spellCheckLang = pLanguage->currentData().toString().toStdString();
        if (_pConfig->enableSpellCheck) (void)CtSpell::get().set_language(_pConfig->spellCheckLang);
        _for_each_window([](CtMainWin* pWin) { pWin->spell_check_changed(); });
    };
    _check(pSpell, _("Enable Spell Check"), _pConfig->enableSpellCheck, [this, pLanguage, f_spell]() {
        pLanguage->setEnabled(_pConfig->enableSpellCheck);
        f_spell();
    });
    auto pLanguageRow = new QHBoxLayout;
    pLanguageRow->addWidget(new QLabel{_("Spell Check Language")});
    pLanguageRow->addWidget(pLanguage, 1);
    pSpell->addLayout(pLanguageRow);
    connect(pLanguage, &QComboBox::currentIndexChanged, this, f_spell);
    if (0 == pLanguage->count()) pSpell->addWidget(new QLabel{_("There is no dictionary installed in this computer.")});

    _symbols(pPage);

    QVBoxLayout* pMisc = _group(pPage, _("Miscellaneous"));
    auto pTimestampRow = new QHBoxLayout;
    auto pFormat = new QLineEdit{_pConfig->timestampFormat};
    pFormat->setObjectName("timestamp_format");
    const auto f_example = [this, pFormat]() { pFormat->setToolTip(str::time_format(_pConfig->timestampFormat, std::time(nullptr))); };
    f_example();
    connect(pFormat, &QLineEdit::textChanged, this, [this, f_example](const QString& text) {
        _pConfig->timestampFormat = text;
        f_example();
    });
    QToolButton* pHelp = _button("ct_help", _("Online Manual"));
    connect(pHelp, &QToolButton::clicked, this, []() { CtOpen::web("https://linux.die.net/man/3/strftime"); });
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    connect(pReset, &QToolButton::clicked, this, [this, pFormat]() {
        if (CtDialogs::question_dialog(question_reset(), *this)) pFormat->setText(CtConst::TIMESTAMP_FORMAT_DEFAULT);
    });
    pTimestampRow->addWidget(new QLabel{_("Timestamp Format")});
    pTimestampRow->addWidget(pFormat, 1);
    pTimestampRow->addWidget(pHelp);
    pTimestampRow->addWidget(pReset);
    pMisc->addLayout(pTimestampRow);
    _spin(pMisc, _("Attached File Size Limit"), _("MB"), _pConfig->embfileMaxSize, 1, 1000);
    _check(pMisc, _("Use Relative Paths for Files And Folders"), _pConfig->linksRelative);
    _check(pMisc, _("Wrap Lines in New Nodes"), _pConfig->newNodeLineWrap)->setObjectName("new_node_line_wrap");
    _check(pMisc, _("At Triple Click Select the Whole Paragraph"), _pConfig->tripleClickParagraph)->setObjectName("triple_click_paragraph");
    pPage->addStretch();
}

void CtPrefDlg::_symbols(QVBoxLayout* pPage)
{
    QVBoxLayout* pChars = _group(pPage, _("Symbols and Replacements"));
    auto pRow = new QHBoxLayout;
    auto pText = new QPlainTextEdit;
    pText->setObjectName("special_chars");
    pText->setPlainText(_pConfig->specialChars.item());
    connect(pText, &QPlainTextEdit::textChanged, this, [this, pText]() {
        _pConfig->specialChars = CtString{pText->toPlainText().remove('\n').remove(' ')};
    });
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    connect(pReset, &QToolButton::clicked, this, [this, pText]() {
        if (CtDialogs::question_dialog(question_reset(), *this)) pText->setPlainText(CtConst::SPECIAL_CHARS_DEFAULT);
    });
    pText->setFixedHeight(90);
    auto pLabelColumn = new QVBoxLayout;
    pLabelColumn->addStretch();
    pLabelColumn->addWidget(new QLabel{_("Special Characters")});
    pLabelColumn->addWidget(pReset, 0, Qt::AlignCenter);
    pLabelColumn->addStretch();
    pRow->addLayout(pLabelColumn);
    pRow->addWidget(pText, 1);
    pChars->addLayout(pRow);

    _check(pChars, _("Enable Smart Quotes Auto Replacement"), _pConfig->autoSmartQuotes);
    auto pSymbolRow = new QHBoxLayout;
    _check(pSymbolRow, _("Enable Symbol Auto Replacement"), _pConfig->enableSymbolAutoreplace);
    QToolButton* pHelp = _button("ct_help", _("Supported Symbols Auto Replacements"));
    pSymbolRow->addWidget(pHelp);
    pSymbolRow->addStretch();
    pChars->addLayout(pSymbolRow);
    const QString symbols = QString{"<table cellspacing='4'><tr><td colspan='6'><b>%1</b></td></tr>"
        "<tr><td>--&gt;</td><td>→</td><td>&lt;--</td><td>←</td><td>&lt;-&gt;</td><td>↔</td></tr>"
        "<tr><td>==&gt;</td><td>⇒</td><td>&lt;==</td><td>⇐</td><td>&lt;=&gt;</td><td>⇔</td></tr>"
        "<tr><td>(c)</td><td>©</td><td>(r)</td><td>®</td><td>(tm)</td><td>™</td></tr>"
        "<tr><td colspan='6'><b>%2</b></td></tr>"
        "<tr><td>*</td><td>•</td><td>[]</td><td>☐</td><td>&lt;&gt;</td><td>◇</td></tr>"
        "<tr><td>-&gt;</td><td>→</td><td>=&gt;</td><td>⇒</td><td>::</td><td>▪</td></tr></table>"}
        .arg(QString{_("Supported Symbols Auto Replacements")}, QString{_("Only at the Start of the Line")});
    connect(pHelp, &QToolButton::clicked, this, [this, symbols]() {
        QMessageBox box{QMessageBox::Information, _("Info"), symbols, QMessageBox::Ok, this};
        box.exec();
    });
}

void CtPrefDlg::_page_tree(QVBoxLayout* pPage)
{
    QVBoxLayout* pIcons = _group(pPage, _("Default Node Icons"));
    auto pButtons = new QButtonGroup{this};
    auto pIcon = new QPushButton;
    pIcon->setAutoDefault(false);
    pIcon->setIconSize(QSize{16, 16});
    pIcon->setIcon(CtIcons::icon(CtStockIcon::at(_pConfig->defaultIconText)));
    pIcon->setEnabled(CtConst::NODE_ICON_TYPE_CUSTOM == _pConfig->nodesIcons);
    const auto f_update = [this]() { _for_each_window([](CtMainWin* pWin) { pWin->get_tree_store().update_nodes_icon(); }); };
    const auto f_choice = [&](const char* type, const CtString& text, QWidget* pBeside) {
        auto pRadio = new QRadioButton{text};
        pRadio->setObjectName(QString{"nodes_icons_"} + type);
        pRadio->setChecked(type == _pConfig->nodesIcons);
        pButtons->addButton(pRadio);
        auto pRow = new QHBoxLayout;
        pRow->addWidget(pRadio);
        if (pBeside) pRow->addWidget(pBeside);
        pRow->addStretch();
        pIcons->addLayout(pRow);
        connect(pRadio, &QRadioButton::toggled, this, [this, type, pIcon, f_update](const bool on) {
            if (not on) return;
            _pConfig->nodesIcons = type;
            pIcon->setEnabled(CtConst::NODE_ICON_TYPE_CUSTOM == _pConfig->nodesIcons);
            f_update();
        });
    };
    f_choice(CtConst::NODE_ICON_TYPE_CHERRY, _("Use Different Cherries per Level"), nullptr);
    f_choice(CtConst::NODE_ICON_TYPE_CUSTOM, _("Use Selected Icon"), pIcon);
    f_choice(CtConst::NODE_ICON_TYPE_NONE, _("No Icon"), nullptr);
    connect(pIcon, &QPushButton::clicked, this, [this, pIcon, f_update]() {
        std::vector<CtDialogs::CtChooseItem> items;
        size_t selected{0u};
        for (const int id : CtConst::NODE_CUSTOM_ICONS_ORDERED) {
            if (id == _pConfig->defaultIconText) selected = items.size();
            items.push_back({CtStockIcon::at(id), ""});
        }
        const auto chosen = CtDialogs::choose_item_dialog(*this, _("Select Node Icon"), items, selected, true/*as_grid*/);
        if (not chosen) return;
        _pConfig->defaultIconText = CtConst::NODE_CUSTOM_ICONS_ORDERED.at(*chosen);
        pIcon->setIcon(CtIcons::icon(CtStockIcon::at(_pConfig->defaultIconText)));
        f_update();
    });
    _check(_group(pPage, _("Display")), _("Show Lines Between Nodes and Subnodes"), _pConfig->treeLinesVisible, [this]() {
        _for_each_window([](CtMainWin* pWin) { pWin->show_hide_tree_lines(); });
    })->setObjectName("tree_lines");
    pPage->addStretch();
}

void CtPrefDlg::_font_row(QGridLayout* pGrid, const char* icon, const CtString& label, CtString& font, int& resetSize, const char* defaultFont, bool* pUse/*= nullptr*/)
{
    const int row = pGrid->rowCount();
    auto pIcon = new QLabel;
    pIcon->setPixmap(CtIcons::command_pixmap(icon, 16, devicePixelRatioF()));
    auto pButton = new QPushButton;
    pButton->setAutoDefault(false);
    pButton->setMinimumWidth(188);
    const auto f_show = [pButton, &font]() {
        pButton->setText(CtFontUtil::get_font_family(font) + "    " + CtString{QString::number(CtFontUtil::get_font_size_d(font))});
    };
    f_show();
    const auto f_changed = [this, f_show]() {
        f_show();
        _for_each_window([](CtMainWin* pWin) {
            pWin->update_theme();
            pWin->get_tree_store().update_nodes_icon();
        });
    };
    connect(pButton, &QPushButton::clicked, this, [this, &font, &resetSize, f_changed]() {
        QFont current{CtFontUtil::get_font_family(font)};
        current.setPointSizeF(CtFontUtil::get_font_size_d(font));
        bool isChosen{false};
        const QFont chosen = QFontDialog::getFont(&isChosen, current, this, _("Pick a Font"));
        if (not isChosen) return;
        font = CtFontUtil::get_font_str(chosen.family(), chosen.pointSizeF());
        resetSize = static_cast<int>(std::round(chosen.pointSizeF())); // 100% of the zoom
        f_changed();
    });
    QToolButton* pReset = _button("ct_undo", _("Reset to Default"));
    connect(pReset, &QToolButton::clicked, this, [&font, &resetSize, defaultFont, f_changed]() {
        font = defaultFont;
        resetSize = CtFontUtil::get_font_size(font);
        f_changed();
    });
    QWidget* pLabel{nullptr};
    if (pUse) {
        auto pCheck = new QCheckBox{label};
        pCheck->setChecked(*pUse);
        pButton->setEnabled(*pUse);
        connect(pCheck, &QCheckBox::toggled, this, [pUse, pButton, &font, &resetSize, f_changed](const bool on) {
            *pUse = on;
            resetSize = CtFontUtil::get_font_size(font);
            pButton->setEnabled(on);
            f_changed();
        });
        pLabel = pCheck;
    }
    else {
        pLabel = new QLabel{label};
    }
    pGrid->addWidget(pIcon, row, 0);
    pGrid->addWidget(pLabel, row, 1, Qt::AlignRight | Qt::AlignVCenter);
    pGrid->addWidget(pButton, row, 2);
    pGrid->addWidget(pReset, row, 3);
}

void CtPrefDlg::_fonts(QVBoxLayout* pPage)
{
    auto pFonts = new QGridLayout;
    pFonts->setColumnStretch(4, 1);
    pFonts->setHorizontalSpacing(6);
    pFonts->setVerticalSpacing(2);
    _group(pPage, _("Fonts"))->addLayout(pFonts);
    _font_row(pFonts, "ct_fonts", _("Text"), _pConfig->rtFont, _pConfig->rtResetFontSize, CtConst::FONT_RT_DEFAULT);
    _font_row(pFonts, "ct_fmt-txt-monospace", _("Monospace"), _pConfig->monospaceFont, _pConfig->msResetFontSize, CtConst::FONT_MS_DEFAULT, &_pConfig->msDedicatedFont);
    _font_row(pFonts, "ct_cherries", _("Node Tree"), _pConfig->treeFont, _pConfig->treeResetFontSize, CtConst::FONT_TREE_DEFAULT);
}

void CtPrefDlg::_page_misc(QVBoxLayout* pPage)
{
    _theme(pPage);
    QVBoxLayout* pSaving = _group(pPage, _("Saving"));
    auto pAutosaveRow = new QHBoxLayout;
    const auto f_autosave = [this]() { _for_each_window([](CtMainWin* pWin) { pWin->file_autosave_restart(); }); };
    QCheckBox* pAutosave = _check(pAutosaveRow, _("Autosave Every"), _pConfig->autosaveOn, f_autosave);
    QSpinBox* pAutosaveMinutes = _spin(pAutosaveRow, "", _("Minutes"), _pConfig->autosaveMinutes, 1, 1000, f_autosave);
    pAutosaveMinutes->setEnabled(_pConfig->autosaveOn);
    connect(pAutosave, &QCheckBox::toggled, pAutosaveMinutes, &QWidget::setEnabled);
    pSaving->addLayout(pAutosaveRow);
    QCheckBox* pBackup = _check(pSaving, _("Create a Backup Copy Before Saving"), _pConfig->backupCopy);
    auto pBackupBox = new QWidget;
    auto pBackupLayout = new QVBoxLayout{pBackupBox};
    pBackupLayout->setContentsMargins(0, 0, 0, 0);
    pBackupLayout->setSpacing(GROUP_SPACING);
    pSaving->addWidget(pBackupBox);
    pBackupBox->setEnabled(_pConfig->backupCopy);
    connect(pBackup, &QCheckBox::toggled, pBackupBox, &QWidget::setEnabled);
    _spin(pBackupLayout, _("Number of Backups to Keep"), "", _pConfig->backupNum, 1, 100);
    auto pFolderRow = new QHBoxLayout;
    auto pFolder = new QPushButton;
    pFolder->setAutoDefault(false);
    const auto f_show_folder = [this, pFolder]() {
        pFolder->setText(_pConfig->customBackupDir.empty() ? QString{_("Select Folder")} : QString::fromStdString(_pConfig->customBackupDir));
    };
    f_show_folder();
    pFolder->setEnabled(_pConfig->customBackupDirOn);
    QCheckBox* pCustom = _check(pFolderRow, _("Custom Backup Directory"), _pConfig->customBackupDirOn);
    connect(pCustom, &QCheckBox::toggled, pFolder, &QWidget::setEnabled);
    connect(pFolder, &QPushButton::clicked, this, [this, f_show_folder]() {
        const std::string folder = CtDialogs::folder_select_dialog(this, _pConfig->customBackupDir);
        if (folder.empty()) return;
        _pConfig->customBackupDir = folder;
        f_show_folder();
    });
    pFolderRow->addWidget(pFolder, 1);
    pBackupLayout->addLayout(pFolderRow);

    _spin(_group(pPage, _("Password Protection")), _("Lock Password Protected Areas After"), _("Minutes of Inactivity"), _pConfig->protectedAreaLockMinutes, 1, 1440, [this]() {
        _for_each_window([](CtMainWin* pWin) { pWin->get_protected_areas().timer_restart(); });
    });

    QVBoxLayout* pMisc = _group(pPage, _("Miscellaneous"));
    _check(pMisc, _("Reload Document From Last Session"), _pConfig->reloadDocLast);
    _check(pMisc, _("Ask Before AI Agents Delete"), _pConfig->agentConfirmDeletions);
    auto pLog = new QCheckBox{_("Enable Debug Log")};
    pLog->setObjectName("debug_log");
    const fs::path logCfg = fs::get_cherrytree_logcfg_filepath();
    pLog->setChecked(fs::is_regular_file(logCfg));
    pLog->setToolTip(CtString{str::format(_("The log is written in %s"), fs::get_cherrytree_configdir().string())});
    connect(pLog, &QCheckBox::toggled, this, [this, logCfg](const bool on) {
        if (on) fs::file_set_contents(logCfg.string(), "");
        else (void)fs::remove(logCfg);
        _need_restart("log");
    });
    pMisc->addWidget(pLog);

    QVBoxLayout* pLanguageGroup = _group(pPage, _("Language"));
    static const std::map<std::string, CtString> names {
        {"ar",      _("Arabic")},
        {"hy",      _("Armenian")},
        {"bg",      _("Bulgarian")},
        {"zh_CN",   _("Chinese Simplified")},
        {"zh_TW",   _("Chinese Traditional")},
        {"hr",      _("Croatian")},
        {"cs",      _("Czech")},
        {"nl",      _("Dutch")},
        {"en",      _("English")},
        {"fa",      _("Persian")},
        {"fi",      _("Finnish")},
        {"fr",      _("French")},
        {"de",      _("German")},
        {"el",      _("Greek")},
        {"hi_IN",   _("Hindi India")},
        {"hu",      _("Hungarian")},
        {"it",      _("Italian")},
        {"ja",      _("Japanese")},
        {"kk_KZ",   _("Kazakh")},
        {"kk_LA",   _("Kazakh (Latin)")},
        {"ko",      _("Korean")},
        {"lt",      _("Lithuanian")},
        {"pl",      _("Polish")},
        {"pt",      _("Portuguese")},
        {"pt_BR",   _("Portuguese Brazil")},
        {"ro",      _("Romanian")},
        {"ru",      _("Russian")},
        {"sk",      _("Slovak")},
        {"sl",      _("Slovenian")},
        {"es",      _("Spanish")},
        {"sv",      _("Swedish")},
        {"ta",      _("Tamil")},
        {"tr",      _("Turkish")},
        {"uk",      _("Ukrainian")},
    };
    auto pLanguage = new QComboBox;
    pLanguage->setObjectName("language");
    for (const char* code : CtConst::AVAILABLE_LANGS) {
        const bool isDefault = std::string{CtConst::LANG_DEFAULT} == code;
        const auto it = names.find(code);
        pLanguage->addItem(isDefault ? QIcon{} : CtIcons::icon(std::string{"ct_"} + code),
                           isDefault ? QString{_("System Default")} : it != names.end() ? QString{it->second} : QString{code},
                           QString{code});
    }
    pLanguage->setCurrentIndex(pLanguage->findData(QString::fromStdString(CtMiscUtil::get_ct_language())));
    connect(pLanguage, &QComboBox::currentIndexChanged, this, [this, pLanguage]() {
        fs::file_set_contents(fs::get_cherrytree_langcfg_filepath().string(), pLanguage->currentData().toString().toStdString());
        _need_restart("language");
    });
    pLanguageGroup->addWidget(pLanguage);
    pPage->addStretch();
}

void CtPrefDlg::_page_timeline(QVBoxLayout* pPage)
{
    auto pOptions = new QWidget;
    auto pLayout = new QVBoxLayout{pOptions};
    pLayout->setContentsMargins(0, 0, 0, 0);
    pOptions->setEnabled(_pConfig->timelineEnabled);
    QCheckBox* pEnable = _check(pPage, _("Enable Timeline"), _pConfig->timelineEnabled, [this, pOptions]() {
        pOptions->setEnabled(_pConfig->timelineEnabled);
        _for_each_window([this](CtMainWin* pWin) {
            if (_pConfig->timelineEnabled) pWin->get_ct_storage()->timeline_switched_on();
            pWin->show_hide_timeline_panel(_pConfig->timelinePanelVisible);
            pWin->menu_rebuild_tool_strip();
        });
    });
    pEnable->setObjectName("timeline_enabled");
    pPage->addWidget(pOptions);
    QSpinBox* pDays = _spin(_group(pLayout, _("Retention")), _("Retention (days of use)"), "", _pConfig->timelineMaxUseDays, 0, 365);
    pDays->setToolTip(_("Entries are kept for this many days that Morello is actually used, not calendar days. 0 = unlimited."));

    QVBoxLayout* pReplay = _group(pLayout, _("Replay"));
    _spin(pReplay, _("Replay cycles"), "", _pConfig->timelineReplayCycles, 1, 10)
        ->setToolTip(_("Number of times to cycle between before/after states when replaying a timeline entry."));
    auto pColourRow = new QHBoxLayout;
    pColourRow->addWidget(new QLabel{_("Highlight Color")});
    pColourRow->addWidget(_colour_button(_pConfig->timelineHighlightColor, _("Highlight Color"), []() {}));
    pColourRow->addStretch();
    pReplay->addLayout(pColourRow);

    QVBoxLayout* pDisplay = _group(pLayout, _("Display"));
    _check(pDisplay, _("Show Node Icons"), _pConfig->timelineShowIcons, [this]() {
        _for_each_window([](CtMainWin* pWin) { pWin->get_timeline_panel()->update_show_icons(); });
    });
    _check(pDisplay, _("Show Visited Nodes"), _pConfig->timelineShowVisits)
        ->setToolTip(_("Opening a node adds it to the timeline, so that the timeline lists the nodes visited as well as the ones changed."));

    auto pClear = new QPushButton{_("Clear Timeline")};
    pClear->setAutoDefault(false);
    connect(pClear, &QPushButton::clicked, this, [this]() {
        if (CtDialogs::question_dialog(_("Are you sure to clear the timeline?"), *this)) _for_each_window([](CtMainWin* pWin) { pWin->get_timeline_panel()->clear(); });
    });
    _group(pLayout, _("Actions"))->addWidget(pClear, 0, Qt::AlignLeft);
    pPage->addStretch();
}
