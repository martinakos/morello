/*
 * ct_dialogs_palette.cc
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

#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_main_win.h"
#include "ct_menu.h"
#include "ct_misc_utils.h"
#include <QDialog>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace {

struct PaletteRow
{
    QString path;
    QString icon;
    QString label;
    QString shortcut;
};

// The lower the better, -1 when it does not match
int row_score(const PaletteRow& row, const QString& filter, const QStringList& words)
{
    const QString label = row.label.toLower();
    const QString path = row.path.toLower();
    const auto f_all = [&words](const QString& text) { return std::all_of(words.begin(), words.end(), [&](const QString& word) { return text.contains(word); }); };
    const auto f_any = [&words](const QString& text) { return std::any_of(words.begin(), words.end(), [&](const QString& word) { return text.contains(word); }); };
    if (label.startsWith(filter)) return 0;
    if (label.contains(filter)) return 1;
    if (f_all(label)) return 2;
    if (f_any(label)) return 3;
    if (f_all(path)) return 4;
    if (f_any(path)) return 5;
    return -1;
}

// The list keeps the focus on the text to look for, and the arrows move in the list
class PaletteDialog : public QDialog
{
public:
    PaletteDialog(QWidget* pParent, const CtString& title, const std::vector<PaletteRow>& rows, const QString& entryStr)
     : QDialog{pParent}
     , _rows{rows}
    {
        setWindowTitle(title);
        resize(700, 420);
        auto pLayout = new QVBoxLayout{this};
        _pEntry = new QLineEdit{entryStr};
        _pEntry->setClearButtonEnabled(true);
        _pEntry->addAction(CtIcons::icon("ct_find"), QLineEdit::LeadingPosition);
        _pList = new QTreeWidget;
        _pList->setColumnCount(3);
        _pList->setHeaderHidden(true);
        _pList->setFrameShape(QFrame::NoFrame);
        _pList->setRootIsDecorated(false);
        _pList->setUniformRowHeights(true);
        _pList->setFocusPolicy(Qt::NoFocus);
        _pList->header()->setStretchLastSection(false);
        _pList->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        pLayout->addWidget(_pEntry);
        pLayout->addWidget(_pList);
        _pEntry->installEventFilter(this);
        connect(_pEntry, &QLineEdit::textChanged, this, [this]() { _fill(); });
        connect(_pEntry, &QLineEdit::returnPressed, this, [this]() { if (_pList->currentItem()) accept(); });
        connect(_pList, &QTreeWidget::itemClicked, this, &QDialog::accept);
        _fill();
        _pEntry->setFocus();
    }
    std::optional<size_t> get_selected() const {
        const QTreeWidgetItem* pItem = _pList->currentItem();
        if (not pItem) return std::nullopt;
        return pItem->data(0, Qt::UserRole).toULongLong();
    }

protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override {
        if (pObject == _pEntry and QEvent::KeyPress == pEvent->type()) {
            const int key = static_cast<QKeyEvent*>(pEvent)->key();
            if (Qt::Key_Up == key or Qt::Key_Down == key or Qt::Key_PageUp == key or Qt::Key_PageDown == key) {
                const int step = (Qt::Key_Up == key or Qt::Key_PageUp == key ? -1 : 1) * (Qt::Key_PageUp == key or Qt::Key_PageDown == key ? 10 : 1);
                const int row = std::clamp(_pList->indexOfTopLevelItem(_pList->currentItem()) + step, 0, std::max(0, _pList->topLevelItemCount() - 1));
                _pList->setCurrentItem(_pList->topLevelItem(row));
                return true;
            }
        }
        return QDialog::eventFilter(pObject, pEvent);
    }

private:
    void _fill() {
        const QString filter = _pEntry->text().simplified().toLower();
        const QStringList words = filter.split(' ', Qt::SkipEmptyParts);
        std::vector<std::pair<int, size_t>> found;
        for (size_t i = 0u; i < _rows.size(); ++i) {
            const int score = filter.isEmpty() ? 0 : row_score(_rows[i], filter, words);
            if (score >= 0) found.emplace_back(score, i);
        }
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        _pList->clear();
        QColor pathColour = palette().color(QPalette::Text);
        pathColour.setAlphaF(0.5f);
        QFont labelFont = font();
        labelFont.setPointSizeF(1.3 * labelFont.pointSizeF());
        QList<QTreeWidgetItem*> items;
        for (const auto& [score, i] : found) {
            const PaletteRow& row = _rows[i];
            auto pItem = new QTreeWidgetItem{QStringList{row.path, row.label, row.shortcut}};
            pItem->setData(0, Qt::UserRole, static_cast<qulonglong>(i));
            pItem->setForeground(0, pathColour);
            pItem->setTextAlignment(0, Qt::AlignRight | Qt::AlignVCenter);
            pItem->setToolTip(0, row.path);
            pItem->setFont(1, labelFont);
            pItem->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
            if (not row.icon.isEmpty()) pItem->setIcon(1, CtIcons::icon(row.icon.toStdString()));
            items.push_back(pItem);
        }
        _pList->addTopLevelItems(items);
        _pList->resizeColumnToContents(0);
        _pList->setColumnWidth(0, std::min(_pList->columnWidth(0), width() / 2));
        _pList->resizeColumnToContents(2);
        if (not items.isEmpty()) _pList->setCurrentItem(items.front());
    }

    const std::vector<PaletteRow>& _rows;
    QLineEdit* _pEntry{nullptr};
    QTreeWidget* _pList{nullptr};
};

std::optional<size_t> choose_row(QWidget& parent, const CtString& title, const std::vector<PaletteRow>& rows, const CtString& entryStr)
{
    if (CtDialogs::get_no_gui()) return std::nullopt;
    PaletteDialog dialog{&parent, title, rows, entryStr};
    return QDialog::Accepted == dialog.exec() ? dialog.get_selected() : std::nullopt;
}

} // namespace

std::string CtDialogs::dialog_palette(CtMainWin* pCtMainWin)
{
    std::vector<PaletteRow> rows;
    std::vector<std::string> ids;
    CtMenu& menu = pCtMainWin->get_ct_menu();
    for (const CtMenuAction& action : menu.get_actions()) {
        if (action.category.empty() or not action.run_action) continue;
        rows.push_back(PaletteRow{QString::fromStdString(action.category), QString::fromStdString(action.image),
                                  CtMenu::mnemonic_remove(action.name), menu.get_shortcut_text(action.id)});
        ids.push_back(action.id);
    }
    const auto selected = choose_row(*pCtMainWin, _("Command Palette"), rows, "");
    return selected ? ids.at(*selected) : "";
}

int64_t CtDialogs::dialog_selnode(CtMainWin* pCtMainWin, const CtString& entryStr)
{
    std::vector<PaletteRow> rows;
    std::vector<int64_t> ids;
    (void)pCtMainWin->get_tree_store().foreach([&](CtTreeIter& treeIter) {
        rows.push_back(PaletteRow{QString::fromStdString(CtMiscUtil::get_node_hierarchical_name(treeIter, " / ", false/*for_filename*/)),
                                  QString::fromStdString(treeIter.get_node_icon()), treeIter.get_node_name(), QString{}});
        ids.push_back(treeIter.get_node_id());
        return false; // continue
    });
    const auto selected = choose_row(*pCtMainWin, _("Quick Node Selection"), rows, entryStr);
    return selected ? ids.at(*selected) : -1;
}
