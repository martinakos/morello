/*
 * tests_style_gui.cpp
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
#include "ct_icons.h"
#include "ct_status_bar.h"
#include "ct_style.h"
#include "tests_gui_common.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHoverEvent>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <cmath>

namespace {

// How well a colour can be read on another one, from 1 to 21, as WCAG counts it
double contrast(const QColor& a, const QColor& b)
{
    const auto f_light = [](const QColor& colour) {
        const auto f_part = [](const double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * f_part(colour.redF()) + 0.7152 * f_part(colour.greenF()) + 0.0722 * f_part(colour.blueF());
    };
    const double la{f_light(a)}, lb{f_light(b)};
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

} // namespace

TEST(StyleColours, CanBeRead)
{
    for (const bool isDark : {false, true}) {
        const CtStyleColours& c = CtStyleColours::get(isDark);
        for (const QColor& background : {c.page, c.side, c.strip, c.tabs, c.selection, c.hover, c.field}) {
            EXPECT_GE(contrast(c.text, background), 4.5) << isDark << background.name().toStdString();
            EXPECT_GE(contrast(c.quiet, background), 4.5) << isDark << background.name().toStdString();
            EXPECT_GE(contrast(c.accent, background), 4.5) << isDark << background.name().toStdString();
        }
        EXPECT_GE(contrast(c.onAccent, c.accent), 4.5) << isDark;
    }
    const auto f_pair = [](const char* fg, const char* bg) { EXPECT_GE(contrast(QColor{fg}, QColor{bg}), 4.5) << fg << bg; };
    f_pair(CtConst::TREE_TEXT_LIGHT_FG, CtConst::TREE_TEXT_LIGHT_BG);
    f_pair(CtConst::TREE_TEXT_LIGHT_SEL_FG, CtConst::TREE_TEXT_LIGHT_SEL_BG);
    f_pair(CtConst::TREE_TEXT_DARK_FG, CtConst::TREE_TEXT_DARK_BG);
    f_pair(CtConst::TREE_TEXT_DARK_SEL_FG, CtConst::TREE_TEXT_DARK_SEL_BG);
    f_pair(CtConst::PAGE_DARK_FG, CtConst::PAGE_DARK_BG);
}

TEST(StyleColours, OfThePalette)
{
    CtStyle style;
    for (const bool isDark : {false, true}) {
        QPalette palette;
        palette.setColor(QPalette::Window, isDark ? Qt::black : Qt::white);
        style.polish(palette);
        const CtStyleColours& c = CtStyleColours::get(isDark);
        EXPECT_EQ(c.accent, palette.color(QPalette::Highlight));
        EXPECT_EQ(c.onAccent, palette.color(QPalette::HighlightedText));
        EXPECT_EQ(&c, &CtStyleColours::get(palette));
    }
}

TEST(StyleColours, LineIcons)
{
    const QIcon icon = CtIcons::line_icon("cut_rich", "ct_edit_cut", Qt::red, Qt::green, Qt::blue);
    const auto f_has = [&icon](const QIcon::Mode mode, const QIcon::State state, const QColor& colour) {
        const QImage image = icon.pixmap(QSize{20, 20}, 1.0, mode, state).toImage();
        int numPoints{0};
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor point = image.pixelColor(x, y);
                if (point.alpha() < 200) continue;
                ++numPoints;
                // the edges are mixed with nothing, that rounds them
                if (std::abs(point.red() - colour.red()) + std::abs(point.green() - colour.green()) + std::abs(point.blue() - colour.blue()) > 6) return false;
            }
        }
        return numPoints > 5;
    };
    EXPECT_TRUE(f_has(QIcon::Normal, QIcon::Off, Qt::red));
    EXPECT_TRUE(f_has(QIcon::Normal, QIcon::On, Qt::green));
    EXPECT_TRUE(f_has(QIcon::Disabled, QIcon::Off, Qt::blue));
    EXPECT_TRUE(CtIcons::line_icon("quit_app", "ct_quit-app", Qt::red, Qt::red, Qt::red).isNull());
    EXPECT_TRUE(CtIcons::has_line_icon("tree_browse_tags", ""));
    EXPECT_FALSE(CtIcons::has_line_icon("", ""));
    EXPECT_TRUE(CtIcons::exists("morello-tile"));
}

class StyleGuiTest : public GuiTest
{
protected:
    void SetUp() override {
        _pWin = open_shown(UT::testCtbDocPath);
        _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_iter_first());
    }
    void TearDown() override {
        CtDialogs::set_no_gui(true);
        close_window(_pWin);
    }
    // Runs steps in a dialog that waits for the user
    template<class F> void in_dialog(const char* name, F f) {
        CtDialogs::set_no_gui(false);
        QTimer::singleShot(50, [this, name, f]() {
            auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            _wasInDialog = pDialog and pDialog->objectName() == name;
            if (_wasInDialog) f(*pDialog);
            if (pDialog and pDialog->isVisible()) pDialog->reject();
        });
    }
    static QToolButton* swatch(const QDialog& dialog, const QString& colour) {
        for (QToolButton* pButton : dialog.findChildren<QToolButton*>()) {
            if (pButton->toolTip() == colour) return pButton;
        }
        return nullptr;
    }
    static QPushButton* accept_button(const QDialog& dialog) {
        auto pButtons = dialog.findChild<QDialogButtonBox*>();
        for (QAbstractButton* pButton : pButtons->buttons()) {
            if (QDialogButtonBox::AcceptRole == pButtons->buttonRole(pButton)) return qobject_cast<QPushButton*>(pButton);
        }
        return nullptr;
    }
    CtMainWin* _pWin{nullptr};
    bool       _wasInDialog{false};
};

TEST_F(StyleGuiTest, ScrollBarIsOverThePageAndShownWhenTheMouseMoves)
{
    CtTextView& view = _pWin->get_text_view();
    CtString text;
    for (int i = 0; i < 200; ++i) text += "line\n";
    _pWin->curr_buffer()->set_text(text);
    QApplication::processEvents();
    QScrollBar* const pBar = view.verticalScrollBar();
    ASSERT_TRUE(pBar->isVisible());

    // it takes no room from the page
    const int barLeft = pBar->mapTo(&view, QPoint{0, 0}).x();
    const int pageRight = view.viewport()->mapTo(&view, QPoint{view.viewport()->width(), 0}).x();
    EXPECT_LT(barLeft, pageRight);

    auto pFader = pBar->findChild<CtScrollBarFader*>();
    ASSERT_TRUE(pFader);
    EXPECT_TRUE(QTest::qWaitFor([pFader]() { return pFader->get_opacity() <= 0.; }, 4000));
    QHoverEvent hover{QEvent::HoverMove, QPointF{50, 50}, QPointF{50, 50}, QPointF{40, 40}};
    QApplication::sendEvent(view.viewport(), &hover);
    EXPECT_TRUE(QTest::qWaitFor([pFader]() { return pFader->get_opacity() >= 1.; }, 2000));
    EXPECT_TRUE(QTest::qWaitFor([pFader]() { return pFader->get_opacity() <= 0.; }, 4000));

    // also when the page moves without the mouse
    pBar->setValue(pBar->maximum() / 2);
    EXPECT_TRUE(QTest::qWaitFor([pFader]() { return pFader->get_opacity() >= 1.; }, 2000));
}

TEST_F(StyleGuiTest, StatusBarShowsTheFieldsThatFit)
{
    CtStatusBar bar;
    bar.update_node_fields({"7", "", "", "12", "3 KB", "date <1>", "date 2", "0"});
    bar.resize(1600, 30);
    bar.show();
    QApplication::processEvents();
    const auto f_shown = [&bar](const QString& name) {
        for (const QLabel* pLabel : bar.findChildren<QLabel*>()) {
            if (pLabel->isVisible() and pLabel->text().contains(name)) return true;
        }
        return false;
    };
    for (const char* name : {"Node:", "Word Count:", "Size:", "Date Created:", "Date Modified:", "Subnodes:", "date &lt;1&gt;"}) {
        EXPECT_TRUE(f_shown(name)) << name;
    }
    EXPECT_FALSE(f_shown("Tags:"));
    bar.resize(400, 30);
    QApplication::processEvents();
    EXPECT_TRUE(f_shown("Node:"));
    EXPECT_FALSE(f_shown("Subnodes:"));
}

// The dark icons of the rows can be seen on it
TEST_F(StyleGuiTest, SelectedRowOfAList)
{
    CtStyle style;
    QPalette palette = QApplication::palette();
    style.polish(palette);
    const CtStyleColours& colours = CtStyleColours::get(palette);
    const auto f_colour_of_row = [](QTreeWidget& list) {
        const QRect row = list.visualItemRect(list.topLevelItem(0));
        return list.viewport()->grab().toImage().pixelColor(row.right() - 4, row.center().y());
    };
    QTreeWidget list;
    list.setStyle(&style);
    list.setPalette(palette);
    list.setHeaderHidden(true);
    new QTreeWidgetItem{&list, QStringList{"row"}};
    list.resize(300, 100);
    list.show();
    ASSERT_TRUE(QTest::qWaitForWindowExposed(&list));
    list.clearSelection();
    EXPECT_NE(colours.selection, f_colour_of_row(list));
    list.topLevelItem(0)->setSelected(true);
    EXPECT_EQ(colours.selection, f_colour_of_row(list));
    // a list with a colour of its own keeps it
    palette.setColor(QPalette::Highlight, Qt::green);
    list.setPalette(palette);
    EXPECT_EQ(QColor{Qt::green}, f_colour_of_row(list));
}

TEST_F(StyleGuiTest, RowsOfADropDown)
{
    CtStyle style;
    QWidget window;
    window.resize(400, 300);
    QComboBox combo{&window};
    combo.setStyle(&style);
    combo.addItems({"Normal", "Heading 1", "Heading 2", "Small"});
    combo.setCurrentIndex(2);
    combo.resize(combo.sizeHint());
    window.show();
    ASSERT_TRUE(QTest::qWaitForWindowExposed(&window));
    combo.showPopup();
    QApplication::processEvents();
    QAbstractItemView* const pView = combo.view();
    ASSERT_TRUE(pView->isVisible());
    const int rowHeight = QFontMetrics{combo.font()}.height();
    const auto f_row = [&](const int row) { return pView->visualRect(combo.model()->index(row, 0)); };
    for (int row = 0; row < combo.count(); ++row) {
        EXPECT_GE(f_row(row).height(), rowHeight) << row;
        EXPECT_LE(f_row(row).height(), rowHeight + 20) << row;
        EXPECT_TRUE(pView->viewport()->rect().contains(f_row(row).center())) << row;
    }
    EXPECT_LE(pView->window()->height(), combo.count() * (rowHeight + 20) + 10);
    // only the current one has something before its text
    const QImage image = pView->viewport()->grab().toImage();
    for (int row = 0; row < combo.count(); ++row) {
        const QRect place{0, f_row(row).y() + 2, 26, f_row(row).height() - 4};
        const QColor background = image.pixelColor(place.topLeft());
        bool isEmpty{true};
        for (int y = place.top(); y <= place.bottom(); ++y) for (int x = place.left(); x <= place.right(); ++x) isEmpty = isEmpty and image.pixelColor(x, y) == background;
        EXPECT_EQ(row != combo.currentIndex(), isEmpty) << row;
    }
    combo.hidePopup();
}

TEST_F(StyleGuiTest, ColourOfThePalette)
{
    CtString colour{"#ff0000"};
    in_dialog("colour_pick", [](QDialog& dialog) {
        QToolButton* const pSwatch = swatch(dialog, "#33d17a");
        ASSERT_TRUE(pSwatch);
        pSwatch->click();
        EXPECT_TRUE(pSwatch->isChecked());
        accept_button(dialog)->click();
    });
    EXPECT_EQ(CtDialogs::CtPickDlgState::SELECTED, CtDialogs::colour_pick_dialog(_pWin, "Pick", colour, false/*allow_remove_colour*/));
    EXPECT_TRUE(_wasInDialog);
    EXPECT_EQ("#33d17a", colour.toStdString());
}

TEST_F(StyleGuiTest, ColourOfTheUserIsRemoved)
{
    auto& userPalette = _pWin->get_ct_config()->coloursUserPalette;
    userPalette.move_or_push_front(CtColor{"#123456"});
    const size_t numBefore = userPalette.size();
    CtString colour{"#ff0000"};
    in_dialog("colour_pick", [](QDialog& dialog) {
        auto pRemove = dialog.findChild<QPushButton*>("remove");
        ASSERT_TRUE(pRemove);
        swatch(dialog, "#33d17a")->click();
        EXPECT_FALSE(pRemove->isEnabled()); // only the ones of the user
        QToolButton* const pSwatch = swatch(dialog, "#123456");
        ASSERT_TRUE(pSwatch);
        pSwatch->click();
        EXPECT_TRUE(pRemove->isEnabled());
        pRemove->click();
    });
    EXPECT_EQ(CtDialogs::CtPickDlgState::CANCEL, CtDialogs::colour_pick_dialog(_pWin, "Pick", colour, false/*allow_remove_colour*/));
    EXPECT_TRUE(_wasInDialog);
    EXPECT_EQ(numBefore - 1, userPalette.size());
    EXPECT_EQ("#ff0000", colour.toStdString());
}

TEST_F(StyleGuiTest, ColourTakenAway)
{
    CtString colour{"#ff0000"};
    in_dialog("colour_pick", [](QDialog& dialog) {
        auto pButtons = dialog.findChild<QDialogButtonBox*>();
        for (QAbstractButton* pButton : pButtons->buttons()) {
            if (QDialogButtonBox::DestructiveRole == pButtons->buttonRole(pButton)) return pButton->click();
        }
        ADD_FAILURE();
    });
    EXPECT_EQ(CtDialogs::CtPickDlgState::REMOVE_COLOR, CtDialogs::colour_pick_dialog(_pWin, "Pick", colour, true/*allow_remove_colour*/));
    EXPECT_TRUE(_wasInDialog);
}
