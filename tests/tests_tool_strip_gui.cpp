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
#include "ct_menu.h"
#include "ct_tool_strip.h"
#include "tests_gui_common.h"
#include <QComboBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QTabBar>
#include <QTimer>
#include <cmath>
#include <set>

class ToolStripTest : public GuiTest
{
protected:
    void SetUp() override {
        _pConfig = CtConfig::GetCtConfig();
        _pConfig->import_preferences(CtConfig::defaults());
        _pWin = open_shown(UT::testCtbDocPath);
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
    CtConfig*  _pConfig{nullptr};
    CtMainWin* _pWin{nullptr};
};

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
            EXPECT_EQ(pAction->pAction->toolTip(), pButton->toolTip()) << id;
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
        // these are the Align buttons of the Table tab
        if (str::startswith(action.id, "table_cell_align_")) continue;
        if (action.pAction and not strip().get_button(action.id)) { EXPECT_TRUE(reached.count(action.id)) << action.id; }
    }
}

TEST_F(ToolStripTest, NoButtonIsCut)
{
    int numSeen{0};
    std::map<int, std::set<CtStripGroup::State>> seen;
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
    EXPECT_FALSE(seen[963].count(CtStripGroup::State::Closed));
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
    pFind->setFocus();
    QTest::keyClick(pFind, Qt::Key_Escape);
    EXPECT_TRUE(_pWin->get_text_view().hasFocus());
    // a narrow window has the button of the search
    _pWin->resize(640, 630);
    QApplication::processEvents();
    EXPECT_FALSE(pFind->isVisible());
    EXPECT_TRUE(strip().findChild<CtStripButton*>("strip_find_button")->isVisible());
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
