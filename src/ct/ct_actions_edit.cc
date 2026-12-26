/*
 * ct_actions_edit.cc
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
#include "ct_clipboard.h"
#include "ct_command_bridge.h"
#include "ct_config.h"
#include "ct_dialogs.h"
#include "ct_drawing.h"
#include "ct_filesystem.h"
#include "ct_image.h"
#include "ct_list.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include "ct_object_host.h"
#include "ct_protected_area.h"
#include "ct_table_ops.h"
#include "ct_text_iter_util.h"
#include "ct_text_view.h"
#include "ct_tree_view.h"
#include <ctime>

namespace {

void content_append(CtNodeContent& content, const CtNodeContent& other)
{
    for (const CtContentElement& element : other.getElements()) {
        const int offset = static_cast<int>(content.length());
        if (element.isTextSpan()) content.insertText(offset, element.textSpan.text, element.textSpan.attributes);
        else content.insertWidget(offset, element.widget);
    }
}

void content_append(CtNodeContent& content, const CtString& text, const std::map<std::string, std::string>& attributes = {})
{
    if (not text.empty()) content.insertText(static_cast<int>(content.length()), text, attributes);
}

// The lines where the cursor or the selection is, with the end of the last one when there is one
CtTextRange whole_lines(const CtConfig* pCtConfig, const CtTextBufferPtr& pBuffer)
{
    CtTextRange range = CtList{pCtConfig, pBuffer}.get_paragraph_iters();
    if (not range.iter_end.is_end()) (void)range.iter_end.forward_char();
    return range;
}

} // namespace

void CtActions::requested_step_back()
{
    if (not _pCtMainWin->curr_tree_iter() or not _is_curr_node_not_read_only_or_error()) return;
    CtCommandBridge* pBridge = _pCtMainWin->get_command_bridge();
    if (not pBridge->canUndo()) return;
    pBridge->undo();
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
}

void CtActions::requested_step_ahead()
{
    if (not _pCtMainWin->curr_tree_iter() or not _is_curr_node_not_read_only_or_error()) return;
    CtCommandBridge* pBridge = _pCtMainWin->get_command_bridge();
    if (not pBridge->canRedo()) return;
    pBridge->redo();
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf);
}

// ---- Objects

void CtActions::object_insert(CtWidgetDesc desc, const std::string& description)
{
    const std::string now = std::to_string(std::time(nullptr));
    if (desc.getProperty("ts_creation").empty()) desc.setProperty("ts_creation", now);
    desc.setProperty("ts_lastsave", now);
    desc.properties.erase(CtConst::TAG_JUSTIFICATION); // the one of the line

    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    CtCommandBridge* pBridge = _pCtMainWin->get_command_bridge();
    if (view.is_table_cell() or not pBridge->isActive()) {
        _pCtMainWin->text_change(view, CtMainWin::TextChange::Other, description, [&]() {
            const int offset = pBuffer->get_insert()->get_iter().get_offset();
            (void)insertObject(pBuffer, pBuffer->get_insert()->get_iter(), desc);
            pBuffer->place_cursor(pBuffer->get_iter_at_offset(offset + 1));
        });
        return;
    }
    const int64_t nodeId = _pCtMainWin->curr_tree_iter().get_node_id();
    pBridge->endTextEditSession();
    const int offset = pBuffer->get_insert()->get_iter().get_offset();
    (void)insertObject(pBuffer, pBuffer->get_insert()->get_iter(), desc);
    pBuffer->place_cursor(pBuffer->get_iter_at_offset(offset + 1));
    const std::vector<CtWidgetDesc> inserted = get_objects(pBuffer, offset, offset + 1);
    if (not inserted.empty()) {
        pBridge->addCommandToStack(std::make_unique<InsertWidgetDeltaCommand>(
            pBridge->getDocumentModel(), nodeId, offset, inserted.front(), description, offset, offset + 1));
        if (const auto node = pBridge->getDocumentModel()->getNodeById(nodeId)) node->getContent().insertWidget(offset, inserted.front());
    }
    pBridge->beginTextEditSession(nodeId);
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, true/*new_machine_state*/);
}

void CtActions::object_change(CtAnchoredWidget* pWidget, CtWidgetDesc newDesc, const std::string& description)
{
    const CtTextBufferPtr pBuffer = pWidget->get_parent_buffer();
    const CtChildAnchorPtr pAnchor = pWidget->getTextChildAnchor();
    CtTextView* pView = pWidget->get_parent_view();
    if (not pBuffer or not pAnchor or not pView) return;
    const int offset = pWidget->getOffset();
    newDesc.setProperty("ts_lastsave", std::to_string(std::time(nullptr)));
    newDesc.setProperty("char_offset", std::to_string(offset));
    CtCommandBridge* pBridge = _pCtMainWin->get_command_bridge();
    if (pView->is_table_cell() or not pBridge->isActive()) {
        _pCtMainWin->text_change(*pView, CtMainWin::TextChange::Other, description, [&]() { change_object(pAnchor, newDesc); });
    }
    else {
        const int64_t nodeId = _pCtMainWin->curr_tree_iter().get_node_id();
        if (pBridge->isTrackingRichCell()) pBridge->endWidgetEdit();
        pBridge->endTextEditSession();
        const std::vector<CtWidgetDesc> before = get_objects(pBuffer, offset, offset + 1);
        change_object(pAnchor, newDesc);
        const std::vector<CtWidgetDesc> after = get_objects(pBuffer, offset, offset + 1);
        if (not before.empty() and not after.empty()) pBridge->commitWidgetModification(nodeId, offset, before.front(), after.front(), description);
        pBridge->beginTextEditSession(nodeId);
    }
    _pCtMainWin->update_window_save_needed(CtSaveNeededUpdType::nbuf, true/*new_machine_state*/);
}

void CtActions::image_insert()
{
    if (not _can_format_or_error()) return;
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirImg;
    const std::string filepath = CtDialogs::file_select_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtConfig->pickDirImg = fs::path{filepath}.parent_path().string();
    const CtPixbufPtr pixbuf = CtPixbuf::create_from_file(filepath);
    if (not pixbuf) {
        CtDialogs::error_dialog(_("Image Format Not Recognized"), *_pCtMainWin);
        return;
    }
    CtDialogs::image_handle_dialog(*_pCtMainWin, pixbuf, QSize{pixbuf->get_width(), pixbuf->get_height()}, nullptr,
        [this](const CtDialogs::CtImageDialogResult& result) {
            if (not _can_format_or_error()) return; // the dialog leaves the window free
            const bool same = result.displaySize == QSize{result.picture->get_width(), result.picture->get_height()};
            object_insert(CtImagePng::make_desc(same ? result.picture :
                result.picture->scale_simple(result.displaySize.width(), result.displaySize.height())), "Insert image");
        });
}

void CtActions::latex_insert()
{
    if (not _can_format_or_error()) return;
    CtImageLatex::ensureRenderingBinariesTested();
    const CtString latex_text = CtDialogs::latex_handle_dialog(*_pCtMainWin, CtImageLatex::LatexTextDefault);
    if (not latex_text.empty()) object_insert(CtImageLatex::make_desc(latex_text), "Insert LaTeX");
}

void CtActions::table_insert()
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const auto f_no_nesting = [this]() {
        CtDialogs::info_dialog(_("Inserting a Table inside a Rich Table Cell is not supported."), *_pCtMainWin);
    };
    if (view.is_table_cell()) return f_no_nesting();
    // The selected text goes to the first cell
    const CtTextBufferPtr pBuffer = view.get_buffer();
    CtTextIter start, end;
    CtCellContent selected;
    const bool has_selection = pBuffer->get_selection_bounds(start, end);
    if (has_selection) {
        const CtTextBufferPtr pCell = _pCtMainWin->get_new_text_buffer();
        const CtNodeContent content = buildContentFromBuffer(pBuffer, start.get_offset(), end.get_offset());
        for (const CtContentElement& element : content.getElements()) {
            if (element.isWidget() and (CtAnchWidgType::TableRich == element.widget.type or CtAnchWidgType::HorizLine == element.widget.type)) return f_no_nesting();
        }
        (void)insertContent(pCell, 0, content);
        selected = buildCellFromBuffer(pCell);
    }

    CtWidgetDesc table;
    bool from_file{false};
    switch (CtDialogs::table_insert_dialog(*_pCtMainWin)) {
        case CtDialogs::CtTableInsert::Cancel: return;
        case CtDialogs::CtTableInsert::Ok:
            table = CtTableOps::make_table(static_cast<size_t>(_pCtConfig->tableRows), static_cast<size_t>(_pCtConfig->tableColumns), _pCtConfig->tableColWidthDefault);
            break;
        case CtDialogs::CtTableInsert::OkFromFile: {
            CtDialogs::CtFileSelectArgs args{};
            args.curr_folder = _pCtConfig->pickDirCsv;
            args.filter_name = _("CSV File");
            args.filter_pattern = {"*.csv"};
            const std::string filepath = CtDialogs::file_select_dialog(_pCtMainWin, args);
            if (filepath.empty()) return;
            _pCtConfig->pickDirCsv = fs::path{filepath}.parent_path().string();
            from_file = true;
            try {
                table = CtTableOps::make_table(CtTableOps::cells_from_csv(filepath), 60/*col_width_default*/);
            }
            catch (const std::exception& ex) {
                CtDialogs::error_dialog(CtString{ex.what()}, *_pCtMainWin);
                return;
            }
            break;
        }
    }
    if (_pCtConfig->tableRowHeightDefault > 0) {
        CtTableOps::PropsChange change;
        change.rowHeightScope = CtTableOps::PropsChange::Scope::Table;
        change.rowHeight = _pCtConfig->tableRowHeightDefault;
        (void)CtTableOps::change_props(table, 0, 0, change);
    }
    if (not has_selection) return object_insert(table, "Insert table");
    if (from_file) { // the cells have their own text: the selected one stays where it is
        pBuffer->place_cursor(end);
        return object_insert(table, "Insert table");
    }

    table.richTableData.at(0).at(0) = selected;
    const std::string now = std::to_string(std::time(nullptr));
    table.setProperty("ts_creation", now);
    table.setProperty("ts_lastsave", now);
    table.properties.erase(CtConst::TAG_JUSTIFICATION);
    _pCtMainWin->text_change(view, CtMainWin::TextChange::Other, "Insert table from selection", [&]() {
        const CtTextIter iter = pBuffer->erase(start, end);
        const int offset = iter.get_offset();
        (void)insertObject(pBuffer, iter, table);
        pBuffer->place_cursor(pBuffer->get_iter_at_offset(offset + 1));
    });
}

std::optional<CtWidgetDesc> CtActions::embfile_desc_from_path(const std::string& filepath)
{
    if (fs::file_size(filepath) > static_cast<uintmax_t>(_pCtConfig->embfileMaxSize) * 1024 * 1024) {
        const CtString message = str::format(_("The Maximum Size for Embedded Files is %s MB."), _pCtConfig->embfileMaxSize);
        if (not CtDialogs::question_dialog(message + "\n" + _("Do you want to Continue?"), *_pCtMainWin)) return std::nullopt;
    }
    return CtImageEmbFile::make_desc(fs::path{filepath}.filename(), fs::file_get_contents(filepath), std::time(nullptr));
}

void CtActions::embfile_insert()
{
    if (not _can_format_or_error()) return;
    CtDialogs::CtFileSelectArgs args{};
    args.curr_folder = _pCtConfig->pickDirFile;
    const std::string filepath = CtDialogs::file_select_dialog(_pCtMainWin, args);
    if (filepath.empty()) return;
    _pCtConfig->pickDirFile = fs::path{filepath}.parent_path().string();
    if (const std::optional<CtWidgetDesc> desc = embfile_desc_from_path(filepath)) object_insert(*desc, "Insert embedded file");
}

void CtActions::anchor_handle()
{
    if (not _can_format_or_error()) return;
    const CtString name = CtDialogs::img_n_entry_dialog(*_pCtMainWin, _("Insert Anchor"), "", "ct_anchor");
    if (not name.empty()) object_insert(CtImageAnchor::make_desc(name), "Insert anchor");
}

void CtActions::horiz_line_insert()
{
    if (not _can_format_or_error()) return;
    if (_active_view().is_table_cell()) {
        CtDialogs::info_dialog(_("Inserting a Horizontal Line inside a Table Cell is not supported."), *_pCtMainWin);
        return;
    }
    object_insert(CtHorizLine::make_desc(), "Insert horizontal line");
}

void CtActions::apply_tag_link()
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    CtTextIter start, end;
    if (pBuffer->get_selection_bounds(start, end) and 1 == end.get_offset() - start.get_offset()) {
        if (auto pImage = dynamic_cast<CtImagePng*>(get_anchored_widget(start))) {
            curr_image_anchor = pImage;
            image_link_edit();
            return;
        }
    }
    _link_entry = CtLinkEntry{};
    // Not a change of the format: the text of the link may be new
    _pCtMainWin->text_change(view, CtMainWin::TextChange::Other, "Insert link", [&]() {
        apply_tag(CtConst::TAG_LINK, "", std::nullopt, std::nullopt, pBuffer);
    });
}

// ---- Table of contents

namespace {

struct TocEntry
{
    std::string link;
    CtString    text;
    int         depth{0};     // of the node
    int         h_level{0};   // 0 for a node
};

// The headings of a page. Each one gets an anchor at its end, when it is not there
void toc_headings(CtMainWin* pCtMainWin, const CtTreeIter& node, const int depth, std::vector<TocEntry>& entries)
{
    const int64_t node_id = node.get_node_id();
    const std::string node_link = "node " + std::to_string(node_id);
    entries.push_back(TocEntry{node_link, node.get_node_name(), depth, 0});
    if (pCtMainWin->get_protected_areas().is_locked(node_id)) return;
    const CtTextBufferPtr pBuffer = node.get_node_text_buffer();
    if (not pBuffer) throw std::runtime_error(str::format(_("Failed to retrieve the content of the node '%s'"), node.get_node_name()));

    struct AnchorChange { int offset; bool replace; CtWidgetDesc desc; };
    std::vector<AnchorChange> changes;
    std::map<int, int> count;
    CtTextIter iter = pBuffer->begin();
    do {
        const auto attributes = iter.get_attributes();
        const auto it = attributes.find(CtConst::TAG_SCALE);
        if (attributes.end() == it or 2u != it->second.size() or 'h' != it->second[0]) continue;
        const int h_level = it->second[1] - '0';
        const std::string anchor = "h" + std::to_string(h_level) + "-" + std::to_string(++count[h_level]);
        CtTextIter iterEnd{iter};
        if (not iterEnd.ends_line()) (void)iterEnd.forward_to_line_end();
        entries.push_back(TocEntry{node_link + " " + anchor, pBuffer->get_text(iter, iterEnd), depth + 1, h_level});

        std::optional<CtWidgetDesc> old;
        for (const CtWidgetDesc& desc : get_objects(pBuffer, iter.get_offset(), iterEnd.get_offset())) {
            if (CtAnchWidgType::ImageAnchor == desc.type and 0 != CtStrUtil::is_header_anchor_name(desc.getAnchorName())) old = desc;
        }
        if (not old) {
            changes.push_back({iterEnd.get_offset(), false, CtImageAnchor::make_desc(anchor, CtAnchorExpCollState::Expanded, CtConst::TAG_PROP_VAL_RIGHT)});
        }
        else if (anchor != old->getAnchorName()) {
            CtWidgetDesc desc = *old;
            desc.setProperty("anchor", anchor);
            changes.push_back({old->getCharOffset(), true, desc});
        }
    } while (iter.forward_line());

    if (changes.empty() or node.get_node_read_only()) return;
    pCtMainWin->get_tree_view().set_cursor_safe(node);
    pCtMainWin->text_change(pCtMainWin->get_text_view(), CtMainWin::TextChange::Other, "Insert anchor", [&]() {
        for (auto it = changes.rbegin(); it != changes.rend(); ++it) { // the offsets of the ones before do not change
            CtTextIter pos = pBuffer->get_iter_at_offset(it->offset);
            if (it->replace) pos = pBuffer->erase(pos, pBuffer->get_iter_at_offset(it->offset + 1));
            (void)insertObject(pBuffer, pos, it->desc);
        }
    });
}

} // namespace

void CtActions::toc_insert()
{
    if (not _can_format_or_error()) return;
    if (_active_view().is_table_cell()) {
        CtDialogs::info_dialog(_("Inserting a Table of Contents inside a Rich Table Cell is not supported."), *_pCtMainWin);
        return;
    }
    const CtExporting toc_type = CtDialogs::selnode_selnodeandsub_alltree_dialog(*_pCtMainWin, false/*also_selection*/, nullptr, nullptr, nullptr, nullptr);
    if (CtExporting::NONESAVE == toc_type) return;

    const CtTreeIter curr_node = _pCtMainWin->curr_tree_iter();
    std::vector<TocEntry> entries;
    try {
        std::function<void(const CtTreeIter&, const int)> f_node = [&](const CtTreeIter& node, const int depth) {
            toc_headings(_pCtMainWin, node, depth, entries);
            for (CtTreeIter child = node.first_child(); child; ++child) f_node(child, depth + 1);
        };
        if (CtExporting::CURRENT_NODE == toc_type) toc_headings(_pCtMainWin, curr_node, 0, entries);
        else if (CtExporting::CURRENT_NODE_AND_SUBNODES == toc_type) f_node(curr_node, 0);
        else for (CtTreeIter node = _pCtMainWin->get_tree_store().get_ct_iter_first(); node; ++node) f_node(node, 0);
    }
    catch (const std::exception& ex) {
        _pCtMainWin->get_tree_view().set_cursor_safe(curr_node);
        CtDialogs::error_dialog(CtString{ex.what()}, *_pCtMainWin);
        return;
    }
    _pCtMainWin->get_tree_view().set_cursor_safe(curr_node);

    const CtStringSplittable& bullets = _pCtConfig->charsToc;
    CtNodeContent content;
    for (const TocEntry& entry : entries) {
        const size_t bullet = 0 == entry.h_level ? 0u : std::min(static_cast<size_t>(entry.h_level) + 1u, bullets.size() - 1u);
        const int indent = entry.depth + std::max(0, entry.h_level - 1);
        content_append(content, CtConst::CHAR_NEWLINE + str::repeat("\t", indent) + CtString{bullets[bullet]} + CtConst::CHAR_SPACE);
        content_append(content, entry.text, {{CtConst::TAG_LINK, entry.link}});
    }
    CtTextView& view = _pCtMainWin->get_text_view();
    const int cursor = view.get_buffer()->get_insert()->get_iter().get_offset();
    _text_replace("Insert table of contents", cursor, cursor, content);
}

void CtActions::_headers_toc(const bool expand)
{
    if (not _is_there_selected_node_or_error()) return;
    const CtTextBufferPtr pBuffer = _pCtMainWin->curr_buffer();
    const CtTextRange range = CtList{_pCtConfig, pBuffer}.get_paragraph_iters();
    const CtAnchorExpCollState from = expand ? CtAnchorExpCollState::Collapsed : CtAnchorExpCollState::Expanded;
    for (CtAnchoredWidget* pWidget : get_anchored_widgets(pBuffer, range.iter_start.get_offset(), range.iter_end.get_offset())) {
        auto pAnchor = dynamic_cast<CtImageAnchor*>(pWidget);
        if (pAnchor and from == pAnchor->get_exp_coll_state()) pAnchor->toggle_exp_coll_state();
    }
}

void CtActions::headers_toc_expand()   { _headers_toc(true); }
void CtActions::headers_toc_collapse() { _headers_toc(false); }

// ---- Text

void CtActions::_text_replace(const char* description, const int start, const int end, const CtNodeContent& content)
{
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    _pCtMainWin->text_change(view, CtMainWin::TextChange::Other, description, [&]() {
        (void)pBuffer->erase(pBuffer->get_iter_at_offset(start), pBuffer->get_iter_at_offset(end));
        (void)insertContent(pBuffer, start, content);
    });
}

void CtActions::timestamp_insert()
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    _pCtMainWin->text_undo_point(view);
    (void)view.get_buffer()->insert_at_cursor(str::time_format(_pCtConfig->timestampFormat, std::time(nullptr)));
    _pCtMainWin->text_undo_point(view);
}

void CtActions::emoji_insert()
{
    if (not _can_format_or_error()) return;
    const CtString emoji = CtDialogs::emoji_dialog(*_pCtMainWin);
    if (emoji.empty()) return;
    CtTextView& view = _active_view();
    _pCtMainWin->text_undo_point(view);
    (void)view.get_buffer()->insert_at_cursor(emoji);
    _pCtMainWin->text_undo_point(view);
}

void CtActions::special_char_insert()
{
    if (not _can_format_or_error()) return;
    std::vector<CtDialogs::CtChooseItem> items;
    size_t selected{0u};
    for (const CtString& specialChar : _pCtConfig->specialChars) {
        if (_pCtConfig->lastSpecialChar == specialChar) selected = items.size();
        items.push_back({"", specialChar});
    }
    const std::optional<size_t> choice = CtDialogs::choose_item_dialog(*_pCtMainWin, _("Special Characters"), items, selected, true/*as_grid*/);
    if (not choice) return;
    CtTextView& view = _active_view();
    (void)view.get_buffer()->insert_at_cursor(items[*choice].text);
    _pCtConfig->lastSpecialChar = items[*choice].text;
}

void CtActions::text_selection_lower_case()  { _text_selection_change_case('l'); }
void CtActions::text_selection_upper_case()  { _text_selection_change_case('u'); }
void CtActions::text_selection_toggle_case() { _text_selection_change_case('t'); }

void CtActions::_text_selection_change_case(const char change_type)
{
    if (not _can_format_or_error()) return;
    const CtTextBufferPtr pBuffer = _active_view().get_buffer();
    if (not pBuffer->get_has_selection() and not apply_tag_try_automatic_bounds(pBuffer, pBuffer->get_insert()->get_iter())) {
        CtDialogs::warning_dialog(_("No Text is Selected."), *_pCtMainWin);
        return;
    }
    CtTextIter start, end;
    (void)pBuffer->get_selection_bounds(start, end);
    const int offset = start.get_offset();
    const CtNodeContent before = buildContentFromBuffer(pBuffer, offset, end.get_offset());
    CtNodeContent after;
    for (const CtContentElement& element : before.getElements()) {
        if (not element.isTextSpan()) {
            after.insertWidget(static_cast<int>(after.length()), element.widget);
            continue;
        }
        const CtString text = element.textSpan.text;
        content_append(after, 'l' == change_type ? text.lowercase() : ('u' == change_type ? text.uppercase() : str::swapcase(text)), element.textSpan.attributes);
    }
    _text_replace("Change case", offset, end.get_offset(), after);
    pBuffer->select_range(pBuffer->get_iter_at_offset(offset), pBuffer->get_iter_at_offset(offset + static_cast<int>(after.length())));
}

void CtActions::toggle_ena_dis_spellcheck()
{
    _pCtConfig->enableSpellCheck = not _pCtConfig->enableSpellCheck;
    _pCtMainWin->spell_check_changed();
}

// ---- Clipboard

void CtActions::cut_rich_text()
{
    if (_can_format_or_error()) CtClipboard{_pCtMainWin}.cut(_active_view());
}

void CtActions::copy_rich_text()
{
    if (_is_there_selected_node_or_error()) CtClipboard{_pCtMainWin}.copy(_active_view());
}

void CtActions::paste_rich_text()
{
    if (not _can_format_or_error()) return;
    if (CtDrawingOverlay::hasClipboard()) _pCtMainWin->get_drawing_overlay()->pasteCanvasInTheMiddle();
    else CtClipboard{_pCtMainWin}.paste(_active_view());
}

void CtActions::cut_as_plain_text()
{
    if (_can_format_or_error()) CtClipboard{_pCtMainWin}.cut(_active_view(), true/*plain_text*/);
}

void CtActions::copy_as_plain_text()
{
    if (_is_there_selected_node_or_error()) CtClipboard{_pCtMainWin}.copy(_active_view(), true/*plain_text*/);
}

void CtActions::paste_as_plain_text()
{
    if (_can_format_or_error()) CtClipboard{_pCtMainWin}.paste(_active_view(), true/*plain_text*/);
}

// ---- Rows

void CtActions::text_row_cut()
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextRange range = whole_lines(_pCtConfig, view.get_buffer());
    if (range.iter_start == range.iter_end) return;
    view.get_buffer()->select_range(range.iter_start, range.iter_end);
    CtClipboard{_pCtMainWin}.cut(view);
}

void CtActions::text_row_copy()
{
    if (not _is_there_selected_node_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextRange range = whole_lines(_pCtConfig, view.get_buffer());
    if (range.iter_start == range.iter_end) return;
    view.get_buffer()->select_range(range.iter_start, range.iter_end);
    CtClipboard{_pCtMainWin}.copy(view);
}

void CtActions::text_row_delete()
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextRange range = whole_lines(_pCtConfig, view.get_buffer());
    if (range.iter_start == range.iter_end) return;
    _pCtMainWin->text_undo_point(view);
    (void)view.get_buffer()->erase(range.iter_start, range.iter_end);
    _pCtMainWin->text_undo_point(view);
}

void CtActions::text_row_selection_duplicate()
{
    if (not _can_format_or_error()) return;
    const CtTextBufferPtr pBuffer = _active_view().get_buffer();
    CtTextIter start, end;
    const bool has_selection = pBuffer->get_selection_bounds(start, end);
    if (not has_selection) {
        const CtTextRange range = CtList{_pCtConfig, pBuffer}.get_paragraph_iters();
        start = range.iter_start;
        end = range.iter_end;
    }
    const int cursor = pBuffer->get_insert()->get_iter().get_offset();
    const int startOffset = start.get_offset();
    const int endOffset = end.get_offset();
    const bool new_line = not has_selection or pBuffer->get_text(start, end).find(CtConst::CHAR_NEWLINE) != CtString::npos;
    CtNodeContent content;
    if (new_line) content_append(content, CtConst::CHAR_NEWLINE);
    content_append(content, buildContentFromBuffer(pBuffer, startOffset, endOffset));
    _text_replace("Duplicate row", endOffset, endOffset, content);
    if (has_selection) pBuffer->select_range(pBuffer->get_iter_at_offset(startOffset), pBuffer->get_iter_at_offset(endOffset));
    else pBuffer->place_cursor(pBuffer->get_iter_at_offset(cursor));
}

void CtActions::text_row_up()
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    const CtTextRange range = CtList{_pCtConfig, pBuffer}.get_paragraph_iters();
    const int start = range.iter_start.get_offset();
    const int end = range.iter_end.get_offset();
    CtTextIter iterBefore = pBuffer->get_iter_at_offset(start);
    if (not iterBefore.backward_line()) return;
    const int before = iterBefore.get_offset();
    // Lines that are hidden are shown first, and nothing moves
    if (view.expand_collapsed_anchors(std::max(0, before - 1), start - before) > 0) return;
    CtNodeContent content = buildContentFromBuffer(pBuffer, start, end);
    content_append(content, CtConst::CHAR_NEWLINE);
    content_append(content, buildContentFromBuffer(pBuffer, before, start - 1));
    _text_replace("Move row up", before, end, content);
    view.set_selection_at_offset_n_delta(before, end - start);
}

void CtActions::text_row_down()
{
    if (not _can_format_or_error()) return;
    CtTextView& view = _active_view();
    const CtTextBufferPtr pBuffer = view.get_buffer();
    const CtTextRange range = CtList{_pCtConfig, pBuffer}.get_paragraph_iters();
    const int start = range.iter_start.get_offset();
    const int end = range.iter_end.get_offset();
    if (range.iter_end.is_end()) return;
    CtTextIter iterAfter = pBuffer->get_iter_at_offset(end + 1);
    if (not iterAfter.ends_line()) (void)iterAfter.forward_to_line_end();
    const int after = iterAfter.get_offset();
    if (view.expand_collapsed_anchors(end, after - end) > 0) return;
    CtNodeContent content = buildContentFromBuffer(pBuffer, end + 1, after);
    content_append(content, CtConst::CHAR_NEWLINE);
    const int newStart = start + static_cast<int>(content.length());
    content_append(content, buildContentFromBuffer(pBuffer, start, end));
    _text_replace("Move row down", start, after, content);
    view.set_selection_at_offset_n_delta(newStart, end - start);
}
