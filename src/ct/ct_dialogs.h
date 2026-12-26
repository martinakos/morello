/*
 * ct_dialogs.h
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

bool question_dialog(const CtString& message, QWidget& parent);
void info_dialog(const CtString& message, QWidget& parent);
void warning_dialog(const CtString& message, QWidget& parent);
void error_dialog(const CtString& message, QWidget& parent);

CtYesNoCancel exit_save_dialog(QWidget& parent);

// Ask for the password of an existing protected area. Empty means cancelled.
CtString ask_area_password_dialog(const CtString& nodeName, QWidget& parent);

// Ask twice for a new protected area password, with the warning that losing it
// loses the content. Empty means cancelled.
CtString new_area_password_dialog(const CtString& nodeName, QWidget& parent);

// ---- ct_dialogs_gen_purp.cc

// A title in bold over what belongs to it, with a line around when it is framed
QGroupBox* group_box(const CtString& title, const bool framed = false);

// OK and Cancel at the bottom. False when the dialog is cancelled, and without a user in front of it
bool run_ok_cancel(QDialog& dialog, QVBoxLayout* pLayout);

struct CtChooseItem
{
    std::string icon;
    CtString    text;
};
// The number of the chosen item. With as_grid only the icons are shown, one beside the other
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

// When an object was made and changed, for the dialogs of the objects. An unknown time, 0, is a line
void append_widget_timestamps(QVBoxLayout* pLayout, const int64_t tsCreation, const int64_t tsLastSave, const CtString& timestampFormat);

struct CtFileSelectArgs
{
    fs::path              curr_folder;
    fs::path              curr_file_name;
    CtString              filter_name;
    std::vector<CtString> filter_pattern;
    bool                  overwrite_confirmation{true};
};
// An empty path means cancelled
std::string file_select_dialog(QWidget* pParentWin, const CtFileSelectArgs& args);
std::string folder_select_dialog(QWidget* pParentWin, const std::string& curr_folder);
std::string file_save_as_dialog(QWidget* pParentWin, const CtFileSelectArgs& args);

// ---- ct_dialogs_tree.cc

bool node_prop_dialog(const CtString& title, CtMainWin* pCtMainWin, CtNodeData& nodeData, const std::set<CtString>& tags_set);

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

bool link_handle_dialog(CtMainWin& ctMainWin, const CtString& title, CtLinkEntry& link_entry);

// ---- ct_dialogs_palette.cc

// The id of the chosen command, empty when cancelled
std::string dialog_palette(CtMainWin* pCtMainWin);
// The id of the chosen node, -1 when cancelled
int64_t dialog_selnode(CtMainWin* pCtMainWin, const CtString& entryStr);

// ---- ct_dialogs_tags.cc

void tags_window(CtMainWin* pCtMainWin);

// ---- ct_dialogs_about.cc

void dialog_about(QWidget& parent);
// The Info dialog with lines of text to copy between the message and the message after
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

// The page can be used while these are open. The first one starts the search
void search_dialog(CtMainWin* pCtMainWin, CtSearchOptions& options, CtFindState& state, const bool multiple_nodes, const bool replace);
void iterated_find_dialog(CtMainWin* pCtMainWin, CtFindState& state);
void match_dialog(CtMainWin* pCtMainWin, CtFindState& state);
void no_matches_dialog(CtMainWin* pCtMainWin, const CtFindState& state, const CtString& pattern);

// ---- ct_dialogs_anch_widg.cc

// The changed text, empty when cancelled
CtString latex_handle_dialog(CtMainWin& ctMainWin, const CtString& latex_text, const int64_t tsCreation = 0, const int64_t tsLastSave = 0);

struct CtImageDialogResult
{
    CtPixbufPtr picture;
    QSize       displaySize;
    bool        pixelsChanged{false};  // rotated, flipped or cut
};
// The page can be used while the dialog is open. pImagePng is the object, when it is not a new one
void image_handle_dialog(CtMainWin& ctMainWin,
                         const CtPixbufPtr& picture,
                         const QSize displaySize,
                         CtImagePng* pImagePng,
                         const std::function<void(const CtImageDialogResult&)>& onAccept);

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
// The properties of a table, starting with the ones of a cell. False when nothing has to change
bool table_properties_dialog(CtMainWin& ctMainWin, CtWidgetDesc& table, const size_t row, const size_t col);

} // namespace CtDialogs
