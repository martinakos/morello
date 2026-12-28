/*
 * tests_tool_strip_gui.cpp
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
#include "ct_image.h"
#include "ct_menu.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include "tests_gui_common.h"
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTabBar>
#include <QTimer>
#include <QToolTip>
#include <cmath>
#include <limits>
#include <map>
#include <set>

class ToolStripTest : public GuiTest
{
protected:
    void SetUp() override {
        _pConfig = CtConfig::GetCtConfig();
        _pConfig->import_preferences(CtConfig::defaults());
        // a copy, because some tests save it
        const fs::path filepath = fs::path{_dir.path().toStdString()} / "document.ctb";
        ASSERT_TRUE(fs::copy_file(UT::testCtbDocPath, filepath));
        _pWin = open_shown(filepath);
        _pWin->resize(1400, 630);
        _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_iter_first());
        _pWin->activateWindow();
        ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
        _pWin->get_text_view().setFocus();
        QApplication::processEvents();
    }
    void TearDown() override {
        close_window(_pWin);
        _pConfig->import_preferences(CtConfig::defaults());
    }
    CtToolStrip& strip() { return _pWin->get_tool_strip(); }
    QMenu* file_menu() { return strip().get_file_button()->menu(); }
    static void commands_of(const QMenu* pMenu, std::set<std::string>& commands) {
        for (const QAction* pAction : pMenu->actions()) {
            if (pAction->menu()) commands_of(pAction->menu(), commands);
            else if (not pAction->isSeparator()) commands.insert(pAction->objectName().toStdString());
        }
    }
    // What is wrong with the width of the buttons that are shown, empty when they are all right
    static std::string cut_buttons(const CtToolStrip& strip, const CtStripPage& page, int& numSeen) {
        std::string ret;
        for (const CtStripGroup* pGroup : page.get_groups()) {
            for (const CtStripButton* pButton : pGroup->findChildren<CtStripButton*>()) {
                if (not pButton->isVisible()) continue;
                ++numSeen;
                const QPoint end = pButton->mapTo(&strip, QPoint{pButton->width(), pButton->height()});
                if (pButton->width() < pButton->sizeHint().width() or end.x() > strip.width() or end.y() > strip.height()) ret += pButton->text().toStdString() + " ";
            }
        }
        return ret;
    }
    QTemporaryDir _dir;
    CtConfig*  _pConfig{nullptr};
    CtMainWin* _pWin{nullptr};
};

// Such as when the size of the icons changes, or just after the window opens
TEST_F(ToolStripTest, IsNotEmptyWhileItIsBuiltAgain)
{
    const CtStripButton* pSave = strip().get_button("ct_save");
    ASSERT_TRUE(pSave and pSave->isVisible());
    const QRect before{pSave->mapTo(&strip(), QPoint{0, 0}), pSave->size()};
    strip().rebuild();
    // with no event handled in between
    pSave = strip().get_button("ct_save");
    ASSERT_TRUE(pSave);
    EXPECT_TRUE(pSave->isVisible());
    EXPECT_EQ(before, (QRect{pSave->mapTo(&strip(), QPoint{0, 0}), pSave->size()}));
}

TEST_F(ToolStripTest, ItsDefaultButtonsHaveALineIconAndAName)
{
    CtMenu& ctMenu = _pWin->get_ct_menu();
    for (const CtToolStrip::Tab& tab : CtToolStrip::get_tabs()) {
        const CtStripPage* const pPage = strip().get_page(tab.id);
        ASSERT_TRUE(pPage) << tab.id;
        size_t numGroups{1};
        for (const std::string& id : str::split(std::string{CtToolStrip::get_default_ui_list(tab.id)}, ",")) {
            if ("separator" == id) ++numGroups;
            if ("separator" == id or CtConst::TOOL_STRIP_STYLE == id) continue;
            const CtMenuAction* const pAction = ctMenu.find_action(id);
            ASSERT_TRUE(pAction) << id;
            EXPECT_TRUE(CtIcons::has_line_icon(id, pAction->image)) << id;
            const CtStripButton* const pButton = strip().get_button(id);
            ASSERT_TRUE(pButton) << id;
            EXPECT_FALSE(pButton->text().isEmpty()) << id;
            EXPECT_LE(pButton->text().size(), 14) << id;
            EXPECT_FALSE(pButton->icon().isNull()) << id;
            // the one with a menu has the name of the menu
            if (CtConst::TOOL_STRIP_SORT != id) { EXPECT_EQ(pAction->pAction->toolTip(), pButton->toolTip()) << id; }
            EXPECT_EQ(Qt::NoFocus, pButton->focusPolicy()) << id;
        }
        EXPECT_EQ(numGroups, pPage->get_groups().size()) << tab.id;
    }
}

// The File button and the menu bar have the same commands
TEST_F(ToolStripTest, FileMenu)
{
    std::set<std::string> ofFile, ofMenuBar;
    commands_of(file_menu(), ofFile);
    for (const QAction* pMenu : _pWin->menuBar()->actions()) commands_of(pMenu->menu(), ofMenuBar);
    EXPECT_GT(ofFile.size(), 130u);
    EXPECT_EQ(ofFile, ofMenuBar);
    EXPECT_EQ("ct_new_inst", file_menu()->actions().front()->objectName());

    // both have the recent documents
    _pConfig->rememberRecentDocs = true;
    const fs::path recent{"/tmp/a recent one.ctbx"};
    _pConfig->recentDocsFilepaths.move_or_push_front(recent);
    for (QWidget* pParent : std::vector<QWidget*>{file_menu(), _pWin->menuBar()}) {
        QMenu* const pRecent = pParent->findChild<QMenu*>("RecentDocsSubMenu");
        ASSERT_TRUE(pRecent);
        Q_EMIT pRecent->aboutToShow();
        ASSERT_FALSE(pRecent->actions().isEmpty());
        EXPECT_TRUE(pRecent->actions().front()->text().contains("a recent one"));
    }
    _pConfig->recentDocsFilepaths.remove(recent);
    // a change of a menu is in both
    _pConfig->menubarFileUiList = "ct_save,quit_app";
    _pWin->menu_rebuild_menubar();
    EXPECT_EQ("ct_save", file_menu()->actions().front()->objectName());
}

// Each command can be reached with the menu bar hidden: in the strip, in its menu or in a right-click menu
TEST_F(ToolStripTest, EveryCommandCanBeReached)
{
    std::set<std::string> reached;
    commands_of(file_menu(), reached);
    for (int i = 0; i < CtMenu::PopupMenuNum; ++i) {
        QMenu menu;
        _pWin->get_ct_menu().fill_popup_menu(&menu, static_cast<CtMenu::POPUP_MENU_TYPE>(i));
        commands_of(&menu, reached);
    }
    for (const CtMenuAction& action : _pWin->get_ct_menu().get_actions()) {
        // these are the field and the buttons above the tree
        if ("select_node" == action.id or str::startswith(action.id, "nodes_all_")) continue;
        // a node is dragged, and these have a shortcut
        if ("tree_node_left" == action.id or "tree_node_right" == action.id or "tree_node_new_father" == action.id) {
            EXPECT_FALSE(action.pAction->shortcut().isEmpty()) << action.id;
            continue;
        }
        // these are the Align buttons of the Table tab
        if (str::startswith(action.id, "table_cell_align_")) continue;
        if (action.pAction and not strip().get_button(action.id)) { EXPECT_TRUE(reached.count(action.id)) << action.id; }
    }
}

TEST_F(ToolStripTest, NoButtonIsCut)
{
    int numSeen{0};
    std::map<int, std::multiset<CtStripGroup::State>> seen;
    for (const bool longNames : {false, true}) {
        if (longNames) {
            // some languages need 1.6 times the room
            for (const CtToolStrip::Tab& tab : CtToolStrip::get_tabs()) {
                CtStripPage* const pPage = strip().get_page(tab.id);
                for (CtStripButton* pButton : pPage->findChildren<CtStripButton*>()) {
                    pButton->setText(pButton->text() + QString(static_cast<int>(std::ceil(0.6 * static_cast<double>(pButton->text().size()))), 'n'));
                }
                pPage->measure_again();
            }
        }
        for (const int width : {1600, 1280, 1100, 963, 800, 640, 520, 420}) {
            _pWin->resize(width, 630);
            QApplication::processEvents();
            ASSERT_EQ(width, _pWin->width());
            for (const CtToolStrip::Tab& tab : CtToolStrip::get_tabs()) {
                strip().set_current_tab(tab.id);
                QApplication::processEvents();
                const CtStripPage& page = *strip().get_page(tab.id);
                EXPECT_EQ("", cut_buttons(strip(), page, numSeen)) << width << " " << tab.id << longNames;
                for (const CtStripGroup* pGroup : page.get_groups()) if (not longNames) seen[width].insert(pGroup->get_state());
            }
        }
    }
    EXPECT_GT(numSeen, 300);
    EXPECT_TRUE(seen[640].count(CtStripGroup::State::Labels));
    EXPECT_TRUE(seen[420].count(CtStripGroup::State::Closed));
    EXPECT_LE(seen[963].count(CtStripGroup::State::Closed), 1u); // the clipboard, in Home
}

TEST_F(ToolStripTest, AClosedGroupOpensInAWindow)
{
    _pWin->resize(420, 630);
    QApplication::processEvents();
    CtStripGroup* pGroup = strip().get_page("home")->get_groups().at(3); // the lists
    ASSERT_EQ(CtStripGroup::State::Closed, pGroup->get_state());
    CtStripButton* const pBullets = strip().get_button("handle_bull_list");
    EXPECT_FALSE(pBullets->isVisible());
    const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
    pBuffer->set_text("one");
    pBuffer->place_cursor(pBuffer->begin());
    for (int i = 0; i < 2; ++i) {
        QTest::mouseClick(pGroup->get_closed_button(), Qt::LeftButton);
        ASSERT_TRUE(pGroup->get_popup());
        EXPECT_TRUE(pBullets->isVisible());
        EXPECT_TRUE(pBullets->is_label_visible());
        if (0 == i) pGroup->get_popup()->close();
        else QTest::mouseClick(pBullets, Qt::LeftButton);
        QApplication::processEvents();
        EXPECT_FALSE(pGroup->get_popup());
        EXPECT_FALSE(pBullets->isVisible());
    }
    EXPECT_EQ("• one", pBuffer->get_text());
    _pWin->resize(1500, 630);
    QApplication::processEvents();
    EXPECT_TRUE(pBullets->isVisible());
}

TEST_F(ToolStripTest, TabsHideAndShowTheButtons)
{
    QTabBar* const pTabs = strip().get_tab_bar();
    const auto f_at = [pTabs](const int i) { return pTabs->tabRect(i).center(); };
    const int height = strip().height();
    EXPECT_LE(height, 110);
    QTest::mouseClick(pTabs, Qt::LeftButton, {}, f_at(1));
    EXPECT_EQ("insert", strip().get_current_tab());
    EXPECT_TRUE(strip().get_button("handle_image")->isVisible());
    QTest::mouseDClick(pTabs, Qt::LeftButton, {}, f_at(1));
    QApplication::processEvents();
    EXPECT_FALSE(strip().is_page_visible());
    EXPECT_LE(strip().height(), 40);
    QTest::mouseClick(pTabs, Qt::LeftButton, {}, f_at(2));
    QApplication::processEvents();
    EXPECT_EQ("nodes", strip().get_current_tab());
    EXPECT_TRUE(strip().is_page_visible());
    EXPECT_EQ(height, strip().height());
    // the same tab and the buttons on after a change of the settings
    _pWin->menu_rebuild_tool_strip();
    EXPECT_EQ("nodes", strip().get_current_tab());
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
}

TEST_F(ToolStripTest, MenuBarAndStripAreNeverBothHidden)
{
    CtActions* const pActions = _pWin->get_ct_actions();
    EXPECT_FALSE(_pWin->menuBar()->isVisible());
    EXPECT_TRUE(strip().isVisible());
    pActions->toggle_show_hide_tool_strip();
    EXPECT_TRUE(_pWin->menuBar()->isVisible());
    EXPECT_FALSE(strip().isVisible());
    pActions->toggle_show_hide_menubar();
    EXPECT_FALSE(_pWin->menuBar()->isVisible());
    EXPECT_TRUE(strip().isVisible());
    pActions->toggle_show_hide_menubar();
    EXPECT_TRUE(_pWin->menuBar()->isVisible());
    EXPECT_TRUE(strip().isVisible());
    EXPECT_TRUE(strip().get_button("toggle_show_menubar")->is_on());
    strip().set_current_tab("view");
    QTest::mouseClick(strip().get_button("toggle_show_menubar"), Qt::LeftButton);
    EXPECT_FALSE(_pWin->menuBar()->isVisible());
    EXPECT_FALSE(strip().get_button("toggle_show_menubar")->is_on());
}

TEST_F(ToolStripTest, FindInAllNodes)
{
    CtTreeStore& store = _pWin->get_tree_store();
    const CtTextBufferPtr pBuffer = store.get_iter_first().get_node_text_buffer();
    pBuffer->set_text("a word zzqq and zzqq");
    QLineEdit* const pFind = strip().get_find_field();
    ASSERT_TRUE(pFind->isVisible());
    QTest::mouseClick(pFind, Qt::LeftButton);
    ASSERT_TRUE(pFind->hasFocus());
    QTest::keyClicks(pFind, "zzqq");
    _pWin->get_ct_actions()->find_options().all_firstsel_firstall = 2;
    QTest::keyClick(pFind, Qt::Key_Return);
    QApplication::processEvents();
    EXPECT_EQ(2u, _pWin->get_ct_actions()->find_state().matches.size());
    EXPECT_EQ(2, _pWin->get_ct_actions()->find_options().all_firstsel_firstall);
    EXPECT_EQ("zzqq", _pConfig->latestSearches.front().raw());
    // Escape goes back to the page
    QWidget* pMatches{nullptr}; // their list is a window of its own
    ASSERT_TRUE(QTest::qWaitFor([&]() {
        for (QWidget* pWidget : QApplication::topLevelWidgets()) if (pWidget != _pWin and qobject_cast<QDialog*>(pWidget) and pWidget->isVisible()) pMatches = pWidget;
        return nullptr != pMatches;
    }));
    pMatches->close();
    _pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    pFind->setFocus();
    QTest::keyClick(pFind, Qt::Key_Escape);
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    // a narrow window has the button of the search
    _pWin->resize(420, 630);
    EXPECT_TRUE(QTest::qWaitFor([&]() { return not pFind->isVisible(); }, 1000));
    EXPECT_TRUE(strip().findChild<CtStripButton*>("strip_find_button")->isVisible());
}

// The button at the end of the field opens the window, with the text of the field
TEST_F(ToolStripTest, OptionsOfTheFindField)
{
    CtActions* const pActions = _pWin->get_ct_actions();
    CtTreeStore& store = _pWin->get_tree_store();
    store.get_iter_first().get_node_text_buffer()->set_text("a word zzqq and ZZQQ");
    _pWin->curr_buffer()->select_range(_pWin->curr_buffer()->get_iter_at_offset(2), _pWin->curr_buffer()->get_iter_at_offset(6));
    QLineEdit* const pFind = strip().get_find_field();
    QAction* const pOptions = pFind->findChild<QAction*>("strip_find_options");
    ASSERT_TRUE(pOptions);
    EXPECT_TRUE(pOptions->toolTip().contains("Ctrl+Shift+F")) << pOptions->toolTip().toStdString();
    QToolButton* pButton{nullptr};
    for (QToolButton* pChild : pFind->findChildren<QToolButton*>()) if (pChild->defaultAction() == pOptions) pButton = pChild;
    ASSERT_TRUE(pButton);
    const auto f_searched_for = [&]() {
        QTest::mouseClick(pButton, Qt::LeftButton);
        QDialog* const pDialog = pActions->find_state().pSearchDialog;
        const std::string ret = pDialog and pDialog->isVisible() ? pDialog->findChild<QComboBox*>("search_for")->currentText().toStdString() : "no window";
        if (pDialog) pDialog->close();
        QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return ret;
    };
    EXPECT_EQ("word", f_searched_for()); // what is selected in the page
    pFind->setText("zzqq");
    EXPECT_EQ("zzqq", f_searched_for());
    // The limits of a search with the window are not for the field
    CtSearchOptions& options = pActions->find_options();
    options.match_case = options.only_sel_n_subnodes = options.reg_exp = options.ts_cre_after.on = true;
    options.ts_cre_after.time = std::numeric_limits<int32_t>::max();
    options.accent_insensitive = true;
    ASSERT_NE(5, store.get_iter_first().get_node_id());
    _pWin->get_tree_view().set_cursor_safe(store.get_node_from_node_id(5));
    pFind->setFocus();
    QTest::keyClick(pFind, Qt::Key_Return);
    EXPECT_EQ(2u, pActions->find_state().matches.size());
    EXPECT_TRUE(options.accent_insensitive);
    EXPECT_FALSE(options.only_sel_n_subnodes);
}

// Beside the File button in every tab, while the names of the tabs have their room
TEST_F(ToolStripTest, BackAndForward)
{
    CtStripButton* const pBack = strip().get_button("go_node_prev");
    CtStripButton* const pForward = strip().get_button("go_node_next");
    ASSERT_TRUE(pBack and pForward);
    for (const CtToolStrip::Tab& tab : CtToolStrip::get_tabs()) {
        strip().set_current_tab(tab.id);
        QApplication::processEvents();
        EXPECT_TRUE(pBack->isVisible() and pForward->isVisible()) << tab.id;
        EXPECT_FALSE(strip().get_page(tab.id)->isAncestorOf(pBack)) << tab.id;
    }
    EXPECT_LT(strip().get_file_button()->x(), pBack->x());
    EXPECT_LT(pBack->x(), pForward->x());
    EXPECT_LT(pForward->x(), strip().get_button("ct_save")->x());
    const int64_t first = _pWin->curr_tree_iter().get_node_id();
    CtTreeIter next = _pWin->curr_tree_iter();
    ++next;
    _pWin->get_tree_view().set_cursor_safe(next);
    QApplication::processEvents();
    const int64_t second = _pWin->curr_tree_iter().get_node_id();
    ASSERT_NE(first, second);
    QTest::mouseClick(pBack, Qt::LeftButton);
    EXPECT_EQ(first, _pWin->curr_tree_iter().get_node_id());
    QTest::mouseClick(pForward, Qt::LeftButton);
    EXPECT_EQ(second, _pWin->curr_tree_iter().get_node_id());
    _pWin->resize(420, 630);
    EXPECT_TRUE(QTest::qWaitFor([&]() { return not pBack->isVisible() and not pForward->isVisible(); }, 1000));
    _pWin->resize(1400, 630);
    EXPECT_TRUE(QTest::qWaitFor([&]() { return pBack->isVisible() and pForward->isVisible(); }, 1000));
}

TEST_F(ToolStripTest, FileButtonWithTheKeyboard)
{
    bool wasOpen{false};
    // the menu waits for the user
    QObject::connect(file_menu(), &QMenu::aboutToShow, file_menu(), [this, &wasOpen]() {
        wasOpen = true;
        QTimer::singleShot(0, file_menu(), &QMenu::close);
    });
    QTest::keyClick(&_pWin->get_text_view(), Qt::Key_F, Qt::AltModifier);
    EXPECT_TRUE(wasOpen);
}

// ---- The format at the cursor

class StripFormatTest : public ToolStripTest
{
protected:
    void SetUp() override {
        ToolStripTest::SetUp();
        _pBuffer = _pWin->curr_buffer();
        _pBuffer->set_text("one two three\nfour five\n\nsix");
    }
    // With the clicks of the user
    void click(const char* id) {
        QTest::mouseClick(strip().get_button(id), Qt::LeftButton);
        QApplication::processEvents();
    }
    void cursor(const int offset, const int end = -1) {
        if (end < 0) _pBuffer->place_cursor(_pBuffer->get_iter_at_offset(offset));
        else _pBuffer->select_range(_pBuffer->get_iter_at_offset(offset), _pBuffer->get_iter_at_offset(end));
    }
    // After the time that the strip waits
    bool becomes_on(const char* id, const bool on) {
        return QTest::qWaitFor([&]() { return on == strip().get_button(id)->is_on(); }, 1000);
    }
    QString style() { return strip().findChild<QComboBox*>("strip_style")->currentText(); }
    CtTextBufferPtr _pBuffer;
};

TEST_F(StripFormatTest, AButtonIsPressedWhenItWouldRemoveTheFormat)
{
    CtTableRich* pTable = insert_rich_table(_pWin, {{{}, {}}, {{}, {}}}, 100, 14);
    ASSERT_TRUE(pTable);
    CtTextView* const pCell = pTable->get_cell_view(1, 0);
    pCell->setFocus();
    pCell->get_buffer()->insert_at_cursor("one two three\nfour five");
    QApplication::processEvents();
    for (CtTextView* pView : {&_pWin->get_text_view(), pCell}) {
        pView->setFocus();
        QApplication::processEvents();
        _pBuffer = pView->get_buffer();
        ASSERT_EQ(pView, &_pWin->active_text_view());
        for (const char* id : {"fmt_bold", "fmt_italic", "fmt_underline", "fmt_strikethrough", "fmt_monospace", "fmt_superscript", "fmt_subscript"}) {
            SCOPED_TRACE(id);
            cursor(4, 7);
            for (const bool on : {true, false, true}) {
                click(id);
                EXPECT_EQ(on, strip().get_button(id)->is_on());
                EXPECT_TRUE(pView->hasFocus());
            }
            // in the word without a selection, in another one, and with text that does not have it
            cursor(5);
            EXPECT_TRUE(becomes_on(id, true));
            cursor(1);
            EXPECT_TRUE(becomes_on(id, false));
            cursor(4, 7);
            EXPECT_TRUE(becomes_on(id, true));
            cursor(4, 9);
            EXPECT_TRUE(becomes_on(id, false));
            click(id);
            EXPECT_TRUE(strip().get_button(id)->is_on());
            click(id);
            EXPECT_FALSE(strip().get_button(id)->is_on());
        }
    }
}

TEST_F(StripFormatTest, ZoomButtons)
{
    strip().set_current_tab("view");
    QApplication::processEvents();
    const double before = _pWin->get_rt_zoom_scale_factor();
    click("zoom_in");
    click("zoom_in");
    const double larger = _pWin->get_rt_zoom_scale_factor();
    EXPECT_GT(larger, before);
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    click("zoom_out");
    click("zoom_out");
    EXPECT_DOUBLE_EQ(before, _pWin->get_rt_zoom_scale_factor());
    // held down it goes on
    CtStripButton* const pButton = strip().get_button("zoom_in");
    QTest::mousePress(pButton, Qt::LeftButton);
    EXPECT_TRUE(QTest::qWaitFor([&]() { return _pWin->get_rt_zoom_scale_factor() > larger; }, 3000));
    QTest::mouseRelease(pButton, Qt::LeftButton);
    click("zoom_reset");
    EXPECT_DOUBLE_EQ(1.0, _pWin->get_rt_zoom_scale_factor());
}

// The buttons around the zoom in the status bar, and the number between them
TEST_F(StripFormatTest, ZoomInTheStatusBar)
{
    const auto f_button = [this](const char* name) { return _pWin->get_status_bar().findChild<QToolButton*>(name); };
    QToolButton* const pLevel = f_button("status_zoom_reset");
    const auto f_shown = [this]() { return QString{"%1%"}.arg(qRound(100. * _pWin->get_rt_zoom_scale_factor())); };
    EXPECT_EQ("100%", pLevel->text());
    const QRect place = f_button("status_zoom_in")->geometry();
    const double before = _pWin->get_rt_zoom_scale_factor();
    QTest::mouseClick(f_button("status_zoom_in"), Qt::LeftButton);
    QTest::mouseClick(f_button("status_zoom_in"), Qt::LeftButton);
    EXPECT_GT(_pWin->get_rt_zoom_scale_factor(), before);
    EXPECT_EQ(f_shown(), pLevel->text());
    QApplication::processEvents();
    EXPECT_EQ(place, f_button("status_zoom_in")->geometry());
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    QTest::mouseClick(pLevel, Qt::LeftButton);
    EXPECT_DOUBLE_EQ(1.0, _pWin->get_rt_zoom_scale_factor());
    QTest::mouseClick(f_button("status_zoom_out"), Qt::LeftButton);
    EXPECT_LT(_pWin->get_rt_zoom_scale_factor(), 1.0);
    EXPECT_EQ(f_shown(), pLevel->text());
    QTest::mouseClick(pLevel, Qt::LeftButton);
    EXPECT_EQ("100%", pLevel->text());
}

TEST_F(StripFormatTest, ButtonsAboveTheTree)
{
    CtTreeView& tree = _pWin->get_tree_view();
    const auto f_button = [this](const char* name) { return _pWin->findChild<QToolButton*>(name); };
    QToolButton* const pExpand = f_button("tree_nodes_all_expand");
    QToolButton* const pCollapse = f_button("tree_nodes_all_collapse");
    ASSERT_TRUE(pExpand and pCollapse);
    EXPECT_FALSE(pExpand->icon().isNull());
    EXPECT_LE(pExpand->mapToGlobal(QPoint{0, pExpand->height()}).y(), tree.mapToGlobal(QPoint{0, 0}).y());
    CtTreeIter parent;
    (void)_pWin->get_tree_store().foreach([&parent](CtTreeIter& treeIter) {
        if (treeIter.first_child()) parent = treeIter;
        return static_cast<bool>(parent);
    });
    ASSERT_TRUE(parent);
    QTest::mouseClick(pCollapse, Qt::LeftButton);
    EXPECT_FALSE(tree.row_expanded(parent));
    QTest::mouseClick(pExpand, Qt::LeftButton);
    EXPECT_TRUE(tree.row_expanded(parent));
    QTest::mouseClick(pCollapse, Qt::LeftButton);
    EXPECT_FALSE(tree.row_expanded(parent));
}

class TreeFindTest : public ToolStripTest
{
protected:
    void SetUp() override {
        ToolStripTest::SetUp();
        CtTreeStore& store = _pWin->get_tree_store();
        const auto f_add = [&](const char* name, const CtTreeIter& parent) {
            CtNodeData data;
            data.name = name;
            data.nodeId = store.node_id_get();
            data.pTextBuffer = _pWin->get_new_text_buffer();
            const int64_t nodeId = store.append_node(data, parent).get_node_id();
            _pWin->get_ct_storage()->pending_new_db_node(nodeId);
            return nodeId;
        };
        _fruits = f_add("Quinces and more", CtTreeIter{});
        _apple = f_add("Zürich apple", node(_fruits));
        _pear = f_add("zurich PEAR", node(_fruits));
        _deep = f_add("Zurich", node(_pear));
        _other = f_add("Quokka", CtTreeIter{});
        _pTree = &_pWin->get_tree_view();
        _pTree->collapseAll();
        _pField = _pWin->get_tree_panel().get_find_field();
        _first = _pWin->curr_tree_iter().get_node_id();
    }
    CtTreeIter node(const int64_t nodeId) const { return _pWin->get_tree_store().get_node_from_node_id(nodeId); }
    bool shown(const int64_t nodeId) const {
        return _pTree->visualRect(_pWin->get_tree_store().to_index(node(nodeId))).isValid();
    }
    int64_t marked() const { return _pTree->get_marked_match() ? _pTree->get_marked_match().get_node_id() : 0; }
    int64_t current() const { return _pWin->curr_tree_iter().get_node_id(); }
    void press(const Qt::Key key, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QTest::keyClick(_pWin->focusWidget(), key, modifiers);
        QApplication::processEvents();
    }
    void type(const char* text) {
        QTest::keyClicks(_pWin->focusWidget(), text);
        QApplication::processEvents();
    }
    int64_t _fruits{0}, _apple{0}, _pear{0}, _deep{0}, _other{0}, _first{0};
    CtTreeView* _pTree{nullptr};
    QLineEdit*  _pField{nullptr};
};

TEST_F(TreeFindTest, ShowsAllTheMatchesAndTheNodesAboveThem)
{
    press(Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
    ASSERT_TRUE(_pField->hasFocus());
    type("zurich");
    EXPECT_TRUE(shown(_fruits) and shown(_apple) and shown(_pear) and shown(_deep));
    EXPECT_FALSE(shown(_other));
    EXPECT_FALSE(shown(_first));
    EXPECT_EQ(3u, _pTree->num_matches());
    EXPECT_EQ(_deep, marked()); // the one with just this name
    EXPECT_EQ(_first, current()); // no page is opened while typing
    press(Qt::Key_Up);
    EXPECT_EQ(_pear, marked());
    press(Qt::Key_Up);
    press(Qt::Key_Up);
    EXPECT_EQ(_apple, marked());
    EXPECT_EQ(_first, current());
    type(" ea");
    EXPECT_EQ(1u, _pTree->num_matches());
    EXPECT_FALSE(shown(_apple) or shown(_deep));
    // the page of the match, and the tree still has only the matches
    press(Qt::Key_Return);
    EXPECT_EQ(_pear, current());
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    EXPECT_FALSE(shown(_other));
    press(Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
    EXPECT_EQ("zurich ea", _pField->selectedText());
    press(Qt::Key_Escape);
    EXPECT_TRUE(_pField->text().isEmpty());
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    EXPECT_TRUE(shown(_other) and shown(_first) and shown(_pear)); // the open node can be seen
    EXPECT_FALSE(shown(_deep));
}

TEST_F(TreeFindTest, TheTreeIsAsItWasAfterwards)
{
    _pTree->set_row_expanded(node(_fruits), true);
    CtTreeStore& store = _pWin->get_tree_store();
    const std::string before = store.treeview_get_tree_expanded_collapsed_string(*_pTree);
    for (const bool withEscape : {true, false}) {
        press(Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
        type("zurich");
        EXPECT_TRUE(shown(_deep));
        EXPECT_EQ(before, store.treeview_get_tree_expanded_collapsed_string(*_pTree)); // it is what is saved
        type(" nothing");
        EXPECT_EQ(0u, _pTree->num_matches());
        EXPECT_FALSE(shown(_fruits) or shown(_first));
        press(Qt::Key_Down);
        press(Qt::Key_Return);
        EXPECT_EQ(_first, current());
        if (withEscape) press(Qt::Key_Escape);
        else _pWin->findChild<QAction*>("tree_find_clear")->trigger();
        EXPECT_FALSE(_pTree->is_filtered());
        EXPECT_FALSE(_pTree->row_expanded(node(_pear)));
        EXPECT_EQ(before, store.treeview_get_tree_expanded_collapsed_string(*_pTree));
        EXPECT_TRUE(shown(_first) and shown(_other) and shown(_apple));
    }
}

TEST_F(TreeFindTest, StartsFromTheTreeAndShowsItWhenItIsHidden)
{
    _pTree->setFocus();
    press(Qt::Key_Q);
    EXPECT_TRUE(_pField->hasFocus());
    type("uok");
    EXPECT_EQ("quok", _pField->text());
    EXPECT_EQ(_other, marked());
    _pTree->setFocus();
    press(Qt::Key_Escape);
    EXPECT_FALSE(_pTree->is_filtered());
    _pWin->get_text_view().setFocus();
    press(Qt::Key_BracketLeft, Qt::ControlModifier);
    ASSERT_FALSE(_pTree->isVisible());
    press(Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
    EXPECT_TRUE(_pTree->isVisible() and _pField->isVisible() and _pField->hasFocus());
}

TEST_F(TreeFindTest, ANodeThatIsNotShownBringsTheWholeTreeBack)
{
    _pField->setText("quokka");
    ASSERT_FALSE(shown(_apple));
    _pTree->set_cursor_safe(node(_apple)); // such as from a link
    EXPECT_EQ(_apple, current());
    EXPECT_TRUE(_pField->text().isEmpty());
    EXPECT_TRUE(shown(_apple) and shown(_other) and shown(_first));
    // a deleted match is left out
    _pField->setText("zurich");
    _pField->setFocus();
    ASSERT_EQ(_deep, marked());
    _pWin->get_tree_store().remove_node(node(_deep));
    press(Qt::Key_Down);
    EXPECT_EQ(2u, _pTree->num_matches());
    press(Qt::Key_Escape);
    EXPECT_TRUE(shown(_other));
}

TEST_F(TreeFindTest, SortHasAMenu)
{
    strip().set_current_tab("nodes");
    CtStripButton* const pSort = strip().get_button("tree_sibl_sort_asc");
    ASSERT_TRUE(pSort and pSort->menu());
    EXPECT_EQ(QToolButton::InstantPopup, pSort->popupMode());
    const auto f_choose = [this, pSort](const char* id) {
        Q_EMIT pSort->menu()->aboutToShow();
        auto pEntry = pSort->menu()->findChild<QAction*>(id);
        ASSERT_TRUE(pEntry and pEntry->isEnabled()) << id;
        pEntry->trigger();
        QApplication::processEvents();
    };
    std::map<std::string, CtTreeIter> byName;
    (void)_pWin->get_tree_store().foreach([&byName](CtTreeIter& treeIter) {
        byName[treeIter.get_node_name().raw()] = treeIter;
        return false;
    });
    const auto f_before = [&byName](const char* first, const char* second) { return byName.at(first).get_position() < byName.at(second).get_position(); };
    ASSERT_TRUE(f_before("c", "sh") and f_before("d", "e") and byName.at("c").parent() == byName.at("b"));
    // also when the page of the node is read only
    _pTree->set_cursor_safe(byName.at("c"));
    _pWin->curr_tree_iter().set_node_read_only(true);
    f_choose("tree_sibl_sort_desc");
    EXPECT_TRUE(f_before("sh", "py") and f_before("py", "c"));
    EXPECT_TRUE(f_before("d", "e")); // the other ones have not changed
    f_choose("tree_sibl_sort_asc");
    EXPECT_TRUE(f_before("c", "py") and f_before("py", "sh"));
    f_choose("tree_all_sort_desc");
    EXPECT_TRUE(f_before("sh", "c") and f_before("e", "d"));
    f_choose("tree_all_sort_asc");
    EXPECT_TRUE(f_before("c", "sh") and f_before("d", "e"));
    Q_EMIT pSort->menu()->aboutToShow();
    EXPECT_EQ(5, pSort->menu()->actions().size()); // four and a line
}

// The lock of a read only node
TEST_F(TreeFindTest, TheLockHasTheColourOfTheName)
{
    CtTreeIter locked = node(_other);
    locked.set_node_read_only(true);
    _pWin->get_tree_store().update_node_aux_icon(locked);
    const auto f_has = [this](const char* colour) {
        QApplication::processEvents();
        const QRect row = _pTree->visualRect(_pWin->get_tree_store().to_index(node(_other)));
        const int size = _pTree->iconSize().width();
        // only the second icon, without the name
        const QImage image = _pTree->viewport()->grab(QRect{row.x() + size + 2, row.y(), size + 2, row.height()}).toImage();
        const QColor wanted{colour};
        int num{0};
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor got = image.pixelColor(x, y);
                if (std::abs(got.red() - wanted.red()) + std::abs(got.green() - wanted.green()) + std::abs(got.blue() - wanted.blue()) < 40) ++num;
            }
        }
        return num > 5;
    };
    const auto f_colours = [this](const char* text, const char* background, const char* selectedText, const char* selectedBackground) {
        _pConfig->ttDefFg = text;
        _pConfig->ttDefBg = background;
        _pConfig->ttSelFg = selectedText;
        _pConfig->ttSelBg = selectedBackground;
        _pTree->apply_config();
    };
    for (const char* iconSet : {"light", "dark"}) {
        CtIcons::set_icon_set(iconSet);
        f_colours("#2020c0", "#ffffff", "#c02020", "#ffffff");
        EXPECT_TRUE(f_has("#2020c0")) << iconSet;
        f_colours("#e0e040", "#222222", "#40e0e0", "#333333");
        EXPECT_TRUE(f_has("#e0e040")) << iconSet;
    }
    _pTree->set_cursor_safe(node(_other));
    EXPECT_TRUE(f_has("#40e0e0"));
    EXPECT_FALSE(f_has("#e0e040"));
    // the first icons have an orange one
    CtIcons::set_icon_set("cherrytree");
    EXPECT_FALSE(f_has("#40e0e0"));
    CtIcons::set_icon_set("light");
}

TEST_F(TreeFindTest, IsFastInALargeTree)
{
    CtTreeStore& store = _pWin->get_tree_store();
    CtTreeIter parent;
    int64_t nodeId = store.node_id_get();
    for (int i = 0; i < 5000; ++i) {
        CtNodeData data;
        data.name = "Large number " + std::to_string(i);
        data.nodeId = nodeId++;
        const CtTreeIter added = store.append_node(data, 0 == i % 50 ? CtTreeIter{} : parent);
        if (0 == i % 50) parent = added;
    }
    QApplication::processEvents();
    _pField->setFocus();
    QElapsedTimer timer;
    int64_t slowest{0};
    const auto f_time = [&](const auto& f_do) {
        timer.start();
        f_do();
        QApplication::processEvents();
        slowest = std::max<int64_t>(slowest, timer.elapsed());
    };
    for (const char* key : {"n", "u", "m", " ", "4", "9"}) f_time([&]() { QTest::keyClicks(_pField, key); });
    f_time([&]() { press(Qt::Key_Escape); });
    RecordProperty("slowest_ms", static_cast<int>(slowest));
    std::cout << "slowest: " << slowest << " ms" << std::endl;
    EXPECT_LT(slowest, 1000);
}

TEST_F(StripFormatTest, KeysOfTheTreeAndTheTimeline)
{
    const auto f_press = [this](const Qt::Key key) {
        QTest::keyClick(_pWin->focusWidget(), key, Qt::ControlModifier);
        QApplication::processEvents();
    };
    const QToolButton* const pExpand = _pWin->findChild<QToolButton*>("tree_nodes_all_expand");
    ASSERT_TRUE(_pWin->get_tree_view().isVisible());
    const bool timelineBefore = _pWin->get_timeline_panel()->isVisible();
    const CtString text = _pWin->curr_buffer()->get_text();
    f_press(Qt::Key_BracketLeft);
    EXPECT_FALSE(_pWin->get_tree_view().isVisible());
    EXPECT_FALSE(pExpand->isVisible());
    f_press(Qt::Key_BracketRight);
    EXPECT_EQ(not timelineBefore, _pWin->get_timeline_panel()->isVisible());
    f_press(Qt::Key_BracketLeft);
    EXPECT_TRUE(_pWin->get_tree_view().isVisible());
    EXPECT_TRUE(pExpand->isVisible());
    f_press(Qt::Key_BracketRight);
    EXPECT_EQ(timelineBefore, _pWin->get_timeline_panel()->isVisible());
    EXPECT_EQ(text, _pWin->curr_buffer()->get_text());
}

TEST_F(StripFormatTest, AlignmentNeedsLinesThatWrap)
{
    const auto f_wrap = [this](const bool wrap) {
        CtCommandBridge& bridge = *_pWin->get_command_bridge();
        const CtTreeIter treeIter = _pWin->curr_tree_iter();
        const CtNodeProps oldProps = nodePropsFromIter(treeIter);
        CtNodeProps newProps = oldProps;
        newProps.lineWrap = wrap;
        bridge.pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), treeIter.get_node_id(), oldProps, newProps));
    };
    const std::vector<const char*> ids{"fmt_justify_left", "fmt_justify_center", "fmt_justify_right", "fmt_justify_fill"};
    const auto f_expect = [&](const bool canAlign) {
        EXPECT_TRUE(QTest::qWaitFor([&]() { return canAlign == strip().get_button(ids[0])->isEnabled(); }, 1000));
        for (const char* id : ids) {
            CtStripButton* const pButton = strip().get_button(id);
            EXPECT_EQ(canAlign, pButton->isEnabled()) << id;
            if (not canAlign) { EXPECT_FALSE(pButton->is_on()) << id; }
            // the hover, that Qt also shows for a button that is disabled
            QHelpEvent event{QEvent::ToolTip, QPoint{5, 5}, pButton->mapToGlobal(QPoint{5, 5})};
            QApplication::sendEvent(pButton, &event);
            EXPECT_EQ(canAlign, not QToolTip::text().contains("Wrap Lines")) << id;
            EXPECT_TRUE(QToolTip::text().startsWith(_pWin->get_ct_menu().find_action(id)->pAction->toolTip())) << id;
        }
        QToolTip::hideText();
    };
    f_wrap(true);
    f_expect(true);
    f_wrap(false);
    f_expect(false);
    // a cell has a width of its own
    CtTableRich* pTable = insert_rich_table(_pWin, {{{}, {}}}, 100, 14);
    ASSERT_TRUE(pTable);
    pTable->get_cell_view(0, 0)->setFocus();
    f_expect(true);
    _pWin->get_text_view().setFocus();
    f_expect(false);
    f_wrap(true);
    f_expect(true);
}

TEST_F(StripFormatTest, StyleAndLines)
{
    auto pStyle = strip().findChild<QComboBox*>("strip_style");
    ASSERT_TRUE(pStyle);
    const auto f_choose = [&](const char* name) {
        pStyle->setCurrentText(name);
        Q_EMIT pStyle->activated(pStyle->currentIndex());
        QApplication::processEvents();
    };
    const auto f_scale = [this](const int offset) {
        for (const CtTextTagPtr& pTag : _pBuffer->get_iter_at_offset(offset).get_tags()) {
            const CtString name{pTag->property_name()};
            if (name.startsWith("scale_")) return name.mid(6).toStdString();
        }
        return std::string{};
    };
    _pWin->get_text_view().set_line_wrap(true); // without it there is no alignment
    cursor(1);
    strip().update_states();
    EXPECT_EQ("Normal", style());
    EXPECT_TRUE(strip().get_button("fmt_justify_left")->is_on());
    f_choose("Heading 2");
    EXPECT_EQ("h2", f_scale(9)); // all the line
    EXPECT_EQ("", f_scale(15));
    EXPECT_EQ("Heading 2", style());
    f_choose("Heading 2"); // again changes nothing
    EXPECT_EQ("h2", f_scale(9));
    // two lines of which one is a heading
    cursor(1, 18);
    EXPECT_TRUE(QTest::qWaitFor([this]() { return style().isEmpty(); }, 1000));
    cursor(16);
    EXPECT_TRUE(QTest::qWaitFor([this]() { return "Normal" == style(); }, 1000));
    cursor(2);
    f_choose("Normal");
    EXPECT_EQ("", f_scale(2));
    EXPECT_EQ("", f_scale(9));
    cursor(4, 7);
    f_choose("Small");
    EXPECT_EQ("small", f_scale(5));
    EXPECT_EQ("", f_scale(9));
    EXPECT_EQ("Small", style());
    f_choose("Small");
    EXPECT_EQ("small", f_scale(5));
    f_choose("Normal");
    EXPECT_EQ("", f_scale(5));

    cursor(16);
    click("fmt_justify_center");
    EXPECT_TRUE(strip().get_button("fmt_justify_center")->is_on());
    EXPECT_FALSE(strip().get_button("fmt_justify_left")->is_on());
    cursor(1);
    EXPECT_TRUE(becomes_on("fmt_justify_left", true));
    for (const char* id : {"handle_bull_list", "handle_num_list", "handle_todo_list"}) {
        click(id);
        EXPECT_TRUE(strip().get_button(id)->is_on()) << id;
        cursor(_pBuffer->end().get_offset());
        EXPECT_TRUE(becomes_on(id, false)) << id;
        cursor(4);
        EXPECT_TRUE(becomes_on(id, true)) << id;
        click(id);
        EXPECT_FALSE(strip().get_button(id)->is_on()) << id;
    }
    // each choice is one step
    _pWin->get_ct_actions()->requested_step_back();
}

// Undo, another page and a hidden page of buttons
TEST_F(StripFormatTest, FollowsWhatIsShown)
{
    cursor(0, 3);
    click("fmt_bold");
    EXPECT_TRUE(strip().get_button("fmt_bold")->is_on());
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_TRUE(becomes_on("fmt_bold", false));
    click("fmt_bold");
    CtTreeStore& store = _pWin->get_tree_store();
    const CtTreeIter first = store.get_ct_iter_first();
    CtTreeIter second = first;
    ++second;
    ASSERT_TRUE(second);
    second.get_node_text_buffer()->set_text("plain");
    _pWin->get_tree_view().set_cursor_safe(second);
    EXPECT_TRUE(becomes_on("fmt_bold", false));
    _pWin->get_tree_view().set_cursor_safe(first);
    _pBuffer = _pWin->curr_buffer();
    cursor(0, 3);
    EXPECT_TRUE(becomes_on("fmt_bold", true));
    strip().set_page_visible(false);
    cursor(5);
    QTest::qWait(150);
    strip().set_page_visible(true);
    EXPECT_TRUE(becomes_on("fmt_bold", false));
}

// A big page with many changes of format, as lines and as a single line
TEST_F(StripFormatTest, IsFast)
{
    for (const bool lines : {true, false}) {
        SCOPED_TRACE(lines);
        CtString text;
        for (int i = 0; i < 20000; ++i) text += lines and 4 == i % 5 ? "a word of a long page\n" : "a word of a long page ";
        _pBuffer->set_text(text);
        for (int i = 0; i < 3000; ++i) _pBuffer->apply_tag_by_name("weight_heavy", _pBuffer->get_iter_at_offset(i * 100), _pBuffer->get_iter_at_offset(i * 100 + 50));
        cursor(200000);
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 20; ++i) strip().update_states();
        const auto atCursor = timer.elapsed() / 20;
        _pBuffer->select_range(_pBuffer->begin(), _pBuffer->end());
        timer.restart();
        strip().update_states();
        const auto allSelected = timer.elapsed();
        ctlog::info("format state, lines {}: at the cursor {} ms, all selected {} ms", lines, atCursor, allSelected);
        EXPECT_LT(atCursor, lines ? 10 : 200);
        EXPECT_LT(allSelected, 500);
    }
}

// ---- The tab of a table

class StripObjectTest : public ToolStripTest
{
protected:
    bool has_tab(const char* tabId) {
        for (int i = 0; i < strip().get_tab_bar()->count(); ++i) if (tabId == strip().get_tab_bar()->tabData(i).toString()) return true;
        return false;
    }
    bool tab_becomes(const char* tabId, const bool visible) { return QTest::qWaitFor([=]() { return visible == has_tab(tabId); }, 1000); }
    template<class T> T* control(const char* id) { return strip().findChild<T*>(id); }
    QSpinBox* number(const char* id) { return control<QSpinBox>(id); }
    // As a person does: a click in the field, and then the digits
    void type(const char* id, const QString& text) {
        QSpinBox* const pField = number(id);
        ASSERT_TRUE(pField->isVisible());
        QTest::mouseClick(pField->findChild<QLineEdit*>(), Qt::LeftButton);
        QApplication::processEvents();
        ASSERT_TRUE(pField->hasFocus());
        pField->selectAll(); // it had the focus already
        QTest::keyClicks(pField, text);
        ASSERT_EQ(text, pField->cleanText());
    }
    void wait_for_save() { QTest::qWait(500); }
    void click(const char* id) {
        CtStripButton* const pButton = control<CtStripButton>(id);
        ASSERT_TRUE(pButton) << id;
        QTest::mouseClick(pButton, Qt::LeftButton);
        QApplication::processEvents();
    }
    bool is_on(const char* id) { return control<CtStripButton>(id)->is_on(); }
    size_t undos() { return _pWin->get_command_bridge()->getUndoStackDescriptions().size() - _numStepsBefore; }
    size_t _numStepsBefore{0};
    void press(const Qt::Key key, const Qt::KeyboardModifiers modifiers = Qt::ControlModifier) {
        QTest::keyClick(QApplication::focusWidget(), key, modifiers);
        QApplication::processEvents();
    }
};

class StripTableTest : public StripObjectTest
{
protected:
    using Scope = CtTableOps::PropsChange::Scope;
    static constexpr int OFFSET{13};

    void SetUp() override {
        StripObjectTest::SetUp();
        _pWin->curr_buffer()->set_text("one two three\nfour five");
        CtCellContent cell;
        cell.textSpans.push_back(CtTextSpan{CtString{"word"}});
        ASSERT_TRUE(insert_rich_table(_pWin, {{cell, cell, cell}, {cell, cell, cell}, {cell, cell, cell}}, 120, OFFSET));
        _pWin->get_command_bridge()->endTextEditSession();
        _pWin->get_command_bridge()->beginTextEditSession(_pWin->curr_tree_iter().get_node_id());
        _numStepsBefore = undos();
    }
    CtTableRich* table() { return dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_offset(OFFSET))); }
    CtWidgetDesc desc() { return table()->to_widget_desc(OFFSET); }
    CtTableStyle style() { return CtTableStyle::fromWidgetDesc(desc()); }
    // With the Table tab open
    void enter(const size_t row, const size_t col) {
        table()->set_current_row_column(row, col);
        table()->grab_focus();
        strip().update_states();
        strip().set_current_tab("table");
        QApplication::processEvents();
        ASSERT_EQ("table", strip().get_current_tab());
    }
    void set_scope(const Scope scope) {
        auto pScope = control<QComboBox>("strip_table_scope");
        pScope->setCurrentIndex(pScope->findData(static_cast<int>(scope)));
        Q_EMIT pScope->activated(pScope->currentIndex());
    }
    void choose(const char* buttonId, const char* entryId) {
        QMenu* const pMenu = control<CtStripButton>(buttonId)->menu();
        Q_EMIT pMenu->aboutToShow();
        auto pEntry = pMenu->findChild<QAction*>(entryId);
        ASSERT_TRUE(pEntry) << entryId;
        ASSERT_TRUE(pEntry->isEnabled()) << entryId;
        pEntry->trigger();
        QApplication::processEvents();
    }
};

TEST_F(StripTableTest, TheTabComesAndGoesWithoutOpening)
{
    CtTextView& page = _pWin->get_text_view();
    page.setFocus();
    QTest::qWait(150);
    EXPECT_FALSE(has_tab("table"));
    const int y = page.mapTo(_pWin, QPoint{0, 0}).y();
    int changes{0};
    QObject::connect(strip().get_tab_bar(), &QTabBar::currentChanged, [&changes]() { ++changes; });
    table()->set_current_row_column(0, 0);
    table()->grab_focus();
    EXPECT_TRUE(tab_becomes("table", true));
    EXPECT_EQ("home", strip().get_current_tab());
    EXPECT_EQ(y, page.mapTo(_pWin, QPoint{0, 0}).y());
    for (size_t i = 0; i < 8; ++i) {
        table()->set_current_row_column(i % 3, i % 2);
        table()->grab_focus();
        QTest::qWait(120);
        EXPECT_TRUE(tab_becomes("table", true));
    }
    EXPECT_EQ(0, changes);
    // in the tab: it stays from one cell to another, and Home opens after the table
    strip().set_current_tab("table");
    enter(2, 1);
    page.setFocus();
    EXPECT_TRUE(tab_becomes("table", false));
    EXPECT_EQ("home", strip().get_current_tab());
    // another tab stays open
    enter(0, 0);
    strip().set_current_tab("view");
    page.setFocus();
    EXPECT_TRUE(tab_becomes("table", false));
    EXPECT_EQ("view", strip().get_current_tab());
    // another page
    enter(0, 0);
    CtTreeIter second = _pWin->get_tree_store().get_ct_iter_first();
    ++second;
    _pWin->get_tree_view().set_cursor_safe(second);
    EXPECT_TRUE(tab_becomes("table", false));
}

TEST_F(StripTableTest, ShowsTheValuesOfTheCell)
{
    CtTableStyle look;
    look.rowMinHeights[1] = 44;
    look.cellHAlign[{1, 2}] = "right";
    look.cellVAlign[{1, 2}] = "bottom";
    look.cellWrap[{1, 2}] = not CtConfig::tableLineWrapping;
    look.cellBorderWidths[{1, 2}] = 4;
    look.cellBorderColors[{1, 2}] = "#00ff00";
    set_table_style(table(), look);
    enter(1, 2);
    EXPECT_EQ(120, number("strip_table_width")->value());
    EXPECT_EQ(44, number("strip_table_height")->value());
    EXPECT_EQ(4, number("strip_table_border")->value());
    EXPECT_TRUE(is_on("strip_table_right"));
    EXPECT_FALSE(is_on("strip_table_left"));
    EXPECT_TRUE(is_on("strip_table_bottom"));
    EXPECT_EQ(not CtConfig::tableLineWrapping, is_on("strip_table_wrap"));
    enter(0, 0);
    EXPECT_EQ(0, number("strip_table_height")->value());
    EXPECT_EQ(1, number("strip_table_border")->value());
    EXPECT_TRUE(is_on("strip_table_left"));
    EXPECT_TRUE(is_on("strip_table_top"));
    EXPECT_EQ(CtConfig::tableLineWrapping, is_on("strip_table_wrap"));
    EXPECT_EQ(0u, undos()); // to show them changes nothing
}

TEST_F(StripTableTest, ANumberIsOneStepAndKeepsTheFocus)
{
    enter(1, 1);
    type("strip_table_width", "250");
    EXPECT_TRUE(has_tab("table"));
    EXPECT_FALSE(_pWin->active_text_view().is_table_cell());
    wait_for_save();
    EXPECT_EQ(250, CtTableOps::col_width(desc(), 1));
    EXPECT_EQ(1u, undos());
    QSpinBox* const pWidth = number("strip_table_width");
    EXPECT_TRUE(pWidth->hasFocus());
    for (int i = 0; i < 20; ++i) QTest::keyClick(pWidth, Qt::Key_Up, Qt::NoModifier, 10);
    wait_for_save();
    EXPECT_EQ(270, CtTableOps::col_width(desc(), 1));
    EXPECT_EQ(2u, undos());
    // Tab goes to the next number
    press(Qt::Key_Tab, Qt::NoModifier);
    EXPECT_TRUE(number("strip_table_height")->hasFocus());
    QTest::keyClicks(number("strip_table_height"), "60");
    // Enter saves at once and goes back to the cell
    press(Qt::Key_Return, Qt::NoModifier);
    EXPECT_EQ(60, get_row_min_height(style(), 1));
    EXPECT_EQ(3u, undos());
    EXPECT_EQ(table()->get_cell_view(1, 1), &_pWin->active_text_view());
    EXPECT_TRUE(table()->get_cell_view(1, 1)->hasFocus());
    // Escape leaves the number as it was, and so does Save
    _pWin->update_window_save_not_needed();
    const QAction* const pSave = _pWin->get_ct_menu().find_action("ct_save")->pAction;
    EXPECT_FALSE(pSave->isEnabled());
    type("strip_table_border", "7");
    EXPECT_TRUE(pSave->isEnabled());
    press(Qt::Key_Escape, Qt::NoModifier);
    EXPECT_FALSE(pSave->isEnabled());
    wait_for_save();
    EXPECT_EQ(3u, undos());
    EXPECT_EQ(1, number("strip_table_border")->value());
    EXPECT_TRUE(table()->get_cell_view(1, 1)->hasFocus());
    // what follows goes into the cell
    QTest::keyClicks(QApplication::focusWidget(), "x");
    EXPECT_TRUE(table()->get_cell_buffer(1, 1)->get_text().contains("x"));
    for (int i = 0; i < 4; ++i) _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(120, table()->get_col_width(1));
    EXPECT_EQ(0, get_row_min_height(style(), 1));
}

// Each control, for each choice of cells
TEST_F(StripTableTest, ApplyTo)
{
    const auto f_cells = [this](const std::function<bool(size_t row, size_t col)>& f_has) {
        std::string ret;
        for (size_t r = 0; r < 3; ++r) for (size_t c = 0; c < 3; ++c) ret += f_has(r, c) ? '1' : '0';
        return ret;
    };
    const std::vector<std::pair<Scope, std::string>> scopes{
        {Scope::Cell, "000010000"}, {Scope::Row, "000111000"}, {Scope::Column, "010010010"}, {Scope::Table, "111111111"}};
    const CtWidgetDesc before = desc();
    for (const auto& [scope, expected] : scopes) {
        SCOPED_TRACE(expected);
        enter(1, 1);
        set_scope(scope);
        click("strip_table_center");
        EXPECT_EQ(expected, f_cells([this](size_t r, size_t c) { return "center" == get_cell_halign(style(), r, c); }));
        EXPECT_TRUE(is_on("strip_table_center"));
        EXPECT_TRUE(table()->get_cell_view(1, 1)->hasFocus());
        click("strip_table_middle");
        EXPECT_EQ(expected, f_cells([this](size_t r, size_t c) { return "middle" == get_cell_valign(style(), r, c); }));
        const bool wrap = not CtConfig::tableLineWrapping;
        click("strip_table_wrap");
        EXPECT_EQ(expected, f_cells([this, wrap](size_t r, size_t c) { return wrap == get_cell_wrap(style(), r, c, CtConfig::tableLineWrapping); }));
        EXPECT_EQ(wrap, is_on("strip_table_wrap"));
        type("strip_table_border", "3");
        wait_for_save();
        EXPECT_EQ(expected, f_cells([this](size_t r, size_t c) { return 3 == CtTableOps::cell_border_width(style(), r, c); }));
        type("strip_table_width", "200");
        wait_for_save();
        EXPECT_EQ(Scope::Table == scope ? "111" : "010", f_cells([this](size_t r, size_t c) { return 0 == r and 200 == table()->get_col_width(c); }).substr(0, 3));
        type("strip_table_height", "50");
        wait_for_save();
        EXPECT_EQ(Scope::Table == scope ? "111111111" : "000111000", f_cells([this](size_t r, size_t) { return 50 == get_row_min_height(style(), r); }));
        // the others are as they were
        EXPECT_EQ(expected, f_cells([this](size_t r, size_t c) { return "center" == get_cell_halign(style(), r, c); }));
        EXPECT_EQ(6u, undos());
        for (int i = 0; i < 6; ++i) _pWin->get_ct_actions()->requested_step_back();
        EXPECT_EQ(0u, undos());
        for (const char* name : {"col_widths", "table_style"}) EXPECT_EQ(before.getProperty(name), desc().getProperty(name));
        EXPECT_EQ(120, table()->get_col_width(1));
    }
}

TEST_F(StripTableTest, Colours)
{
    CtTableStyle look;
    look.cellBgColors[{1, 1}] = "#ff0000";
    look.cellBgColors[{0, 1}] = "#ff0000";
    set_table_style(table(), look);
    enter(1, 1);
    choose("strip_table_fill", "strip_table_fill_none");
    EXPECT_EQ("", get_cell_bg_color(style(), 1, 1));
    EXPECT_EQ("#ff0000", get_cell_bg_color(style(), 0, 1));
    // the window for the colour is cancelled in the tests
    const size_t steps = undos();
    choose("strip_table_fill", "strip_table_fill_choose");
    QTest::mouseClick(control<QToolButton>("strip_table_border_color"), Qt::LeftButton);
    EXPECT_EQ(steps, undos());
}

TEST_F(StripTableTest, RowsColumnsAndMenus)
{
    enter(1, 1);
    click("table_row_add");
    EXPECT_EQ(4u, table()->get_num_rows());
    EXPECT_EQ(2u, table()->current_row());
    click("table_column_add");
    EXPECT_EQ(4u, table()->get_num_columns());
    choose("strip_table_row", "table_row_up");
    EXPECT_EQ(1u, table()->current_row());
    choose("strip_table_column", "table_column_delete");
    EXPECT_EQ(3u, table()->get_num_columns());
    choose("strip_table_sort", "table_rows_sort_descending");
    EXPECT_TRUE(has_tab("table"));
    choose("strip_table_more", "table_delete");
    EXPECT_FALSE(table());
    EXPECT_FALSE(has_tab("table"));
    EXPECT_EQ("home", strip().get_current_tab());
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    _pWin->get_ct_actions()->requested_step_back();
    ASSERT_TRUE(table());
    enter(0, 0);
}

// Something else happens before the number is saved
TEST_F(StripTableTest, AWaitingNumberIsNotLost)
{
    enter(1, 1);
    // undo: it takes away what was just typed, and the field shows it
    type("strip_table_width", "250");
    press(Qt::Key_Z);
    EXPECT_EQ(120, table()->get_col_width(1));
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 120 == number("strip_table_width")->value(); }, 1000));
    EXPECT_TRUE(number("strip_table_width")->hasFocus());
    press(Qt::Key_Y);
    EXPECT_EQ(250, table()->get_col_width(1));
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 250 == number("strip_table_width")->value(); }, 1000));
    // a command for the text goes to the cell
    type("strip_table_width", "260");
    press(Qt::Key_B);
    EXPECT_EQ(260, table()->get_col_width(1));
    EXPECT_TRUE(table()->get_cell_view(1, 1)->hasFocus());
    EXPECT_FALSE(table()->get_cell_buffer(1, 1)->get_iter_at_offset(1).get_tags().empty());
    EXPECT_TRUE(_pWin->curr_buffer()->get_iter_at_offset(1).get_tags().empty());
    // a button
    type("strip_table_width", "270");
    click("strip_table_right");
    EXPECT_EQ(270, table()->get_col_width(1));
    EXPECT_EQ("right", get_cell_halign(style(), 1, 1));
    // another number
    type("strip_table_width", "280");
    type("strip_table_height", "33");
    EXPECT_EQ(280, table()->get_col_width(1));
    // other cells
    set_scope(Scope::Table);
    EXPECT_EQ(33, get_row_min_height(style(), 1));
    EXPECT_EQ(0, get_row_min_height(style(), 0));
    // another cell: the number is of the first one
    set_scope(Scope::Cell);
    type("strip_table_width", "290");
    QTest::mouseClick(table()->get_cell_view(0, 0)->viewport(), Qt::LeftButton);
    QApplication::processEvents();
    EXPECT_EQ(290, table()->get_col_width(1));
    EXPECT_EQ(120, table()->get_col_width(0));
    EXPECT_TRUE(table()->get_cell_view(0, 0)->hasFocus());
    EXPECT_EQ(0u, table()->current_column());
    const size_t steps = undos();
    QTest::keyClicks(QApplication::focusWidget(), "y");
    _pWin->get_command_bridge()->endWidgetEdit();
    EXPECT_EQ(steps + 1, undos()); // what is typed there is a step
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(290, table()->get_col_width(1));
    enter(0, 0);
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 120 == number("strip_table_width")->value(); }, 1000));
    // another page
    const CtTreeIter first = _pWin->curr_tree_iter();
    CtTreeIter second = first;
    ++second;
    type("strip_table_width", "300");
    _pWin->get_tree_view().set_cursor_safe(second);
    wait_for_save();
    _pWin->get_tree_view().set_cursor_safe(first);
    EXPECT_EQ(300, table()->get_col_width(0));
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(120, table()->get_col_width(0));
}

// Ctrl+S, the automatic save and closing write the number into the file
TEST_F(StripTableTest, AWaitingNumberIsInTheFile)
{
    QTemporaryDir dir;
    const fs::path filepath = fs::path{dir.path().toStdString()} / "table.ctb";
    ASSERT_TRUE(_pWin->file_save_as(filepath));
    const auto f_saved = [&]() {
        CtMainWin* const pOther = open_document(filepath);
        pOther->get_tree_view().set_cursor_safe(pOther->get_tree_store().get_iter_first());
        const std::vector<PlacedObject> objects = objects_of(pOther->get_tree_store().get_iter_first());
        const int width = objects.empty() ? -1 : CtTableOps::col_width(objects.front().desc, 1);
        close_window(pOther);
        _pWin->activateWindow();
        EXPECT_TRUE(QTest::qWaitForWindowActive(_pWin));
        return width;
    };
    _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_iter_first());
    enter(1, 1);
    type("strip_table_width", "251");
    press(Qt::Key_S);
    EXPECT_TRUE(number("strip_table_width")->hasFocus()); // more numbers may follow
    EXPECT_EQ(251, f_saved());
    enter(1, 1);
    type("strip_table_width", "252");
    EXPECT_TRUE(_pWin->file_save(false/*need_vacuum*/));
    EXPECT_EQ(252, f_saved());
    // closing asks about it
    enter(1, 1);
    EXPECT_FALSE(_pWin->get_file_save_needed());
    type("strip_table_width", "253");
    EXPECT_FALSE(_pWin->file_save_ask_user()); // cancelled in the tests
    EXPECT_TRUE(_pWin->get_file_save_needed());
    EXPECT_EQ(253, table()->get_col_width(1));
}

// Undo takes the table away, and brings it back, while the cursor is in a field
TEST_F(StripTableTest, TheTableGoesAwayUnderTheField)
{
    _pWin->get_text_view().setFocus();
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(3));
    _pWin->get_ct_actions()->object_insert(CtTableOps::make_table(2, 2, 90), "Insert table");
    const auto f_new = [this]() { return dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_offset(3))); };
    ASSERT_TRUE(f_new());
    f_new()->grab_focus();
    EXPECT_TRUE(tab_becomes("table", true));
    strip().set_current_tab("table");
    type("strip_table_width", "250");
    press(Qt::Key_Z);
    EXPECT_EQ(90, f_new()->get_col_width(0));
    press(Qt::Key_Z);
    EXPECT_FALSE(f_new());
    EXPECT_TRUE(tab_becomes("table", false));
    EXPECT_EQ("home", strip().get_current_tab());
    wait_for_save();
    EXPECT_FALSE(f_new());
    _pWin->get_ct_actions()->requested_step_ahead();
    ASSERT_TRUE(f_new());
    f_new()->grab_focus();
    EXPECT_TRUE(tab_becomes("table", true));
}

TEST_F(StripTableTest, ReadOnlyPage)
{
    enter(1, 1);
    _pWin->curr_tree_iter().set_node_read_only(true);
    strip().update_states();
    for (const char* id : {"strip_table_scope", "strip_table_width", "strip_table_height", "strip_table_border", "strip_table_border_color", "strip_table_left",
                           "strip_table_bottom", "strip_table_wrap", "strip_table_fill", "table_row_add", "table_column_add"}) {
        EXPECT_FALSE(control<QWidget>(id)->isEnabled()) << id;
    }
    std::set<std::string> canBeUsed;
    for (const char* id : {"strip_table_row", "strip_table_column", "strip_table_sort", "strip_table_more"}) {
        QMenu* const pMenu = control<CtStripButton>(id)->menu();
        Q_EMIT pMenu->aboutToShow();
        for (const QAction* pEntry : pMenu->actions()) if (not pEntry->isSeparator() and pEntry->isEnabled()) canBeUsed.insert(pEntry->objectName().toStdString());
    }
    EXPECT_EQ((std::set<std::string>{"table_row_copy", "table_column_copy", "table_copy", "table_export"}), canBeUsed);
    // the menus of the window and the other tabs do not change with it
    EXPECT_TRUE(_pWin->get_ct_menu().find_action("table_row_add")->pAction->isEnabled());
    _pWin->curr_tree_iter().set_node_read_only(false);
    strip().update_states();
    EXPECT_TRUE(control<QWidget>("strip_table_width")->isEnabled());
    EXPECT_TRUE(control<QWidget>("table_row_add")->isEnabled());
}

// A number in the small window of a closed group
TEST_F(StripTableTest, ClosedGroup)
{
    _pWin->resize(420, 500);
    enter(1, 1);
    QTest::qWait(50);
    CtStripGroup* pGroup{nullptr};
    for (CtStripGroup* pOther : strip().get_page("table")->get_groups()) if (pOther->findChild<QSpinBox*>("strip_table_border")) pGroup = pOther;
    ASSERT_TRUE(pGroup);
    ASSERT_EQ(CtStripGroup::State::Closed, pGroup->get_state());
    QTest::mouseClick(pGroup->get_closed_button(), Qt::LeftButton);
    ASSERT_TRUE(pGroup->get_popup());
    const auto f_field = [pGroup]() { return pGroup->get_popup()->findChild<QSpinBox*>("strip_table_border"); };
    ASSERT_TRUE(f_field()->isVisible());
    QTest::mouseClick(f_field()->findChild<QLineEdit*>(), Qt::LeftButton);
    QApplication::processEvents();
    QTest::keyClicks(f_field(), "5");
    wait_for_save();
    EXPECT_EQ(5, CtTableOps::cell_border_width(style(), 1, 1));
    ASSERT_TRUE(pGroup->get_popup());
    EXPECT_TRUE(has_tab("table"));
    EXPECT_EQ("table", strip().get_current_tab());
    QTest::keyClicks(f_field(), "\b4");
    QTest::keyClick(f_field(), Qt::Key_Return);
    QApplication::processEvents();
    EXPECT_EQ(4, CtTableOps::cell_border_width(style(), 1, 1));
    EXPECT_FALSE(pGroup->get_popup());
    EXPECT_TRUE(QTest::qWaitFor([this]() { return table()->get_cell_view(1, 1)->hasFocus(); }, 1000));
    // a button closes it too
    for (CtStripGroup* pOther : strip().get_page("table")->get_groups()) if (pOther->findChild<CtStripButton*>("strip_table_center")) pGroup = pOther;
    ASSERT_EQ(CtStripGroup::State::Closed, pGroup->get_state());
    QTest::mouseClick(pGroup->get_closed_button(), Qt::LeftButton);
    ASSERT_TRUE(pGroup->get_popup());
    QTest::mouseClick(pGroup->get_popup()->findChild<CtStripButton*>("strip_table_center"), Qt::LeftButton);
    EXPECT_FALSE(pGroup->get_popup());
    EXPECT_EQ("center", get_cell_halign(style(), 1, 1));
}

TEST_F(StripTableTest, NoButtonIsCut)
{
    enter(1, 1);
    int numSeen{0};
    for (const int width : {1400, 1280, 1100, 963, 850, 760, 640, 520, 420}) {
        _pWin->resize(width, 500);
        QTest::qWait(20);
        EXPECT_EQ("", cut_buttons(strip(), *strip().get_page("table"), numSeen)) << width;
        for (const char* id : {"strip_table_width", "strip_table_height", "strip_table_border"}) {
            const QSpinBox* const pField = number(id);
            if (not pField->isVisible()) continue;
            EXPECT_GE(pField->width(), pField->sizeHint().width()) << id << " " << width;
        }
    }
    EXPECT_GT(numSeen, 60);
}

// The strip is made again, for example with another icon size
TEST_F(StripTableTest, StaysAfterAChangeOfTheStrip)
{
    enter(1, 1);
    set_scope(Scope::Row);
    type("strip_table_width", "250");
    _pConfig->toolStripIconSize = 32;
    _pWin->menu_rebuild_tool_strip();
    EXPECT_EQ(250, table()->get_col_width(1));
    QApplication::processEvents();
    EXPECT_TRUE(has_tab("table"));
    EXPECT_EQ("table", strip().get_current_tab());
    EXPECT_EQ(static_cast<int>(Scope::Row), control<QComboBox>("strip_table_scope")->currentData().toInt());
}

TEST_F(StripTableTest, TwoWindows)
{
    CtMainWin* const pOther = open_shown(UT::testCtbDocPath);
    pOther->get_tree_view().set_cursor_safe(pOther->get_tree_store().get_iter_first());
    pOther->resize(1400, 630);
    pOther->curr_buffer()->set_text("other");
    CtTableRich* const pOtherTable = insert_rich_table(pOther, {{{}, {}}, {{}, {}}}, 80, 2);
    ASSERT_TRUE(pOtherTable);
    _pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    enter(1, 1);
    pOther->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(pOther));
    EXPECT_TRUE(has_tab("table")); // this one stays as it was
    pOtherTable->grab_focus();
    CtToolStrip& otherStrip = pOther->get_tool_strip();
    // the tab comes a moment later
    ASSERT_TRUE(QTest::qWaitFor([&]() { otherStrip.set_current_tab("table"); return "table" == otherStrip.get_current_tab(); }));
    QTest::mouseClick(otherStrip.findChild<QSpinBox*>("strip_table_width")->findChild<QLineEdit*>(), Qt::LeftButton);
    QApplication::processEvents();
    QTest::keyClicks(otherStrip.findChild<QSpinBox*>("strip_table_width"), "333");
    wait_for_save();
    EXPECT_EQ(333, pOtherTable->get_col_width(0));
    EXPECT_EQ(120, table()->get_col_width(0));
    EXPECT_EQ(120, table()->get_col_width(1));
    _pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    type("strip_table_width", "222");
    wait_for_save();
    EXPECT_EQ(222, table()->get_col_width(1));
    EXPECT_EQ(333, pOtherTable->get_col_width(0));
    close_window(pOther);
}

// ---- The tab of a picture

class StripPictureTest : public StripObjectTest
{
protected:
    static constexpr int OFFSET{4};

    void SetUp() override {
        StripObjectTest::SetUp();
        _pWin->curr_buffer()->set_text("one two three");
    }
    // Wider than high, and with other colours in each corner
    static CtPixbufPtr pixbuf(const int width = 300, const int height = 100) {
        QImage image{width, height, QImage::Format_RGB32};
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) image.setPixel(x, y, qRgb(x * 255 / width, y * 255 / height, 90));
        return CtPixbuf::create(image);
    }
    void insert(const CtTextBufferPtr& pBuffer, const int offset, const CtString& link = "") {
        (void)insertObject(pBuffer, pBuffer->get_iter_at_offset(offset), CtImagePng::make_desc(pixbuf(), link));
        QApplication::processEvents();
        _pWin->get_command_bridge()->endTextEditSession();
        _pWin->get_command_bridge()->beginTextEditSession(_pWin->curr_tree_iter().get_node_id());
        _numStepsBefore += undos();
    }
    CtImagePng* picture() { return picture_of(_pWin->curr_buffer(), OFFSET); }
    static CtImagePng* picture_of(const CtTextBufferPtr& pBuffer, const int offset) {
        return dynamic_cast<CtImagePng*>(get_anchored_widget(pBuffer->get_iter_at_offset(offset)));
    }
    void click_picture(CtImagePng* pPicture) {
        QTest::mouseClick(pPicture, Qt::LeftButton);
        ASSERT_TRUE(tab_becomes("picture", true));
        strip().set_current_tab("picture");
        QApplication::processEvents();
    }
    static QImage image_of(const CtImagePng* pPicture) { return pPicture->get_orig_pixbuf()->image().convertToFormat(QImage::Format_RGB32); }
};

TEST_F(StripPictureTest, Size)
{
    EXPECT_FALSE(has_tab("picture"));
    insert(_pWin->curr_buffer(), OFFSET);
    click_picture(picture());
    EXPECT_FALSE(has_tab("table"));
    EXPECT_EQ(300, number("strip_picture_width")->value());
    EXPECT_EQ(100, number("strip_picture_height")->value());
    EXPECT_TRUE(is_on("strip_picture_keep_shape"));
    type("strip_picture_width", "151");
    EXPECT_EQ(50, number("strip_picture_height")->value()); // at once
    wait_for_save();
    EXPECT_EQ((QSize{151, 50}), picture()->get_display_size());
    EXPECT_TRUE(number("strip_picture_width")->hasFocus());
    EXPECT_TRUE(has_tab("picture"));
    EXPECT_EQ(1u, undos());
    // the shape is the one of the picture, not of the rounded size
    type("strip_picture_width", "1500");
    EXPECT_EQ(500, number("strip_picture_height")->value());
    type("strip_picture_height", "200");
    EXPECT_EQ(600, number("strip_picture_width")->value());
    press(Qt::Key_Return, Qt::NoModifier);
    EXPECT_EQ((QSize{600, 200}), picture()->get_display_size());
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    QTest::qWait(150);
    EXPECT_TRUE(has_tab("picture")); // it is still selected
    EXPECT_EQ("picture", strip().get_current_tab());
    // without the shape
    click("strip_picture_keep_shape");
    EXPECT_FALSE(is_on("strip_picture_keep_shape"));
    type("strip_picture_width", "400");
    EXPECT_EQ(200, number("strip_picture_height")->value());
    press(Qt::Key_S); // before it is saved
    EXPECT_EQ((QSize{400, 200}), picture()->get_display_size());
    press(Qt::Key_Z);
    EXPECT_EQ((QSize{600, 200}), picture()->get_display_size());
    EXPECT_TRUE(QTest::qWaitFor([this]() { return 600 == number("strip_picture_width")->value(); }, 1000));
    EXPECT_TRUE(number("strip_picture_width")->hasFocus());
    // and with it again: now of the size that it has
    press(Qt::Key_Y);
    click("strip_picture_keep_shape");
    type("strip_picture_width", "200");
    EXPECT_EQ(100, number("strip_picture_height")->value());
    // the number is saved when the picture itself is clicked
    QTest::mouseClick(picture(), Qt::LeftButton);
    QApplication::processEvents();
    EXPECT_EQ((QSize{200, 100}), picture()->get_display_size());
    EXPECT_TRUE(has_tab("picture"));
    // the text
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(1));
    EXPECT_TRUE(tab_becomes("picture", false));
    EXPECT_EQ("home", strip().get_current_tab());
}

TEST_F(StripPictureTest, Turn)
{
    insert(_pWin->curr_buffer(), OFFSET);
    picture()->set_ocr_text("some words");
    picture()->set_ocr_boxes("300,100;0,10,1,1,50,1,50,20,1,20");
    const QImage first = image_of(picture());
    click_picture(picture());
    EXPECT_TRUE(control<CtStripButton>("strip_picture_show_text") == nullptr or control<CtStripButton>("strip_picture_show_text")->isEnabled());
    click("strip_picture_right");
    ASSERT_TRUE(picture());
    EXPECT_EQ((QSize{100, 300}), picture()->get_display_size());
    EXPECT_EQ(first.pixel(0, 99), image_of(picture()).pixel(0, 0));
    EXPECT_TRUE(picture()->get_ocr_text().empty());
    EXPECT_TRUE(has_tab("picture"));
    EXPECT_EQ("picture", strip().get_current_tab());
    EXPECT_EQ(100, number("strip_picture_width")->value());
    EXPECT_EQ(300, number("strip_picture_height")->value());
    if (auto pShow = control<CtStripButton>("strip_picture_show_text")) {
        EXPECT_FALSE(pShow->isEnabled());
    }
    // three more
    for (int i = 0; i < 3; ++i) click("strip_picture_right");
    EXPECT_EQ(first, image_of(picture()));
    click("strip_picture_left");
    EXPECT_EQ(first.pixel(299, 0), image_of(picture()).pixel(0, 0));
    click("strip_picture_right");
    click("strip_picture_across");
    EXPECT_EQ(first.pixel(299, 0), image_of(picture()).pixel(0, 0));
    click("strip_picture_down");
    EXPECT_EQ(first.pixel(299, 99), image_of(picture()).pixel(0, 0));
    EXPECT_EQ(8u, undos());
    // one at a time, and with the text that was read
    for (int i = 0; i < 7; ++i) _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ((QSize{100, 300}), picture()->get_display_size());
    EXPECT_TRUE(picture()->get_ocr_text().empty());
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(first, image_of(picture()));
    EXPECT_EQ((QSize{300, 100}), picture()->get_display_size());
    EXPECT_EQ(CtString{"some words"}, picture()->get_ocr_text());
}

TEST_F(StripPictureTest, InATableCell)
{
    CtTableRich* const pTable = insert_rich_table(_pWin, {{{}, {}}, {{}, {}}}, 400, 9);
    ASSERT_TRUE(pTable);
    const CtTextBufferPtr pCell = pTable->get_cell_buffer(1, 1);
    pCell->insert_at_cursor("ab");
    insert(pCell, 1);
    ASSERT_TRUE(picture_of(pCell, 1));
    click_picture(picture_of(pCell, 1));
    EXPECT_TRUE(has_tab("table"));
    // the table is first
    QTabBar* const pTabs = strip().get_tab_bar();
    EXPECT_EQ(QString{"table"}, pTabs->tabData(4).toString());
    EXPECT_EQ(QString{"picture"}, pTabs->tabData(5).toString());
    // from the tab of the table, the one of the picture can still be opened
    strip().set_current_tab("table");
    QTest::qWait(150);
    EXPECT_TRUE(has_tab("picture"));
    strip().set_current_tab("picture");
    click("strip_picture_right");
    ASSERT_TRUE(picture_of(pCell, 1));
    EXPECT_EQ((QSize{100, 300}), picture_of(pCell, 1)->get_display_size());
    EXPECT_TRUE(has_tab("picture"));
    type("strip_picture_width", "50");
    wait_for_save();
    EXPECT_EQ((QSize{50, 150}), picture_of(pCell, 1)->get_display_size());
    EXPECT_TRUE(number("strip_picture_width")->hasFocus());
    EXPECT_FALSE(_pWin->get_command_bridge()->isTrackingRichCell());
    type("strip_picture_width", "60");
    press(Qt::Key_Return, Qt::NoModifier);
    EXPECT_EQ((QSize{60, 180}), picture_of(pCell, 1)->get_display_size());
    EXPECT_TRUE(pTable->get_cell_view(1, 1)->hasFocus());
    QTest::qWait(150);
    EXPECT_TRUE(has_tab("picture"));
    EXPECT_TRUE(has_tab("table"));
    EXPECT_EQ(3u, undos());
    for (int i = 0; i < 3; ++i) _pWin->get_ct_actions()->requested_step_back();
    const auto pTableNow = dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_offset(9)));
    ASSERT_TRUE(pTableNow);
    ASSERT_TRUE(picture_of(pTableNow->get_cell_buffer(1, 1), 1));
    EXPECT_EQ((QSize{300, 100}), picture_of(pTableNow->get_cell_buffer(1, 1), 1)->get_display_size());
}

// A click follows the link. The right button and the keyboard select the picture
TEST_F(StripPictureTest, WithALink)
{
    CtTreeIter second = _pWin->curr_tree_iter();
    ++second;
    const CtString link{"node " + std::to_string(second.get_node_id())};
    insert(_pWin->curr_buffer(), OFFSET, link);
    // the menu closes before the tab is used
    QTimer::singleShot(100, [this]() { while (QWidget* pPopup = QApplication::activePopupWidget()) pPopup->close(); });
    QTest::mouseClick(picture(), Qt::RightButton);
    EXPECT_TRUE(tab_becomes("picture", true));
    QTest::qWait(150);
    strip().set_current_tab("picture");
    EXPECT_TRUE(control<CtStripButton>("img_link_dismiss")->isEnabled());
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(OFFSET));
    EXPECT_TRUE(tab_becomes("picture", false));
    _pWin->get_ct_actions()->curr_image_anchor.clear();
    QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Right, Qt::ShiftModifier);
    EXPECT_TRUE(tab_becomes("picture", true));
    strip().set_current_tab("picture");
    click("img_link_dismiss");
    EXPECT_TRUE(picture()->get_link().empty());
    EXPECT_FALSE(control<CtStripButton>("img_link_dismiss")->isEnabled());
    EXPECT_TRUE(control<CtStripButton>("img_link_edit")->isEnabled());
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(link, picture()->get_link());
}

TEST_F(StripPictureTest, CommandsAndReadOnlyPage)
{
    insert(_pWin->curr_buffer(), OFFSET);
    picture()->set_ocr_text("some words");
    picture()->set_ocr_boxes("300,100;0,10,1,1,50,1,50,20,1,20");
    // selected with the keyboard, and another picture was the last one that was clicked
    _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(OFFSET));
    QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Right, Qt::ShiftModifier);
    EXPECT_TRUE(tab_becomes("picture", true));
    strip().set_current_tab("picture");
    if (control<CtStripButton>("strip_picture_show_text")) {
        click("strip_picture_show_text");
        EXPECT_TRUE(is_on("strip_picture_show_text"));
        EXPECT_GE(picture()->get_highlight_display_y(), 0);
        click("strip_picture_show_text");
        EXPECT_EQ(-1, picture()->get_highlight_display_y());
        // it goes away with the tab
        click("strip_picture_show_text");
        _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(0));
        EXPECT_TRUE(tab_becomes("picture", false));
        EXPECT_EQ(-1, picture()->get_highlight_display_y());
        click_picture(picture());
        EXPECT_FALSE(is_on("strip_picture_show_text"));
    }
    _pWin->curr_tree_iter().set_node_read_only(true);
    strip().update_states();
    std::set<std::string> canBeUsed;
    for (const QWidget* pControl : strip().get_page("picture")->findChildren<QWidget*>()) {
        if (pControl->isEnabled() and not pControl->objectName().isEmpty() and (qobject_cast<const CtStripButton*>(pControl) or qobject_cast<const QSpinBox*>(pControl))) {
            canBeUsed.insert(pControl->objectName().toStdString());
        }
    }
    EXPECT_EQ((std::set<std::string>{"img_copy", "img_save"}), canBeUsed);
    _pWin->curr_tree_iter().set_node_read_only(false);
    strip().update_states();
    click("img_del");
    EXPECT_FALSE(picture());
    EXPECT_TRUE(tab_becomes("picture", false));
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_TRUE(picture());
}

TEST_F(StripPictureTest, NoButtonIsCut)
{
    insert(_pWin->curr_buffer(), OFFSET);
    click_picture(picture());
    int numSeen{0};
    for (const int width : {1400, 1280, 1100, 963, 850, 760, 640, 520, 420}) {
        _pWin->resize(width, 500);
        QTest::qWait(20);
        EXPECT_EQ("", cut_buttons(strip(), *strip().get_page("picture"), numSeen)) << width;
    }
    EXPECT_GT(numSeen, 60);
}
