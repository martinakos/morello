/*
 * ct_actions_find.cc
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
#include <QMenuBar>
#include <utility>
#include <climits>

namespace {

// The window does not answer to the user, except for the Stop button, while a long search goes on
class BusyWindow
{
public:
    explicit BusyWindow(CtMainWin* pCtMainWin) : _pCtMainWin{pCtMainWin} { _timer.start(); }
    ~BusyWindow() {
        if (_shown) {
            _set_enabled(true);
            _pCtMainWin->get_status_bar().set_progress_visible(false);
        }
    }
    // False when the user wants to stop
    bool step(const size_t done, const size_t total, const size_t found) {
        if (_timer.elapsed() < (_shown ? 100 : 400)) return true;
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
        _pCtMainWin->menuBar()->setEnabled(enabled);
        _pCtMainWin->get_tree_view().setEnabled(enabled);
        _pCtMainWin->get_text_view().setEnabled(enabled);
        _pCtMainWin->get_tool_strip().setEnabled(enabled);
        if (enabled and _pFocus) _pFocus->setFocus();
    }
    CtMainWin* const  _pCtMainWin;
    QElapsedTimer     _timer;
    QPointer<QWidget> _pFocus;
    bool              _shown{false};
};

bool in_same_text(const CtFindMatch& a, const CtFindMatch& b)
{
    return a.node_id == b.node_id and a.table == b.table and a.row == b.row and a.col == b.col;
}

std::pair<int, int> selection_of(const CtTextBufferPtr& pBuffer)
{
    CtTextIter start, end;
    (void)pBuffer->get_selection_bounds(start, end);
    return {start.get_offset(), end.get_offset()};
}

std::vector<int> path_of(const CtTreeIter& iter)
{
    return CtStrUtil::gstring_split_to_int(iter.get_path().c_str(), ":");
}

} // namespace

// ---- What the menu starts

void CtActions::find_in_selected_node()      { _find_dialog(CtFindState::Type::SingleNode, false/*replace*/); }
void CtActions::replace_in_selected_node()   { _find_dialog(CtFindState::Type::SingleNode, true/*replace*/); }
void CtActions::replace_in_multiple_nodes()  { _find_dialog(CtFindState::Type::MultipleNodes, true/*replace*/); }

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
    _findOptions.all_firstsel_firstall = last.all_firstsel_firstall;
    _findOptions.iterative_dialog = last.iterative_dialog;
    _findOptions.replace_in_link_targets = last.replace_in_link_targets;
    _findOptions.str_find = text;
    _findOptions.multiple_words = _pCtConfig->multipleWordsSearchType;
    _pCtConfig->latestSearches.move_or_push_front(text);
    _findState.type = CtFindState::Type::MultipleNodes;
    _findState.replace = false;
    // the list of all the matches, whatever the last search showed
    const int range = std::exchange(_findOptions.all_firstsel_firstall, 0);
    find_start();
    _findOptions.all_firstsel_firstall = range;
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
    if (0 == _findOptions.ts_cre_after.time) {
        const std::time_t now = std::time(nullptr);
        for (CtSearchOptions::time_search* pFilter : {&_findOptions.ts_cre_after, &_findOptions.ts_mod_after}) pFilter->time = now - 24*60*60;
        for (CtSearchOptions::time_search* pFilter : {&_findOptions.ts_cre_before, &_findOptions.ts_mod_before}) pFilter->time = now;
    }
    _findOptions.multiple_words = _pCtConfig->multipleWordsSearchType;
    // Of a selection of several lines, only the first one
    const CtString selected = text.empty() ? CtTextIterUtil::get_selected_text(_active_view().get_buffer()) : text;
    if (const CtString line = selected.substr(0, selected.find('\n')); not line.empty()) _findOptions.str_find = line;
    CtDialogs::search_dialog(_pCtMainWin, _findOptions, _findState, CtFindState::Type::MultipleNodes == type, replace);
}

void CtActions::find_again()
{
    if (CtFindState::Type::None == _findState.type) {
        CtDialogs::warning_dialog(_("No Previous Search Was Performed During This Session."), *_pCtMainWin);
        return;
    }
    find_step(false/*backwards*/);
}

void CtActions::find_back()
{
    if (CtFindState::Type::None == _findState.type) find_again();
    else find_step(true/*backwards*/);
}

void CtActions::replace_again()
{
    if (CtFindState::Type::None == _findState.type) find_again();
    else replace_step();
}

void CtActions::find_allmatchesdialog_restore()
{
    CtDialogs::match_dialog(_pCtMainWin, _findState);
}

// ---- The search

std::optional<CtFinder> CtActions::_find_make_finder()
{
    try {
        return CtFinder{_findOptions, _findOptions.str_find};
    }
    catch (const CtError& e) {
        CtDialogs::error_dialog(CtString{_("Regular Expression")} + ": " + e.what(), *_pCtMainWin);
        return std::nullopt;
    }
}

void CtActions::find_start()
{
    if (not _is_there_selected_node_or_error()) return;
    const std::optional<CtFinder> finder = _find_make_finder();
    if (not finder) return;
    _findState.last.reset();
    _findState.rangeRoot = _findOptions.only_sel_n_subnodes and CtFindState::Type::MultipleNodes == _findState.type ?
                           _pCtMainWin->curr_tree_iter().get_node_id() : 0;
    if (0 == _findOptions.all_firstsel_firstall) {
        _find_all(*finder);
        return;
    }
    const bool found = _find_next(*finder, not _findOptions.direction_fw, 2 == _findOptions.all_firstsel_firstall, _findState.replace);
    if (not found) {
        _find_nothing();
        return;
    }
    if (_findState.replace) (void)_find_replace_last(*finder);
    if (_findOptions.iterative_dialog) CtDialogs::iterated_find_dialog(_pCtMainWin, _findState);
}

void CtActions::find_step(const bool backwards)
{
    if (not _is_there_selected_node_or_error()) return;
    if (const std::optional<CtFinder> finder = _find_make_finder()) {
        if (not _find_next(*finder, backwards == _findOptions.direction_fw, false/*from_ends*/, false/*use_selection*/)) _find_nothing();
    }
}

void CtActions::replace_step()
{
    if (not _is_there_selected_node_or_error()) return;
    const std::optional<CtFinder> finder = _find_make_finder();
    if (not finder) return;
    const auto [start, end] = selection_of(_active_view().get_buffer());
    const bool lastIsShown = _findState.last and not _findState.lastIsReplaced and
                             _findState.last->node_id == _pCtMainWin->curr_tree_iter().get_node_id() and
                             _findState.pLastBuffer == _active_view().get_buffer().get() and
                             _findState.lastSelection == std::make_pair(start, end);
    if (not lastIsShown and not _find_next(*finder, not _findOptions.direction_fw, false/*from_ends*/, false/*use_selection*/)) {
        _find_nothing();
        return;
    }
    (void)_find_replace_last(*finder);
}

void CtActions::_find_nothing()
{
    CtDialogs::no_matches_dialog(_pCtMainWin, _findState, _findOptions.str_find);
}

// The nodes to search, in the order of the tree
std::vector<CtTreeIter> CtActions::_find_nodes()
{
    _findState.skippedLocked = false;
    _findState.skippedExcluded = false;
    _findState.skippedReadOnly = false;
    std::vector<CtTreeIter> nodes;
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    if (CtFindState::Type::SingleNode == _findState.type) {
        if (not _pCtMainWin->get_protected_areas().is_locked(currIter.get_node_id())) nodes.push_back(currIter);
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
        else if (f_in_time(iter)) nodes.push_back(iter);
        if (iter.get_node_children_are_excluded_from_search() and not _findOptions.override_exclusions) {
            if (iter.first_child()) _findState.skippedExcluded = true;
            return;
        }
        for (CtTreeIter child = iter.first_child(); child; ++child) f_add(child);
    };
    CtTreeStore& treeStore = _pCtMainWin->get_tree_store();
    if (const CtTreeIter root = _findState.rangeRoot > 0 ? treeStore.get_node_from_node_id(_findState.rangeRoot) : CtTreeIter{}) f_add(root);
    else for (CtTreeIter iter = treeStore.get_ct_iter_first(); iter; ++iter) f_add(iter);
    return nodes;
}

std::vector<CtFindMatch> CtActions::_find_in_node(const CtTreeIter& treeIter, const CtFinder& finder)
{
    std::vector<CtFindMatch> matches;
    const bool several = CtFindState::Type::MultipleNodes == _findState.type;
    CtFinder::Where where;
    where.content = not several or _findOptions.node_content;
    where.link_targets = where.content and (not _findState.replace or _findOptions.replace_in_link_targets);
    where.image_texts = several and not _findState.replace and _findOptions.text_in_images;
    if (where.content or where.image_texts) {
        const CtTextBufferPtr pBuffer = treeIter.get_node_text_buffer();
        if (not pBuffer) throw CtError{str::format(_("Failed to retrieve the content of the node '%s'"), treeIter.get_node_name())};
        matches = finder.in_content(buildContentFromBuffer(pBuffer), where);
    }
    // These come after the page
    const auto f_add = [&matches](const CtFindMatch::Kind kind, const int start, const CtString& line) {
        CtFindMatch match;
        match.kind = kind;
        match.start = match.end = INT_MAX;
        match.in_start = start;
        match.line = line;
        matches.push_back(match);
    };
    if (several and _findOptions.node_name_n_tags) {
        const CtString tags = treeIter.get_node_tags();
        if (finder.is_in(tags.empty() ? treeIter.get_node_name() : treeIter.get_node_name() + " " + tags)) {
            f_add(CtFindMatch::Kind::NameAndTags, 0, treeIter.get_node_name());
        }
    }
    if (several and not _findState.replace and _findOptions.drawing_canvases) {
        const std::vector<CtDrawingCanvas> canvases = _pCtMainWin->get_node_drawing_canvases(treeIter);
        for (size_t i = 0u; i < canvases.size(); ++i) {
            if (finder.is_in(canvases[i].name)) f_add(CtFindMatch::Kind::Canvas, static_cast<int>(i), canvases[i].name);
            for (const CtDrawingStroke& stroke : canvases[i].strokes) {
                if (CtDrawingElementType::Text == stroke.type and finder.is_in(stroke.textContent)) {
                    f_add(CtFindMatch::Kind::Canvas, static_cast<int>(i), stroke.textContent);
                }
            }
        }
    }
    for (CtFindMatch& match : matches) match.node_id = treeIter.get_node_id();
    return matches;
}

bool CtActions::_find_next(const CtFinder& finder, const bool backwards, const bool from_ends, const bool use_selection)
{
    std::vector<CtTreeIter> nodes = _find_nodes();
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    const int64_t currId = currIter.get_node_id();
    const CtTextView& view = _active_view();
    const auto [selStart, selEnd] = selection_of(view.get_buffer());

    // Where the search starts: after the last match, or after the cursor
    CtFindMatch place;
    const bool afterLast = _findState.last and _findState.last->node_id == currId and
                           _findState.pLastBuffer == view.get_buffer().get() and _findState.lastSelection == std::make_pair(selStart, selEnd);
    if (afterLast) place = *_findState.last;
    else {
        place.node_id = currId;
        place.start = place.end = (backwards != use_selection) ? selStart : selEnd;
        if (view.is_table_cell()) {
            for (CtAnchoredWidget* pWidget : get_anchored_widgets(_pCtMainWin->curr_buffer())) {
                size_t row{0u}, col{0u};
                auto pTable = dynamic_cast<CtTableRich*>(pWidget);
                if (not pTable or not pTable->find_cell(&view, row, col)) continue;
                place.table = pTable->getOffset();
                place.row = static_cast<int>(row);
                place.col = static_cast<int>(col);
                break;
            }
        }
    }
    const auto f_is_after = [&](const CtFindMatch& match) {
        if (not afterLast) return not (match < place);
        // The new text of a replacement may be empty, and then the next match is in the same place
        if (CtFindMatch::Kind::Text == match.kind and CtFindMatch::Kind::Text == place.kind and in_same_text(place, match)) return match.start >= place.end;
        return place < match;
    };
    const auto f_is_before = [&](const CtFindMatch& match) {
        if (not (match < place)) return false;
        return INT_MAX == place.start or not in_same_text(place, match) or match.end <= place.start or
               (afterLast and CtFindMatch::Kind::Text != match.kind);
    };

    // The nodes from the current one. A search can start in a node that is not searched itself: its place
    // is the one of the tree
    if (backwards) std::reverse(nodes.begin(), nodes.end());
    size_t first{0u};
    if (not from_ends) {
        const std::vector<int> currPath = path_of(currIter);
        while (first < nodes.size() and (backwards ? currPath < path_of(nodes[first]) : path_of(nodes[first]) < currPath)) ++first;
    }
    std::optional<CtFindMatch> found;
    CtString error;
    {
        BusyWindow busy{_pCtMainWin};
        for (size_t i = first; i < nodes.size() and not found; ++i) {
            if (not busy.step(i, nodes.size(), 0u)) return true;
            std::vector<CtFindMatch> matches;
            try {
                matches = _find_in_node(nodes[i], finder);
            }
            catch (const std::exception& e) {
                error = e.what();
                break;
            }
            const bool isCurrent = not from_ends and nodes[i].get_node_id() == currId;
            if (backwards) {
                for (auto it = matches.rbegin(); it != matches.rend() and not found; ++it) if (not isCurrent or f_is_before(*it)) found = *it;
            }
            else {
                for (auto it = matches.begin(); it != matches.end() and not found; ++it) if (not isCurrent or f_is_after(*it)) found = *it;
            }
        }
    }
    if (not error.empty()) {
        CtDialogs::error_dialog(error, *_pCtMainWin);
        return true;
    }
    if (not found) return false;
    find_show_match(*found);
    _findState.last = found;
    _findState.lastIsReplaced = false;
    _find_remember_selection();
    return true;
}

void CtActions::_find_remember_selection()
{
    const CtTextBufferPtr pBuffer = _active_view().get_buffer();
    _findState.pLastBuffer = pBuffer.get();
    _findState.lastSelection = selection_of(pBuffer);
}

void CtActions::_find_all(const CtFinder& finder)
{
    if (_findState.pMatchesDialog) _findState.pMatchesDialog->close();
    _findState.matches.clear();
    _findState.selectedRow = -1;
    const std::vector<CtTreeIter> nodes = _find_nodes();
    CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
    bridge.endTextEditSession();
    const CtTreeIter currIter = _pCtMainWin->curr_tree_iter();
    auto pCommand = std::make_unique<CompoundCommand>("Replace all");
    std::vector<CtTreeIter> changedNodes;
    {
        BusyWindow busy{_pCtMainWin};
        for (size_t i = 0u; i < nodes.size(); ++i) {
            if (not busy.step(i, nodes.size(), _findState.matches.size())) {
                if (_findState.replace) { // nothing is changed
                    _findState.matches.clear();
                    bridge.beginTextEditSession(currIter.get_node_id());
                    return;
                }
                break;
            }
            std::vector<CtFindMatch> matches;
            try {
                matches = _find_in_node(nodes[i], finder);
            }
            catch (const std::exception& e) {
                CtDialogs::error_dialog(e.what(), *_pCtMainWin);
                continue;
            }
            if (matches.empty()) continue;
            if (_findState.replace) {
                const int64_t nodeId = nodes[i].get_node_id();
                if (nodes[i].get_node_read_only()) {
                    _findState.skippedReadOnly = true;
                    continue;
                }
                std::vector<CtFindMatch> inPage;
                bool inName{false};
                for (const CtFindMatch& match : matches) {
                    if (INT_MAX != match.start) inPage.push_back(match);
                    else if (CtFindMatch::Kind::NameAndTags == match.kind) inName = true;
                }
                bool changed{false};
                if (not inPage.empty()) {
                    const CtNodeContent before = buildContentFromBuffer(nodes[i].get_node_text_buffer());
                    CtNodeContent after = finder.replace(before, inPage, _findOptions.str_replace);
                    if (after != before) {
                        const int firstChange = inPage.front().page_start();
                        pCommand->addCommand(std::make_unique<TextEditCommand>(bridge.getDocumentModel(), nodeId, before, std::move(after), firstChange, firstChange, "Replace all"));
                        changed = true;
                    }
                    std::copy(inPage.begin(), inPage.end(), matches.begin()); // with the new positions. The others are after them
                }
                if (inName) {
                    const CtNodeProps props = nodePropsFromIter(nodes[i]);
                    CtNodeProps newProps = props;
                    newProps.name = finder.replace_in_text(props.name, _findOptions.str_replace);
                    if (newProps.name != props.name and not newProps.name.empty()) {
                        pCommand->addCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), nodeId, props, newProps));
                        changed = true;
                    }
                }
                if (changed) changedNodes.push_back(nodes[i]);
            }
            _findState.matches.insert(_findState.matches.end(), matches.begin(), matches.end());
        }
    }
    if (not changedNodes.empty()) {
        // To undo this from the page where the user is, when it is one of them
        const bool currChanged = std::any_of(changedNodes.begin(), changedNodes.end(), [&](const CtTreeIter& iter) { return iter.get_node_id() == currIter.get_node_id(); });
        pCommand->setNodeId(currChanged ? currIter.get_node_id() : changedNodes.front().get_node_id());
        bridge.executeInNodes(std::move(pCommand));
        for (const CtTreeIter& iter : changedNodes) _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, false/*new_machine_state*/, &iter);
    }
    else bridge.beginTextEditSession(currIter.get_node_id());
    if (_findState.matches.empty()) _find_nothing();
    else CtDialogs::match_dialog(_pCtMainWin, _findState);
}

// ---- One replacement

bool CtActions::_find_replace_last(const CtFinder& finder)
{
    if (not _findState.last) return false;
    CtFindMatch match = *_findState.last;
    if (not _is_curr_node_not_read_only_or_error()) return false;
    const CtString& with = _findOptions.str_replace;
    if (CtFindMatch::Kind::NameAndTags == match.kind) {
        const CtTreeIter treeIter = _pCtMainWin->curr_tree_iter();
        const CtNodeProps props = nodePropsFromIter(treeIter);
        CtNodeProps newProps = props;
        newProps.name = finder.replace_in_text(props.name, with);
        if (newProps.name != props.name and not newProps.name.empty()) {
            CtCommandBridge& bridge = *_pCtMainWin->get_command_bridge();
            bridge.pushNodeCommand(std::make_unique<EditNodePropertiesCommand>(bridge.getDocumentModel().get(), treeIter.get_node_id(), props, newProps));
        }
    }
    else if (CtFindMatch::Kind::Text == match.kind or CtFindMatch::Kind::LinkTarget == match.kind or CtFindMatch::Kind::ImageLink == match.kind) {
        // In the text where the match is: the page or a cell, which has the focus now
        const CtTextBufferPtr pBuffer = _active_view().get_buffer();
        const CtNodeContent before = buildContentFromBuffer(pBuffer);
        std::vector<CtFindMatch> one{match};
        one[0].table = one[0].row = one[0].col = -1;
        const CtNodeContent after = finder.replace(before, one, with);
        if (CtFindMatch::Kind::ImageLink == match.kind) {
            if (CtAnchoredWidget* pWidget = get_anchored_widget(pBuffer->get_iter_at_offset(match.start))) {
                object_change(pWidget, after.getWidgetDescAt(match.start), "Replace");
            }
        }
        else if (after != before) {
            CtNodeContent part;
            for (const CtContentElement& element : after.extractRange(one[0].start, one[0].end - one[0].start).elements) {
                if (element.isTextSpan()) part.append(element.textSpan.text, element.textSpan.attributes);
                else part.append(element.widget);
            }
            _text_replace("Replace", match.start, match.end, part);
            _active_view().set_selection_at_offset_n_delta(one[0].start, one[0].end - one[0].start);
        }
        match.start = one[0].start;
        match.end = one[0].end;
        match.in_end = one[0].in_end;
        match.line = one[0].line;
        // The next match of the same link is after the new text
        if (match.in_end > match.in_start) match.in_start = match.in_end - 1;
    }
    _findState.last = match;
    _findState.lastIsReplaced = true;
    _find_remember_selection();
    return true;
}

// ---- What the user sees

std::pair<CtString, CtString> CtActions::find_node_names(const int64_t nodeId) const
{
    const CtTreeIter treeIter = _pCtMainWin->get_tree_store().get_node_from_node_id(nodeId);
    if (not treeIter) return {};
    CtString name = treeIter.get_node_name();
    if (const CtString tags = treeIter.get_node_tags(); not tags.empty()) name += CtString{"  ["} + _("Tags") + ": " + tags + "]";
    return {name, CtMiscUtil::get_node_hierarchical_name(treeIter, "  /  ", false/*for_filename*/, true/*root_to_leaf*/)};
}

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
    CtTextView& page = _pCtMainWin->get_text_view();
    const CtTextBufferPtr pBuffer = page.get_buffer();
    if (not pBuffer) return;
    if (CtFindMatch::Kind::NameAndTags == match.kind) {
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
        (void)page.expand_collapsed_anchors(match.table, 1);
        page.scroll_to(pBuffer->get_iter_at_offset(match.table));
        auto pTable = dynamic_cast<CtTableRich*>(get_anchored_widget(pBuffer->get_iter_at_offset(match.table)));
        pView = pTable ? pTable->get_cell_view(static_cast<size_t>(match.row), static_cast<size_t>(match.col)) : nullptr;
        if (not pView) return; // the page has changed since the search
        pTable->set_current_row_column(static_cast<size_t>(match.row), static_cast<size_t>(match.col));
    }
    pView->setFocus();
    if (&_active_view() != pView) _pCtMainWin->view_got_focus(*pView); // the window of the search may have the focus
    pView->set_selection_at_offset_n_delta(match.start, match.end - match.start);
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
