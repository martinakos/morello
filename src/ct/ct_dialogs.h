/*
 * ct_dialogs.h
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

#pragma once

#include "ct_node_content.h"
#include "ct_pixbuf.h"
#include "ct_string.h"
#include "ct_types.h"
#include "ct_filesystem.h"
#include <ctime>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

class CtImagePng;
class CtMainWin;
class CtTreeIter;
class QDialog;
class QGroupBox;
class QLabel;
class QVBoxLayout;
class QWidget;
struct CtFindState;
struct CtNodeData;

// All messages are plain text
namespace CtDialogs {

// Without a user in front of it, such as in the tests and on the command line: the messages go
// to the log, and the questions get the answer that changes nothing
void set_no_gui(bool noGui);
bool get_no_gui();

bool question_dialog(const CtString& message, QWidget& parent, const bool isNoDefault = false);
void info_dialog(const CtString& message, QWidget& parent);
void warning_dialog(const CtString& message, QWidget& parent);
void error_dialog(const CtString& message, QWidget& parent);

CtYesNoCancel exit_save_dialog(QWidget& parent);
// The file and the open document have changed. Yes saves the document, No opens the file again
CtYesNoCancel changed_outside_dialog(QWidget& parent);
// Whether to write over a file that is there
bool replace_file_dialog(const fs::path& filepath, QWidget& parent);

// A window of Qt, such as the ones for the printer, gets the margins of the other windows, and the width that
// its texts and fields need: Qt opens it with the width of the part that is shown first
void fit_dialog_of_qt(QDialog& dialog);

// Ask for the password of an existing protected area. Empty means cancelled.
CtString ask_area_password_dialog(const CtString& nodeName, QWidget& parent);

// Ask twice for a new protected area password, with the warning that losing it
// loses the content. Empty means cancelled.
CtString new_area_password_dialog(const CtString& nodeName, QWidget& parent, bool isNewArea = true);

// ---- ct_dialogs_gen_purp.cc

// A title in bold over what belongs to it, with a line around when it is framed
QGroupBox* group_box(const CtString& title, const bool framed = false);

// OK and Cancel at the bottom. False when the dialog is cancelled, and without a user in front of it. The name of the OK
// button can say what it does. pOther goes to the other side
bool run_ok_cancel(QDialog& dialog, QVBoxLayout* pLayout, const CtString& okName = {}, QWidget* pOther = nullptr,
                   const std::function<bool()>& fCheck = {} /*false keeps it open*/, bool isMovable = false);

// As QDialog::exec(), for a dialog that the user can move. GNOME fixes the modal ones to their window. This one is not modal for
// the desktop, and the other windows of the program wait until it is closed
int exec_movable(QDialog& dialog);

struct CtChooseItem
{
    std::string icon;
    CtString    text;
    std::string command{}; // the one that has the icon
};
// The number of the chosen item. With as_grid only the icons are shown, one beside the other: the ones of the nodes
std::optional<size_t> choose_item_dialog(QWidget& parent,
                                         const CtString& title,
                                         const std::vector<CtChooseItem>& items,
                                         const size_t selected = 0u,
                                         const bool as_grid = false,
                                         const bool with_filter = false);

// Empty when cancelled
CtString emoji_dialog(QWidget& parent);

enum class CtPickDlgState { SELECTED, CANCEL, REMOVE_COLOR };
CtPickDlgState colour_pick_dialog(CtMainWin* pCtMainWin, const CtString& title, CtString& colour, const bool allow_remove_colour,
                                  QWidget* pParent = nullptr /*the main window*/);

// Empty means cancelled
CtString img_n_entry_dialog(QWidget& parent,
                            const CtString& title,
                            const CtString& entry_content,
                            const char* icon,
                            const CtString& timestampFormat = "",
                            const int64_t tsCreation = 0,
                            const int64_t tsLastSave = 0);

// What a window tells, beside its buttons
QLabel* quiet_label(const CtString& text);
// When something was made and changed, in two lines
CtString dates_text(int64_t tsCreation, int64_t tsLastSave, const CtString& timestampFormat);
// When an object was made and changed. An unknown time, 0, is a line. Null when nothing is known
QLabel* dates_label(const int64_t tsCreation, const int64_t tsLastSave, const CtString& timestampFormat);

struct CtFileSelectArgs
{
    fs::path              curr_folder;
    fs::path              curr_file_name;
    CtString              filter_name;
    std::vector<CtString> filter_pattern;
    bool                  overwrite_confirmation{true};
    std::string           extension; // for a file to save: it is added when the name has none, with its dot
    CtString              title;     // for a file to save, when it is not the usual one
};
// An empty path means cancelled
std::string file_select_dialog(QWidget* pParentWin, const CtFileSelectArgs& args);
std::string folder_select_dialog(QWidget* pParentWin, const std::string& curr_folder);
std::string file_save_as_dialog(QWidget* pParentWin, const CtFileSelectArgs& args);

// ---- ct_dialogs_tree.cc

// okName: what its main button says. depth: of the node in the tree, 0 for the ones at the top
bool node_prop_dialog(const CtString& title, const CtString& okName, CtMainWin* pCtMainWin, CtNodeData& nodeData, const int depth, const std::set<CtString>& tags_set);

CtTreeIter choose_node_dialog(CtMainWin* pCtMainWin, const CtString& title, const CtTreeIter& selected);

// Which nodes an operation is for. The options that are null are not shown
CtExporting selnode_selnodeandsub_alltree_dialog(QWidget& parent,
                                                 const bool also_selection,
                                                 bool* last_include_node_name,
                                                 bool* last_new_node_page,
                                                 bool* last_index_in_page,
                                                 bool* last_single_file);

void summary_info_dialog(CtMainWin* pCtMainWin, const CtSummaryInfo& summaryInfo);

// ---- ct_dialogs_link.cc

bool link_handle_dialog(CtMainWin& ctMainWin, const bool isNew, CtLinkEntry& link_entry);

// ---- ct_dialogs_palette.cc

// The id of the chosen command, empty when cancelled
std::string dialog_palette(CtMainWin* pCtMainWin);

// ---- ct_dialogs_tags.cc

void tags_window(CtMainWin* pCtMainWin);

// ---- ct_dialogs_about.cc

void dialog_about(QWidget& parent);
// The Info dialog with lines of text to copy between the message and the message after. Its window has the name INFO_WITH_COPY
inline constexpr const char* INFO_WITH_COPY{"info_with_copy"};
void info_dialog_with_copy(const CtString& message,
                           const std::vector<std::pair<CtString, CtString>>& entries,
                           const CtString& messageAfter,
                           QWidget& parent);

// Asks the user whether an AI agent may make a change. The details are shown one per line, and
// the preview, when there is one, is a picture of what goes. offerTimed adds a button that
// allows such changes for the next minutes, without asking
enum class CtAgentConfirm { Deny, Allow, AllowTimed };
CtAgentConfirm agent_confirm_dialog(QWidget& parent,
                                    const CtString& summary,
                                    const std::vector<CtString>& details,
                                    const CtPixbufPtr& preview,
                                    const bool offerTimed);

// ---- ct_dialogs_find.cc

// The window to search and to replace, for a new search with these options. The page can be used while it is open
void search_dialog(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state, const bool replace);
// The same window with the matches of the last search
void search_dialog_matches(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state);
void search_dialog_forget(CtFindState& state);
// Some matches went away. These are the places of the other ones in the list of before
void search_dialog_matches_kept(CtFindState& state, const std::vector<size_t>& kept);

// ---- ct_dialogs_anch_widg.cc

// The changed text, empty when cancelled
CtString latex_handle_dialog(CtMainWin& ctMainWin, const CtString& latex_text, const int64_t tsCreation = 0, const int64_t tsLastSave = 0);

struct CtCanvasPropsDialogData
{
    std::string name;
    std::string bgColor{"#ffffff"};
    double      bgOpacity{1.0};
    double      cornerRadius{0.0};
    bool        showBorderWhenInactive{true};
    int64_t     tsCreation{0};
    int64_t     tsLastSave{0};
};
struct CtDrawingText
{
    CtString    text;
    std::string fontFamily{"Sans"};
    double      fontSize{14.0};
};
// A text of a canvas
bool drawing_text_dialog(CtMainWin& ctMainWin, CtDrawingText& data);

bool canvas_properties_dialog(CtMainWin& ctMainWin, CtCanvasPropsDialogData& data);

enum class CtTableInsert { Cancel, Ok, OkFromFile };
// The numbers go to the configuration
CtTableInsert table_insert_dialog(CtMainWin& ctMainWin);

} // namespace CtDialogs
