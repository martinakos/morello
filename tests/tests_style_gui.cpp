/*
 * tests_style_gui.cpp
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

#include "ct_dialog_widgets.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_status_bar.h"
#include "ct_style.h"
#include "tests_gui_common.h"
#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHoverEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QTimer>
#include <QWindow>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cmath>
#include <map>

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
    using C = CtThemeColour;
    for (const auto& [fg, bg] : std::vector<std::pair<C, C>>{{C::TreeText, C::TreeBackground}, {C::TreeSelectedText, C::TreeSelectedBackground}, {C::PageText, C::PageBackground}}) {
        f_pair(CtTheme::entry(fg).light, CtTheme::entry(bg).light);
        f_pair(CtTheme::entry(fg).dark, CtTheme::entry(bg).dark);
    }
    for (const C link : {C::LinkWeb, C::LinkNode, C::LinkFile, C::LinkFolder, C::PageSelectedText}) {
        f_pair(CtTheme::entry(link).dark, CtTheme::entry(C::PageSelectedText == link ? C::PageSelectedBackground : C::PageBackground).dark);
    }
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
    EXPECT_TRUE(CtIcons::line_icon("missing", "ct_missing", Qt::red, Qt::red, Qt::red).isNull());
    EXPECT_TRUE(CtIcons::has_line_icon("tree_browse_tags", ""));
    EXPECT_FALSE(CtIcons::has_line_icon("", ""));
    EXPECT_TRUE(CtIcons::exists("morello-tile"));
}

// Also the ones of older documents
TEST(StyleColours, NodeIcons)
{
    for (size_t i = 0; i < CtStockIcon::size(); ++i) EXPECT_TRUE(CtIcons::exists(CtStockIcon::at(i))) << CtStockIcon::at(i);
    for (const char* name : CtConst::NODE_CHERRY_ICONS) EXPECT_TRUE(CtIcons::exists(name)) << name;
    for (const char* name : {"ct_ghost", "ct_ghostlock", "ct_keys", "ct_shield", "ct_warning", "ct_bug", "ct_anchor", "ct_file_icon", "ct_home"}) EXPECT_TRUE(CtIcons::exists(name)) << name;
    // the coloured ones have their colour in both themes
    for (const bool isDark : {false, true}) {
        CtIcons::set_dark(isDark);
        for (const char* name : {"cherry_red", "ct_cancel", "ct_edit_delete", "ct_warning", "ct_leaf"}) {
            const QImage picture = CtIcons::pixmap(name, 32).toImage();
            int numColoured{0};
            for (int y = 0; y < picture.height(); ++y) {
                for (int x = 0; x < picture.width(); ++x) {
                    if (const QColor point = picture.pixelColor(x, y); point.alpha() > 200 and point.saturation() > 90) ++numColoured;
                }
            }
            EXPECT_GT(numColoured, 10) << name << isDark;
        }
    }
    CtIcons::set_dark(false);
}

// The icons of the menus have the colour of the text, but the bin and the shield
TEST(StyleColours, CommandIcons)
{
    for (const bool isDark : {false, true}) {
        CtIcons::set_dark(isDark);
        const auto f_num = [](const std::string& image, const std::string& command, const auto& f_is) {
            const QImage picture = CtIcons::command_icon(image, command).pixmap(QSize{32, 32}, 1.0).toImage();
            int num{0};
            for (int y = 0; y < picture.height(); ++y) {
                for (int x = 0; x < picture.width(); ++x) {
                    if (const QColor point = picture.pixelColor(x, y); point.alpha() > 200 and f_is(point)) ++num;
                }
            }
            return num;
        };
        const auto f_grey = [](const QColor& point) { return point.saturation() < 60; };
        const auto f_coloured = [](const QColor& point) { return point.saturation() > 90; };
        for (const auto& [command, image] : std::vector<std::pair<std::string, std::string>>{{"tree_dup_node", "ct_tree-node-dupl"},
                {"tree_dup_node_subnodes", "ct_tree-nodesub-dupl"}, {"tree_node_prop", "ct_cherry_edit"}, {"export_pdf", "ct_to_pdf"}, {"quit_app", "ct_quit-app"}}) {
            EXPECT_EQ(0, f_num(image, command, f_coloured)) << command << isDark;
            EXPECT_GT(f_num(image, command, f_grey), 20) << command << isDark;
        }
        EXPECT_GT(f_num("ct_edit_delete", "tree_node_del", f_coloured), 20) << isDark;
        EXPECT_GT(f_num("ct_shield", "tree_node_protect", f_coloured), 20) << isDark;
        EXPECT_FALSE(CtIcons::icon("ct_shield").isNull());
    }
    CtIcons::set_dark(false);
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
            // the ones that can be moved are not modal
            if (not pDialog) pDialog = _pWin->findChild<QDialog*>(name);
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
    bar.update_node_fields({"7", "", "", "12", "size <1>", "0"});
    bar.resize(1600, 30);
    bar.show();
    QApplication::processEvents();
    const auto f_shown = [&bar](const QString& name) {
        for (const QLabel* pLabel : bar.findChildren<QLabel*>()) {
            if (pLabel->isVisible() and pLabel->text().contains(name)) return true;
        }
        return false;
    };
    for (const char* name : {"Node:", "Word Count:", "Size:", "Subnodes:", "size &lt;1&gt;"}) {
        EXPECT_TRUE(f_shown(name)) << name;
    }
    EXPECT_FALSE(f_shown("Tags:"));
    bar.resize(300, 30);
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

// The button that Enter presses has the colour of the accent
TEST_F(StyleGuiTest, MainButtonOfAWindow)
{
    QDialog dialog;
    QVBoxLayout layout{&dialog};
    QPushButton other{"no"}, main{"yes"};
    main.setDefault(true);
    other.setAutoDefault(false);
    layout.addWidget(&other);
    layout.addWidget(&main);
    dialog.show();
    const auto f_colour = [](QPushButton& button) { return button.grab().toImage().pixelColor(10, 8); };
    const CtStyleColours& colours = CtStyleColours::get(dialog.palette());
    EXPECT_EQ(colours.accent, f_colour(main));
    EXPECT_NE(colours.accent, f_colour(other));
    main.setEnabled(false);
    EXPECT_NE(colours.accent, f_colour(main));

    // Cancel, Close, No and Discard are plain also when Enter presses them
    for (const QDialogButtonBox::StandardButton which : {QDialogButtonBox::Cancel, QDialogButtonBox::Close, QDialogButtonBox::No, QDialogButtonBox::Discard, QDialogButtonBox::Ok}) {
        QDialog another;
        QVBoxLayout anotherLayout{&another};
        auto pButtons = new QDialogButtonBox{which};
        anotherLayout.addWidget(pButtons);
        QPushButton& button = *pButtons->button(which);
        button.setDefault(true);
        another.show();
        EXPECT_TRUE(button.isDefault());
        EXPECT_EQ(QDialogButtonBox::Ok == which, colours.accent == f_colour(button)) << button.text().toStdString();
    }
}

TEST_F(StyleGuiTest, InsertTableWindow)
{
    in_dialog("insert_table", [](QDialog& dialog) {
        const QList<QSpinBox*> numbers = dialog.findChildren<QSpinBox*>();
        ASSERT_EQ(4, numbers.size());
        for (int i = 0; i < 4; ++i) numbers[i]->setValue(5 + i);
        accept_button(dialog)->click();
    });
    EXPECT_EQ(CtDialogs::CtTableInsert::Ok, CtDialogs::table_insert_dialog(*_pWin));
    EXPECT_TRUE(_wasInDialog);
    const CtConfig& config = *_pWin->get_ct_config();
    EXPECT_EQ(5, config.tableRows);
    EXPECT_EQ(6, config.tableColumns);
    EXPECT_EQ(7, config.tableColWidthDefault);
    EXPECT_EQ(8, config.tableRowHeightDefault);
    in_dialog("insert_table", [](QDialog& dialog) { dialog.findChild<QPushButton*>("from_file")->click(); });
    EXPECT_EQ(CtDialogs::CtTableInsert::OkFromFile, CtDialogs::table_insert_dialog(*_pWin));
    in_dialog("insert_table", [](QDialog& dialog) { dialog.reject(); });
    EXPECT_EQ(CtDialogs::CtTableInsert::Cancel, CtDialogs::table_insert_dialog(*_pWin));
}

TEST_F(StyleGuiTest, LinkWindow)
{
    CtLinkEntry entry;
    in_dialog("link", [](QDialog& dialog) {
        auto pWebsite = dialog.findChild<QLineEdit*>("link_website");
        EXPECT_TRUE(pWebsite->isVisible());
        EXPECT_FALSE(dialog.findChild<QLineEdit*>("link_file")->isVisible());
        QTest::keyClicks(pWebsite, " https://example.org ");
        QTest::keyClick(pWebsite, Qt::Key_Return);
    });
    EXPECT_TRUE(CtDialogs::link_handle_dialog(*_pWin, true/*isNew*/, entry));
    EXPECT_TRUE(_wasInDialog);
    EXPECT_EQ(CtLinkType::Webs, entry.type);
    EXPECT_EQ("https://example.org", entry.webs.raw());

    // A node by its name, and a heading of it
    CtTreeIter target;
    CtTreeStore& store = _pWin->get_tree_store();
    std::map<std::string, int> names; // some of the document have the same one
    (void)store.foreach([&names](CtTreeIter& iter) { ++names[iter.get_node_name().raw()]; return false; });
    (void)store.foreach([&](CtTreeIter& iter) {
        if (1 != names[iter.get_node_name().raw()] or iter.get_node_id() == _pWin->curr_tree_iter().get_node_id()) return false;
        target = iter;
        return true;
    });
    ASSERT_TRUE(target);
    target.get_node_text_buffer()->set_text("Fruit\ntext");
    target.get_node_text_buffer()->apply_tag_by_name("scale_h2", target.get_node_text_buffer()->get_iter_at_offset(0), target.get_node_text_buffer()->get_iter_at_offset(5));
    const QString name = target.get_node_name();
    in_dialog("link", [name](QDialog& dialog) {
        dialog.findChild<CtChoiceBar*>("link_type")->get_button(3)->click();
        auto pFind = dialog.findChild<QLineEdit*>("link_find_node");
        EXPECT_TRUE(pFind->isVisible());
        QTest::keyClicks(pFind, name);
        QTest::keyClick(pFind, Qt::Key_Return);
        ASSERT_TRUE(dialog.isVisible());
        auto pPlace = dialog.findChild<QComboBox*>("link_place");
        EXPECT_EQ(1, pPlace->count());
        pPlace->showPopup();
        pPlace->hidePopup();
        ASSERT_EQ(2, pPlace->count());
        EXPECT_EQ("Fruit", pPlace->itemText(1));
        pPlace->setCurrentIndex(1);
        accept_button(dialog)->click();
    });
    EXPECT_TRUE(CtDialogs::link_handle_dialog(*_pWin, false/*isNew*/, entry));
    EXPECT_EQ(CtLinkType::Node, entry.type);
    EXPECT_EQ(target.get_node_id(), entry.node_id);
    EXPECT_EQ("h2-1 Fruit", entry.anch.raw());
    // The place stays when nothing is changed
    in_dialog("link", [](QDialog& dialog) {
        EXPECT_EQ("Fruit", dialog.findChild<QComboBox*>("link_place")->currentText());
        accept_button(dialog)->click();
    });
    EXPECT_TRUE(CtDialogs::link_handle_dialog(*_pWin, false/*isNew*/, entry));
    EXPECT_EQ("h2-1 Fruit", entry.anch.raw());
}

// The window of a node: a new one, with the name of its button, and nothing else than what is chosen
// GNOME lets the user move it because it is not modal, and the main window waits as if it was
TEST_F(StyleGuiTest, NodeWindowCanBeMoved)
{
    CtNodeData data;
    data.name = "a node";
    _pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    const bool wasReadOnly = _pWin->curr_tree_iter().get_node_read_only();
    bool wasClicked{false};
    QPushButton button{_pWin};
    button.setGeometry(0, 0, 60, 60);
    button.show();
    button.raise();
    QObject::connect(&button, &QPushButton::clicked, [&wasClicked]() { wasClicked = true; });
    in_dialog("node_properties", [&](QDialog& dialog) {
        EXPECT_FALSE(dialog.isModal());
        EXPECT_EQ(Qt::NonModal, dialog.windowHandle()->modality());
        QTest::mouseClick(_pWin->windowHandle(), Qt::LeftButton, {}, QPoint{30, 30});
        QTest::keyClick(_pWin->windowHandle(), Qt::Key_R, Qt::AltModifier | Qt::ShiftModifier);
        EXPECT_FALSE(wasClicked);
        EXPECT_EQ(wasReadOnly, _pWin->curr_tree_iter().get_node_read_only());
        _pWin->windowHandle()->close();
        EXPECT_TRUE(_pWin->isVisible());
        // it takes the keys back
        _pWin->activateWindow();
        EXPECT_TRUE(QTest::qWaitFor([&dialog]() { return dialog.isActiveWindow(); }, 1000));
        dialog.findChild<QLineEdit*>("node_name")->setText("another name");
        accept_button(dialog)->click();
    });
    EXPECT_TRUE(CtDialogs::node_prop_dialog("Node", "Save", _pWin, data, 0, {}));
    EXPECT_TRUE(_wasInDialog);
    EXPECT_EQ(CtString{"another name"}, data.name);
    // and then the main window works again
    QTest::mouseClick(_pWin->windowHandle(), Qt::LeftButton, {}, QPoint{30, 30});
    EXPECT_TRUE(wasClicked);
}

TEST_F(StyleGuiTest, NodeWindow)
{
    CtConfig* const pConfig = _pWin->get_ct_config();
    pConfig->currColour_nn = "#1f6f3f";
    CtNodeData data;
    data.tags = "house  spring";
    const std::set<CtString> known{"garden", "house", "kitchen", "spring"};
    in_dialog("node_properties", [](QDialog& dialog) {
        EXPECT_EQ("Add Node", accept_button(dialog)->text());
        EXPECT_FALSE(dialog.findChild<QLabel*>("node_information"));
        EXPECT_TRUE(QTest::qWaitFor([&dialog]() { return dialog.findChild<QLineEdit*>("node_name")->hasFocus(); }, 2000));
        QTest::keyClicks(dialog.findChild<QLineEdit*>("node_name"), "Beds");
        accept_button(dialog)->click();
    });
    EXPECT_TRUE(CtDialogs::node_prop_dialog("New", "Add Node", _pWin, data, 0, known));
    EXPECT_TRUE(_wasInDialog);
    EXPECT_EQ("Beds", data.name.raw());
    EXPECT_EQ("house  spring", data.tags.raw()); // as it was
    EXPECT_EQ(0u, data.customIconId);
    EXPECT_TRUE(data.foregroundRgb24.empty());
    EXPECT_FALSE(data.isBold);

    in_dialog("node_properties", [](QDialog& dialog) {
        dialog.findChild<QToolButton*>("ct_fmt-txt-bold")->click();
        auto pIcons = dialog.findChild<QListWidget*>("node_icons");
        Q_EMIT pIcons->itemClicked(pIcons->item(4));
        dialog.findChild<QAction*>("node_colour_last")->trigger();
        auto pTags = dialog.findChild<CtTagsField*>("node_tags");
        // Enter adds the tag and does not close the window, a space ends one too, and Backspace takes the last one away
        QTest::keyClicks(pTags->get_entry(), "roof");
        QTest::keyClick(pTags->get_entry(), Qt::Key_Return);
        ASSERT_TRUE(dialog.isVisible());
        EXPECT_EQ("house spring roof", pTags->get_tags().raw());
        QTest::keyClicks(pTags->get_entry(), "new house ");
        EXPECT_EQ("house spring roof new", pTags->get_tags().raw());
        QTest::keyClick(pTags->get_entry(), Qt::Key_Backspace);
        pTags->remove_tag(0);
        EXPECT_EQ("spring roof", pTags->get_tags().raw());
        QTest::keyClicks(pTags->get_entry(), "last"); // still being written
        accept_button(dialog)->click();
    });
    EXPECT_TRUE(CtDialogs::node_prop_dialog("Change", "Save", _pWin, data, 0, known));
    EXPECT_TRUE(data.isBold);
    EXPECT_EQ(static_cast<uint32_t>(CtConst::NODE_CUSTOM_ICONS_ORDERED.at(4)), data.customIconId);
    EXPECT_EQ("#1f6f3f", data.foregroundRgb24);
    EXPECT_EQ("spring roof last", data.tags.raw());

    in_dialog("node_properties", [](QDialog& dialog) {
        dialog.findChild<QAction*>("node_colour_default")->trigger();
        dialog.findChild<QAction*>("node_icon_default")->trigger();
        accept_button(dialog)->click();
    });
    EXPECT_TRUE(CtDialogs::node_prop_dialog("Change", "Save", _pWin, data, 0, known));
    EXPECT_EQ(0u, data.customIconId);
    EXPECT_TRUE(data.foregroundRgb24.empty());
}

// The field gets higher with more tags, and all of them are inside
TEST_F(StyleGuiTest, ManyTags)
{
    CtDialogs::set_no_gui(false);
    CtTagsField field{"one two", {}};
    field.resize(300, field.heightForWidth(300));
    const int height = field.height();
    for (int i = 0; i < 20; ++i) field.add_tag(QString{"garden%1"}.arg(i));
    EXPECT_GT(field.heightForWidth(300), 4 * height);
    field.resize(300, field.heightForWidth(300));
    field.show();
    QApplication::processEvents();
    for (const QObject* pChild : field.children()) {
        const auto pWidget = qobject_cast<const QWidget*>(pChild);
        if (not pWidget or not pWidget->isVisible()) continue;
        EXPECT_TRUE(field.rect().contains(pWidget->geometry()));
    }
}

TEST_F(StyleGuiTest, CanvasWindow)
{
    CtDialogs::CtCanvasPropsDialogData data;
    data.name = "Plan";
    data.bgOpacity = 0.15;
    data.tsCreation = 1796000000;
    in_dialog("canvas_properties", [](QDialog& dialog) {
        EXPECT_EQ("Save", accept_button(dialog)->text());
        EXPECT_TRUE(dialog.findChild<QLabel*>("dates")->text().startsWith("Created: "));
        QTest::keyClicks(dialog.findChild<QLineEdit*>(), "Beds"); // the old name is selected
        const auto spins = dialog.findChildren<QSpinBox*>();
        ASSERT_EQ(2, spins.size());
        EXPECT_EQ("15%", spins[0]->text());
        spins[1]->setValue(12);
        dialog.findChild<QCheckBox*>()->click();
        accept_button(dialog)->click();
    });
    EXPECT_TRUE(CtDialogs::canvas_properties_dialog(*_pWin, data));
    EXPECT_TRUE(_wasInDialog);
    EXPECT_EQ("Beds", data.name);
    EXPECT_DOUBLE_EQ(0.15, data.bgOpacity);
    EXPECT_DOUBLE_EQ(12., data.cornerRadius);
    EXPECT_FALSE(data.showBorderWhenInactive);
}

TEST_F(StyleGuiTest, LatexWindow)
{
    in_dialog("latex", [](QDialog& dialog) {
        EXPECT_EQ("Insert", accept_button(dialog)->text());
        EXPECT_FALSE(dialog.findChild<QLabel*>("dates"));
        dialog.findChild<QPlainTextEdit*>()->setPlainText("x^2");
        accept_button(dialog)->click();
    });
    EXPECT_EQ("x^2", CtDialogs::latex_handle_dialog(*_pWin, "x").raw());
    EXPECT_TRUE(_wasInDialog);
    in_dialog("latex", [](QDialog& dialog) {
        EXPECT_EQ("Save", accept_button(dialog)->text());
        EXPECT_TRUE(dialog.findChild<QLabel*>("dates"));
        dialog.reject();
    });
    EXPECT_EQ("", CtDialogs::latex_handle_dialog(*_pWin, "x", 1796000000, 1796000000).raw());
}

TEST_F(StyleGuiTest, PasswordWindows)
{
    in_dialog("new_password", [](QDialog& dialog) {
        EXPECT_EQ("Protect", accept_button(dialog)->text());
        const auto fields = dialog.findChildren<QLineEdit*>();
        ASSERT_EQ(2, fields.size());
        // the eye is for both
        for (const QLineEdit* pField : fields) EXPECT_EQ(QLineEdit::Password, pField->echoMode());
        dialog.findChild<QAction*>("show_password")->trigger();
        for (const QLineEdit* pField : fields) EXPECT_EQ(QLineEdit::Normal, pField->echoMode());
        dialog.findChild<QAction*>("show_password")->trigger();
        for (const QLineEdit* pField : fields) EXPECT_EQ(QLineEdit::Password, pField->echoMode());
        fields[0]->setText("secret");
        fields[1]->setText("other");
        // it says that they are not the same, and stays open
        QTimer::singleShot(50, []() { if (auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) pBox->accept(); });
        accept_button(dialog)->click();
        ASSERT_TRUE(dialog.isVisible());
        fields[1]->setText("secret");
        accept_button(dialog)->click();
    });
    EXPECT_EQ("secret", CtDialogs::new_area_password_dialog("Diary", *_pWin).raw());
    EXPECT_TRUE(_wasInDialog);
    in_dialog("ask_password", [](QDialog& dialog) {
        QTest::keyClicks(dialog.findChild<QLineEdit*>(), "secret");
        QTest::keyClick(dialog.findChild<QLineEdit*>(), Qt::Key_Return);
    });
    EXPECT_EQ("secret", CtDialogs::ask_area_password_dialog("Diary", *_pWin).raw());
    EXPECT_TRUE(_wasInDialog);
}

#if !defined(_WIN32) && !defined(__APPLE__) // there the system draws it
// The window of the printer, with and without its options
TEST_F(StyleGuiTest, TextsOfThePrintWindowAreNotCut)
{
    QPrinter printer{QPrinter::HighResolution};
    QPrintDialog dialog{&printer};
    dialog.setMinMax(1, 12);
    dialog.setOptions(QAbstractPrintDialog::PrintPageRange | QAbstractPrintDialog::PrintToFile | QAbstractPrintDialog::PrintCollateCopies);
    CtDialogs::fit_dialog_of_qt(dialog);
    dialog.show();
    QPushButton* pOptions{nullptr};
    for (QPushButton* const pButton : dialog.findChildren<QPushButton*>()) if (pButton->text().contains(">>")) pOptions = pButton;
    ASSERT_TRUE(pOptions);
    for (const bool withOptions : {false, true}) {
        SCOPED_TRACE(withOptions);
        if (withOptions) pOptions->click();
        QApplication::processEvents();
        EXPECT_EQ(withOptions, static_cast<bool>(dialog.findChild<QWidget*>("gbPrintRange")->isVisible()));
        for (const QWidget* const pWidget : dialog.findChildren<QWidget*>()) {
            if (not pWidget->isVisible() or 0 == pWidget->minimumSizeHint().width()) continue;
            EXPECT_GE(pWidget->width(), pWidget->minimumSizeHint().width()) << pWidget->metaObject()->className() << " " << pWidget->objectName().toStdString();
        }
    }
}
#endif // !_WIN32 && !__APPLE__
