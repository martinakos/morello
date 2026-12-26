/*
 * ct_dialogs.h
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

#pragma once

#include "ct_misc_utils.h"
#include "ct_filesystem.h"
#include "ct_types.h"
#include <glibconfig.h>
#include <gtkmm.h>
#include <array>
#include <set>
#include <functional>

class CtMainWin;
class CtTreeStore;
class CtImagePng;
struct CtNodeData;

class CtDialogTextEntry : public Gtk::Dialog
{
public:
    CtDialogTextEntry(const CtString& title,
                      const bool forPassword,
                      Gtk::Window* pParentWin);
    CtString get_entry_text() { return _entry.get_text(); }

protected:
    bool _on_entry_key_press_event(GdkEventKey* pEventKey);
    void _on_entry_icon_press(Gtk::EntryIconPosition /*iconPosition*/, const GdkEventButton* /*pEvent*/) { _entry.set_text(""); }
    Gtk::Entry _entry;
    // only added for a password entry, lets the user check what they typed
    Gtk::CheckButton _checkbuttonShow;
};

template<class GtkStoreBase> class CtChooseDialogStore : public GtkStoreBase
{
public:
    struct CtChooseDialogModelColumns : public Gtk::TreeModelColumnRecord 
    {
        Gtk::TreeModelColumn<std::string>   stock_id;
        Gtk::TreeModelColumn<CtString> key;
        Gtk::TreeModelColumn<CtString> desc;
        Gtk::TreeModelColumn<int64_t>        node_id;
        CtChooseDialogModelColumns() {
            add(stock_id);
            add(key);
            add(desc);
            add(node_id);
        }
    } columns;

public:
    static Glib::RefPtr<CtChooseDialogStore<GtkStoreBase>> create()
    {
        Glib::RefPtr<CtChooseDialogStore<GtkStoreBase>> rModel{new CtChooseDialogStore<GtkStoreBase>()};
        rModel->set_column_types(rModel->columns);
        return rModel;
    }
    void add_row(const std::string& stock_id,
                 const std::string& key,
                 const std::string& desc,
                 int64_t node_id = 0)
    {
        Gtk::TreeRow row = *GtkStoreBase::append();
        row[columns.stock_id] = stock_id;
        row[columns.key] = key;
        row[columns.desc] = desc;
        row[columns.node_id] = node_id;
    }
};

typedef CtChooseDialogStore<Gtk::ListStore> CtChooseDialogListStore;
typedef CtChooseDialogStore<Gtk::TreeStore> CtChooseDialogTreeStore;

struct CtTableStyle; // defined in ct_table.h

namespace CtDialogs {

enum class CtStartDialogAction { None, NewDoc, OpenFile, OpenFolder, OpenRecent };

CtStartDialogAction start_dialog(CtMainWin* pCtMainWin,
                                 const CtRecentDocsFilepaths& recent_docs,
                                 bool remember_recent_docs,
                                 std::string& recent_filepath,
                                 bool& dont_show_again);

CtTreeRowIter choose_item_dialog(Gtk::Window& parent,
                                 const CtString& title,
                                 Glib::RefPtr<CtChooseDialogListStore> model,
                                 const char* single_column_name = nullptr,
                                 const std::string& pathToSelect = "0",
                                 std::optional<std::pair<int,int>> use_size = std::nullopt,
                                 const bool column_is_colour = false);

// Dialog to select between the Selected Node/Selected Node + Subnodes/All Tree
CtExporting selnode_selnodeandsub_alltree_dialog(Gtk::Window& parent,
                                                 bool also_selection,
                                                 bool* last_include_node_name,
                                                 bool* last_new_node_page,
                                                 bool* last_index_in_page,
                                                 bool* last_single_file);

// Dialog to select a color, featuring a palette
enum class CtPickDlgState {SELECTED, CANCEL, REMOVE_COLOR, CALL_AGAIN };
CtPickDlgState colour_pick_dialog(CtMainWin* pCtMainWin, const CtString& title,
                                  CtString& colour, bool allow_remove_colour);

// The Question dialog, returns True if the user presses OK
// Ask for the password of an existing protected area. Empty means cancelled.
CtString ask_area_password_dialog(const CtString& nodeName, Gtk::Window& parent);

// Ask twice for a new protected area password, with the warning that losing it
// loses the content. Empty means cancelled.
CtString new_area_password_dialog(const CtString& nodeName, Gtk::Window& parent);

bool question_dialog(const CtString& message,
                     Gtk::Window& parent);

// The Info dialog
void info_dialog(const CtString& message,
                 Gtk::Window& parent);

// The Info dialog with lines of text to copy between the message and the message after:
// each item is a label and its text, shown selectable with a Copy button
void info_dialog_with_copy(const CtString& message,
                           const std::vector<std::pair<CtString, CtString>>& itemsToCopy,
                           const CtString& messageAfter,
                           Gtk::Window& parent);

// Asks the user whether an AI agent may make a change; details are shown one per line
// and preview, when set, is a picture of what goes. offerTimed adds a button that allows
// such changes for the next minutes, without asking.
enum class CtAgentConfirm { Deny, Allow, AllowTimed };
CtAgentConfirm agent_confirm_dialog(Gtk::Window& parent,
                                    const CtString& summary,
                                    const std::vector<CtString>& details,
                                    CtPixbufPtr preview,
                                    const bool offerTimed);

// The Warning dialog
void warning_dialog(const CtString& message,
                    Gtk::Window& parent);

// The Error dialog
void error_dialog(const CtString& message,
                  Gtk::Window& parent);

// Dialog to Select a Node
CtTreeRowIter choose_node_dialog(CtMainWin* pCtMainWin,
                                 Gtk::TreeView& parentTreeView,
                                 const CtString& title,
                                 CtTreeStore* treestore,
                                 CtTreeRowIter sel_tree_iter);

// Handle the Bookmarks List
void bookmarks_handle_dialog(CtMainWin* pCtMainWin);

// Dialog to select a Date
std::time_t date_select_dialog(Gtk::Window& parent,
                               const CtString& title,
                               const std::time_t& curr_time);

void no_matches_dialog(CtMainWin* pCtMainWin,
                       const CtString& title,
                       const CtString& message);

// the All Matches Dialog
void match_dialog(const std::string& str_find,
                  CtMainWin* ctMainWin,
                  CtSearchState& s_state);

void iterated_find_dialog(CtMainWin* pCtMainWin,
                          CtSearchState& s_state);

void dialog_search(CtMainWin* pCtMainWin,
                   const CtString& title,
                   CtSearchOptions& s_options,
                   CtSearchState& s_state,
                   bool multiple_nodes);

// Insert/Edit Anchor Name
CtString img_n_entry_dialog(Gtk::Window& parent,
                                 const CtString& title,
                                 const CtString& entry_content,
                                 const char* img_stock,
                                 const CtString& timestampFormat = "",
                                 int64_t tsCreation = 0,
                                 int64_t tsLastSave = 0);

// Dialog to Insert/Edit Links
bool link_handle_dialog(CtMainWin& ctMainWin,
                        const CtString& title,
                        CtTreeRowIter sel_tree_iter,
                        CtLinkEntry& link_entry);

struct CtFileSelectArgs
{
    fs::path                    curr_folder;
    fs::path                    curr_file_name;
    CtString               filter_name;
    std::vector<CtString>  filter_pattern;
    std::vector<CtString>  filter_mime;
    bool                        overwrite_confirmation{true};
};

std::string file_select_dialog(Gtk::Window* pParentWin, const CtFileSelectArgs& args);

std::string folder_select_dialog(Gtk::Window* pParentWin, const std::string& curr_folder);

std::string file_save_as_dialog(Gtk::Window* pParentWin, const CtFileSelectArgs& args);

std::string folder_save_as_dialog(Gtk::Window* pParentWin, const CtFileSelectArgs& args);

// Insert/Edit Image (non-modal; calls onAccept with the resulting pixbuf on OK)
void image_handle_dialog(Gtk::Window& parent_win,
                         CtPixbufPtr rOriginalPixbuf,
                         std::function<void(CtPixbufPtr)> onAccept,
                         CtPixbufPtr rHighResPixbuf = {},
                         const CtString& timestampFormat = "",
                         int64_t tsCreation = 0,
                         int64_t tsLastSave = 0,
                         CtImagePng* pImagePng = nullptr);
// Insert/Edit Latex
CtString latex_handle_dialog(CtMainWin* pCtMainWin,
                                  const CtString& latex_text,
                                  int64_t tsCreation = 0,
                                  int64_t tsLastSave = 0);

// Append "Created" / "Modified" read-only labels to a dialog content area.
void append_widget_timestamps(Gtk::Box& vbox, int64_t tsCreation, int64_t tsLastSave, const CtString& timestampFormat);

// Opens the CodeBox Handle Dialog
bool codeboxhandle_dialog(CtMainWin* pCtMainWin,
                          const CtString& title,
                          int64_t tsCreation = 0,
                          int64_t tsLastSave = 0);

struct CtCanvasPropsDialogData {
    std::string name;
    std::string bgColor;
    double bgOpacity;
    double cornerRadius;
    bool showBorderWhenInactive;
    int64_t tsCreation{0};
    int64_t tsLastSave{0};
};

bool canvas_properties_dialog(CtMainWin* pCtMainWin,
                              CtCanvasPropsDialogData& data);

struct CtStorageSelectArgs
{
    CtDocType     ctDocType{CtDocType::None};
    CtDocEncrypt  ctDocEncrypt{CtDocEncrypt::None};
    CtString password;
    bool          showAutosaveOptions{false};
};

// Choose the CherryTree data storage type and protection
bool choose_data_storage_dialog(CtMainWin* pCtMainWin, CtStorageSelectArgs& args);

bool node_prop_dialog(const CtString &title,
                      CtMainWin* pCtMainWin,
                      CtNodeData& nodeData,
                      const std::set<CtString>& tags_set);

CtYesNoCancel exit_save_dialog(CtMainWin& ct_main_win);

bool exec_code_confirm_dialog(CtMainWin& ct_main_win,
                              const std::string& syntax_highl,
                              const CtString& code_txt);

// Application About Dialog
void dialog_about(Gtk::Window& parent, CtPixbufPtr icon);

std::string dialog_palette(CtMainWin* pCtMainWin);
int64_t dialog_selnode(CtMainWin* pCtMainWin, const CtString& entryStr);

void summary_info_dialog(CtMainWin* pCtMainWin, const CtSummaryInfo& summaryInfo);

enum class TableHandleResp { Cancel, Ok, OkFromFile };
TableHandleResp table_handle_dialog(CtMainWin* pCtMainWin,
                                    const CtString& title,
                                    const bool is_insert,
                                    bool& is_light,
                                    bool& is_rich,
                                    CtTableStyle* pTableStyle = nullptr,
                                    size_t currentRow = 0,
                                    size_t currentCol = 0,
                                    size_t numRows = 0,
                                    size_t numCols = 0,
                                    int currentColWidth = 0,
                                    int64_t tsCreation = 0,
                                    int64_t tsLastSave = 0);

} // namespace CtDialogs
