/*
 * ct_pref_dlg.cc
 *
 * Copyright 2009-2026
 * Giuseppe Penone <giuspen@gmail.com>
 * Evgenii Gurianov <https://github.com/txe>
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

#include <sigc++/sigc++.h>
#include "ct_pref_dlg.h"
#include "ct_main_win.h"
#include "ct_actions.h"

CtPrefDlg::CtPrefDlg(CtMainWin* parent)
 : Gtk::Dialog{_("Preferences"), *parent, Gtk::DialogFlags::DIALOG_MODAL | Gtk::DialogFlags::DIALOG_DESTROY_WITH_PARENT}
 , _pCtMainWin{parent}
 , _pCtMenu{&_pCtMainWin->get_ct_menu()}
 , _pConfig{_pCtMainWin->get_ct_config()}
 , _mapCountryLanguages{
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
    {"uk",      _("Ukrainian")}}
{
    auto pNotebook = Gtk::manage(new Gtk::Notebook{});
    pNotebook->set_tab_pos(Gtk::PositionType::POS_LEFT);
    pNotebook->append_page(*build_tab_text_n_code(),        _("Text and Code"));
    pNotebook->append_page(*build_tab_rich_text(),          _("Rich Text"));
    pNotebook->append_page(*build_tab_format(),             _("Format"));
    pNotebook->append_page(*build_tab_plain_text_n_code(),  _("Plain Text and Code"));
    pNotebook->append_page(*build_tab_special_characters(), _("Special Characters"));
    pNotebook->append_page(*build_tab_tree(),               _("Tree Explorer"));
    pNotebook->append_page(*build_tab_theme(),              _("Theme"));
    pNotebook->append_page(*build_tab_interface(),          _("Interface"));
    pNotebook->append_page(*build_tab_links(),              _("Links"));
    pNotebook->append_page(*build_tab_toolbar(),            _("Toolbar"));
    pNotebook->append_page(*build_tab_menubar(),            _("Menu Bar"));
    pNotebook->append_page(*build_tab_context_menus(),      _("Context Menus"));
    pNotebook->append_page(*build_tab_kb_shortcuts(),       _("Keyboard Shortcuts"));
    pNotebook->append_page(*build_tab_misc(),               _("Miscellaneous"));
    pNotebook->append_page(*build_tab_timeline(),      _("Timeline"));

    get_content_area()->pack_start(*pNotebook);
    get_content_area()->show_all();

    (void)CtMiscUtil::dialog_add_button(this, _("OK"), (Gtk::ResponseType)1, "ct_close");
}

Gtk::Frame* CtPrefDlg::new_managed_frame_with_align(const Glib::ustring& frameLabel, Gtk::Widget* pFrameChild)
{
    auto pFrame = Gtk::manage(new Gtk::Frame{Glib::ustring{"<b>"}+frameLabel+"</b>"});
    dynamic_cast<Gtk::Label*>(pFrame->get_label_widget())->set_use_markup(true);
    CtMiscUtil::set_widget_margins(*pFrameChild, 3, 6, 6, 6);
    pFrame->set_shadow_type(Gtk::SHADOW_NONE);
    pFrame->add(*pFrameChild);
    return pFrame;
}

Gtk::Widget* CtPrefDlg::build_tab_interface()
{
    Gtk::Image* image_rt = _pCtMainWin->new_managed_image_from_stock("ct_fonts", Gtk::ICON_SIZE_MENU);
    Gtk::Image* image_ms = _pCtMainWin->new_managed_image_from_stock("ct_fmt-txt-monospace", Gtk::ICON_SIZE_MENU);
    Gtk::Image* image_pt = _pCtMainWin->new_managed_image_from_stock("ct_fonts", Gtk::ICON_SIZE_MENU);
    Gtk::Image* image_code = _pCtMainWin->new_managed_image_from_stock("ct_code", Gtk::ICON_SIZE_MENU);
    Gtk::Image* image_tree = _pCtMainWin->new_managed_image_from_stock("ct_cherries", Gtk::ICON_SIZE_MENU);
    auto label_rt = Gtk::manage(new Gtk::Label{_("Rich Text")});
        label_rt->set_halign(
        Gtk::Align::ALIGN_END
        );
    auto checkbutton_ms = Gtk::manage(new Gtk::CheckButton{_("Monospace")});
        checkbutton_ms->set_halign(
        Gtk::Align::ALIGN_END
        );
    checkbutton_ms->set_active(_pConfig->msDedicatedFont);
    auto label_pt = Gtk::manage(new Gtk::Label{_("Plain Text")});
        label_pt->set_halign(
        Gtk::Align::ALIGN_END
        );
    auto label_code = Gtk::manage(new Gtk::Label{_("Code Font")});
        label_code->set_halign(
        Gtk::Align::ALIGN_END
        );
    auto label_tree = Gtk::manage(new Gtk::Label{_("Tree Font")});
        label_tree->set_halign(
        Gtk::Align::ALIGN_END
        );
    auto fontbutton_rt = Gtk::manage(new Gtk::FontButton{_pConfig->rtFont});
    auto fontbutton_ms = Gtk::manage(new Gtk::FontButton{_pConfig->monospaceFont});
    fontbutton_ms->set_sensitive(_pConfig->msDedicatedFont);
    auto fontbutton_pt = Gtk::manage(new Gtk::FontButton{_pConfig->ptFont});
    auto fontbutton_code = Gtk::manage(new Gtk::FontButton{_pConfig->codeFont});
    auto fontbutton_tree = Gtk::manage(new Gtk::FontButton{_pConfig->treeFont});
    auto button_reset_rt = Gtk::manage(new Gtk::Button{});
    button_reset_rt->set_image(*_pCtMainWin->new_managed_image_from_stock("ct_undo", Gtk::ICON_SIZE_BUTTON));
    button_reset_rt->set_tooltip_text(_("Reset to Default"));
    auto button_reset_pt = Gtk::manage(new Gtk::Button{});
    button_reset_pt->set_image(*_pCtMainWin->new_managed_image_from_stock("ct_undo", Gtk::ICON_SIZE_BUTTON));
    button_reset_pt->set_tooltip_text(_("Reset to Default"));
    auto button_reset_tree = Gtk::manage(new Gtk::Button{});
    button_reset_tree->set_image(*_pCtMainWin->new_managed_image_from_stock("ct_undo", Gtk::ICON_SIZE_BUTTON));
    button_reset_tree->set_tooltip_text(_("Reset to Default"));
    auto button_reset_code = Gtk::manage(new Gtk::Button{});
    button_reset_code->set_image(*_pCtMainWin->new_managed_image_from_stock("ct_undo", Gtk::ICON_SIZE_BUTTON));
    button_reset_code->set_tooltip_text(_("Reset to Default"));
    auto button_reset_ms = Gtk::manage(new Gtk::Button{});
    button_reset_ms->set_image(*_pCtMainWin->new_managed_image_from_stock("ct_undo", Gtk::ICON_SIZE_BUTTON));
    button_reset_ms->set_tooltip_text(_("Reset to Default"));

    auto grid_fonts = Gtk::manage(new Gtk::Grid{});
    grid_fonts->set_row_spacing(2);
    grid_fonts->set_column_spacing(4);
    grid_fonts->set_row_homogeneous(true);
    grid_fonts->attach(*image_rt,          0, 0, 1, 1);
    grid_fonts->attach(*image_ms,          0, 1, 1, 1);
    grid_fonts->attach(*image_pt,          0, 2, 1, 1);
    grid_fonts->attach(*image_code,        0, 3, 1, 1);
    grid_fonts->attach(*image_tree,        0, 4, 1, 1);
    grid_fonts->attach(*label_rt,          1, 0, 1, 1);
    grid_fonts->attach(*checkbutton_ms,    1, 1, 1, 1);
    grid_fonts->attach(*label_pt,          1, 2, 1, 1);
    grid_fonts->attach(*label_code,        1, 3, 1, 1);
    grid_fonts->attach(*label_tree,        1, 4, 1, 1);
    grid_fonts->attach(*fontbutton_rt,     2, 0, 1, 1);
    grid_fonts->attach(*fontbutton_ms,     2, 1, 1, 1);
    grid_fonts->attach(*fontbutton_pt,     2, 2, 1, 1);
    grid_fonts->attach(*fontbutton_code,   2, 3, 1, 1);
    grid_fonts->attach(*fontbutton_tree,   2, 4, 1, 1);
    grid_fonts->attach(*button_reset_rt,   3, 0, 1, 1);
    grid_fonts->attach(*button_reset_ms,   3, 1, 1, 1);
    grid_fonts->attach(*button_reset_pt,   3, 2, 1, 1);
    grid_fonts->attach(*button_reset_code, 3, 3, 1, 1);
    grid_fonts->attach(*button_reset_tree, 3, 4, 1, 1);
    Gtk::Frame* frame_fonts = new_managed_frame_with_align(_("Fonts"), grid_fonts);

    auto vbox_misc = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL});
    auto checkbutton_word_count = Gtk::manage(new Gtk::CheckButton{_("Enable Word Count in Statusbar")});
    auto checkbutton_node_size = Gtk::manage(new Gtk::CheckButton{_("Enable Node Size in Statusbar")});
    auto checkbutton_subnodes = Gtk::manage(new Gtk::CheckButton{_("Enable Subnodes Count in Statusbar")});
    auto checkbutton_win_title_doc_dir = Gtk::manage(new Gtk::CheckButton{_("Show the Document Directory in the Window Title")});
    auto checkbutton_show_node_name_header = Gtk::manage(new Gtk::CheckButton{_("Show Node Name Header")});
    auto checkbutton_show_node_name_label = Gtk::manage(new Gtk::CheckButton{_("Show Node Name in Header")});
    auto checkbutton_nn_header_full_path = Gtk::manage(new Gtk::CheckButton{_("Show the Full Path in the Node Name Header")});
    auto checkbutton_bookmarks_top_menu = Gtk::manage(new Gtk::CheckButton{_("Dedicated Bookmarks Menu in Menubar")});
    auto checkbutton_menubar_in_titlebar = Gtk::manage(new Gtk::CheckButton{_("Menubar in Titlebar")});

    checkbutton_word_count->set_active(_pConfig->wordCountOn);
    checkbutton_node_size->set_active(_pConfig->nodeSizeOn);
    checkbutton_subnodes->set_active(_pConfig->subnodesOn);
    checkbutton_win_title_doc_dir->set_active(_pConfig->winTitleShowDocDir);
    checkbutton_show_node_name_header->set_active(_pConfig->showNodeNameHeader);
    checkbutton_show_node_name_label->set_active(_pConfig->showNodeNameLabel);
    checkbutton_nn_header_full_path->set_active(_pConfig->nodeNameHeaderShowFullPath);
    checkbutton_bookmarks_top_menu->set_active(_pConfig->bookmarksInTopMenu);
    checkbutton_menubar_in_titlebar->set_active(_pConfig->menubarInTitlebar);
    auto hbox_toolbar_icons_size = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4/*spacing*/});
    auto label_toolbar_icons_size = Gtk::manage(new Gtk::Label{_("Toolbar Icons Size")});
    Glib::RefPtr<Gtk::Adjustment> adjustment_toolbar_icons_size = Gtk::Adjustment::create(_pConfig->toolbarIconSize, 2, 5, 1);
    auto spinbutton_toolbar_icons_size = Gtk::manage(new Gtk::SpinButton{adjustment_toolbar_icons_size});
    hbox_toolbar_icons_size->pack_start(*label_toolbar_icons_size, false, false);
    hbox_toolbar_icons_size->pack_start(*spinbutton_toolbar_icons_size, false, false);

    auto hbox_nodes_on_node_name_header = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4/*spacing*/});
    auto label_nodes_on_node_name_header = Gtk::manage(new Gtk::Label{_("Last Visited Nodes on Node Name Header")});
    Glib::RefPtr<Gtk::Adjustment> adj_nodes_on_node_name_header = Gtk::Adjustment::create(_pConfig->nodesOnNodeNameHeader, 0, 100, 1);
    auto spinbutton_nodes_on_node_name_header = Gtk::manage(new Gtk::SpinButton{adj_nodes_on_node_name_header});
    spinbutton_nodes_on_node_name_header->set_value(_pConfig->nodesOnNodeNameHeader);
    hbox_nodes_on_node_name_header->pack_start(*label_nodes_on_node_name_header, false, false);
    hbox_nodes_on_node_name_header->pack_start(*spinbutton_nodes_on_node_name_header, false, false);

    auto checkbutton_nodes_on_header_auto_size = Gtk::manage(new Gtk::CheckButton{_("Auto-Size Last Visited Node Buttons to Fit Name")});
    checkbutton_nodes_on_header_auto_size->set_active(_pConfig->nodesOnNodeNameHeaderAutoSize);
    auto checkbutton_nodes_on_header_fifo = Gtk::manage(new Gtk::CheckButton{_("Last Visited Nodes as History (Allow Duplicates)")});
    checkbutton_nodes_on_header_fifo->set_active(_pConfig->nodesOnNodeNameHeaderFIFO);
    auto checkbutton_header_full_width = Gtk::manage(new Gtk::CheckButton{_("Header Bar Full Window Width")});
    checkbutton_header_full_width->set_active(_pConfig->nodeNameHeaderFullWidth);

    auto hbox_scrollbar_min_size = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4/*spacing*/});
    auto label_scrollbar_min_size = Gtk::manage(new Gtk::Label{_("Scrollbar Slider Minimum Size (0 = System Default)")});
    Glib::RefPtr<Gtk::Adjustment> adjustment_scrollbar_min_size = Gtk::Adjustment::create(_pConfig->scrollSliderMin, 0, 1000, 1);
    auto spinbutton_scrollbar_min_size = Gtk::manage(new Gtk::SpinButton{adjustment_scrollbar_min_size});
    hbox_scrollbar_min_size->pack_start(*label_scrollbar_min_size, false, false);
    hbox_scrollbar_min_size->pack_start(*spinbutton_scrollbar_min_size, false, false);

    auto hbox_scrollbar_overlay = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 6/*spacing*/});
    auto label_scrollbar_overlay = Gtk::manage(new Gtk::Label{_("Scrollbar Overlays Text Editor")});
    auto radiobutton_scrollbar_overlay_default = Gtk::manage(new Gtk::RadioButton{_("System Default")});
    auto radiobutton_scrollbar_overlay_on = Gtk::manage(new Gtk::RadioButton{_("Yes")});
    radiobutton_scrollbar_overlay_on->join_group(*radiobutton_scrollbar_overlay_default);
    auto radiobutton_scrollbar_overlay_off = Gtk::manage(new Gtk::RadioButton{_("No")});
    radiobutton_scrollbar_overlay_off->join_group(*radiobutton_scrollbar_overlay_default);
    hbox_scrollbar_overlay->pack_start(*label_scrollbar_overlay, false, false);
    hbox_scrollbar_overlay->pack_start(*radiobutton_scrollbar_overlay_default, false, false);
    hbox_scrollbar_overlay->pack_start(*radiobutton_scrollbar_overlay_on, false, false);
    hbox_scrollbar_overlay->pack_start(*radiobutton_scrollbar_overlay_off, false, false);
    radiobutton_scrollbar_overlay_default->set_active(2 == _pConfig->overlayScroll);
    radiobutton_scrollbar_overlay_on->set_active(1 == _pConfig->overlayScroll);
    radiobutton_scrollbar_overlay_off->set_active(0 ==_pConfig->overlayScroll);

    auto hbox_tooltips_enable = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 3/*spacing*/});
    auto label_tooltips_enable = Gtk::manage(new Gtk::Label{_("Enable Tooltips When Hovering")});
    auto checkbutton_tooltips_enable_tree = Gtk::manage(new Gtk::CheckButton{_("Tree")});
    auto checkbutton_tooltips_enable_menus = Gtk::manage(new Gtk::CheckButton{_("Menus")});
    auto checkbutton_tooltips_enable_toolbar = Gtk::manage(new Gtk::CheckButton{_("Toolbar")});
    hbox_tooltips_enable->pack_start(*label_tooltips_enable, false, false);
    hbox_tooltips_enable->pack_start(*checkbutton_tooltips_enable_tree, false, false);
    hbox_tooltips_enable->pack_start(*checkbutton_tooltips_enable_menus, false, false);
    hbox_tooltips_enable->pack_start(*checkbutton_tooltips_enable_toolbar, false, false);
    checkbutton_tooltips_enable_tree->set_active(_pConfig->treeTooltips);
    checkbutton_tooltips_enable_menus->set_active(_pConfig->menusTooltips);
    checkbutton_tooltips_enable_toolbar->set_active(_pConfig->toolbarTooltips);

    auto checkbutton_store_latest_searches = Gtk::manage(new Gtk::CheckButton{_("Save Search/Replace History Between Sessions")});
    checkbutton_store_latest_searches->set_active(_pConfig->storeLatestSearches);
    auto hbox_find_all_max_in_page = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4/*spacing*/});
    auto label_find_all_max_in_page = Gtk::manage(new Gtk::Label{_("Max Search Results per Page")});
    label_find_all_max_in_page->set_margin_start(2);
    Glib::RefPtr<Gtk::Adjustment> adjustment_find_all_max_in_page = Gtk::Adjustment::create(_pConfig->maxMatchesInPage, 0, 100000, 1);
    auto spinbutton_find_all_max_in_page = Gtk::manage(new Gtk::SpinButton{adjustment_find_all_max_in_page});
    hbox_find_all_max_in_page->pack_start(*label_find_all_max_in_page, false, false);
    hbox_find_all_max_in_page->pack_start(*spinbutton_find_all_max_in_page, false, false);

    vbox_misc->pack_start(*checkbutton_word_count, false, false);
    vbox_misc->pack_start(*checkbutton_node_size, false, false);
    vbox_misc->pack_start(*checkbutton_subnodes, false, false);
    vbox_misc->pack_start(*checkbutton_win_title_doc_dir, false, false);
    vbox_misc->pack_start(*checkbutton_show_node_name_header, false, false);
    vbox_misc->pack_start(*checkbutton_show_node_name_label, false, false);
    vbox_misc->pack_start(*checkbutton_nn_header_full_path, false, false);
    vbox_misc->pack_start(*checkbutton_bookmarks_top_menu, false, false);
    vbox_misc->pack_start(*checkbutton_menubar_in_titlebar, false, false);
    vbox_misc->pack_start(*hbox_toolbar_icons_size, false, false);
    vbox_misc->pack_start(*hbox_nodes_on_node_name_header, false, false);
    vbox_misc->pack_start(*checkbutton_nodes_on_header_auto_size, false, false);
    vbox_misc->pack_start(*checkbutton_nodes_on_header_fifo, false, false);
    vbox_misc->pack_start(*checkbutton_header_full_width, false, false);
    vbox_misc->pack_start(*hbox_scrollbar_min_size, false, false);
    vbox_misc->pack_start(*hbox_scrollbar_overlay, false, false);
    vbox_misc->pack_start(*hbox_tooltips_enable, false, false);
    vbox_misc->pack_start(*hbox_find_all_max_in_page, false, false);
    vbox_misc->pack_start(*checkbutton_store_latest_searches, false, false);

    Gtk::Frame* frame_misc = new_managed_frame_with_align(_("Miscellaneous"), vbox_misc);

    auto pMainBox = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL, 3/*spacing*/});
    pMainBox->set_margin_start(6);
    pMainBox->set_margin_top(6);
    pMainBox->pack_start(*frame_fonts, false, false);
    pMainBox->pack_start(*frame_misc, false, false);

    auto f_on_font_rt_set = [this, fontbutton_rt](){
        _pConfig->rtFont = fontbutton_rt->get_font_name();
        _pConfig->rtResetFontSize = 0;
        apply_for_each_window([](CtMainWin* win) { win->update_theme(); });
    };
    fontbutton_rt->signal_font_set().connect(f_on_font_rt_set);
    checkbutton_ms->signal_toggled().connect([this, checkbutton_ms, fontbutton_ms](){
        _pConfig->msDedicatedFont = checkbutton_ms->get_active();
        _pConfig->msResetFontSize = 0;
        fontbutton_ms->set_sensitive(_pConfig->msDedicatedFont);
        if (auto tag = _pCtMainWin->get_text_tag_table()->lookup(CtConst::TAG_ID_MONOSPACE)) {
            tag->property_family() = _pConfig->msDedicatedFont ? "" : CtConst::TAG_PROP_VAL_MONOSPACE;
            tag->property_font() = _pConfig->msDedicatedFont ? _pConfig->monospaceFont : "";
        }
    });
    auto f_on_font_ms_set = [this, fontbutton_ms](){
        _pConfig->monospaceFont = fontbutton_ms->get_font_name();
        if (_pConfig->msDedicatedFont) {
            if (auto tag = _pCtMainWin->get_text_tag_table()->lookup(CtConst::TAG_ID_MONOSPACE)) {
                tag->property_font() = _pConfig->monospaceFont;
            }
        }
    };
    fontbutton_ms->signal_font_set().connect(f_on_font_ms_set);
    auto f_on_font_pt_set = [this, fontbutton_pt](){
        _pConfig->ptFont = fontbutton_pt->get_font_name();
        _pConfig->ptResetFontSize = 0;
        apply_for_each_window([](CtMainWin* win) { win->update_theme(); });
    };
    fontbutton_pt->signal_font_set().connect(f_on_font_pt_set);
    auto f_on_font_code_set = [this, fontbutton_code](){
        _pConfig->codeFont = fontbutton_code->get_font_name();
        _pConfig->codeResetFontSize = 0;
        apply_for_each_window([](CtMainWin* win) { win->update_theme(); });
    };
    fontbutton_code->signal_font_set().connect(f_on_font_code_set);
    auto f_on_font_tree_set = [this, fontbutton_tree](){
        _pConfig->treeFont = fontbutton_tree->get_font_name();
        _pConfig->treeResetFontSize = 0;
        apply_for_each_window([](CtMainWin* win) {
            win->update_theme();
            win->window_header_update();
            win->get_tree_store().update_nodes_icon(Gtk::TreeModel::iterator{}, false);
        });
    };
    fontbutton_tree->signal_font_set().connect(f_on_font_tree_set);
    button_reset_rt->signal_clicked().connect([fontbutton_rt, f_on_font_rt_set](){
        fontbutton_rt->set_font_name(CtConst::FONT_RT_DEFAULT);
        f_on_font_rt_set();
    });
    button_reset_pt->signal_clicked().connect([fontbutton_pt, f_on_font_pt_set](){
        fontbutton_pt->set_font_name(CtConst::FONT_PT_DEFAULT);
        f_on_font_pt_set();
    });
    button_reset_tree->signal_clicked().connect([fontbutton_tree, f_on_font_tree_set](){
        fontbutton_tree->set_font_name(CtConst::FONT_TREE_DEFAULT);
        f_on_font_tree_set();
    });
    button_reset_code->signal_clicked().connect([fontbutton_code, f_on_font_code_set](){
        fontbutton_code->set_font_name(CtConst::FONT_CODE_DEFAULT);
        f_on_font_code_set();
    });
    button_reset_ms->signal_clicked().connect([fontbutton_ms, f_on_font_ms_set](){
        fontbutton_ms->set_font_name(CtConst::FONT_MS_DEFAULT);
        f_on_font_ms_set();
    });

    checkbutton_win_title_doc_dir->signal_toggled().connect([this, checkbutton_win_title_doc_dir](){
        _pConfig->winTitleShowDocDir = checkbutton_win_title_doc_dir->get_active();
        _pCtMainWin->window_title_update();
    });
    checkbutton_show_node_name_header->signal_toggled().connect([this, checkbutton_show_node_name_header](){
        _pConfig->showNodeNameHeader = checkbutton_show_node_name_header->get_active();
        apply_for_each_window([this](CtMainWin* win) { win->show_hide_win_header(_pConfig->showNodeNameHeader); });
    });
    checkbutton_show_node_name_label->signal_toggled().connect([this, checkbutton_show_node_name_label](){
        _pConfig->showNodeNameLabel = checkbutton_show_node_name_label->get_active();
        apply_for_each_window([](CtMainWin* win) { win->window_header_update(); });
    });
    checkbutton_nn_header_full_path->signal_toggled().connect([this, checkbutton_nn_header_full_path](){
        _pConfig->nodeNameHeaderShowFullPath = checkbutton_nn_header_full_path->get_active();
        _pCtMainWin->window_header_update();
    });
    checkbutton_bookmarks_top_menu->signal_toggled().connect([this, checkbutton_bookmarks_top_menu](){
        _pConfig->bookmarksInTopMenu = checkbutton_bookmarks_top_menu->get_active();
        _pCtMainWin->menu_top_optional_bookmarks_enforce();
    });
    checkbutton_menubar_in_titlebar->signal_toggled().connect([this, checkbutton_menubar_in_titlebar](){
        _pConfig->menubarInTitlebar = checkbutton_menubar_in_titlebar->get_active();
        need_restart(RESTART_REASON::MENUBAR_IN_TITLEBAR);
    });
    checkbutton_word_count->signal_toggled().connect([this, checkbutton_word_count](){
        _pConfig->wordCountOn = checkbutton_word_count->get_active();
        apply_for_each_window([](CtMainWin* win) { win->update_selected_node_statusbar_info(); });
    });
    checkbutton_node_size->signal_toggled().connect([this, checkbutton_node_size](){
        _pConfig->nodeSizeOn = checkbutton_node_size->get_active();
        apply_for_each_window([](CtMainWin* win) { win->update_selected_node_statusbar_info(); });
    });
    checkbutton_subnodes->signal_toggled().connect([this, checkbutton_subnodes](){
        _pConfig->subnodesOn = checkbutton_subnodes->get_active();
        apply_for_each_window([](CtMainWin* win) { win->update_selected_node_statusbar_info(); });
    });
    spinbutton_toolbar_icons_size->signal_value_changed().connect([this, spinbutton_toolbar_icons_size](){
        _pConfig->toolbarIconSize = spinbutton_toolbar_icons_size->get_value_as_int();
        apply_for_each_window([this](CtMainWin* win) { win->set_toolbars_icon_size(_pConfig->toolbarIconSize); });
    });
    spinbutton_nodes_on_node_name_header->signal_value_changed().connect([this, spinbutton_nodes_on_node_name_header](){
        _pConfig->nodesOnNodeNameHeader = spinbutton_nodes_on_node_name_header->get_value_as_int();
        apply_for_each_window([](CtMainWin* win) { win->window_header_update(); });
    });
    checkbutton_nodes_on_header_auto_size->signal_toggled().connect([this, checkbutton_nodes_on_header_auto_size](){
        _pConfig->nodesOnNodeNameHeaderAutoSize = checkbutton_nodes_on_header_auto_size->get_active();
        apply_for_each_window([](CtMainWin* win) { win->window_header_update(); });
    });
    checkbutton_nodes_on_header_fifo->signal_toggled().connect([this, checkbutton_nodes_on_header_fifo](){
        _pConfig->nodesOnNodeNameHeaderFIFO = checkbutton_nodes_on_header_fifo->get_active();
        apply_for_each_window([](CtMainWin* win) { win->window_header_update(); });
    });
    checkbutton_header_full_width->signal_toggled().connect([this, checkbutton_header_full_width](){
        _pConfig->nodeNameHeaderFullWidth = checkbutton_header_full_width->get_active();
        apply_for_each_window([](CtMainWin* win) { win->config_switch_header_full_width(); });
    });
    spinbutton_scrollbar_min_size->signal_value_changed().connect([this, spinbutton_scrollbar_min_size](){
        _pConfig->scrollSliderMin = spinbutton_scrollbar_min_size->get_value_as_int();
        apply_for_each_window([](CtMainWin* win) { win->update_theme(); });
    });
    radiobutton_scrollbar_overlay_default->signal_toggled().connect([this, pRadiobutton_scrollbar_overlay_default=radiobutton_scrollbar_overlay_default](){
        if (not pRadiobutton_scrollbar_overlay_default->get_active()) return;
        _pConfig->overlayScroll = 2;
        need_restart(RESTART_REASON::OVERLAY_SCROLL);
    });
    radiobutton_scrollbar_overlay_on->signal_toggled().connect([this, pRadiobutton_scrollbar_overlay_on=radiobutton_scrollbar_overlay_on](){
        if (not pRadiobutton_scrollbar_overlay_on->get_active()) return;
        _pConfig->overlayScroll = 1;
        _pCtMainWin->getScrolledwindowText().set_overlay_scrolling(static_cast<bool>(_pConfig->overlayScroll));
    });
    radiobutton_scrollbar_overlay_off->signal_toggled().connect([this, pRadiobutton_scrollbar_overlay_off=radiobutton_scrollbar_overlay_off](){
        if (not pRadiobutton_scrollbar_overlay_off->get_active()) return;
        _pConfig->overlayScroll = 0;
        _pCtMainWin->getScrolledwindowText().set_overlay_scrolling(static_cast<bool>(_pConfig->overlayScroll));
    });
    checkbutton_tooltips_enable_tree->signal_toggled().connect([this, checkbutton_tooltips_enable_tree](){
        _pConfig->treeTooltips = checkbutton_tooltips_enable_tree->get_active();
        apply_for_each_window([this](CtMainWin* win) { win->get_tree_view().set_tooltips_enable(_pConfig->treeTooltips/*on*/); });
    });
    checkbutton_tooltips_enable_menus->signal_toggled().connect([this, checkbutton_tooltips_enable_menus](){
        _pConfig->menusTooltips = checkbutton_tooltips_enable_menus->get_active();
        need_restart(RESTART_REASON::MENUS_TOOLTIPS);
    });
    checkbutton_tooltips_enable_toolbar->signal_toggled().connect([this, checkbutton_tooltips_enable_toolbar](){
        _pConfig->toolbarTooltips = checkbutton_tooltips_enable_toolbar->get_active();
        _pCtMainWin->emit_app_apply_for_each_window([](CtMainWin* win) { win->menu_rebuild_toolbars(true/*new_toolbar*/); });
    });
    spinbutton_find_all_max_in_page->signal_value_changed().connect([this, spinbutton_find_all_max_in_page](){
        _pConfig->maxMatchesInPage = spinbutton_find_all_max_in_page->get_value_as_int();
        _pCtMainWin->get_ct_actions()->find_matches_store_reset();
    });
    checkbutton_store_latest_searches->signal_toggled().connect([this, checkbutton_store_latest_searches](){
        _pConfig->storeLatestSearches = checkbutton_store_latest_searches->get_active();
    });
    return pMainBox;
}

Gtk::Widget* CtPrefDlg::build_tab_timeline()
{
    // --- Enable checkbox ---
    auto checkbutton_enable = Gtk::manage(new Gtk::CheckButton{_("Enable Timeline")});
    checkbutton_enable->set_active(_pConfig->timelineEnabled);

    // --- Retention frame ---
    auto vbox_retention = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL, 4});
    auto hbox_retention_days = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4});
    auto label_retention_days = Gtk::manage(new Gtk::Label{_("Retention (days of use)")});
    label_retention_days->set_margin_start(2);
    Glib::RefPtr<Gtk::Adjustment> adj_retention = Gtk::Adjustment::create(_pConfig->timelineMaxUseDays, 0, 365, 1);
    auto spinbutton_retention = Gtk::manage(new Gtk::SpinButton{adj_retention});
    spinbutton_retention->set_tooltip_text(_("Entries are kept for this many days that CherryTree is actually used, not calendar days. 0 = unlimited."));
    hbox_retention_days->pack_start(*label_retention_days, false, false);
    hbox_retention_days->pack_start(*spinbutton_retention, false, false);
    vbox_retention->pack_start(*hbox_retention_days, false, false);
    Gtk::Frame* frame_retention = new_managed_frame_with_align(_("Retention"), vbox_retention);

    // --- Replay frame ---
    auto vbox_replay = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL, 4});
    auto hbox_replay_cycles = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4});
    auto label_replay_cycles = Gtk::manage(new Gtk::Label{_("Replay cycles")});
    label_replay_cycles->set_margin_start(2);
    Glib::RefPtr<Gtk::Adjustment> adj_replay = Gtk::Adjustment::create(_pConfig->timelineReplayCycles, 1, 10, 1);
    auto spinbutton_replay = Gtk::manage(new Gtk::SpinButton{adj_replay});
    spinbutton_replay->set_tooltip_text(_("Number of times to cycle between before/after states when replaying a timeline entry."));
    auto hbox_highlight_color = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4});
    auto label_highlight_color = Gtk::manage(new Gtk::Label{_("Highlight Color")});
    label_highlight_color->set_margin_start(2);
    auto colorbutton_highlight = Gtk::manage(new Gtk::ColorButton{Gdk::RGBA(_pConfig->timelineHighlightColor)});
    colorbutton_highlight->set_tooltip_text(_("Color of the area highlighted while a timeline entry is replayed."));
    hbox_replay_cycles->pack_start(*label_replay_cycles, false, false);
    hbox_replay_cycles->pack_start(*spinbutton_replay, false, false);
    vbox_replay->pack_start(*hbox_replay_cycles, false, false);
    hbox_highlight_color->pack_start(*label_highlight_color, false, false);
    hbox_highlight_color->pack_start(*colorbutton_highlight, false, false);
    vbox_replay->pack_start(*hbox_highlight_color, false, false);
    Gtk::Frame* frame_replay = new_managed_frame_with_align(_("Replay"), vbox_replay);

    // --- Display frame ---
    auto vbox_display = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL, 4});
    auto checkbutton_show_icons = Gtk::manage(new Gtk::CheckButton{_("Show Node Icons")});
    checkbutton_show_icons->set_active(_pConfig->timelineShowIcons);
    auto checkbutton_show_visits = Gtk::manage(new Gtk::CheckButton{_("Show Visited Nodes")});
    checkbutton_show_visits->set_active(_pConfig->timelineShowVisits);
    checkbutton_show_visits->set_tooltip_text(_("Opening a node adds it to the timeline, so that the timeline lists the nodes visited as well as the ones changed."));
    vbox_display->pack_start(*checkbutton_show_icons, false, false);
    vbox_display->pack_start(*checkbutton_show_visits, false, false);
    Gtk::Frame* frame_display = new_managed_frame_with_align(_("Display"), vbox_display);

    // --- Actions frame ---
    auto vbox_actions = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL, 4});
    auto button_clear_timeline = Gtk::manage(new Gtk::Button{_("Clear Timeline")});
    button_clear_timeline->set_halign(
        Gtk::Align::ALIGN_START
    );
    vbox_actions->pack_start(*button_clear_timeline, false, false);
    Gtk::Frame* frame_actions = new_managed_frame_with_align(_("Actions"), vbox_actions);

    // --- Main box ---
    auto pMainBox = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL, 3});
    pMainBox->set_margin_start(6);
    pMainBox->set_margin_top(6);
    pMainBox->pack_start(*checkbutton_enable, false, false);
    pMainBox->pack_start(*frame_retention, false, false);
    pMainBox->pack_start(*frame_replay, false, false);
    pMainBox->pack_start(*frame_display, false, false);
    pMainBox->pack_start(*frame_actions, false, false);

    // Initial sensitivity based on enabled state
    frame_retention->set_sensitive(_pConfig->timelineEnabled);
    frame_replay->set_sensitive(_pConfig->timelineEnabled);
    frame_display->set_sensitive(_pConfig->timelineEnabled);
    frame_actions->set_sensitive(_pConfig->timelineEnabled);

    // --- Signal handlers ---
    checkbutton_enable->signal_toggled().connect([this, checkbutton_enable, frame_retention, frame_replay, frame_display, frame_actions](){
        _pConfig->timelineEnabled = checkbutton_enable->get_active();
        frame_retention->set_sensitive(_pConfig->timelineEnabled);
        frame_replay->set_sensitive(_pConfig->timelineEnabled);
        frame_display->set_sensitive(_pConfig->timelineEnabled);
        frame_actions->set_sensitive(_pConfig->timelineEnabled);
        apply_for_each_window([this](CtMainWin* win) {
            if (!_pConfig->timelineEnabled) {
                win->show_hide_timeline_panel(false);
            }
            win->menu_rebuild_toolbars(true);
            win->menu_rebuild_menubar();
        });
    });
    spinbutton_retention->signal_value_changed().connect([this, spinbutton_retention](){
        _pConfig->timelineMaxUseDays = spinbutton_retention->get_value_as_int();
    });
    spinbutton_replay->signal_value_changed().connect([this, spinbutton_replay](){
        _pConfig->timelineReplayCycles = spinbutton_replay->get_value_as_int();
    });
    colorbutton_highlight->signal_color_set().connect([this, colorbutton_highlight](){
        _pConfig->timelineHighlightColor = CtRgbUtil::rgb_to_string_24(colorbutton_highlight->get_rgba());
    });
    checkbutton_show_icons->signal_toggled().connect([this, checkbutton_show_icons](){
        _pConfig->timelineShowIcons = checkbutton_show_icons->get_active();
        apply_for_each_window([](CtMainWin* win) { win->get_timeline_panel()->update_show_icons(); });
    });
    checkbutton_show_visits->signal_toggled().connect([this, checkbutton_show_visits](){
        _pConfig->timelineShowVisits = checkbutton_show_visits->get_active();
    });
    button_clear_timeline->signal_clicked().connect([this](){
        apply_for_each_window([](CtMainWin* win) { win->get_timeline_panel()->clear(); });
    });

    return pMainBox;
}

Gtk::Widget* CtPrefDlg::build_tab_links()
{
    auto vbox_links_actions = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL});
    auto checkbutton_custom_weblink_cmd = Gtk::manage(new Gtk::CheckButton{_("Enable Custom Web Link Clicked Action")});
    auto entry_custom_weblink_cmd = Gtk::manage(new Gtk::Entry{});
    auto checkbutton_custom_filelink_cmd = Gtk::manage(new Gtk::CheckButton{_("Enable Custom File Link Clicked Action")});
    auto entry_custom_filelink_cmd = Gtk::manage(new Gtk::Entry{});
    auto checkbutton_custom_folderlink_cmd = Gtk::manage(new Gtk::CheckButton{_("Enable Custom Folder Link Clicked Action")});
    auto entry_custom_folderlink_cmd = Gtk::manage(new Gtk::Entry{});
    vbox_links_actions->pack_start(*checkbutton_custom_weblink_cmd, false, false);
    vbox_links_actions->pack_start(*entry_custom_weblink_cmd, false, false);
    vbox_links_actions->pack_start(*checkbutton_custom_filelink_cmd, false, false);
    vbox_links_actions->pack_start(*entry_custom_filelink_cmd, false, false);
    vbox_links_actions->pack_start(*checkbutton_custom_folderlink_cmd, false, false);
    vbox_links_actions->pack_start(*entry_custom_folderlink_cmd, false, false);

    Gtk::Frame* frame_links_actions = new_managed_frame_with_align(_("Custom Actions"), vbox_links_actions);

    checkbutton_custom_weblink_cmd->set_active(_pConfig->weblinkCustomOn);
    entry_custom_weblink_cmd->set_sensitive(_pConfig->weblinkCustomOn);
    entry_custom_weblink_cmd->set_text(_pConfig->weblinkCustomAct);
    checkbutton_custom_filelink_cmd->set_active(_pConfig->filelinkCustomOn);
    entry_custom_filelink_cmd->set_sensitive(_pConfig->filelinkCustomOn);
    entry_custom_filelink_cmd->set_text(_pConfig->filelinkCustomAct);
    checkbutton_custom_folderlink_cmd->set_active(_pConfig->folderlinkCustomOn);
    entry_custom_folderlink_cmd->set_sensitive(_pConfig->folderlinkCustomOn);
    entry_custom_folderlink_cmd->set_text(_pConfig->folderlinkCustomAct);

    auto grid_links_colors = Gtk::manage(new Gtk::Grid{});
    grid_links_colors->set_row_spacing(2);
    grid_links_colors->set_column_spacing(15);
    grid_links_colors->set_row_homogeneous(true);

    auto label_col_link_webs = Gtk::manage(new Gtk::Label{_("To WebSite")});
    auto colorbutton_col_link_webs = Gtk::manage(new Gtk::ColorButton{Gdk::RGBA(_pConfig->colLinkWebs)});
    auto label_col_link_node = Gtk::manage(new Gtk::Label{_("To Node")});
    auto colorbutton_col_link_node = Gtk::manage(new Gtk::ColorButton{Gdk::RGBA(_pConfig->colLinkNode)});
    auto label_col_link_file = Gtk::manage(new Gtk::Label{_("To File")});
    auto colorbutton_col_link_file = Gtk::manage(new Gtk::ColorButton{Gdk::RGBA(_pConfig->colLinkFile)});
    auto label_col_link_fold = Gtk::manage(new Gtk::Label{_("To Folder")});
    auto colorbutton_col_link_fold = Gtk::manage(new Gtk::ColorButton{Gdk::RGBA(_pConfig->colLinkFold)});

    grid_links_colors->attach(*label_col_link_webs, 0, 0, 1, 1);
    grid_links_colors->attach(*colorbutton_col_link_webs, 1, 0, 1, 1);

    grid_links_colors->attach(*label_col_link_node, 0, 1, 1, 1);
    grid_links_colors->attach(*colorbutton_col_link_node, 1, 1, 1, 1);

    grid_links_colors->attach(*label_col_link_file, 2, 0, 1, 1);
    grid_links_colors->attach(*colorbutton_col_link_file, 3, 0, 1, 1);

    grid_links_colors->attach(*label_col_link_fold, 2, 1, 1, 1);
    grid_links_colors->attach(*colorbutton_col_link_fold, 3, 1, 1, 1);

    Gtk::Frame* frame_links_colors = new_managed_frame_with_align(_("Colors"), grid_links_colors);

    auto vbox_links_misc = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL});
    auto checkbutton_links_doubleclick = Gtk::manage(new Gtk::CheckButton{_("Double Click for Link Action")});
    checkbutton_links_doubleclick->set_active(_pConfig->doubleClickLink);
    auto checkbutton_links_underline = Gtk::manage(new Gtk::CheckButton{_("Underline Links")});
    checkbutton_links_underline->set_active(_pConfig->linksUnderline);
    auto checkbutton_links_relative = Gtk::manage(new Gtk::CheckButton{_("Use Relative Paths for Files And Folders")});
    checkbutton_links_relative->set_active(_pConfig->linksRelative);
    auto hbox_anchor_size = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_HORIZONTAL, 4/*spacing*/});
    auto label_anchor_size = Gtk::manage(new Gtk::Label{_("Anchor Size")});
    Glib::RefPtr<Gtk::Adjustment> adj_anchor_size = Gtk::Adjustment::create(_pConfig->anchorSize, 1, 1000, 1);
    auto spinbutton_anchor_size = Gtk::manage(new Gtk::SpinButton{adj_anchor_size});
    spinbutton_anchor_size->set_value(_pConfig->anchorSize);
    hbox_anchor_size->pack_start(*label_anchor_size, false, false);
    hbox_anchor_size->pack_start(*spinbutton_anchor_size, false, false);
    vbox_links_misc->pack_start(*checkbutton_links_doubleclick, false, false);
    vbox_links_misc->pack_start(*checkbutton_links_underline, false, false);
    vbox_links_misc->pack_start(*checkbutton_links_relative, false, false);
    vbox_links_misc->pack_start(*hbox_anchor_size, false, false);

    Gtk::Frame* frame_links_misc = new_managed_frame_with_align(_("Miscellaneous"), vbox_links_misc);

    auto pMainBox = Gtk::manage(new Gtk::Box{Gtk::ORIENTATION_VERTICAL, 3/*spacing*/});
    pMainBox->set_margin_start(6);
    pMainBox->set_margin_top(6);
    pMainBox->pack_start(*frame_links_actions, false, false);
    pMainBox->pack_start(*frame_links_colors, false, false);
    pMainBox->pack_start(*frame_links_misc, false, false);

    checkbutton_custom_weblink_cmd->signal_toggled().connect([this, checkbutton_custom_weblink_cmd, entry_custom_weblink_cmd](){
        _pConfig->weblinkCustomOn = checkbutton_custom_weblink_cmd->get_active();
        entry_custom_weblink_cmd->set_sensitive(_pConfig->weblinkCustomOn);
    });
    entry_custom_weblink_cmd->signal_changed().connect([this, entry_custom_weblink_cmd](){
        _pConfig->weblinkCustomAct = entry_custom_weblink_cmd->get_text();
    });
    checkbutton_custom_filelink_cmd->signal_toggled().connect([this, checkbutton_custom_filelink_cmd, entry_custom_filelink_cmd](){
        _pConfig->filelinkCustomOn = checkbutton_custom_filelink_cmd->get_active();
        entry_custom_filelink_cmd->set_sensitive(_pConfig->filelinkCustomOn);
    });
    entry_custom_filelink_cmd->signal_changed().connect([this, entry_custom_filelink_cmd](){
        _pConfig->filelinkCustomAct = entry_custom_filelink_cmd->get_text();
    });
    checkbutton_custom_folderlink_cmd->signal_toggled().connect([this, checkbutton_custom_folderlink_cmd, entry_custom_folderlink_cmd](){
        _pConfig->folderlinkCustomOn = checkbutton_custom_folderlink_cmd->get_active();
        entry_custom_folderlink_cmd->set_sensitive(_pConfig->folderlinkCustomOn);
    });
    entry_custom_folderlink_cmd->signal_changed().connect([this, entry_custom_folderlink_cmd](){
        _pConfig->folderlinkCustomAct = entry_custom_folderlink_cmd->get_text();
    });
    checkbutton_links_doubleclick->signal_toggled().connect([this, checkbutton_links_doubleclick](){
        _pConfig->doubleClickLink = checkbutton_links_doubleclick->get_active();
    });
    checkbutton_links_relative->signal_toggled().connect([this, checkbutton_links_relative](){
        _pConfig->linksRelative = checkbutton_links_relative->get_active();
    });
    checkbutton_links_underline->signal_toggled().connect([this, checkbutton_links_underline](){
        _pConfig->linksUnderline = checkbutton_links_underline->get_active();
        need_restart(RESTART_REASON::LINKS);
    });
    spinbutton_anchor_size->signal_value_changed().connect([this, spinbutton_anchor_size](){
        _pConfig->anchorSize = spinbutton_anchor_size->get_value_as_int();
        need_restart(RESTART_REASON::ANCHOR_SIZE);
    });
    colorbutton_col_link_webs->signal_color_set().connect([this, colorbutton_col_link_webs](){
        _pConfig->colLinkWebs = CtRgbUtil::rgb_to_string_24(colorbutton_col_link_webs->get_rgba());
        need_restart(RESTART_REASON::COLOR);
    });
    colorbutton_col_link_node->signal_color_set().connect([this, colorbutton_col_link_node](){
        _pConfig->colLinkNode = CtRgbUtil::rgb_to_string_24(colorbutton_col_link_node->get_rgba());
        need_restart(RESTART_REASON::COLOR);
    });
    colorbutton_col_link_file->signal_color_set().connect([this, colorbutton_col_link_file](){
        _pConfig->colLinkFile =  CtRgbUtil::rgb_to_string_24(colorbutton_col_link_file->get_rgba());
        need_restart(RESTART_REASON::COLOR);
    });
    colorbutton_col_link_fold->signal_color_set().connect([this, colorbutton_col_link_fold](){
        _pConfig->colLinkFold = CtRgbUtil::rgb_to_string_24(colorbutton_col_link_fold->get_rgba());
        need_restart(RESTART_REASON::COLOR);
    });

    return pMainBox;
}

void CtPrefDlg::need_restart(RESTART_REASON reason, const gchar* msg /*= nullptr*/)
{
    if (!(_restartReasons & (int)reason)) {
        _restartReasons |= (int)reason;
        CtDialogs::info_dialog(msg ? msg : _("This Change will have Effect Only After Restarting CherryTree."), *this);
    }
}

void CtPrefDlg::apply_for_each_window(std::function<void(CtMainWin*)> callback)
{
    _pCtMainWin->emit_app_apply_for_each_window(callback);
}
