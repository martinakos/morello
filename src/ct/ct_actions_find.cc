/*
 * ct_actions_find.cc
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

#include "ct_actions.h"
#include "ct_buffer_converter.h"
#include "ct_command_bridge.h"
#include "ct_const.h"
#include "ct_dialogs.h"
#include "ct_image.h"
#include "ct_main_win.h"
#include "ct_node_commands.h"
#include "ct_status_bar.h"
#include "ct_table.h"
#include "ct_text_commands.h"
#include "ct_text_iter_util.h"
#include "ct_text_view.h"
#include "ct_tool_strip.h"
#include "ct_tree_view.h"
#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <algorithm>
#include <set>
#include <utility>
#include <climits>

namespace {

// The window does not answer to the user, except for the Stop button, while a long search goes on
class BusyWindow
{
public:
    BusyWindow(CtMainWin* pCtMainWin, const int after) : _pCtMainWin{pCtMainWin}, _after{after} { _timer.start(); }
    ~BusyWindow() {
        if (_shown) {
            _set_enabled(true);
            _pCtMainWin->get_status_bar().set_progress_visible(false);
        }
    }
    // False when the user wants to stop
    bool step(const size_t done, const size_t total, const size_t found) {
        if (_timer.elapsed() < (_shown ? std::min(100, _after) : _after)) return true;
        CtStatusBar& statusBar = _pCtMainWin->get_status_bar();
        if (not _shown) {
            _shown = true;
            statusBar.set_progress_stop(false);
            statusBar.set_progress_visible(true);
            _set_enabled(false);
        }
        statusBar.set_progress(total > 0u ? static_cast<double>(done) / static_cast<double>(total) : 0.0, std::to_string(found));
        QApplication::processEvents();
        _timer.restart();
        return not statusBar.is_progress_stop();
    }
private:
    void _set_enabled(const bool enabled) {
        if (not enabled) _pFocus = QApplication::focusWidget();
        _pCtMainWin->get_tree_view().setEnabled(enabled);
        _pCtMainWin->get_text_view().setEnabled(enabled);
        _pCtMainWin->get_tool_strip().setEnabled(enabled);
        if (QDialog* const pDialog = _pCtMainWin->get_ct_actions()->find_state().pDialog) pDialog->setEnabled(enabled);
        if (enabled and _pFocus) _pFocus->setFocus();
    }
    CtMainWin* const  _pCtMainWin;
    const int         _after;
    QElapsedTimer     _timer;
    QPointer<QWidget> _pFocus;
    bool              _shown{false};
};

} // namespace

// ---- What the menu starts

void CtActions::find_in_selected_node()
{
    _findOptions.node_content = true;
    _find_dialog(CtFindState::Type::SingleNode, false/*replace*/);
}

void CtActions::replace_in_selected_node()
{
    _findOptions.node_content = true;
    _find_dialog(CtFindState::Type::SingleNode, true/*replace*/);
}

void CtActions::replace_in_multiple_nodes()
{
    _findOptions.node_content = true;
    _find_dialog(CtFindState::Type::MultipleNodes, true/*replace*/);
}

void CtActions::find_in_multiple_nodes_act(const CtString& text/*= {}*/)
{
    _findOptions.node_content = true;
    _find_dialog(CtFindState::Type::MultipleNodes, false/*replace*/, text);
}

void CtActions::find_text_in_all_nodes(const CtString& text)
{
    if (not _is_there_selected_node_or_error()) return;
    // What the last search was limited to, such as a part of the tree, cannot be seen where the text was typed
    const CtSearchOptions last = std::exchange(_findOptions, CtSearchOptions{});
    _findOptions.str_replace = last.str_replace;
    _findOptions.accent_insensitive = last.accent_insensitive;
    _findOptions.replace_in_link_targets = last.replace_in_link_targets;
    _findOptions.str_find = text;
    _findOptions.multiple_words = _pCtConfig->multipleWordsSearchType;
    _pCtConfig->latestSearches.move_or_push_front(text);
    _findState.type = CtFindState::Type::MultipleNodes;
    find_start();
}

void CtActions::find_a_node()
{
    _findOptions.node_content = false;
    _findOptions.node_name_n_tags = true;
    _find_dialog(CtFindState::Type::MultipleNodes, false/*replace*/);
}

void CtActions::_find_dialog(const CtFindState::Type type, const bool replace, const CtString& text/*= {}*/)
{
    if (not _is_there_selected_node_or_error()) return;
    _findOptions.multiple_words = _pCtConfig->multipleWordsSearchType;
    // Of a selection of several lines, only the first one
    const CtString selected = text.empty() ? CtTextIterUtil::get_selected_text(_active_view().get_buffer()) : text;
    // The match that is on the screen is not another text to search
    if (const CtString line = selected.substr(0, selected.find('\n')); not line.empty() and selected != _findState.shownText) _findOptions.str_find = line;
    _findState.type = type;
    CtDialogs::search_dialog(_pCtMainWin, _findOptions, _findState, replace);
}

void CtActions::find_allmatchesdialog_restore()
{
    if (CtFindState::Type::None == _findState.lastType) {
        CtDialogs::warning_dialog(_("No Previous Search Was Performed During This Session."), *_pCtMainWin);
        return;
    }
    // the fields as they were in that search
    _findOptions = _findState.lastOptions;
    _findState.type = _findState.lastType;
    CtDialogs::search_dialog_matches(_pCtMainWin, _findOptions, _findState);
}

// ---- The search

std::optional<CtFinder> CtActions::_find_make_finder(const CtSearchOptions& options)
{
    try {
        return CtFinder{options, options.str_find};
    }
    catch (const CtError& e) {
        QWidget* const pDialog = _findState.pDialog;
        CtDialogs::error_dialog(CtString{_("Regular Expression")} + ": " + e.what(), pDialog and pDialog->isVisible() ? *pDialog : *_pCtMainWin);
        return std::nullopt;
    }
}

void CtActions::find_start()
{
    if (_findState.isRunning or not _is_there_selected_node_or_error()) return;
    const std::optional<CtFinder> finder = _find_make_finder(_findOptions);
    if (not finder) return;
    _findState.isRunning = true;
    _findState.isAbandoned = false;
    const auto on_scope_exit = scope_guard([this](void*) { _findState.isRunning = false; });
    _findState.lastOptions = _findOptions;
    _findState.lastType = _findState.type;
    const std::vector<int64_t> nodes = _find_nodes();
    std::vector<CtFindMatch> found; // the list shows the ones of before until the end
    CtString error;
    {
        BusyWindow busy{_pCtMainWin, _findState.busyAfter};
        for (size_t i = 0u; i < nodes.size() and busy.step(i, nodes.size(), found.size()) and not _findState.isAbandoned; ++i) {
            if (0 != _pCtMainWin->get_protected_areas().locked_area_of(nodes[i])) {
                _findState.skippedLocked = true; // it was locked meanwhile
                continue;
            }
            const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodes[i]);
            if (not treeIter) continue; // deleted meanwhile
            try {
                const std::vector<CtFindMatch> matches = _find_in_node(treeIter, *finder);
                found.insert(found.end(), matches.begin(), matches.end());
            }
            catch (const std::exception& e) {
                if (error.empty()) error = e.what();
            }
        }
    }
    if (_findState.isAbandoned) return;
    _findState.matches = std::move(found);
    CtDialogs::search_dialog_matches(_pCtMainWin, _findOptions, _findState);
    find_forget_locked();
    if (not error.empty()) CtDialogs::error_dialog(error, *_pCtMainWin);
}

void CtActions::find_forget()
{
    _findState.isAbandoned = true;
    if (_findState.pDialog) CtDialogs::search_dialog_forget(_findState);
    _findState.matches.clear();
    _findState.lastType = CtFindState::Type::None;
    _findState.shownText.clear();
}

void CtActions::find_forget_locked()
{
    std::vector<size_t> kept;
    std::vector<CtFindMatch> matches;
    for (size_t i = 0u; i < _findState.matches.size(); ++i) {
        if (0 != _pCtMainWin->get_protected_areas().locked_area_of(_findState.matches[i].node_id)) continue;
        kept.push_back(i);
        matches.push_back(_findState.matches[i]);
    }
    if (kept.size() == _findState.matches.size()) return;
    _findState.matches = std::move(matches);
    _findState.skippedLocked = true;
    _findState.shownText.clear();
    CtDialogs::search_dialog_matches_kept(_findState, kept);
}

// The nodes to search, in the order of the tree
std::vector<int64_t> CtActions::_find_nodes()
{
    _findState.skippedLocked = false;
    _findState.skippedExcluded = false;
    std::vector<int64_t> nodes;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (CtFindState::Type::SingleNode == _findState.type) {
        if (not _pCtMainWin->get_protected_areas().is_locked(currIter.get_node_id())) nodes.push_back(currIter.get_node_id());
        else _findState.skippedLocked = true;
        return nodes;
    }
    const auto f_in_time = [this](const CtTreeIter& iter) {
        const int64_t created = iter.get_node_creating_time();
        const int64_t modified = iter.get_node_modification_time();
        return (not _findOptions.ts_cre_after.on or created >= _findOptions.ts_cre_after.time) and
               (not _findOptions.ts_cre_before.on or created <= _findOptions.ts_cre_before.time) and
               (not _findOptions.ts_mod_after.on or modified >= _findOptions.ts_mod_after.time) and
               (not _findOptions.ts_mod_before.on or modified <= _findOptions.ts_mod_before.time);
    };
    const std::function<void(const CtTreeIter&)> f_add = [&](const CtTreeIter& iter) {
        // A locked area has nothing below it in the tree
        if (_pCtMainWin->get_protected_areas().is_locked(iter.get_node_id())) {
            _findState.skippedLocked = true;
            return;
        }
        if (iter.get_node_is_excluded_from_search() and not _findOptions.override_exclusions) _findState.skippedExcluded = true;
        else if (f_in_time(iter)) nodes.push_back(iter.get_node_id());
        if (iter.get_node_children_are_excluded_from_search() and not _findOptions.override_exclusions) {
            if (iter.first_child()) _findState.skippedExcluded = true;
            return;
        }
        for (CtTreeIter child = iter.first_child(); child; ++child) f_add(child);
    };
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    if (_findOptions.only_sel_n_subnodes) f_add(currIter);
    else for (CtTreeIter iter = treeStore.get_ct_iter_first(); iter; ++iter) f_add(iter);
    return nodes;
}

std::vector<CtFindMatch> CtActions::_find_in_node(const CtTreeIter& treeIter, const CtFinder& finder)
{
    std::vector<CtFindMatch> matches;
    const CtSearchOptions& options = _findState.lastOptions;
    CtFinder::Where where;
    where.content = where.link_targets = options.node_content;
    where.image_texts = options.text_in_images;
    if (where.content or where.image_texts) {
        const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
        if (not pBuffer) throw CtError{str::format(_("Failed to retrieve the content of the node '%s'"), treeIter.get_node_name())};
        matches = finder.in_content(buildContentFromBuffer(pBuffer), where);
    }
    // These are not in the page
    const auto f_add = [&matches](const CtFindMatch::Kind kind, const int start, const CtString& line, const std::pair<int, int>& in_line) {
        CtFindMatch match;
        match.kind = kind;
        match.start = match.end = INT_MAX;
        match.in_start = start;
        match.line = line;
        match.line_start = in_line.first;
        match.line_end = in_line.second;
        matches.push_back(match);
    };
    if (options.node_name_n_tags) {
        const CtString name = treeIter.get_node_name(), tags = treeIter.get_node_tags(), both = name + " " + tags;
        if (const auto inName = finder.in_text(name); not inName.empty()) f_add(CtFindMatch::Kind::Name, 0, name, inName.front());
        else if (const auto inTags = finder.in_text(tags); not inTags.empty()) f_add(CtFindMatch::Kind::Tags, 0, tags, inTags.front());
        else if (const auto inBoth = finder.in_text(both); not inBoth.empty()) f_add(CtFindMatch::Kind::Tags, 0, both, inBoth.front());
    }
    if (options.drawing_canvases) {
        const std::vector<CtDrawingCanvas> canvases = _pCtMainWin->get_node_drawing_canvases(treeIter);
        for (size_t i = 0u; i < canvases.size(); ++i) {
            const auto f_text = [&](const CtString& text) {
                if (const auto found = finder.in_text(text); not found.empty()) f_add(CtFindMatch::Kind::Canvas, static_cast<int>(i), text, found.front());
            };
            f_text(canvases[i].name);
            for (const CtDrawingStroke& stroke : canvases[i].strokes) if (CtDrawingElementType::Text == stroke.type) f_text(stroke.textContent);
        }
    }
    // The name of the node is the first one
    std::stable_partition(matches.begin(), matches.end(), [](const CtFindMatch& match) { return CtFindMatch::Kind::Name == match.kind or CtFindMatch::Kind::Tags == match.kind; });
    for (CtFindMatch& match : matches) match.node_id = treeIter.get_node_id();
    return matches;
}

std::optional<size_t> CtActions::find_replace(const std::vector<size_t>& chosen, const CtString& with)
{
    if (chosen.empty()) return 0u;
    const std::optional<CtFinder> finder = _find_make_finder(_findState.lastOptions);
    if (not finder) return std::nullopt;
    if (not finder->can_replace()) return 0u;
    const std::vector<CtFindMatch>& all = _findState.matches;
    const std::set<size_t> wanted{chosen.begin(), chosen.end()};
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    bridge.endTextEditSession();
    const int64_t currId = _pCtMainWin->curr_tree_iter().get_node_id();
    auto pCommand = std::make_unique<CompoundCommand>("Replace all");
    pCommand->setDocumentModel(bridge.getDocumentModel());
    std::vector<CtTreeIter> changedNodes;
    size_t numChanged{0u};
    bool isAsFound{true};
    for (size_t first = 0u, last = 0u; first < all.size() and isAsFound; first = last) {
        const int64_t nodeId = all[first].node_id;
        while (last < all.size() and all[last].node_id == nodeId) ++last;
        const auto itWanted = wanted.lower_bound(first);
        if (itWanted == wanted.end() or *itWanted >= last) continue;
        const CtTreeIter treeIter = treeStore.get_node_from_node_id(nodeId);
        if (not treeIter or _pCtMainWin->get_protected_areas().is_locked(nodeId)) {
            isAsFound = false;
            break;
        }
        if (treeIter.get_node_read_only()) continue;
        // The user may have written in the page after the search
        std::vector<CtFindMatch> now;
        try {
            now = _find_in_node(treeIter, *finder);
        }
        catch (const std::exception&) {
            ctlog::error("node {} cannot be searched", nodeId);
        }
        isAsFound = std::equal(now.begin(), now.end(), all.begin() + static_cast<std::ptrdiff_t>(first), all.begin() + static_cast<std::ptrdiff_t>(last));
        if (not isAsFound) break;

        std::vector<CtFindMatch> inPage;
        bool inName{false};
        for (auto it = itWanted; it != wanted.end() and *it < last; ++it) {
            if (CtFindMatch::Kind::Name == all[*it].kind) inName = true;
            else if (INT_MAX != all[*it].start) inPage.push_back(all[*it]);
        }
        bool changed{false};
        if (not inPage.empty()) {
            const CtNodeContent before = buildContentFromBuffer(treeIter.get_node_text_buffer());
            const int firstChange = inPage.front().page_start();
            CtNodeContent after = finder->replace(before, inPage, with);
            if (after != before) {
                pCommand->addCommand(std::make_unique<TextEditCommand>(bridge.getDocumentModel(), nodeId, before, std::move(after), firstChange, firstChange, "Replace all"));
                changed = true;
                numChanged += inPage.size();
            }
        }
        if (inName) {
            const CtNodeProps props = nodePropsFromIter(treeIter);
            CtNodeProps newProps = props;
            newProps.name = finder->replace_in_text(props.name, with);
            if (newProps.name != props.name and not newProps.name.empty()) {
                pCommand->addCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), nodeId, props, newProps));
                changed = true;
                ++numChanged;
            }
        }
        if (changed) changedNodes.push_back(treeIter);
    }
    if (not isAsFound or changedNodes.empty()) {
        bridge.beginTextEditSession(currId);
        return isAsFound ? std::optional<size_t>{0u} : std::nullopt;
    }
    // To undo this from the page where the user is, when it is one of them
    const bool currChanged = std::any_of(changedNodes.begin(), changedNodes.end(), [currId](const CtTreeIter& iter) { return iter.get_node_id() == currId; });
    pCommand->setNodeId(currChanged ? currId : changedNodes.front().get_node_id());
    bridge.executeInNodes(std::move(pCommand));
    for (const CtTreeIter& iter : changedNodes) _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, false/*new_machine_state*/, &iter);
    return numChanged;
}

// ---- What the user sees

void CtActions::find_clear_highlights()
{
    for (QWidget* pWidget : _pCtMainWin->get_text_view().findChildren<QWidget*>()) {
        if (auto pImage = dynamic_cast<CtImagePng*>(pWidget)) pImage->clear_ocr_highlight();
    }
}

void CtActions::find_show_match(const CtFindMatch& match)
{
    const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(match.node_id);
    if (not treeIter) {
        CtDialogs::error_dialog(str::format(_("The Link Refers to a Node that Does Not Exist Anymore (Id = %s)"), match.node_id), *_pCtMainWin);
        return;
    }
    find_clear_highlights();
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (not currIter or currIter.get_node_id() != match.node_id) _pCtMainWin->get_tree_view().set_cursor_safe(treeIter);
    // Without the password of its area another page is shown
    if (_pCtMainWin->curr_tree_iter() != treeIter or _pCtMainWin->get_protected_areas().is_locked(match.node_id)) return;
    CtTextView& page = _pCtMainWin->get_text_view();
    const CtTextBufferPtr pBuffer = page.get_buffer();
    if (not pBuffer) return;
    if (CtFindMatch::Kind::Name == match.kind or CtFindMatch::Kind::Tags == match.kind) {
        page.setFocus();
        return;
    }
    if (CtFindMatch::Kind::Canvas == match.kind) {
        const std::vector<CtDrawingCanvas> canvases = _pCtMainWin->get_node_drawing_canvases(treeIter);
        if (static_cast<size_t>(match.in_start) < canvases.size()) {
            const double zoom = _pCtMainWin->get_rt_zoom_scale_factor();
            const CtDrawingCanvas& canvas = canvases[static_cast<size_t>(match.in_start)];
            _pCtMainWin->text_scroll_to(std::max(0.0, (canvas.y + canvas.height / 2.0) * zoom - page.viewport()->height() / 2.0));
        }
        page.setFocus();
        return;
    }
    CtTextView* pView = &page;
    if (match.in_cell()) {
        page.scroll_to(pBuffer->get_iter_at_offset(match.table));
        auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pBuffer->get_iter_at_offset(match.table)));
        pView = pTable ? pTable->get_cell_view(static_cast<size_t>(match.row), static_cast<size_t>(match.col)) : nullptr;
        if (not pView) return; // the page has changed since the search
        pTable->set_current_row_column(static_cast<size_t>(match.row), static_cast<size_t>(match.col));
    }
    pView->setFocus();
    if (&_active_view() != pView) _pCtMainWin->view_got_focus(*pView); // the window of the search may have the focus
    pView->set_selection_at_offset_n_delta(match.start, match.end - match.start);
    _findState.shownText = CtTextIterUtil::get_selected_text(pView->get_buffer());
    QRect rect = pView->get_iter_rect(pView->get_buffer()->get_iter_at_offset(match.start));
    if (CtFindMatch::Kind::ImageText == match.kind) {
        if (auto pImage = dynamic_cast<CtImagePng*>(get_anchored_widget(pView->get_buffer()->get_iter_at_offset(match.start)))) {
            // The places of the lines in the picture count characters
            const CtString text = pImage->get_ocr_text();
            pImage->highlight_ocr_match(CtOffset::to_file(text, match.in_start).value, CtOffset::to_file(text, match.in_end).value);
            if (const int y = pImage->get_highlight_display_y(); y >= 0) rect = QRect{rect.left(), rect.top() + y, rect.width(), 1};
        }
    }
    else if (not match.in_cell()) return;
    // The middle of the page shows it
    const QRect inPage{pView->viewport()->mapTo(page.viewport(), rect.topLeft()), rect.size()};
    const int height = page.viewport()->height();
    if (inPage.top() < 0 or inPage.bottom() > height) _pCtMainWin->text_scroll_to(std::max(0.0, _pCtMainWin->text_scroll_pos() + inPage.center().y() - height / 2.0));
    page.show_rect(QRect{pView->viewport()->mapTo(page.viewport(), rect.topLeft()), rect.size()});
}
