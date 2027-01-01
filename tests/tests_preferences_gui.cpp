/*
 * tests_preferences_gui.cpp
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

#include "ct_dialogs_tags.h"
#include "ct_icons.h"
#include "ct_menu.h"
#include "ct_node_commands.h"
#include "ct_pref_dlg.h"
#include "ct_style.h"
#include "ct_dialogs.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include "ct_protected_area.h"
#include "tests_gui_common.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QDropEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QTimer>
#include <QRadioButton>
#include <QTabWidget>
#include <QToolButton>
#include <QToolButton>
#include <QTest>
#include <QTreeWidget>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QTranslator>
#include <QKeySequenceEdit>

// The commands of the text recognition are not in the programs built without it
static bool is_left_out(CtMenu& ctMenu, const std::string& id)
{
    return std::string::npos != id.find("ocr") and not ctMenu.find_action("img_ocr");
}

class PreferencesGuiTest : public GuiTest
{
protected:
    void SetUp() override {
        _pConfig->import_preferences(CtConfig::defaults());
        _pWin = open_shown(UT::testCtbDocPath);
    }
    void TearDown() override {
        close_window(_pWin);
        _pConfig->import_preferences(CtConfig::defaults());
        _pConfig->customKbShortcuts.clear(); // the defaults have none that would replace them
        CtIcons::set_dark(false);
        CtStyle::set_theme(*_pConfig);
    }
    // As text, to compare it
    std::string config_text() {
        const std::string filepath = _tmpDir.getHiddenDirPath("cfg").string() + "/cfg.cfg";
        EXPECT_TRUE(_pConfig->write_to_file(filepath));
        return fs::file_get_contents(filepath);
    }
    template<class T> T* find(QWidget& parent, const char* name) {
        T* pWidget = parent.findChild<T*>(name);
        EXPECT_TRUE(pWidget) << name;
        return pWidget;
    }
    // All the entries of a menu and of its submenus, with the submenus as {id
    static void entries_of(const QMenu* pMenu, std::vector<std::string>& entries) {
        for (const QAction* pAction : pMenu->actions()) {
            if (pAction->isSeparator()) continue;
            if (pAction->menu()) {
                entries.push_back("{" + pAction->menu()->objectName().toStdString());
                entries_of(pAction->menu(), entries);
            }
            else entries.push_back(pAction->objectName().toStdString());
        }
    }
    QMenu* file_menu() { return _pWin->get_tool_strip().get_file_button()->menu(); }

    CtMainWin* _pWin{nullptr};
    CtConfig*  _pConfig{CtConfig::GetCtConfig()};
    CtTmp      _tmpDir;
};

TEST_F(PreferencesGuiTest, OpensWithoutChangingAnything)
{
    const std::string before = config_text();
    {
        CtPrefDlg dialog{_pWin};
        EXPECT_EQ(8, dialog.get_page_count());
        dialog.show();
        for (int i = 0; i < dialog.get_page_count(); ++i) {
            dialog.show_page(i);
            QApplication::processEvents();
        }
    }
    EXPECT_EQ(before, config_text());
}

// A language with a long text on one page
class LongTextTranslator : public QTranslator
{
public:
    bool isEmpty() const override { return false; }
    QString translate(const char*, const char* text, const char*, int) const override
    {
        return 0 == qstrcmp(text, "Ask Before AI Agents Delete") ? QString(90, 'm') : QString{};
    }
};

TEST_F(PreferencesGuiTest, AsWideAsThePagesNeed)
{
    const auto f_width = [this]() {
        CtPrefDlg dialog{_pWin};
        dialog.show();
        for (int i = 0; i < dialog.get_page_count(); ++i) {
            dialog.show_page(i);
            QApplication::processEvents();
            const int hidden = find<QScrollArea>(dialog, ("page_" + std::to_string(i)).c_str())->horizontalScrollBar()->maximum();
            // no wider than the screen
            EXPECT_TRUE(0 == hidden or dialog.width() >= dialog.screen()->availableGeometry().width()) << "page " << i << " hides " << hidden;
        }
        return dialog.width();
    };
    const int usual = f_width();
    LongTextTranslator translator;
    ASSERT_TRUE(QCoreApplication::installTranslator(&translator));
    const int wide = f_width();
    QCoreApplication::removeTranslator(&translator);
    EXPECT_GT(wide, usual);
}

TEST_F(PreferencesGuiTest, FormatOfTheHeadings)
{
    CtPrefDlg dialog{_pWin};
    auto pTabs = find<QTabWidget>(dialog, "scalable_tags");
    QStringList names;
    for (int i = 0; i < pTabs->count(); ++i) names << pTabs->tabText(i);
    EXPECT_EQ("h1 h2 h3 h4 Small", names.join(' '));
    QWidget* pH1 = pTabs->widget(0);
    pH1->findChild<QDoubleSpinBox*>()->setValue(3.0);
    EXPECT_DOUBLE_EQ(3.0, _pConfig->scalableH1.scale);
    const QString tag = QString::fromStdString(_pWin->get_text_tag_table()->name_exist_or_create(CtConst::TAG_SCALE, CtConst::TAG_PROP_VAL_H1));
    const CtTextTagPtr pTag = _pWin->get_text_tag_table()->lookup(tag);
    ASSERT_TRUE(pTag);
    const int set = _pWin->get_text_tag_table()->set_with(0, pTag);
    const double base = _pWin->get_text_tag_table()->get_base_font().pointSizeF();
    EXPECT_NEAR(3.0 * base, _pWin->get_text_tag_table()->set_format(set).fontPointSize(), 0.6);

    // the colour is optional
    QCheckBox* pForeground{nullptr};
    for (QCheckBox* pCheck : pH1->findChildren<QCheckBox*>()) {
        if (pCheck->text() == "Text Color") pForeground = pCheck;
    }
    ASSERT_TRUE(pForeground);
    const bool had = pForeground->isChecked();
    pForeground->setChecked(not had);
    EXPECT_EQ(had, _pConfig->scalableH1.foreground.empty());
}

// It changes at once, and it is there at the next start
TEST_F(PreferencesGuiTest, PageBorder)
{
    _pWin->show();
    CtPrefDlg dialog{_pWin};
    dialog.show();
    auto pCheck = find<QCheckBox>(dialog, "page_border");
    EXPECT_TRUE(pCheck->isChecked());
    for (const bool on : {false, true}) {
        pCheck->setChecked(on);
        QApplication::processEvents();
        EXPECT_EQ(on, _pConfig->pageBorder);
        EXPECT_EQ(on, _pWin->get_text_view().y() > 0);
    }
}

// Light or Dark, for all the program and without closing the window
TEST_F(PreferencesGuiTest, Theme)
{
    CtPrefDlg dialog{_pWin};
    dialog.show();
    EXPECT_FALSE(find<QPushButton>(dialog, "close")->isDefault()); // it would have the main colour
    EXPECT_TRUE(find<QRadioButton>(dialog, "theme_light")->isChecked());
    const QImage lightIcon = CtIcons::pixmap("ct_save", 24).toImage();
    const std::string exported = CtIcons::export_svg("ct_save");
    for (const bool isDark : {true, false}) {
        find<QRadioButton>(dialog, isDark ? "theme_dark" : "theme_light")->setChecked(true);
        QApplication::processEvents(); // the pages are made again
        EXPECT_EQ(isDark, _pConfig->is_dark());
        EXPECT_TRUE(find<QRadioButton>(dialog, isDark ? "theme_dark" : "theme_light")->isChecked());
        EXPECT_EQ(8, dialog.get_page_count());
        const auto f_colour = [this](const CtThemeColour colour) { return to_qcolor(_pConfig->get_colour(colour)).name().toStdString(); };
        const auto f_of = [](const QWidget& widget, const QPalette::ColorRole role) { return widget.palette().color(QPalette::Active, role).name().toStdString(); };
        EXPECT_EQ(f_colour(CtThemeColour::PageBackground), f_of(_pWin->get_text_view(), QPalette::Base));
        EXPECT_EQ(f_colour(CtThemeColour::PageText), f_of(_pWin->get_text_view(), QPalette::Text));
        EXPECT_EQ(f_colour(CtThemeColour::TreeBackground), f_of(_pWin->get_tree_view(), QPalette::Base));
        EXPECT_EQ(f_colour(CtThemeColour::WindowBackground), f_of(*_pWin, QPalette::Window));
        EXPECT_EQ(f_colour(CtThemeColour::WindowBackground), f_of(dialog, QPalette::Window));
        for (QScrollArea* pPage : dialog.findChildren<QScrollArea*>()) {
            if (not pPage->objectName().startsWith("page_")) continue;
            EXPECT_EQ(f_colour(CtThemeColour::FieldBackground), f_of(*pPage->widget(), QPalette::Window)) << pPage->objectName().toStdString();
            EXPECT_EQ(f_colour(CtThemeColour::Text), f_of(*pPage->widget(), QPalette::WindowText)) << pPage->objectName().toStdString();
        }
        EXPECT_EQ(isDark, lightIcon != CtIcons::pixmap("ct_save", 24).toImage());
        // what is exported is always for a light page
        EXPECT_EQ(exported, CtIcons::export_svg("ct_save"));
    }
}

TEST_F(PreferencesGuiTest, LinesOfNewNodes)
{
    CtPrefDlg dialog{_pWin};
    const bool wrapOfOld = _pWin->get_tree_store().get_iter_first().get_node_line_wrap();
    const auto f_new_node = [this](const char* name) { return _pWin->get_ct_actions()->node_child_exist_or_create(CtTreeIter{}, name); };
    EXPECT_FALSE(f_new_node("not wrapped").get_node_line_wrap());
    find<QCheckBox>(dialog, "new_node_line_wrap")->setChecked(true);
    EXPECT_TRUE(_pConfig->newNodeLineWrap);
    EXPECT_TRUE(f_new_node("wrapped").get_node_line_wrap());
    // the ones that are there keep theirs
    EXPECT_FALSE(f_new_node("not wrapped").get_node_line_wrap());
    EXPECT_EQ(wrapOfOld, _pWin->get_tree_store().get_iter_first().get_node_line_wrap());
}

TEST_F(PreferencesGuiTest, NodesIcons)
{
    CtPrefDlg dialog{_pWin};
    CtTreeIter first = _pWin->get_tree_store().get_ct_iter_first();
    find<QRadioButton>(dialog, "nodes_icons_n")->setChecked(true);
    const std::string none = first.get_node_icon();
    find<QRadioButton>(dialog, "nodes_icons_b")->setChecked(true);
    EXPECT_EQ("b", _pConfig->nodesIcons);
    EXPECT_NE(none, first.get_node_icon());
    EXPECT_EQ(CtStockIcon::at(_pConfig->defaultIconText), first.get_node_icon());
}

TEST_F(PreferencesGuiTest, TextAndSpecialCharacters)
{
    CtPrefDlg dialog{_pWin};
    find<QLineEdit>(dialog, "timestamp_format")->setText("%Y");
    EXPECT_EQ("%Y", _pConfig->timestampFormat);
    find<QPlainTextEdit>(dialog, "special_chars")->setPlainText("→😀 π\n§");
    EXPECT_EQ(4u, _pConfig->specialChars.size());
    EXPECT_EQ("😀", _pConfig->specialChars[1]);
}

// Every list of the configuration is shown and written back without a difference
TEST_F(PreferencesGuiTest, MenuListsRoundTrip)
{
    CtPrefDlg dialog{_pWin};
    const std::string before = config_text();
    struct Case { const char* editor; const char* menus; int count; };
    for (const Case& c : {Case{"toolbar_editor", "toolbar_tabs", 5}, Case{"context_editor", "context_menus", 8}}) {
        auto pEditor = find<QTreeWidget>(dialog, c.editor);
        QComboBox* pMenus = find<QComboBox>(dialog, c.menus);
        EXPECT_EQ(c.count, pMenus->count());
        for (int i = 0; i < c.count; ++i) {
            pMenus->setCurrentIndex(i);
            EXPECT_GT(pEditor->topLevelItemCount(), 0);
            // all the entries have a name of their own
            for (QTreeWidgetItemIterator it{pEditor}; *it; ++it) {
                EXPECT_NE((*it)->text(0), (*it)->data(0, Qt::UserRole).toString());
            }
            // a change and the way back
            const int last = pEditor->topLevelItemCount() - 1;
            pEditor->setCurrentItem(pEditor->topLevelItem(last));
            const std::string without_change = config_text();
            QToolButton* pRemove = pEditor->parentWidget()->findChild<QToolButton*>("remove");
            ASSERT_TRUE(pRemove);
            pRemove->click();
            EXPECT_EQ(last, pEditor->topLevelItemCount());
            EXPECT_NE(without_change, config_text());
            _pConfig->import_preferences(CtConfig::defaults());
            EXPECT_EQ(before, config_text());
        }
    }
}

TEST_F(PreferencesGuiTest, RemovedEntriesLeaveTheMenuAndTheToolbar)
{
    CtPrefDlg dialog{_pWin};
    std::vector<std::string> entries;
    entries_of(file_menu(), entries);
    EXPECT_EQ("ct_new_inst", entries.front());
    auto pToolbar = find<QTreeWidget>(dialog, "toolbar_editor");
    pToolbar->setCurrentItem(pToolbar->topLevelItem(0));
    QTest::keyClick(pToolbar, Qt::Key_Delete);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    entries.clear();
    entries_of(file_menu(), entries);
    EXPECT_EQ("ct_open_file", entries.front());
    EXPECT_FALSE(vec::exists(entries, std::string{"ct_new_inst"}));

    find<QComboBox>(dialog, "toolbar_tabs")->setCurrentIndex(1);
    EXPECT_TRUE(_pWin->get_tool_strip().get_button("paste_rich"));
    pToolbar->setCurrentItem(pToolbar->topLevelItem(0));
    QTest::keyClick(pToolbar, Qt::Key_Delete);
    EXPECT_FALSE(_pWin->get_tool_strip().get_button("paste_rich"));
    // another tab, where it can be added
    find<QComboBox>(dialog, "toolbar_tabs")->setCurrentIndex(4);
    EXPECT_EQ("toggle_show_tree", pToolbar->topLevelItem(0)->data(0, Qt::UserRole).toString());
    EXPECT_TRUE(_pWin->get_tool_strip().get_button("toggle_show_tree"));
    pToolbar->setCurrentItem(pToolbar->topLevelItem(0));
    QTest::keyClick(pToolbar, Qt::Key_Delete);
    EXPECT_FALSE(_pWin->get_tool_strip().get_button("toggle_show_tree"));
    EXPECT_EQ(std::string::npos, _pConfig->toolStripViewUiList.find("toggle_show_tree,"));
    EXPECT_NE(std::string::npos, _pConfig->toolStripHomeUiList.find("cut_rich"));
}

// The buttons of each tab of the strip: added, moved, removed and as they were. In all the windows
TEST_F(PreferencesGuiTest, ButtonsOfTheTabs)
{
    CtMainWin* const pOther = open_shown(UT::testCtbDocPath);
    CtPrefDlg dialog{_pWin};
    auto pEditor = find<QTreeWidget>(dialog, "toolbar_editor");
    auto pTabs = find<QComboBox>(dialog, "toolbar_tabs");
    const auto f_click = [&](const char* name) { pEditor->parentWidget()->findChild<QToolButton*>(name)->click(); };
    // The ids of the buttons of a tab, with | between the groups
    const auto f_shown = [](CtMainWin* pWin, const std::string& tabId) {
        std::string ret;
        for (const CtStripGroup* pGroup : pWin->get_tool_strip().get_page(tabId)->get_groups()) {
            if (not ret.empty()) ret += "|,";
            const QLayout* const pLayout = pGroup->findChild<QWidget*>(QString{}, Qt::FindDirectChildrenOnly)->layout();
            for (int i = 0; i < pLayout->count(); ++i) ret += pLayout->itemAt(i)->widget()->objectName().toStdString() + ",";
        }
        return ret;
    };
    // in no tab
    const CtMenuAction* const pCommand = _pWin->get_ct_menu().find_action("tree_node_link");
    ASSERT_TRUE(pCommand);
    for (int tab = 1; tab < 5; ++tab) { // the first one is File
        pTabs->setCurrentIndex(tab);
        const std::string tabId = pTabs->currentData().toString().toStdString();
        SCOPED_TRACE(tabId);
        const std::string& uiList = *CtToolStrip::get_ui_list(_pConfig, tabId);
        const std::string before = f_shown(_pWin, tabId);
        const std::string first = pEditor->topLevelItem(0)->data(0, Qt::UserRole).toString().toStdString();
        const std::string second = pEditor->topLevelItem(1)->data(0, Qt::UserRole).toString().toStdString();
        EXPECT_EQ(0u, before.find(first + "," + ("separator" == second ? "|" : second) + ","));

        // it is added after the selected one
        pEditor->setCurrentItem(pEditor->topLevelItem(0));
        bool wasChosen{false};
        CtDialogs::set_no_gui(false);
        QTimer::singleShot(50, [&]() {
            auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (not pDialog) return;
            pDialog->findChild<QLineEdit*>()->setText(QString::fromStdString(pCommand->desc));
            auto pList = pDialog->findChild<QListWidget*>();
            wasChosen = pList->currentItem() and pList->currentItem()->text().toStdString() == pCommand->desc;
            if (wasChosen) pDialog->accept();
            else pDialog->reject();
        });
        f_click("add");
        CtDialogs::set_no_gui(true);
        ASSERT_TRUE(wasChosen);
        const std::string added = first + "," + pCommand->id + before.substr(first.size());
        EXPECT_NE(std::string::npos, uiList.find("," + pCommand->id + ","));
        for (CtMainWin* pWin : {_pWin, pOther}) {
            EXPECT_EQ(added, f_shown(pWin, tabId));
            const CtStripButton* const pButton = pWin->get_tool_strip().get_button(pCommand->id);
            ASSERT_TRUE(pButton);
            // the icon that it has in the menus
            EXPECT_EQ(CtIcons::command_icon(pCommand->image, pCommand->id).pixmap(20, 20).toImage(), pButton->icon().pixmap(20, 20).toImage());
            EXPECT_FALSE(pButton->text().isEmpty());
        }

        // moved to the first place, as when it is dragged there
        pEditor->insertTopLevelItem(0, pEditor->takeTopLevelItem(1));
        QMimeData mime;
        QDropEvent drop{QPointF{-1, -1}, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier};
        struct Editor : QTreeWidget { using QTreeWidget::dropEvent; };
        (pEditor->*(&Editor::dropEvent))(&drop);
        for (CtMainWin* pWin : {_pWin, pOther}) EXPECT_EQ(pCommand->id + "," + before, f_shown(pWin, tabId));

        pEditor->setCurrentItem(pEditor->topLevelItem(0));
        f_click("remove");
        for (CtMainWin* pWin : {_pWin, pOther}) {
            EXPECT_EQ(before, f_shown(pWin, tabId));
            EXPECT_FALSE(pWin->get_tool_strip().get_button(pCommand->id));
        }

        // the first two leave, and all is as it was after the question
        pEditor->setCurrentItem(pEditor->topLevelItem(0));
        f_click("remove");
        EXPECT_FALSE(pOther->get_tool_strip().get_button(first));
        f_click("reset"); // answered no
        EXPECT_NE(before, f_shown(_pWin, tabId));
        CtDialogs::set_no_gui(false);
        QTimer::singleShot(50, []() {
            auto pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            ASSERT_TRUE(pBox);
            pBox->button(QMessageBox::Yes)->click();
        });
        f_click("reset");
        CtDialogs::set_no_gui(true);
        EXPECT_EQ(CtToolStrip::get_default_ui_list(tabId), uiList);
        for (CtMainWin* pWin : {_pWin, pOther}) EXPECT_EQ(before, f_shown(pWin, tabId));
    }
    // the tabs of the table and of the picture are fixed
    for (const CtToolStrip::Tab& tab : CtToolStrip::get_tabs()) EXPECT_TRUE("table" != tab.id and "picture" != tab.id);
    close_window(pOther);
}

TEST_F(PreferencesGuiTest, SubmenusOfTheUserAndEntriesOfOlderVersions)
{
    // a submenu made by the user, one of docmodel that is empty here, and commands that are not here
    _pConfig->toolStripFileUiList = "command_palette,{My Menu,act_undo,{Inner,act_redo,},},{BookmarksSubMenu,bookmark_a,separator,bookmark_b,},exec_code_all";
    _pWin->menu_rebuild_tool_strip();
    const QMenu* pTools = file_menu();
    ASSERT_EQ(2, pTools->actions().size());
    const QMenu* pMine = pTools->actions().at(1)->menu();
    ASSERT_TRUE(pMine);
    EXPECT_EQ("My Menu", pMine->title());
    ASSERT_EQ(2, pMine->actions().size());
    EXPECT_EQ("Inner", pMine->actions().at(1)->menu()->title());

    CtPrefDlg dialog{_pWin};
    auto pEditor = find<QTreeWidget>(dialog, "toolbar_editor");
    ASSERT_EQ(2, pEditor->topLevelItemCount());
    EXPECT_EQ("My Menu", pEditor->topLevelItem(1)->text(0));
    EXPECT_EQ(2, pEditor->topLevelItem(1)->childCount());
    // after a change the list is written without the commands that are not here
    pEditor->setCurrentItem(pEditor->topLevelItem(0));
    QTest::keyClick(pEditor, Qt::Key_Delete);
    EXPECT_EQ("{My Menu,act_undo,{Inner,act_redo,},}", _pConfig->toolStripFileUiList);
}

// The buttons of the toolbar may have a menu: a new one, one for a button that is there, and what is dropped into them
TEST_F(PreferencesGuiTest, MenusOfTheToolbar)
{
    _pConfig->toolStripViewUiList = "zoom_in,zoom_out";
    CtPrefDlg dialog{_pWin};
    find<QComboBox>(dialog, "toolbar_tabs")->setCurrentIndex(4);
    auto pEditor = find<QTreeWidget>(dialog, "toolbar_editor");
    const std::string& uiList = _pConfig->toolStripViewUiList;
    // Answers the lists and the question for the name, one after another
    const auto f_add = [&](const std::vector<QString>& answers) {
        size_t next{0};
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto pDialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (not pDialog) return;
            auto pEntry = pDialog->findChild<QLineEdit*>();
            if (next >= answers.size() or not pEntry) return pDialog->reject();
            pEntry->setText(answers[next++]);
            pDialog->accept();
        });
        CtDialogs::set_no_gui(false);
        timer.start(30);
        pEditor->parentWidget()->findChild<QToolButton*>("add")->click();
        CtDialogs::set_no_gui(true);
        EXPECT_EQ(answers.size(), next);
    };
    const auto f_command = [this](const char* id) { return QString::fromStdString(_pWin->get_ct_menu().find_action(id)->desc); };
    f_add({"New Submenu", "Mine"});
    EXPECT_EQ("zoom_in,{Mine,},zoom_out", uiList);
    EXPECT_FALSE(_pWin->get_tool_strip().get_button("Mine")); // nothing to open yet
    f_add({f_command("zoom_reset")}); // goes into it, and the next one after that
    f_add({f_command("zoom_in")});
    EXPECT_EQ("zoom_in,{Mine,zoom_reset,zoom_in,},zoom_out", uiList);
    const CtStripButton* pMine = _pWin->get_tool_strip().get_button("Mine");
    ASSERT_TRUE(pMine and pMine->menu());
    // a menu for a button
    pEditor->setCurrentItem(pEditor->topLevelItem(0));
    f_add({"Menu for the Button"});
    EXPECT_EQ("{zoom_in,zoom_in,},{Mine,zoom_reset,zoom_in,},zoom_out", uiList);
    f_add({f_command("toggle_fullscreen")});
    EXPECT_EQ("{zoom_in,zoom_in,toggle_fullscreen,},{Mine,zoom_reset,zoom_in,},zoom_out", uiList);
    EXPECT_EQ(QToolButton::MenuButtonPopup, _pWin->get_tool_strip().get_button("zoom_in")->popupMode());
    // read again as it was written
    find<QComboBox>(dialog, "toolbar_tabs")->setCurrentIndex(1);
    find<QComboBox>(dialog, "toolbar_tabs")->setCurrentIndex(4);
    ASSERT_EQ(3, pEditor->topLevelItemCount());
    EXPECT_EQ(2, pEditor->topLevelItem(0)->childCount());
    EXPECT_TRUE(pEditor->topLevelItem(0)->flags() & Qt::ItemIsDropEnabled);
    EXPECT_FALSE(pEditor->topLevelItem(2)->flags() & Qt::ItemIsDropEnabled);
    // a button with a menu that is dropped into another menu leaves its entries there
    pEditor->topLevelItem(1)->insertChild(0, pEditor->takeTopLevelItem(0));
    pEditor->topLevelItem(0)->addChild(pEditor->takeTopLevelItem(1));
    QMimeData mime;
    QDropEvent drop{QPointF{-1, -1}, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier};
    struct Editor : QTreeWidget { using QTreeWidget::dropEvent; };
    (pEditor->*(&Editor::dropEvent))(&drop);
    EXPECT_EQ("{Mine,zoom_in,toggle_fullscreen,zoom_reset,zoom_in,zoom_out,}", uiList);
    // without its last entry it is a button without a menu
    _pConfig->toolStripViewUiList = "{zoom_out,zoom_out,}";
    find<QComboBox>(dialog, "toolbar_tabs")->setCurrentIndex(1);
    find<QComboBox>(dialog, "toolbar_tabs")->setCurrentIndex(4);
    pEditor->setCurrentItem(pEditor->topLevelItem(0)->child(0));
    pEditor->parentWidget()->findChild<QToolButton*>("remove")->click();
    EXPECT_EQ("zoom_out", uiList);
}

TEST_F(PreferencesGuiTest, LinesOfTheTree)
{
    CtTreeView& tree = _pWin->get_tree_view();
    tree.expandAll();
    QApplication::processEvents();
    CtPrefDlg dialog{_pWin};
    auto pLines = find<QCheckBox>(dialog, "tree_lines");
    ASSERT_FALSE(pLines->isChecked());
    const QImage before = tree.grab().toImage();
    pLines->click();
    EXPECT_TRUE(_pConfig->treeLinesVisible);
    EXPECT_NE(before, tree.grab().toImage());
    pLines->click();
    EXPECT_FALSE(_pConfig->treeLinesVisible);
    EXPECT_EQ(before, tree.grab().toImage());
}

// The other windows can be used while it is open, and there is only one
TEST_F(PreferencesGuiTest, TheWindowIsNotModal)
{
    const auto f_open = []() {
        std::vector<CtPrefDlg*> ret;
        for (QWidget* pWidget : QApplication::topLevelWidgets()) if (auto pDialog = dynamic_cast<CtPrefDlg*>(pWidget)) ret.push_back(pDialog);
        return ret;
    };
    CtDialogs::set_no_gui(false);
    const auto on_scope_exit = scope_guard([](void*) { CtDialogs::set_no_gui(true); });
    _pWin->get_ct_actions()->dialog_preferences();
    _pWin->get_ct_actions()->dialog_preferences();
    ASSERT_EQ(1u, f_open().size());
    EXPECT_TRUE(f_open().front()->isVisible());
    EXPECT_FALSE(f_open().front()->isModal());
    EXPECT_FALSE(QApplication::activeModalWidget());
    f_open().front()->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    EXPECT_TRUE(f_open().empty());
}

// Each entry of the default menus and toolbar is a command that exists
TEST_F(PreferencesGuiTest, DefaultListsHaveOnlyKnownCommands)
{
    CtMenu& ctMenu = _pWin->get_ct_menu();
    for (const char* list : {CtConst::TOOL_STRIP_HOME_DEFAULT, CtConst::TOOL_STRIP_INSERT_DEFAULT, CtConst::TOOL_STRIP_NODES_DEFAULT, CtConst::TOOL_STRIP_VIEW_DEFAULT, CtConst::TOOL_STRIP_FILE_DEFAULT,
                             CtConst::POPUP_NODE_DEFAULT,
                             CtConst::POPUP_TEXT_DEFAULT, CtConst::POPUP_IMAGE_DEFAULT, CtConst::POPUP_LATEX_DEFAULT, CtConst::POPUP_ANCHOR_DEFAULT,
                             CtConst::POPUP_EMBFILE_DEFAULT, CtConst::POPUP_LINK_DEFAULT, CtConst::POPUP_TABLE_CELL_DEFAULT}) {
        int depth{0};
        for (std::string token : str::split(std::string{list}, ",")) {
            if (token.empty() or "separator" == token or CtConst::TOOL_STRIP_STYLE == token) continue;
            if ("}" == token) { --depth; continue; }
            if ('{' == token.front()) { ++depth; token = token.substr(1); }
            EXPECT_TRUE(ctMenu.find_action(token) or is_left_out(ctMenu, token)) << token;
        }
        EXPECT_EQ(0, depth) << list;
    }
    // each command with a shortcut or a button has its texts and its icon
    std::set<QString> shortcuts;
    for (const CtMenuAction& action : ctMenu.get_actions()) {
        if (action.category.empty()) continue;
        EXPECT_FALSE(action.desc.empty()) << action.id;
        // all the menus have the same kind of icons
        EXPECT_TRUE(CtIcons::has_line_icon(action.id, action.image)) << action.id << " " << action.image;
        const QString shortcut = CtMenu::shortcut_to_qt(action.built_in_shortcut).toString();
        EXPECT_EQ(action.built_in_shortcut.empty(), shortcut.isEmpty()) << action.id << " " << action.built_in_shortcut;
        EXPECT_TRUE(shortcut.isEmpty() or shortcuts.insert(shortcut).second) << action.id << " " << shortcut.toStdString();
    }
}

TEST_F(PreferencesGuiTest, KeyboardShortcuts)
{
    _pConfig->customKbShortcuts["ct_save"] = "<control><alt>j";
    _pWin->get_ct_menu().update_shortcuts();
    EXPECT_EQ(QKeySequence{"Ctrl+Alt+J"}, _pWin->get_ct_menu().find_action("ct_save")->pAction->shortcut());
    CtPrefDlg dialog{_pWin};
    auto pTree = find<QTreeWidget>(dialog, "shortcuts");
    QTreeWidgetItem* pSave{nullptr};
    int rows{0};
    for (QTreeWidgetItemIterator it{pTree}; *it; ++it) {
        if ((*it)->data(0, Qt::UserRole).toString() == "ct_save") pSave = *it;
        ++rows;
    }
    EXPECT_GT(rows, 100);
    ASSERT_TRUE(pSave);
    // a Mac shows the symbols of its keys
    const QString shown = QKeySequence{"Ctrl+Alt+J"}.toString(QKeySequence::NativeText);
    EXPECT_EQ(shown, pSave->text(1));
    EXPECT_TRUE(pSave->font(0).bold());
    find<QLineEdit>(dialog, "shortcut_filter")->setText(shown.right(5).toLower());
    EXPECT_FALSE(pSave->isHidden());
    int visible{0};
    for (QTreeWidgetItemIterator it{pTree}; *it; ++it) {
        if (not (*it)->isHidden() and (*it)->parent() and not (*it)->parent()->isHidden()) ++visible;
    }
    EXPECT_EQ(1, visible);
}

TEST_F(PreferencesGuiTest, TimelineOff)
{
    CtPrefDlg dialog{_pWin};
    EXPECT_TRUE(_pWin->get_tool_strip().get_button("toggle_show_timeline_panel"));
    find<QCheckBox>(dialog, "timeline_enabled")->setChecked(false);
    EXPECT_FALSE(_pConfig->timelineEnabled);
    EXPECT_FALSE(_pWin->get_tool_strip().get_button("toggle_show_timeline_panel"));
}

TEST_F(PreferencesGuiTest, ToolbarIconSize)
{
    CtPrefDlg dialog{_pWin};
    auto pSizes = find<QComboBox>(dialog, "toolbar_icon_size");
    ASSERT_EQ(4, pSizes->count());
    EXPECT_EQ("20", pSizes->currentText());
    for (int i = 0; i < pSizes->count(); ++i) {
        pSizes->setCurrentIndex(i);
        EXPECT_EQ(CtToolStrip::ICON_SIZES[static_cast<size_t>(i)], _pWin->get_tool_strip().get_button("fmt_bold")->iconSize().width());
    }
    _pConfig->toolStripIconSize = 33; // of a file that somebody changed
    _pWin->menu_rebuild_tool_strip();
    EXPECT_EQ(32, _pWin->get_tool_strip().get_button("fmt_bold")->iconSize().width());
}

// ---- Tags

class TagsGuiTest : public GuiTest
{
protected:
    void SetUp() override {
        _pWin = open_shown(UT::testCtbDocPath);
        _first = _pWin->get_tree_store().get_ct_iter_first().get_node_id();
    }
    void TearDown() override { close_window(_pWin); }
    CtCommandBridge& bridge() { return *_pWin->get_command_bridge(); }
    void add_node(const int64_t id, const int64_t parentId, const CtString& name, const CtString& tags) {
        CtNodeProps props;
        props.name = name;
        props.tags = tags;
        bridge().pushNodeCommand(std::make_unique<AddNodeCommand>(bridge().getDocumentModel().get(), id, parentId, -1, props, CtNodeContent{}));
    }
    std::vector<int64_t> nodes_of(const char* tag) { return CtTagsWindow::nodes_of_tags(_pWin)[tag]; }
    static QStringList texts(const QTreeWidget* pTree, const int column = 0) {
        QStringList ret;
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) ret.push_back(pTree->topLevelItem(i)->text(column));
        return ret;
    }
    CtMainWin* _pWin{nullptr};
    int64_t    _first{0};
};

TEST_F(TagsGuiTest, NodesUnderEachTag)
{
    add_node(9001, 0, "one", "zz_red zz_blue");
    add_node(9002, 9001, "two", "zz_blue  zz_blue Zz_green");
    EXPECT_EQ((std::vector<int64_t>{9001}), nodes_of("zz_red"));
    EXPECT_EQ((std::vector<int64_t>{9001, 9002}), nodes_of("zz_blue"));

    CtTagsWindow window{_pWin};
    window.show();
    window.get_filter()->setText("ZZ_");
    EXPECT_EQ((QStringList{"zz_blue", "Zz_green", "zz_red"}), texts(window.get_tags_list()));
    EXPECT_EQ((QStringList{"2", "1", "1"}), texts(window.get_tags_list(), 1));
    window.select_tag("zz_blue");
    EXPECT_EQ((QStringList{"one", "two"}), texts(window.get_nodes_list()));
    EXPECT_EQ((QStringList{"", "one"}), texts(window.get_nodes_list(), 1));
    // a click opens the page
    window.get_nodes_list()->itemClicked(window.get_nodes_list()->topLevelItem(1), 0);
    EXPECT_EQ(9002, _pWin->curr_tree_iter().get_node_id());
}

TEST_F(TagsGuiTest, FollowsTheChanges)
{
    add_node(9001, 0, "one", "zz_red");
    CtTagsWindow window{_pWin};
    window.show();
    window.get_filter()->setText("zz_");
    EXPECT_EQ(QStringList{"zz_red"}, texts(window.get_tags_list()));

    CtNodeProps before;
    before.name = "one";
    before.tags = "zz_red";
    CtNodeProps changed = before;
    changed.tags = "zz_green";
    bridge().pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge().getDocumentModel().get(), 9001, before, changed));
    QApplication::processEvents();
    EXPECT_EQ(QStringList{"zz_green"}, texts(window.get_tags_list()));
    bridge().undo();
    QApplication::processEvents();
    EXPECT_EQ(QStringList{"zz_red"}, texts(window.get_tags_list()));
    bridge().redo();
    QApplication::processEvents();
    EXPECT_EQ(QStringList{"zz_green"}, texts(window.get_tags_list()));

    add_node(9002, 0, "two", "zz_green");
    QApplication::processEvents();
    EXPECT_EQ(QStringList{"2"}, texts(window.get_tags_list(), 1));
    bridge().undo();
    QApplication::processEvents();
    EXPECT_EQ(QStringList{"1"}, texts(window.get_tags_list(), 1));
    bridge().redo();
    QApplication::processEvents();
    EXPECT_EQ(QStringList{"2"}, texts(window.get_tags_list(), 1));
}

TEST_F(TagsGuiTest, LockedAreaIsNotListed)
{
    add_node(9001, 0, "one", "zz_red");
    add_node(9002, 9001, "two", "zz_blue");
    CtString error;
    ASSERT_TRUE(_pWin->get_protected_areas().protect(_pWin->get_tree_store().get_node_from_node_id(9001), "password", error)) << error;
    EXPECT_EQ(1u, nodes_of("zz_red").size());
    EXPECT_EQ(1u, nodes_of("zz_blue").size());
    CtTagsWindow window{_pWin};
    window.show();
    window.get_filter()->setText("zz_");
    EXPECT_EQ(2, texts(window.get_tags_list()).size());
    ASSERT_TRUE(_pWin->get_protected_areas().lock(9001, error)) << error;
    QApplication::processEvents();
    EXPECT_TRUE(nodes_of("zz_red").empty());
    EXPECT_TRUE(nodes_of("zz_blue").empty());
    EXPECT_TRUE(texts(window.get_tags_list()).isEmpty());
    ASSERT_TRUE(_pWin->get_protected_areas().unlock(9001, "password", error)) << error;
    QApplication::processEvents();
    EXPECT_EQ(2, texts(window.get_tags_list()).size());
}

// Each command of the program, one after another, on the page, on a cell of a table and on a page
// that is read only. The questions are cancelled. Undoing all of it gives the document back
TEST_F(PreferencesGuiTest, EveryCommandRuns)
{
    // What the commands of the View menu change is not one of the preferences
    const auto f_shown = [this]() {
        return std::tie(_pConfig->treeVisible, _pConfig->statusbarVisible, _pConfig->timelinePanelVisible,
                        _pConfig->treeLinesVisible, _pConfig->winIsMaximised, _pConfig->hpanedPos, _pConfig->hpanedRightPos,
                        _pConfig->winRect[0], _pConfig->winRect[1], _pConfig->winRect[2], _pConfig->winRect[3]);
    };
    const std::tuple<bool, bool, bool, bool, bool, int, int, int, int, int, int> shown = f_shown();
    const auto on_scope_exit = scope_guard([&](void*) { f_shown() = shown; });
    const fs::path copy = _tmpDir.getHiddenDirPath("doc") / "copy.ctbx";
    ASSERT_TRUE(_pWin->file_save_as(copy));
    // these leave the program, or open another one
    const std::set<std::string> outside{"quit_app", "ct_homepage", "ct_github", "ct_issues", "ct_help", "open_cfg_folder", "ct_check_newer", "ct_new_inst"};
    std::vector<std::string> ids;
    for (const CtMenuAction& action : _pWin->get_ct_menu().get_actions()) {
        if (action.run_action and not outside.count(action.id)) ids.push_back(action.id);
    }
    EXPECT_GT(ids.size(), 150u);
    CtTreeStore& store = _pWin->get_tree_store();
    const auto cell = [](const char* text) {
        CtCellContent content;
        content.textSpans.push_back(CtTextSpan{text, {}});
        return content;
    };
    enum class Place { Page, Cell, ReadOnly };
    for (const Place place : {Place::Page, Place::Cell, Place::ReadOnly}) {
        for (const std::string& id : ids) {
            SCOPED_TRACE(id);
            // a page of its own for each command
            _pWin->get_tree_view().set_cursor_safe(store.get_ct_iter_first());
            const int64_t nodeId = store.node_id_get();
            CtNodeProps props;
            props.name = CtString{id};
            props.isReadOnly = Place::ReadOnly == place;
            CtNodeContent content;
            content.insertText(0, "one two\nthree\n\nfour", {});
            CtCommandBridge& bridge = *_pWin->get_command_bridge();
            bridge.pushNodeCommand(std::make_unique<AddNodeCommand>(bridge.getDocumentModel().get(), nodeId, 0, -1, props, content));
            CtTreeIter treeIter = store.get_node_from_node_id(nodeId);
            ASSERT_TRUE(treeIter);
            _pWin->get_tree_view().set_cursor_safe(treeIter);
            ASSERT_EQ(nodeId, _pWin->curr_tree_iter().get_node_id());
            const CtTextBufferPtr pBuffer = _pWin->curr_buffer();
            if (Place::Cell == place) {
                CtTableRich* pTable = insert_rich_table(_pWin, {{cell("a"), cell("b")}, {cell("c d"), cell("d")}}, 100, 14);
                ASSERT_TRUE(pTable);
                _pWin->text_undo_point(_pWin->get_text_view()); // the model has the table too
                CtTextView* pCell = pTable->get_cell_view(1, 0);
                pCell->setFocus();
                pCell->get_buffer()->select_range(pCell->get_buffer()->begin(), pCell->get_buffer()->get_iter_at_offset(1));
            }
            else {
                _pWin->get_text_view().setFocus();
                pBuffer->select_range(pBuffer->get_iter_at_offset(4), pBuffer->get_iter_at_offset(7));
            }
            QApplication::processEvents();
            const CtMenuAction* pAction = _pWin->get_ct_menu().find_action(id);
            ASSERT_TRUE(pAction);
            pAction->run_action();
            QApplication::processEvents();
            if (Place::ReadOnly == place and store.get_node_from_node_id(nodeId)) {
                EXPECT_EQ("one two\nthree\n\nfour", store.get_node_from_node_id(nodeId).get_node_text_buffer()->get_text());
            }
            for (int i = 0; i < 100 and bridge.canUndo(); ++i) EXPECT_TRUE(bridge.undo()) << "a step was refused";
            EXPECT_FALSE(bridge.canUndo());
        }
    }
}

// The keys and the toolbar, as the user has them: the word being typed counts too
TEST_F(PreferencesGuiTest, UndoWithTheKeyboard)
{
    _pWin->activateWindow();
    _pWin->get_tree_view().set_cursor_safe(_pWin->get_tree_store().get_iter_first());
    CtCommandBridge& bridge = *_pWin->get_command_bridge();
    CtTextView& view = _pWin->get_text_view();
    ASSERT_TRUE(_pWin->curr_buffer());
    ASSERT_FALSE(view.isReadOnly());
    view.setFocus();
    const auto f_text = [this]() { return _pWin->curr_buffer()->get_text(); };
    while (bridge.canUndo()) bridge.undo();
    const CtString before = f_text();

    QAction* const pUndo = _pWin->get_ct_menu().find_action("act_undo")->pAction;
    QAction* const pRedo = _pWin->get_ct_menu().find_action("act_redo")->pAction;
    ASSERT_TRUE(pUndo and pRedo);
    view.textCursor().clearSelection();
    QTest::keyClicks(&view, "Hello");
    const CtString typed = f_text();
    EXPECT_NE(before, typed);
    EXPECT_TRUE(bridge.canUndo());
    EXPECT_TRUE(pUndo->isEnabled());
    pUndo->trigger();
    EXPECT_EQ(before, f_text());
    EXPECT_TRUE(pRedo->isEnabled());
    pRedo->trigger();
    EXPECT_EQ(typed, f_text());

    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    QTest::keyClick(&view, Qt::Key_Z, Qt::ControlModifier);
    EXPECT_EQ(before, f_text());
    QTest::keyClick(&view, Qt::Key_Y, Qt::ControlModifier);
    EXPECT_EQ(typed, f_text());

    // the list of the toolbar button has the word being typed as its first step
    QTest::keyClicks(&view, " one two");
    QMenu* pMenu{nullptr};
    if (const CtStripButton* pButton = _pWin->get_tool_strip().get_button("act_undo")) pMenu = pButton->menu();
    ASSERT_TRUE(pMenu);
    Q_EMIT pMenu->aboutToShow();
    ASSERT_GE(pMenu->actions().size(), 2);
    EXPECT_TRUE(pMenu->actions().first()->text().contains("two"));
    EXPECT_TRUE(pMenu->isEnabled());
    const CtString all = f_text();
    pMenu->actions().first()->trigger();
    EXPECT_NE(all, f_text());
    EXPECT_EQ(-1, f_text().indexOf("two"));
    EXPECT_NE(-1, f_text().indexOf("one"));
}

// Nothing that has the focus keeps the keys of a command
TEST_F(PreferencesGuiTest, EveryShortcutReachesItsCommand)
{
    _pWin->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(_pWin));
    CtMenu& menu = _pWin->get_ct_menu();
    CtTableRich* pTable = insert_rich_table(_pWin, {{{}, {}}, {{}, {}}}, 100, 0);
    ASSERT_TRUE(pTable);
    std::vector<std::string> ids;
    for (const CtMenuAction& action : menu.get_actions()) {
        if (action.pAction and not action.pAction->shortcut().isEmpty()) ids.push_back(action.id);
    }
    EXPECT_GT(ids.size(), 80u);
    std::string ran;
    std::map<std::string, std::function<void()>> commands;
    for (const std::string& id : ids) {
        CtMenuAction* pAction = menu.find_action(id);
        commands[id] = pAction->run_action;
        pAction->run_action = [&ran, id]() { ran += id + " "; };
    }
    for (QWidget* pWidget : std::vector<QWidget*>{&_pWin->get_text_view(), pTable->get_cell_view(1, 0), &_pWin->get_tree_view()}) {
        SCOPED_TRACE(pWidget->metaObject()->className());
        pWidget->setFocus();
        QApplication::processEvents();
        ASSERT_EQ(pWidget, QApplication::focusWidget());
        const CtString before = _pWin->curr_buffer()->get_text();
        for (const std::string& id : ids) {
            const QKeySequence keys = menu.find_action(id)->pAction->shortcut();
            ran.clear();
            QTest::keyClick(QApplication::focusWidget(), keys[0].key(), keys[0].keyboardModifiers());
            EXPECT_EQ(id + " ", ran) << keys.toString().toStdString();
        }
        EXPECT_EQ(before, _pWin->curr_buffer()->get_text());
    }
    for (const auto& [id, command] : commands) menu.find_action(id)->run_action = command;
}

TEST_F(PreferencesGuiTest, KeyboardShortcutChanged)
{
    CtPrefDlg dialog{_pWin};
    auto pTree = find<QTreeWidget>(dialog, "shortcuts");
    const auto f_shortcut = [this](const char* id) { return _pWin->get_ct_menu().find_action(id)->pAction->shortcut().toString().toStdString(); };
    // Double click, the keys, and the answer when another command has them
    int numQuestions{0};
    const auto f_change = [&](const char* id, const QKeySequence& keys, const QMessageBox::StandardButton answer = QMessageBox::No) {
        for (QTreeWidgetItemIterator it{pTree}; *it; ++it) if ((*it)->data(0, Qt::UserRole).toString() == id) pTree->setCurrentItem(*it);
        numQuestions = 0;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            QWidget* const pModal = QApplication::activeModalWidget();
            if (auto pBox = qobject_cast<QMessageBox*>(pModal)) {
                ++numQuestions;
                pBox->button(answer)->click();
            }
            else if (auto pEdit = qobject_cast<QDialog*>(pModal)) {
                if (keys.isEmpty()) {
                    for (QRadioButton* pButton : pEdit->findChildren<QRadioButton*>()) if ("No Keyboard Shortcut" == pButton->text()) QTest::mouseClick(pButton, Qt::LeftButton, {}, QPoint{10, pButton->height() / 2});
                }
                else pEdit->findChild<QKeySequenceEdit*>()->setKeySequence(keys);
                pEdit->accept();
            }
        });
        timer.start(20);
        CtDialogs::set_no_gui(false);
        Q_EMIT pTree->itemActivated(pTree->currentItem(), 0);
        CtDialogs::set_no_gui(true);
    };
    const std::string save = f_shortcut("ct_save"), bold = f_shortcut("fmt_bold");
    ASSERT_FALSE(save.empty() or bold.empty());
    f_change("ct_save", QKeySequence{"Ctrl+Alt+J"});
    EXPECT_EQ("Ctrl+Alt+J", f_shortcut("ct_save"));
    EXPECT_EQ(1u, _pConfig->customKbShortcuts.count("ct_save"));
    EXPECT_EQ(0, numQuestions);
    f_change("ct_save", QKeySequence::fromString(QString::fromStdString(bold)), QMessageBox::No);
    EXPECT_EQ(1, numQuestions);
    EXPECT_EQ("Ctrl+Alt+J", f_shortcut("ct_save"));
    EXPECT_EQ(bold, f_shortcut("fmt_bold"));
    f_change("ct_save", QKeySequence::fromString(QString::fromStdString(bold)), QMessageBox::Yes);
    EXPECT_EQ(bold, f_shortcut("ct_save"));
    EXPECT_EQ("", f_shortcut("fmt_bold"));
    f_change("ct_save", QKeySequence{});
    EXPECT_EQ("", f_shortcut("ct_save"));
    // the one of the program again
    f_change("ct_save", QKeySequence::fromString(QString::fromStdString(save)));
    EXPECT_EQ(save, f_shortcut("ct_save"));
    EXPECT_EQ(0u, _pConfig->customKbShortcuts.count("ct_save"));
}
