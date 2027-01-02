/*
 * tests_tool_strip_gui.cpp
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

#include "ct_clipboard.h"
#include "ct_dialogs.h"
#include "ct_icons.h"
#include "ct_dialog_widgets.h"
#include "ct_image.h"
#include "ct_image_crop.h"
#include "ct_menu.h"
#include "ct_status_bar.h"
#include "ct_storage_control.h"
#include "ct_timeline_panel.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include "tests_gui_common.h"
#include <QClipboard>
#include <QMimeData>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTabBar>
#include <QTimer>
#include <QToolTip>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <QDir>
#include <QFileDialog>
#include <QMessageBox>
#include <fstream>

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
        CtMenu::for_each_ui_item(CtToolStrip::get_default_ui_list(tab.id), [&](const std::string& id, const std::string* pSubItems) {
            if ("separator" == id) ++numGroups;
            if ("separator" == id or CtConst::TOOL_STRIP_STYLE == id) return;
            const CtMenuAction* const pAction = ctMenu.find_action(id);
            ASSERT_TRUE(pAction) << id;
            EXPECT_TRUE(CtIcons::has_line_icon(id, pAction->image)) << id;
            const CtStripButton* const pButton = strip().get_button(id);
            ASSERT_TRUE(pButton) << id;
            EXPECT_FALSE(pButton->text().isEmpty()) << id;
            EXPECT_LE(pButton->text().size(), 14) << id;
            EXPECT_FALSE(pButton->icon().isNull()) << id;
            EXPECT_EQ(nullptr != pSubItems or "zoom_reset" == id, nullptr != pButton->menu()) << id;
            // the ones that only open a menu have the name of the menu
            EXPECT_EQ(pAction->pAction ? pAction->pAction->toolTip() : QString{CtMenu::mnemonic_remove(pAction->name)}, pButton->toolTip()) << id;
            EXPECT_EQ(Qt::NoFocus, pButton->focusPolicy()) << id;
        });
        EXPECT_EQ(numGroups + ("nodes" == tab.id ? 1u : 0u), pPage->get_groups().size()) << tab.id;
    }
}

// The File button ends with the Tools and Help menus, and the icon of the program has Help too
TEST_F(ToolStripTest, FileMenu)
{
    std::set<std::string> ofFile, ofHelp, ofLogo;
    commands_of(file_menu(), ofFile);
    EXPECT_GT(ofFile.size(), 30u);
    EXPECT_EQ("ct_new_inst", file_menu()->actions().front()->objectName());
    const auto f_last = [this](const int fromEnd) { return file_menu()->actions().at(file_menu()->actions().size() - fromEnd)->menu(); };
    ASSERT_TRUE(f_last(2) and f_last(1));
    EXPECT_EQ("ToolsMenu", f_last(2)->objectName());
    EXPECT_EQ("HelpMenu", f_last(1)->objectName());
    commands_of(f_last(1), ofHelp);
    commands_of(strip().get_logo_button()->menu(), ofLogo);
    EXPECT_TRUE(ofLogo.count("ct_about"));
    EXPECT_EQ(ofHelp, ofLogo);
    EXPECT_FALSE(ofFile.count("tree_parse_info"));

    _pConfig->rememberRecentDocs = true;
    const fs::path recent{"/tmp/a recent one.ctbx"};
    _pConfig->recentDocsFilepaths.move_or_push_front(recent);
    QMenu* const pRecent = file_menu()->findChild<QMenu*>("RecentDocsSubMenu");
    ASSERT_TRUE(pRecent);
    Q_EMIT pRecent->aboutToShow();
    ASSERT_FALSE(pRecent->actions().isEmpty());
    EXPECT_TRUE(pRecent->actions().front()->text().contains("a recent one"));
    _pConfig->recentDocsFilepaths.remove(recent);
    // a change of the user. The icon has Help also when File does not
    _pConfig->toolStripFileUiList = "ct_save,{HelpMenu,ct_about,},quit_app";
    _pWin->menu_rebuild_tool_strip();
    EXPECT_EQ("ct_save", file_menu()->actions().front()->objectName());
    EXPECT_EQ(1, strip().get_logo_button()->menu()->actions().size());
    _pConfig->toolStripFileUiList = "ct_save";
    _pWin->menu_rebuild_tool_strip();
    EXPECT_EQ(1, file_menu()->actions().size());
    EXPECT_GT(strip().get_logo_button()->menu()->actions().size(), 3);
}

// Each command is in the strip, in one of its menus, in the search window or in a right-click menu
TEST_F(ToolStripTest, EveryCommandCanBeReached)
{
    std::set<std::string> reached;
    commands_of(file_menu(), reached);
    for (const CtStripButton* pButton : strip().findChildren<CtStripButton*>()) {
        if (not pButton->menu()) continue;
        Q_EMIT pButton->menu()->aboutToShow();
        commands_of(pButton->menu(), reached);
    }
    EXPECT_TRUE(reached.count("tree_parse_info"));
    for (int i = 0; i < CtMenu::PopupMenuNum; ++i) {
        QMenu menu;
        _pWin->get_ct_menu().fill_popup_menu(&menu, static_cast<CtMenu::POPUP_MENU_TYPE>(i));
        commands_of(&menu, reached);
    }
    for (const CtMenuAction& action : _pWin->get_ct_menu().get_actions()) {
        // these are the field and the buttons above the tree
        if ("select_node" == action.id or str::startswith(action.id, "nodes_all_")) continue;
        // these have only a shortcut
        if (str::endswith(action.id, "_row") or "toggle_focus_tree_text" == action.id) {
            EXPECT_FALSE(action.pAction->shortcut().isEmpty()) << action.id;
            continue;
        }
        // these are in the search window, and in the list of styles
        if (vec::exists(std::vector<std::string>{"find_in_node_names", "find_in_node", "replace_in_node", "replace_in_allnodes", "toggle_show_allmatches_dlg",
                                                 "fmt_h1", "fmt_h2", "fmt_h3", "fmt_h4", "fmt_small", "fmt_highlight_code"}, action.id)) continue;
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
    QTest::keyClick(pFind, Qt::Key_Return);
    QApplication::processEvents();
    EXPECT_EQ(2u, _pWin->get_ct_actions()->find_state().matches.size());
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
    EXPECT_TRUE(pOptions->toolTip().contains(QKeySequence{"Ctrl+Shift+F"}.toString(QKeySequence::NativeText))) << pOptions->toolTip().toStdString();
    QToolButton* pButton{nullptr};
    for (QToolButton* pChild : pFind->findChildren<QToolButton*>()) if (pChild->defaultAction() == pOptions) pButton = pChild;
    ASSERT_TRUE(pButton);
    const auto f_searched_for = [&]() {
        QTest::mouseClick(pButton, Qt::LeftButton);
        QDialog* const pDialog = pActions->find_state().pDialog;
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
    QToolButton* const pLevel = f_button("status_zoom_level");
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
    _pWin->zoom_text(std::nullopt);
    EXPECT_EQ("100%", pLevel->text());
    QTest::mouseClick(f_button("status_zoom_out"), Qt::LeftButton);
    EXPECT_LT(_pWin->get_rt_zoom_scale_factor(), 1.0);
    EXPECT_EQ(f_shown(), pLevel->text());
    _pWin->zoom_text(std::nullopt);
}

// The 100% button and the number in the status bar have the same list
TEST_F(StripFormatTest, ZoomList)
{
    const CtString rtFont = _pConfig->rtFont, monospaceFont = _pConfig->monospaceFont;
    const int rtResetFontSize = _pConfig->rtResetFontSize, msResetFontSize = _pConfig->msResetFontSize;
    const bool msDedicatedFont = _pConfig->msDedicatedFont;
    const QStringList levels{"50%", "75%", "100%", "125%", "150%", "200%"};
    strip().set_current_tab("view");
    QApplication::processEvents();
    QToolButton* const pLevel = _pWin->get_status_bar().findChild<QToolButton*>("status_zoom_level");
    ASSERT_TRUE(pLevel);
    const auto f_actions = [](const QToolButton* pButton) {
        Q_EMIT pButton->menu()->aboutToShow();
        return pButton->menu()->actions();
    };
    _pConfig->msDedicatedFont = true;
    _pConfig->monospaceFont = "Monospace 9";
    _pConfig->msResetFontSize = 9;
    // also sizes of which a part has two decimals
    for (const int size : {9, 11, 12}) {
        _pConfig->rtResetFontSize = size;
        _pConfig->rtFont = "Sans " + std::to_string(size);
        for (const QToolButton* pButton : std::initializer_list<const QToolButton*>{strip().get_button("zoom_reset"), pLevel}) {
            for (int i = 0; i < levels.size(); ++i) {
                SCOPED_TRACE(pButton->objectName().toStdString() + " " + levels.at(i).toStdString() + " of " + std::to_string(size));
                const QList<QAction*> actions = f_actions(pButton);
                ASSERT_EQ(levels.size(), actions.size());
                EXPECT_EQ(levels.at(i), actions.at(i)->text());
                actions.at(i)->trigger();
                const double factor = levels.at(i).chopped(1).toInt() / 100.;
                EXPECT_DOUBLE_EQ(factor, _pWin->get_rt_zoom_scale_factor());
                EXPECT_DOUBLE_EQ(9 * factor, CtFontUtil::get_font_size_d(_pConfig->monospaceFont));
                EXPECT_EQ(levels.at(i), pLevel->text());
            }
        }
    }
    // the number has only its list
    Q_EMIT pLevel->clicked();
    EXPECT_EQ("200%", pLevel->text());
    // the button itself goes back to the normal size
    click("zoom_reset");
    EXPECT_EQ("100%", pLevel->text());
    _pConfig->rtFont = rtFont;
    _pConfig->rtResetFontSize = rtResetFontSize;
    _pConfig->monospaceFont = monospaceFont;
    _pConfig->msResetFontSize = msResetFontSize;
    _pConfig->msDedicatedFont = msDedicatedFont;
    _pWin->update_theme();
}

TEST_F(StripFormatTest, PlaceOfTheZoomLists)
{
    // with room below the window too
    _pWin->setWindowState(Qt::WindowNoState);
    _pWin->resize(780, 450);
    _pWin->move(0, 0);
    QApplication::processEvents();
    strip().set_current_tab("view");
    QApplication::processEvents();
    QToolButton* const pLevel = _pWin->get_status_bar().findChild<QToolButton*>("status_zoom_level");
    CtStripButton* const pReset = strip().get_button("zoom_reset");
    ASSERT_TRUE(pLevel and pReset);
    for (QToolButton* pButton : {pLevel, static_cast<QToolButton*>(pReset)}) {
        SCOPED_TRACE(pButton->objectName().toStdString());
        QRect ofMenu;
        QTimer::singleShot(200, pButton, [&]() {
            ofMenu = pButton->menu()->geometry();
            pButton->menu()->close();
        });
        QTest::mouseClick(pButton, Qt::LeftButton, {}, pButton == pReset ? pReset->arrow_area().center() : pButton->rect().center());
        ASSERT_TRUE(QTest::qWaitFor([&]() { return not ofMenu.isNull(); }, 3000));
        const QRect ofButton{pButton->mapToGlobal(QPoint{0, 0}), pButton->size()};
        if (pButton == pLevel) EXPECT_EQ(ofButton.top(), ofMenu.bottom() + 1);
        else EXPECT_GE(ofMenu.top(), ofButton.center().y());
        EXPECT_GT(ofMenu.height(), 6 * 10);
        // the numbers are in the middle of the list, and have no column for icons before them
        EXPECT_NEAR(ofButton.center().x(), ofMenu.center().x(), 1);
        EXPECT_LE(ofMenu.width(), pButton->menu()->fontMetrics().horizontalAdvance("200%") + 30);
    }
    EXPECT_TRUE(QTest::qWaitFor([&]() { return _pWin->get_text_view().hasFocus(); }, 1000));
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

TEST_F(TreeFindTest, MoveHasAMenu)
{
    strip().set_current_tab("nodes");
    CtStripButton* const pMove = strip().get_button("TreeMoveSubMenu");
    ASSERT_TRUE(pMove and pMove->menu());
    EXPECT_EQ("Move", pMove->text());
    EXPECT_EQ(QToolButton::InstantPopup, pMove->popupMode());
    Q_EMIT pMove->menu()->aboutToShow();
    std::string ids;
    for (const QAction* pAction : pMove->menu()->actions()) if (not pAction->isSeparator()) ids += pAction->objectName().toStdString() + " ";
    EXPECT_EQ("tree_node_up tree_node_down tree_node_left tree_node_right tree_node_new_father ", ids);
    CtTreeIter second = _pWin->get_tree_store().get_iter_first();
    ++second;
    ASSERT_TRUE(second);
    const int64_t nodeId = second.get_node_id();
    _pTree->set_cursor_safe(second);
    for (const auto& [id, expected] : {std::pair{"tree_node_up", 0}, std::pair{"tree_node_down", 1}}) {
        Q_EMIT pMove->menu()->aboutToShow();
        pMove->menu()->findChild<QAction*>(id)->trigger();
        QApplication::processEvents();
        EXPECT_EQ(expected, node(nodeId).get_position()) << id;
    }
}

TEST_F(TreeFindTest, SortHasAMenu)
{
    strip().set_current_tab("nodes");
    CtStripButton* const pSort = strip().get_button("TreeSortSubMenu");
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

// The button pastes, and its arrow has that and the other way
TEST_F(ToolStripTest, PasteHasAMenu)
{
    CtStripButton* const pPaste = strip().get_button("paste_rich");
    ASSERT_TRUE(pPaste and pPaste->menu());
    EXPECT_EQ(QToolButton::MenuButtonPopup, pPaste->popupMode());
    Q_EMIT pPaste->menu()->aboutToShow();
    ASSERT_EQ(2, pPaste->menu()->actions().size());
    EXPECT_EQ("paste_rich", pPaste->menu()->actions()[0]->objectName());
    EXPECT_EQ("paste_plain", pPaste->menu()->actions()[1]->objectName());

    const CtTextBufferPtr pBuffer = _pWin->get_text_view().get_buffer();
    const QString before = pBuffer->get_text();
    auto pMime = new QMimeData;
    pMime->setText("some words");
    pMime->setHtml("<b>some words</b>");
    QApplication::clipboard()->setMimeData(pMime);
    pPaste->menu()->actions()[1]->trigger();
    const QString after = pBuffer->get_text();
    EXPECT_EQ(before.size() + 10, after.size());
    const int at = static_cast<int>(after.indexOf("some words"));
    ASSERT_GE(at, 0);
    EXPECT_TRUE(pBuffer->get_iter_at_offset(at + 2).get_attributes().empty());
}

// The first entry is what the button does
TEST_F(ToolStripTest, ButtonsWithAMenu)
{
    for (const auto& [id, expected] : {std::pair{"cut_rich", "cut_rich cut_plain "}, std::pair{"copy_rich", "copy_rich copy_plain "},
                                       std::pair{"tree_dup_node", "tree_dup_node tree_dup_node_subnodes tree_copy_node_subnodes tree_paste_node_subnodes "},
                                       std::pair{"tree_node_prop", "tree_node_prop tree_parse_info tree_node_link "},
                                       std::pair{"tree_node_protect", "tree_node_protect tree_node_change_password tree_node_unprotect tree_lock_protected "}}) {
        CtStripButton* const pButton = strip().get_button(id);
        ASSERT_TRUE(pButton and pButton->menu()) << id;
        EXPECT_EQ(QToolButton::MenuButtonPopup, pButton->popupMode()); // the button does the usual thing
        Q_EMIT pButton->menu()->aboutToShow();
        std::string ids;
        for (const QAction* pAction : pButton->menu()->actions()) if (not pAction->isSeparator()) ids += pAction->objectName().toStdString() + " ";
        EXPECT_EQ(expected, ids);
    }
    CtTreeStore& store = _pWin->get_tree_store();
    const auto before = store.nodes_count();
    CtStripButton* const pDuplicate = strip().get_button("tree_dup_node");
    Q_EMIT pDuplicate->menu()->aboutToShow();
    pDuplicate->menu()->actions()[1]->trigger();
    EXPECT_GT(store.nodes_count(), before);
}

// The lists say which buttons have a menu: one of a command, one of the user, and one with a menu inside
TEST_F(ToolStripTest, MenusOfTheUser)
{
    const std::string before = _pConfig->toolStripViewUiList;
    const auto on_scope_exit = scope_guard([&](void*) { _pConfig->toolStripViewUiList = before; });
    _pConfig->toolStripViewUiList = "{zoom_in,zoom_in,zoom_out,},copy_rich,{My_Things,zoom_reset,{Inner,ct_about,},move_to_parent:b,},"
                                    "{Empty,},{Unknown,not_a_command,},{zoom_out,},separator,move_to_parent:b";
    _pWin->menu_rebuild_tool_strip();
    strip().set_current_tab("view");
    const CtStripButton* const pZoom = strip().get_button("zoom_in");
    ASSERT_TRUE(pZoom and pZoom->menu());
    EXPECT_EQ(QToolButton::MenuButtonPopup, pZoom->popupMode());
    const QList<CtStripButton*> copies = strip().get_page("view")->findChildren<CtStripButton*>("copy_rich");
    ASSERT_EQ(1, copies.size());
    EXPECT_FALSE(copies.front()->menu());
    const CtStripButton* const pMine = strip().get_button("My_Things");
    ASSERT_TRUE(pMine and pMine->menu());
    EXPECT_EQ("My_Things", pMine->text());
    EXPECT_EQ(QToolButton::InstantPopup, pMine->popupMode());
    EXPECT_FALSE(pMine->icon().isNull());
    Q_EMIT pMine->menu()->aboutToShow();
    ASSERT_EQ(3, pMine->menu()->actions().size());
    ASSERT_TRUE(pMine->menu()->actions()[1]->menu());
    EXPECT_EQ("ct_about", pMine->menu()->actions()[1]->menu()->actions().front()->objectName());
    EXPECT_EQ("Move to 'b'", pMine->menu()->actions()[2]->text());
    // without entries there is nothing to open
    for (const char* id : {"Empty", "Unknown"}) EXPECT_FALSE(strip().get_button(id)) << id;
    ASSERT_TRUE(strip().get_button("zoom_out"));
    EXPECT_FALSE(strip().get_button("zoom_out")->menu());
    // a button for a favourite place
    CtTreeStore& store = _pWin->get_tree_store();
    CtTreeIter moved = store.get_node_from_node_name("e");
    ASSERT_TRUE(moved and strip().get_button("move_to_parent:b"));
    const int64_t nodeId = moved.get_node_id();
    ASSERT_NE("b", moved.parent().get_node_name().raw());
    _pWin->get_tree_view().set_cursor_safe(moved);
    strip().get_button("move_to_parent:b")->click();
    QApplication::processEvents();
    EXPECT_EQ("b", store.get_node_from_node_id(nodeId).parent().get_node_name().raw());
}

// What can be done without changing the page
TEST_F(StripFormatTest, CopyHasAMenuInAReadOnlyPage)
{
    _pWin->get_ct_actions()->node_toggle_read_only();
    for (const auto& [id, isEnabled] : {std::pair{"copy_rich", true}, std::pair{"cut_rich", false}, std::pair{"paste_rich", false}}) {
        QMenu* const pMenu = strip().get_button(id)->menu();
        ASSERT_TRUE(pMenu) << id;
        Q_EMIT pMenu->aboutToShow();
        for (const QAction* pAction : pMenu->actions()) EXPECT_EQ(isEnabled, pAction->isEnabled()) << pAction->objectName().toStdString();
    }
    _pWin->get_ct_actions()->node_toggle_read_only();
    cursor(0, 3);
    QMenu* const pMenu = strip().get_button("copy_rich")->menu();
    Q_EMIT pMenu->aboutToShow();
    pMenu->actions()[1]->trigger();
    EXPECT_EQ(3, QApplication::clipboard()->text().size());
    EXPECT_FALSE(QApplication::clipboard()->mimeData()->hasHtml());
}

TEST_F(StripFormatTest, ReadOnly)
{
    const auto f_is_read_only = [this]() { return _pWin->curr_tree_iter().get_node_read_only(); };
    ASSERT_FALSE(f_is_read_only());
    click("tree_node_toggle_ro");
    EXPECT_TRUE(f_is_read_only());
    EXPECT_TRUE(becomes_on("tree_node_toggle_ro", true));
    CtTreeIter other = _pWin->get_tree_store().get_ct_iter_first();
    if (other == _pWin->curr_tree_iter()) ++other;
    ASSERT_TRUE(other);
    const CtTreeIter first = _pWin->curr_tree_iter();
    _pWin->get_tree_view().set_cursor_safe(other);
    EXPECT_TRUE(becomes_on("tree_node_toggle_ro", other.get_node_read_only()));
    _pWin->get_tree_view().set_cursor_safe(first);
    EXPECT_TRUE(becomes_on("tree_node_toggle_ro", true));
    click("tree_node_toggle_ro");
    EXPECT_FALSE(f_is_read_only());
    EXPECT_TRUE(becomes_on("tree_node_toggle_ro", false));
}

// A click on the arrow opens the menu wherever the arrow is drawn, and one on the icon or the name does not
TEST_F(ToolStripTest, ArrowsOpenTheirMenus)
{
    int count{0};
    for (const char* tab : {"home", "insert", "nodes", "view"}) {
        strip().set_current_tab(tab);
        QApplication::processEvents();
        for (CtStripButton* pButton : strip().findChildren<CtStripButton*>()) {
            if (not pButton->isVisible() or not pButton->isEnabled() or not pButton->menu() or QToolButton::MenuButtonPopup != pButton->popupMode()) continue;
            ++count;
            const std::string id = pButton->objectName().toStdString() + " of " + tab;
            // the arrow is what is painted beside the icon
            const int content = pButton->iconSize().width() + 12;
            const int icon = (pButton->width() - content) / 2;
            const int y = pButton->is_label_visible() ? 5 + pButton->iconSize().height() / 2 : pButton->height() / 2;
            const auto f_opens = [&](const QPoint& pos) {
                bool isOpen{false};
                QTimer::singleShot(0, pButton, [&]() { isOpen = pButton->menu()->isVisible(); pButton->menu()->close(); });
                QTest::mousePress(pButton, Qt::LeftButton, Qt::NoModifier, pos);
                QApplication::processEvents();
                // outside of the button nothing is done
                QTest::mouseRelease(pButton, Qt::LeftButton, Qt::NoModifier, QPoint{-50, -50});
                return isOpen;
            };
            for (int x = icon + pButton->iconSize().width() + 1; x < pButton->width() - 1; x += 3) EXPECT_TRUE(f_opens(QPoint{x, y})) << id << " " << x;
            EXPECT_FALSE(f_opens(QPoint{icon + pButton->iconSize().width() / 2, y})) << id;
            if (pButton->is_label_visible()) {
                for (const int x : {5, pButton->width() / 2, pButton->width() - 5}) EXPECT_FALSE(f_opens(QPoint{x, pButton->height() - 6})) << id << " " << x;
            }
        }
    }
    EXPECT_GE(count, 5); // Undo or Redo may have nothing to do
}

// Under the mouse, the part that a click uses is darker: the button or its arrow
TEST_F(ToolStripTest, TheTwoPartsOfAButtonWithAnArrow)
{
    strip().set_current_tab("nodes");
    QApplication::processEvents();
    const auto f_lightness = [](CtStripButton* pButton, const QPoint& mouse, const QPoint& at) {
        const QPointF global = pButton->mapToGlobal(QPointF{mouse});
        QEnterEvent enter{QPointF{mouse}, QPointF{mouse}, global};
        QApplication::sendEvent(pButton, &enter);
        pButton->setAttribute(Qt::WA_UnderMouse, true);
        const QColor ret = pButton->grab().toImage().pixelColor(at);
        pButton->setAttribute(Qt::WA_UnderMouse, false);
        return ret.lightness();
    };
    CtStripButton* const pDuplicate = strip().get_button("tree_dup_node");
    const QPoint inArrow{pDuplicate->width() - 6, 6};
    const QPoint inButton{6, 6};
    ASSERT_TRUE(pDuplicate->arrow_area().contains(inArrow) and not pDuplicate->arrow_area().contains(inButton));
    EXPECT_LT(f_lightness(pDuplicate, inArrow, inArrow), f_lightness(pDuplicate, inButton, inArrow));
    EXPECT_LT(f_lightness(pDuplicate, inButton, inButton), f_lightness(pDuplicate, inArrow, inButton));
    // this one opens its menu everywhere
    CtStripButton* const pMove = strip().get_button("TreeMoveSubMenu");
    const QPoint right{pMove->width() - 6, 6};
    EXPECT_TRUE(pMove->arrow_area().isNull());
    EXPECT_EQ(f_lightness(pMove, right, inButton), f_lightness(pMove, right, right));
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
        _pConfig->themeOwnColours[0] = {{"tree_text", text}, {"tree_background", background},
                                        {"tree_selected_text", selectedText}, {"tree_selected_background", selectedBackground}};
        _pTree->apply_config();
    };
    for (const bool isDark : {false, true}) {
        CtIcons::set_dark(isDark);
        f_colours("#2020c0", "#ffffff", "#c02020", "#ffffff");
        EXPECT_TRUE(f_has("#2020c0")) << isDark;
        f_colours("#e0e040", "#222222", "#40e0e0", "#333333");
        EXPECT_TRUE(f_has("#e0e040")) << isDark;
    }
    _pTree->set_cursor_safe(node(_other));
    EXPECT_TRUE(f_has("#40e0e0"));
    EXPECT_FALSE(f_has("#e0e040"));
    CtIcons::set_dark(false);
    _pConfig->themeOwnColours[0].clear();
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

// The lines are aligned in the window. Only Justify needs lines that wrap
TEST_F(StripFormatTest, AlignmentAndWrap)
{
    const auto f_wrap = [this](const bool wrap) {
        ASSERT_NE(wrap, _pWin->curr_tree_iter().get_node_line_wrap());
        click("tree_node_toggle_wrap");
        EXPECT_EQ(wrap, _pWin->curr_tree_iter().get_node_line_wrap());
        EXPECT_EQ(wrap, QTextEdit::NoWrap != _pWin->get_text_view().lineWrapMode());
        EXPECT_TRUE(becomes_on("tree_node_toggle_wrap", wrap));
    };
    const auto f_expect = [&](const bool canFill) {
        EXPECT_TRUE(QTest::qWaitFor([&]() { return canFill == strip().get_button("fmt_justify_fill")->isEnabled(); }, 1000));
        EXPECT_EQ(canFill, _pWin->get_ct_menu().find_action("fmt_justify_fill")->pAction->isEnabled());
        for (const char* id : {"fmt_justify_left", "fmt_justify_center", "fmt_justify_right", "fmt_justify_fill"}) {
            const bool isAllowed = canFill or std::string{"fmt_justify_fill"} != id;
            CtStripButton* const pButton = strip().get_button(id);
            EXPECT_EQ(isAllowed, pButton->isEnabled()) << id;
            // the hover, that Qt also shows for a button that is disabled
            QHelpEvent event{QEvent::ToolTip, QPoint{5, 5}, pButton->mapToGlobal(QPoint{5, 5})};
            QApplication::sendEvent(pButton, &event);
            EXPECT_EQ(isAllowed, not QToolTip::text().contains("Wrap Lines")) << id;
            EXPECT_TRUE(QToolTip::text().startsWith(_pWin->get_ct_menu().find_action(id)->pAction->toolTip())) << id;
        }
        QToolTip::hideText();
    };
    if (_pWin->curr_tree_iter().get_node_line_wrap()) f_wrap(false);
    f_expect(false);
    // the line goes to the right of the window, the button shows it, and it can go back
    CtTextView& view = _pWin->get_text_view();
    cursor(1);
    const int left = view.cursorRect().left();
    click("fmt_justify_right");
    EXPECT_TRUE(becomes_on("fmt_justify_right", true));
    EXPECT_GT(view.cursorRect().left(), left + 50);
    EXPECT_LT(view.cursorRect().left(), view.viewport()->width());
    click("fmt_justify_left");
    EXPECT_TRUE(becomes_on("fmt_justify_left", true));
    EXPECT_EQ(left, view.cursorRect().left());

    f_wrap(true);
    f_expect(true);
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_FALSE(_pWin->curr_tree_iter().get_node_line_wrap());
    f_expect(false);
    // the lines of a cell always wrap, and the button is for the page
    CtTableRich* pTable = insert_rich_table(_pWin, {{{}, {}}}, 100, 14);
    ASSERT_TRUE(pTable);
    pTable->get_cell_view(0, 0)->setFocus();
    f_expect(true);
    f_wrap(true);
    EXPECT_TRUE(pTable->get_cell_view(0, 0)->hasFocus());
    f_wrap(false);
    f_expect(true);
    view.setFocus();
    f_expect(false);
}

TEST_F(StripFormatTest, CaseHasAMenu)
{
    CtStripButton* const pCase = strip().get_button("ChangeCaseSubMenu");
    ASSERT_TRUE(pCase and pCase->menu());
    EXPECT_EQ(QToolButton::InstantPopup, pCase->popupMode());
    _pBuffer->set_text("Some Words");
    for (const auto& [id, expected] : {std::pair{"case_up", "SOME Words"}, std::pair{"case_down", "some Words"}}) {
        cursor(0, 4);
        Q_EMIT pCase->menu()->aboutToShow();
        EXPECT_EQ(2, pCase->menu()->actions().size());
        pCase->menu()->findChild<QAction*>(id)->trigger();
        EXPECT_EQ(expected, _pBuffer->get_text().toStdString()) << id;
    }
}

// The last entry of the styles asks for the language. The list goes on showing the style of the text
TEST_F(StripFormatTest, CodeIsInTheListOfStyles)
{
    auto pStyle = strip().findChild<QComboBox*>("strip_style");
    ASSERT_TRUE(pStyle);
    _pBuffer->set_text("int x = 1;");
    cursor(0, 10);
    strip().update_states();
    EXPECT_EQ("Normal", style());
    const int last = pStyle->count() - 1;
    EXPECT_EQ("Code...", pStyle->itemText(last));
    bool hasAsked{false};
    CtDialogs::set_no_gui(false);
    QTimer::singleShot(50, [&]() {
        CtDialogs::set_no_gui(true);
        auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        hasAsked = pDialog;
        EXPECT_EQ("Normal", style());
        if (pDialog) pDialog->accept();
    });
    pStyle->setCurrentIndex(last);
    Q_EMIT pStyle->activated(last);
    CtDialogs::set_no_gui(true);
    EXPECT_TRUE(hasAsked);
    EXPECT_EQ("Normal", style());
    EXPECT_FALSE(_pBuffer->get_iter_at_offset(1).get_attributes().empty()); // at least the font of the code
    EXPECT_EQ("int x = 1;", _pBuffer->get_text().toStdString());
}

// The text that is at the top of the window stays there
TEST_F(StripFormatTest, WrapKeepsThePlace)
{
    if (_pWin->curr_tree_iter().get_node_line_wrap()) click("tree_node_toggle_wrap");
    CtString text;
    for (int i = 0; i < 200; ++i) text += "line" + std::to_string(i) + str::repeat(" a line longer than the window", 20) + "\n";
    _pBuffer->set_text(text);
    CtTextView& view = _pWin->get_text_view();
    view.finish_layout();
    view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum() / 2);
    const auto f_top = [&view]() { return view.cursorForPosition(QPoint{0, 0}).block().blockNumber(); };
    const int top = f_top();
    ASSERT_GT(top, 50);
    for (const bool wrap : {true, false}) {
        click("tree_node_toggle_wrap");
        EXPECT_EQ(wrap, QTextEdit::NoWrap != view.lineWrapMode());
        EXPECT_EQ(top, f_top());
    }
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
    // Up to heading 4. A page of CherryTree may have the other two, that say what they are
    EXPECT_GE(pStyle->findText("Heading 4"), 0);
    EXPECT_EQ(-1, pStyle->findText("Heading 5"));
    _pWin->get_ct_actions()->set_text_scale("h5");
    strip().update_states();
    EXPECT_EQ("h5", f_scale(9));
    EXPECT_EQ("", style());
    EXPECT_EQ("Heading 5", pStyle->placeholderText());
    f_choose("Heading 2");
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

TEST_F(StripFormatTest, Spelling)
{
    CtConfig* const pConfig = _pWin->get_ct_config();
    const bool before = pConfig->enableSpellCheck;
    ASSERT_TRUE(strip().get_button("spellcheck_toggle"));
    for (int i = 0; i < 2; ++i) {
        const bool now = not pConfig->enableSpellCheck;
        click("spellcheck_toggle");
        EXPECT_EQ(now, pConfig->enableSpellCheck);
        EXPECT_TRUE(becomes_on("spellcheck_toggle", now));
    }
    EXPECT_EQ(before, pConfig->enableSpellCheck);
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
    void wait_for_save() {
        QTest::qWait(500);
        QApplication::processEvents(); // a computer that was busy meanwhile has not run the timer yet
    }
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
    // the dates, only to read
    table()->setTsCreation(1700000000);
    table()->setTsLastSave(0);
    strip().update_states();
    const QStringList dates = control<QLabel>("strip_table_dates")->text().split('\n');
    ASSERT_EQ(2, dates.size());
    EXPECT_TRUE(dates[0].startsWith("Created: ") and dates[0].contains("2023")) << dates[0].toStdString();
    EXPECT_EQ("Modified: —", dates[1]);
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

TEST_F(StripPictureTest, Crop)
{
    insert(_pWin->curr_buffer(), OFFSET);
    const QImage first = image_of(picture());
    picture()->set_display_size(600, 200); // twice as big on the page
    // a double click opens the tab
    QTest::mouseClick(picture(), Qt::LeftButton);
    QTest::mouseDClick(picture(), Qt::LeftButton);
    EXPECT_EQ("picture", strip().get_current_tab());
    ASSERT_TRUE(QTest::qWaitFor([this]() { return 600 == picture()->width(); }, 1000));
    click("strip_picture_crop");
    CtImageCrop* pCrop = CtImageCrop::of(picture());
    ASSERT_TRUE(pCrop);
    EXPECT_TRUE(tab_becomes("picture", true));
    EXPECT_TRUE(QTest::qWaitFor([this]() { return is_on("strip_picture_crop"); }, 1000));
    auto pBar = _pWin->get_text_view().findChild<QWidget*>("image_crop_bar");
    ASSERT_TRUE(pBar);
    EXPECT_TRUE(pBar->isVisible());
    EXPECT_EQ((QRect{0, 0, 300, 100}), pCrop->get_crop());
    const auto f_drag = [&pCrop](const QPoint& from, const QPoint& to) {
        QTest::mousePress(pCrop, Qt::LeftButton, {}, from);
        QTest::mouseMove(pCrop, (from + to) / 2);
        QMouseEvent move{QEvent::MouseMove, QPointF{to}, QPointF{pCrop->mapToGlobal(to)}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(pCrop, &move);
        QTest::mouseRelease(pCrop, Qt::LeftButton, {}, to);
    };
    // A new frame, its corner, and the frame itself
    f_drag(QPoint{100, 40}, QPoint{300, 160});
    EXPECT_EQ((QRect{50, 20, 100, 60}), pCrop->get_crop());
    f_drag(QPoint{300, 160}, QPoint{400, 180});
    EXPECT_EQ((QRect{50, 20, 150, 70}), pCrop->get_crop());
    f_drag(QPoint{250, 100}, QPoint{270, 120});
    EXPECT_EQ((QRect{60, 30, 150, 70}), pCrop->get_crop());
    EXPECT_EQ("300 × 140", pBar->findChild<QLabel*>("image_crop_size")->text());
    // What is typed does not take the place of the picture
    QTest::keyClicks(&_pWin->get_text_view(), "abc");
    QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Delete);
    ASSERT_TRUE(picture());
    EXPECT_EQ(0u, undos());
    QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Return);
    ASSERT_TRUE(QTest::qWaitFor([this]() { return picture() and QSize{150, 70} == picture()->get_orig_size(); }, 1000));
    EXPECT_EQ((QSize{300, 140}), picture()->get_display_size());
    EXPECT_EQ(first.copy(QRect{60, 30, 150, 70}), image_of(picture()));
    EXPECT_FALSE(CtImageCrop::of(picture()));
    EXPECT_FALSE(is_on("strip_picture_crop"));
    EXPECT_EQ("picture", strip().get_current_tab());
    EXPECT_EQ(1u, undos());
    _pWin->get_ct_actions()->requested_step_back();
    EXPECT_EQ(first, image_of(picture()));
    EXPECT_EQ((QSize{600, 200}), picture()->get_display_size());
}

// Each button with the name Crop cuts the picture, also when the lower one is over a picture that is higher than the page
TEST_F(StripPictureTest, CropWithEachButton)
{
    insert(_pWin->curr_buffer(), OFFSET);
    const QImage first = image_of(picture());
    for (const bool isOfStrip : {true, false}) {
        SCOPED_TRACE(isOfStrip);
        picture()->set_display_size(600, 3000);
        ASSERT_TRUE(QTest::qWaitFor([this]() { return 3000 <= picture()->height(); }, 1000));
        click_picture(picture());
        click("strip_picture_crop");
        CtImageCrop* const pCrop = CtImageCrop::of(picture());
        ASSERT_TRUE(pCrop);
        QTest::mousePress(pCrop, Qt::LeftButton, {}, QPoint{100, 300});
        QMouseEvent move{QEvent::MouseMove, QPointF{300, 1500}, QPointF{pCrop->mapToGlobal(QPoint{300, 1500})}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(pCrop, &move);
        QTest::mouseRelease(pCrop, Qt::LeftButton, {}, QPoint{300, 1500});
        EXPECT_EQ((QRect{50, 10, 100, 40}), pCrop->get_crop());
        if (isOfStrip) click("strip_picture_crop");
        else {
            QApplication::processEvents();
            QPushButton* const pButton = _pWin->get_text_view().findChild<QWidget*>("image_crop_bar")->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            const QPoint middle = pButton->mapTo(_pWin, pButton->rect().center());
            ASSERT_EQ(pButton, _pWin->childAt(middle)); // what the mouse finds there
            QTest::mouseClick(pButton, Qt::LeftButton);
        }
        ASSERT_TRUE(QTest::qWaitFor([this]() { return picture() and QSize{100, 40} == picture()->get_orig_size(); }, 1000));
        EXPECT_EQ(first.copy(QRect{50, 10, 100, 40}), image_of(picture()));
        EXPECT_EQ(1u, undos());
        _pWin->get_ct_actions()->requested_step_back();
        EXPECT_EQ(first, image_of(picture()));
        EXPECT_EQ(0u, undos());
    }
}

// Each way of leaving it as it was
TEST_F(StripPictureTest, CropIsCancelled)
{
    insert(_pWin->curr_buffer(), OFFSET);
    const QImage first = image_of(picture());
    const std::vector<std::function<void()>> ways{
        [this]() { QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Escape); },
        [this]() { click("strip_picture_crop"); }, // all of the picture
        [this]() { _pWin->get_text_view().findChild<QWidget*>("image_crop_bar")->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click(); },
        [this]() { _pWin->curr_buffer()->place_cursor(_pWin->curr_buffer()->get_iter_at_offset(0)); },
        [this]() { QTest::keyClick(&_pWin->get_text_view(), Qt::Key_Return); }, // all of the picture
    };
    for (size_t i = 0u; i < ways.size(); ++i) {
        SCOPED_TRACE(i);
        click_picture(picture());
        click("strip_picture_crop");
        ASSERT_TRUE(CtImageCrop::of(picture()));
        ways[i]();
        EXPECT_TRUE(QTest::qWaitFor([this]() { return not CtImageCrop::of(picture()) and not _pWin->get_text_view().findChild<QWidget*>("image_crop_bar"); }, 1000));
        EXPECT_EQ(first, image_of(picture()));
        EXPECT_EQ(0u, undos());
    }
    // the page is another one, and the picture goes away
    click_picture(picture());
    click("strip_picture_crop");
    CtTreeIter second = _pWin->curr_tree_iter();
    ++second;
    _pWin->get_tree_view().set_cursor_safe(second);
    EXPECT_TRUE(QTest::qWaitFor([this]() { return not _pWin->get_text_view().findChild<QWidget*>("image_crop_bar"); }, 1000));
}

TEST_F(StripPictureTest, CropInATableCell)
{
    CtTableRich* const pTable = insert_rich_table(_pWin, {{{}, {}}, {{}, {}}}, 400, 9);
    ASSERT_TRUE(pTable);
    pTable->get_cell_buffer(1, 1)->insert_at_cursor("ab");
    insert(pTable->get_cell_buffer(1, 1), 1);
    const auto f_picture = [this]() {
        const auto pTableNow = dynamic_cast<CtTableRich*>(get_anchored_widget(_pWin->curr_buffer()->get_iter_at_offset(9)));
        return pTableNow ? picture_of(pTableNow->get_cell_buffer(1, 1), 1) : nullptr;
    };
    for (const bool isOfStrip : {true, false}) {
        SCOPED_TRACE(isOfStrip);
        click_picture(f_picture());
        strip().set_current_tab("picture");
        click("strip_picture_crop");
        CtImageCrop* const pCrop = CtImageCrop::of(f_picture());
        ASSERT_TRUE(pCrop);
        auto pBar = _pWin->get_text_view().findChild<QWidget*>("image_crop_bar");
        ASSERT_TRUE(pBar);
        QTest::mousePress(pCrop, Qt::LeftButton, {}, QPoint{100, 20});
        QMouseEvent move{QEvent::MouseMove, QPointF{200, 80}, QPointF{pCrop->mapToGlobal(QPoint{200, 80})}, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(pCrop, &move);
        QTest::mouseRelease(pCrop, Qt::LeftButton, {}, QPoint{200, 80});
        QTest::qWait(400); // as long as a person takes to reach the button
        ASSERT_EQ(pCrop, CtImageCrop::of(f_picture()));
        // a person holds the button for a moment
        QWidget* const pButton = isOfStrip ? static_cast<QWidget*>(control<CtStripButton>("strip_picture_crop")) : pBar->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        QTest::mousePress(pButton, Qt::LeftButton);
        QTest::qWait(150);
        ASSERT_EQ(pCrop, CtImageCrop::of(f_picture()));
        QTest::mouseRelease(pButton, Qt::LeftButton);
        EXPECT_TRUE(QTest::qWaitFor([&f_picture]() { return f_picture() and QSize{100, 60} == f_picture()->get_display_size(); }, 1000));
        EXPECT_TRUE(has_tab("picture"));
        EXPECT_EQ(1u, undos());
        _pWin->get_ct_actions()->requested_step_back();
        ASSERT_TRUE(f_picture());
        EXPECT_EQ((QSize{300, 100}), f_picture()->get_display_size());
        QTest::qWait(300); // the page is laid out again
    }
}

// The size as a part of the original one
TEST_F(StripPictureTest, SizeInPercentage)
{
    insert(_pWin->curr_buffer(), OFFSET);
    click_picture(picture());
    strip().set_current_tab("picture");
    auto pUnit = control<CtChoiceBar>("strip_picture_unit");
    ASSERT_TRUE(pUnit);
    EXPECT_EQ(0, pUnit->get_chosen());
    EXPECT_EQ("300", number("strip_picture_width")->text());
    QTest::mouseClick(pUnit->get_button(1), Qt::LeftButton);
    EXPECT_FALSE(_pWin->get_ct_config()->imageSizeUnitPixels);
    EXPECT_EQ("100%", number("strip_picture_width")->text());
    EXPECT_EQ("100%", number("strip_picture_height")->text());
    EXPECT_EQ(0u, undos());
    // the other one goes with it
    type("strip_picture_width", "50");
    EXPECT_EQ("50%", number("strip_picture_height")->text());
    press(Qt::Key_Return, Qt::NoModifier);
    EXPECT_EQ((QSize{150, 50}), picture()->get_display_size());
    EXPECT_EQ(1u, undos());
    // with a point or a comma
    for (const char* text : {"33.5", "33,5"}) {
        type("strip_picture_width", "80");
        type("strip_picture_width", text);
        wait_for_save();
        EXPECT_EQ((QSize{101, 34}), picture()->get_display_size()) << text;
    }
    strip().update_states();
    number("strip_picture_height")->stepUp(); // one per cent
    EXPECT_EQ("35%", number("strip_picture_width")->text()); // from 34 of 100
    wait_for_save();
    // on its own
    click("strip_picture_keep_shape");
    type("strip_picture_height", "200");
    press(Qt::Key_Return, Qt::NoModifier);
    EXPECT_EQ(200, picture()->get_display_size().height());
    EXPECT_EQ("35%", number("strip_picture_width")->text());
    click("strip_picture_keep_shape");
    // Again in pixels. What waits is saved before
    type("strip_picture_height", "100");
    QTest::mouseClick(pUnit->get_button(0), Qt::LeftButton);
    EXPECT_EQ(100, picture()->get_display_size().height());
    EXPECT_EQ("100", number("strip_picture_height")->text());
    EXPECT_EQ("53", number("strip_picture_width")->text());
    EXPECT_TRUE(_pWin->get_ct_config()->imageSizeUnitPixels);
}

TEST_F(StripPictureTest, DatesOfTheNode)
{
    CtTreeIter treeIter = _pWin->curr_tree_iter();
    strip().set_current_tab("nodes");
    strip().update_states();
    auto pDates = control<QLabel>("strip_node_dates");
    ASSERT_TRUE(pDates);
    const CtString& format = _pWin->get_ct_config()->timestampFormat;
    EXPECT_EQ(CtDialogs::dates_text(treeIter.get_node_creating_time(), treeIter.get_node_modification_time(), format), pDates->text());
    // of the node that is open
    CtTreeIter second = treeIter;
    ++second;
    treeIter.set_node_modification_time(1700000000);
    strip().update_states();
    EXPECT_TRUE(pDates->text().contains(QString{str::time_format(format, 1700000000)})) << pDates->text().toStdString();
    _pWin->get_tree_view().set_cursor_safe(second);
    EXPECT_TRUE(QTest::qWaitFor([&]() { return pDates->text() == CtDialogs::dates_text(second.get_node_creating_time(), second.get_node_modification_time(), format); }, 1000));
}

// At the end of the strip, or in a small window when there is no room
TEST_F(StripPictureTest, Information)
{
    insert(_pWin->curr_buffer(), OFFSET);
    picture()->setTsCreation(1700000000);
    picture()->set_display_size(150, 50);
    click_picture(picture());
    strip().set_current_tab("picture");
    _pWin->resize(2200, 800);
    CtStripPage* const pPage = strip().get_page("picture");
    ASSERT_TRUE(QTest::qWaitFor([pPage]() { return pPage->width() > 2000; }, 2000));
    auto pAbout = control<QLabel>("strip_picture_about"), pDates = control<QLabel>("strip_picture_dates");
    ASSERT_TRUE(pAbout and pDates);
    EXPECT_TRUE(pAbout->text().startsWith("Original Size: 300 × 100")) << pAbout->text().toStdString();
    if (control<CtStripButton>("img_ocr")) {
        EXPECT_TRUE(pAbout->text().endsWith("\nOCR: Not scanned")) << pAbout->text().toStdString();
        picture()->set_ocr_text("some words");
        strip().update_states();
        EXPECT_TRUE(pAbout->text().endsWith("\nOCR: Scanned")) << pAbout->text().toStdString();
    }
    EXPECT_TRUE(pDates->text().startsWith("Created: ") and pDates->text().contains("2023")) << pDates->text().toStdString();
    QApplication::processEvents();
    EXPECT_TRUE(pDates->isVisible());
    EXPECT_GE(pDates->width(), pDates->sizeHint().width());
    EXPECT_GT(pDates->mapTo(pPage, QPoint{pDates->width(), 0}).x(), pPage->width() - 40);
    // It goes before the names of the buttons
    CtStripGroup* const pGroup = pPage->get_groups().back();
    int needed = 0;
    for (const CtStripGroup* pOther : pPage->get_groups()) needed += pOther == pGroup ? 0 : pOther->width_of(CtStripGroup::State::Labels);
    _pWin->resize(needed + pGroup->width_of(CtStripGroup::State::Closed) + 60, 800);
    EXPECT_TRUE(QTest::qWaitFor([pGroup]() { return CtStripGroup::State::Closed == pGroup->get_state(); }, 2000));
    EXPECT_EQ(CtStripGroup::State::Closed, pGroup->get_state());
    for (const CtStripGroup* pOther : pPage->get_groups()) {
        if (pOther == pGroup) continue;
        EXPECT_EQ(CtStripGroup::State::Labels, pOther->get_state());
    }
    pGroup->open_popup();
    EXPECT_TRUE(pDates->isVisible());
    pGroup->close_popup();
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
    std::set<std::string> expected{"img_copy", "img_save"}; // and what changes nothing in the page
    if (control<CtStripButton>("strip_picture_show_text")) expected.insert("strip_picture_show_text");
    EXPECT_EQ(expected, canBeUsed);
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

// It changes nothing in the page
TEST_F(StripPictureTest, TextShownInAReadOnlyPage)
{
    if (not control<CtStripButton>("strip_picture_show_text")) GTEST_SKIP() << "without the reading of text";
    insert(_pWin->curr_buffer(), OFFSET);
    picture()->set_ocr_text("some words");
    picture()->set_ocr_boxes("300,100;0,10,1,1,50,1,50,20,1,20");
    _pWin->curr_tree_iter().set_node_read_only(true);
    click_picture(picture());
    strip().update_states();
    EXPECT_FALSE(control<CtStripButton>("strip_picture_right")->isEnabled());
    ASSERT_TRUE(control<CtStripButton>("strip_picture_show_text")->isEnabled());
    click("strip_picture_show_text");
    EXPECT_TRUE(is_on("strip_picture_show_text"));
    EXPECT_GE(picture()->get_highlight_display_y(), 0);
}

// The question is about the whole name, with the extension that is added
// The data of a picture stays as it is when it cannot be read: a part of it is missing, it is of another kind, or it is too large for the memory
TEST_F(StripPictureTest, ThatCannotBeRead)
{
    const int limit = QImageReader::allocationLimit();
    const auto guard = scope_guard([limit](void*) { QImageReader::setAllocationLimit(limit); });
    const std::string png = pixbuf(900, 600)->to_png();
    for (const auto& [name, data] : std::vector<std::pair<const char*, std::string>>{
            {"damaged", png.substr(0, 40)}, {"another kind", "no picture"}, {"large", png}, {"empty", ""}}) {
        SCOPED_TRACE(name);
        QImageReader::setAllocationLimit(1);
        _pWin->curr_buffer()->set_text("one two three");
        CtWidgetDesc desc = CtImagePng::make_desc(CtPixbufPtr{});
        desc.contentData = CtBase64::encode(data);
        desc.setProperty("display_width", "90");
        desc.setProperty("display_height", "60");
        (void)insertObject(_pWin->curr_buffer(), _pWin->curr_buffer()->get_iter_at_offset(OFFSET), desc);
        QApplication::processEvents();
        ASSERT_TRUE(picture());
        ASSERT_FALSE(picture()->get_orig_pixbuf());
        const std::string content = picture()->to_widget_desc(0).getContent();
        ASSERT_EQ(CtBase64::encode(data), content);
        click_picture(picture());
        const size_t steps = undos();
        for (const char* const button : {"strip_picture_right", "strip_picture_left", "strip_picture_across", "strip_picture_down", "strip_picture_crop"}) {
            SCOPED_TRACE(button);
            click(button);
            ASSERT_TRUE(picture());
            EXPECT_EQ(content, picture()->to_widget_desc(0).getContent());
            EXPECT_EQ((QSize{90, 60}), picture()->get_display_size());
            EXPECT_EQ(steps, undos());
            EXPECT_EQ(nullptr, QApplication::overrideCursor());
        }
        // The size is no part of the data
        _pWin->get_ct_actions()->curr_image_anchor = picture();
        _pWin->get_ct_actions()->image_set_size(QSize{45, 30});
        ASSERT_TRUE(picture());
        EXPECT_EQ(content, picture()->to_widget_desc(0).getContent());
        EXPECT_EQ((QSize{45, 30}), picture()->get_display_size());
        EXPECT_EQ(steps + 1, undos());
        _pWin->get_ct_actions()->requested_step_back();
        ASSERT_TRUE(picture());
        EXPECT_EQ(content, picture()->to_widget_desc(0).getContent());
        EXPECT_EQ((QSize{90, 60}), picture()->get_display_size());
    }
}

// More than Qt reads without the limit of the program
TEST_F(StripPictureTest, VeryLarge)
{
    const auto f_insert = [this](const QSize& size) {
        _pWin->curr_buffer()->set_text("one two three");
        QImage image = large_image(size);
        for (int y = 0; y < image.height() / 2; ++y) std::memset(image.scanLine(y), 0, static_cast<size_t>(image.bytesPerLine() / 2)); // one black corner
        CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(image));
        desc.setProperty("display_width", "90");
        desc.setProperty("display_height", "80");
        (void)insertObject(_pWin->curr_buffer(), _pWin->curr_buffer()->get_iter_at_offset(OFFSET), desc);
        QApplication::processEvents();
    };
    f_insert(QSize{9000, 8000});
    ASSERT_TRUE(picture() and picture()->get_orig_pixbuf());
    const auto f_corner = [this]() {
        const QImage shown = picture()->grab(picture()->get_picture_rect()).toImage();
        std::string ret;
        for (const QPoint& pos : {QPoint{shown.width() / 4, shown.height() / 4}, QPoint{shown.width() * 3 / 4, shown.height() / 4},
                                  QPoint{shown.width() / 4, shown.height() * 3 / 4}, QPoint{shown.width() * 3 / 4, shown.height() * 3 / 4}}) {
            ret += qGray(shown.pixel(pos)) < 100 ? 'x' : '.';
        }
        return ret;
    };
    _pWin->get_text_view().setFocus();
    EXPECT_EQ("x...", f_corner());
    click_picture(picture());
    const std::string content = picture()->to_widget_desc(0).getContent();
    for (const auto& [button, size] : std::vector<std::pair<const char*, QSize>>{
            {"strip_picture_right", {8000, 9000}}, {"strip_picture_across", {8000, 9000}}, {"strip_picture_down", {8000, 9000}}, {"strip_picture_left", {9000, 8000}}}) {
        SCOPED_TRACE(button);
        const std::string before = picture()->to_widget_desc(0).getContent();
        click(button);
        ASSERT_TRUE(picture());
        EXPECT_EQ(size, picture()->get_orig_size());
        EXPECT_NE(before, picture()->to_widget_desc(0).getContent());
        ASSERT_TRUE(picture()->get_orig_pixbuf());
        click_picture(picture());
    }
    _pWin->get_ct_actions()->curr_image_anchor = picture();
    _pWin->get_ct_actions()->image_set_size(QSize{45, 40});
    _pWin->get_ct_actions()->image_crop();
    ASSERT_TRUE(CtImageCrop::of(picture()));
    QTest::mousePress(CtImageCrop::of(picture()), Qt::LeftButton, Qt::NoModifier, QPoint{1, 20});
    QTest::mouseMove(CtImageCrop::of(picture()), QPoint{20, 20});
    QTest::mouseRelease(CtImageCrop::of(picture()), Qt::LeftButton, Qt::NoModifier, QPoint{20, 20});
    _pWin->get_ct_actions()->image_crop();
    QApplication::processEvents();
    ASSERT_TRUE(picture());
    EXPECT_LT(picture()->get_orig_size().width(), 9000);
    EXPECT_EQ(8000, picture()->get_orig_size().height());
    for (int i = 0; i < 6; ++i) _pWin->get_ct_actions()->requested_step_back();
    ASSERT_TRUE(picture());
    EXPECT_EQ(content, picture()->to_widget_desc(0).getContent());
    // The program has a limit of its own
    f_insert(QSize{17000, 17000});
    EXPECT_EQ((QSize{17000, 17000}), picture()->get_orig_size());
    EXPECT_FALSE(picture()->get_orig_pixbuf());
}

#ifdef HAS_LITTLE_MEMORY
// Whatever there is no memory for, the picture is changed or it stays as it is
TEST_F(StripPictureTest, NotEnoughMemory)
{
    CtWidgetDesc desc = CtImagePng::make_desc(CtPixbuf::create(noise_image(600, 400)));
    desc.setProperty("display_width", "90");
    desc.setProperty("display_height", "60");
    desc.setProperty("ocr_text", "words");
    const std::string content = desc.getContent();
    const auto f_insert = [&]() {
        _pWin->curr_buffer()->set_text("one two three");
        (void)insertObject(_pWin->curr_buffer(), _pWin->curr_buffer()->get_iter_at_offset(OFFSET), desc);
        QApplication::processEvents();
        _pWin->get_command_bridge()->endTextEditSession();
        _pWin->get_command_bridge()->beginTextEditSession(_pWin->curr_tree_iter().get_node_id());
        _pWin->get_ct_actions()->curr_image_anchor = picture();
    };
    CtActions* const pActions = _pWin->get_ct_actions();
    const std::vector<std::pair<const char*, std::function<void()>>> changes{
        {"turn", [&]() { pActions->image_turn(true); }}, {"flip", [&]() { pActions->image_flip(true); }}, {"crop", [&]() {
            pActions->image_crop();
            CtImageCrop* const pCrop = CtImageCrop::of(picture());
            if (not pCrop) return;
            QTest::mousePress(pCrop, Qt::LeftButton, Qt::NoModifier, QPoint{1, 30});
            QTest::mouseMove(pCrop, QPoint{70, 30});
            QTest::mouseRelease(pCrop, Qt::LeftButton, Qt::NoModifier, QPoint{70, 30});
            pActions->image_crop();
            QApplication::processEvents();
        }}};
    f_insert();
    for (const auto& change : changes) change.second(); // what is made once
    int numChanged{0}, numRefused{0};
    for (size_t megabytes = 1; megabytes <= 70; megabytes += 3) {
        for (const auto& [name, f_change] : changes) {
            SCOPED_TRACE(std::string{name} + " with " + std::to_string(megabytes) + " MB");
            f_insert();
            const size_t steps = undos();
            {
                const LittleMemory littleMemory{megabytes};
                f_change();
                _pWin->repaint();
            }
            ASSERT_TRUE(picture());
            const CtWidgetDesc now = picture()->to_widget_desc(0);
            if (now.getContent() == content) {
                ++numRefused;
                EXPECT_EQ("words", now.getProperty("ocr_text"));
                EXPECT_EQ(steps, undos());
            }
            else {
                ++numChanged;
                ASSERT_TRUE(CtImagePng::pixbuf_of(now));
                EXPECT_EQ(picture()->get_orig_size(), CtImagePng::pixbuf_of(now)->image().size());
                pActions->requested_step_back();
                ASSERT_TRUE(picture());
                EXPECT_EQ(content, picture()->to_widget_desc(0).getContent());
            }
            EXPECT_EQ(nullptr, QApplication::overrideCursor());
        }
    }
    EXPECT_GT(numRefused, 0);
    EXPECT_GT(numChanged, 3);
    // A new one is put in the page with all its data, or not at all
    QMimeData mime;
    mime.setImageData(noise_image(600, 400));
    int numPasted{0};
    for (size_t megabytes = 1; megabytes <= 40; megabytes += 3) {
        SCOPED_TRACE(megabytes);
        _pWin->curr_buffer()->set_text("text");
        _pWin->get_command_bridge()->endTextEditSession();
        _pWin->get_command_bridge()->beginTextEditSession(_pWin->curr_tree_iter().get_node_id());
        bool isPasted{false};
        {
            const LittleMemory littleMemory{megabytes};
            isPasted = CtClipboard{_pWin}.paste_mime(_pWin->get_text_view(), &mime);
        }
        QApplication::processEvents();
        const auto objects = objects_of(_pWin->curr_tree_iter());
        ASSERT_EQ(isPasted ? 1u : 0u, objects.size());
        if (isPasted) {
            EXPECT_TRUE(CtImagePng::pixbuf_of(objects[0].desc));
        }
        numPasted += isPasted;
    }
    EXPECT_GT(numPasted, 1);
}
#endif

TEST_F(StripPictureTest, SaveAs)
{
    insert(_pWin->curr_buffer(), OFFSET);
    click_picture(picture());
    QTemporaryDir dir;
    const auto f_path = [&dir](const char* name) { return dir.filePath(name); };
    std::ofstream{f_path("photo.png").toStdString()} << "another file";
    CtDialogs::set_no_gui(false);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs); // the window for files of Qt
    auto guard = scope_guard([](void*) {
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
        CtDialogs::set_no_gui(true);
    });
    // The names that are given one after the other, and how many questions there were
    const auto f_save = [&](std::vector<const char*> names, const QMessageBox::StandardButton answer) {
        int numQuestions{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                ++numQuestions;
                EXPECT_TRUE(pBox->text().contains("photo.png")) << pBox->text().toStdString();
                pBox->button(answer)->click();
            }
            else if (auto pFiles = qobject_cast<QFileDialog*>(pModal)) {
                auto pName = pFiles->findChild<QLineEdit*>("fileNameEdit");
                if (names.empty() or not pName) return pFiles->reject();
                pName->setText(f_path(names.front()));
                names.erase(names.begin());
                QTest::keyClick(pName, Qt::Key_Return);
            }
        });
        timer.start(30);
        _pWin->get_ct_actions()->curr_image_anchor = picture();
        _pWin->get_ct_actions()->image_save();
        return numQuestions;
    };
    EXPECT_EQ(1, f_save({"photo", "other"}, QMessageBox::No));
    EXPECT_EQ("another file", fs::file_get_contents(f_path("photo.png").toStdString()));
    EXPECT_FALSE(QImage{f_path("other.png")}.isNull());
    EXPECT_EQ(1, f_save({"photo"}, QMessageBox::Yes));
    EXPECT_FALSE(QImage{f_path("photo.png")}.isNull());
    EXPECT_EQ(0, f_save({"big.PNG"}, QMessageBox::Yes));
    EXPECT_FALSE(QImage{f_path("big.PNG")}.isNull());
    EXPECT_EQ(3, static_cast<int>(QDir{dir.path()}.entryList(QDir::Files).size()));
    EXPECT_EQ(0, f_save({}, QMessageBox::Yes)); // cancelled
}
