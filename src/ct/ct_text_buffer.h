/*
 * ct_text_buffer.h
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
#include "ct_signal.h"
#include "ct_string.h"
#include <QFont>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class CtConfig;
class CtTextBuffer;
class CtTextIter;

using CtTextBufferPtr = std::shared_ptr<CtTextBuffer>;

// Not valid when the text is not a colour
QColor to_qcolor(const std::string& text);

// A named format, such as "weight_heavy". Any number of tags can be on the same character
class CtTextTag
{
public:
    enum class Rise { None, Sub, Super };

    static std::shared_ptr<CtTextTag> create(const CtString& name = "") { return std::make_shared<CtTextTag>(name); }
    explicit CtTextTag(const CtString& name) : _name{name} {}

    const CtString& property_name() const { return _name; }

    std::optional<int> weight;        // as in QFont
    bool italic{false};
    std::optional<bool> underline;    // false takes away the line of a link
    bool strikethrough{false};
    Rise rise{Rise::None};
    double scale{1.0};
    std::string foreground;
    std::string background;
    std::string family;               // "monospace" is the one of the system
    std::string font;                 // family and size, wins over family
    std::string justification;        // of the line, when its first character has the tag
    int indent{0};                    // levels, of the line too

private:
    friend class CtTextTagTable;
    const CtString _name;
    int _priority{0};
    int _idx{-1};
};
using CtTextTagPtr = std::shared_ptr<CtTextTag>;

// The tags of all buffers. A character stores one number, the set of its tags
class CtTextTagTable
{
public:
    static std::shared_ptr<CtTextTagTable> create(const CtConfig* pCtConfig = nullptr) { return std::make_shared<CtTextTagTable>(pCtConfig); }
    explicit CtTextTagTable(const CtConfig* pCtConfig);

    CtTextTagPtr lookup(const CtString& name) const;
    void add(const CtTextTagPtr& pTag);

    // The tag for an attribute of the document, such as weight and heavy. Returns its name
    std::string name_exist_or_create(const std::string& propertyName, const std::string& propertyValue);
    // Reads again from the configuration the look of the tags that depend on it
    void update_from_config();

    // Set 0 is no tags
    int set_with(int setId, const CtTextTagPtr& pTag);
    int set_without(int setId, const CtTextTagPtr& pTag);
    int set_common(int setIdA, int setIdB);
    int set_of(const std::map<std::string, std::string>& attributes);
    bool set_has(int setId, const CtTextTagPtr& pTag) const;
    const std::vector<CtTextTagPtr>& set_tags(int setId) const { return _sets.at(static_cast<size_t>(setId)).tags; }
    // The attributes of the document in a set
    const std::map<std::string, std::string>& set_attributes(int setId) const { return _sets.at(static_cast<size_t>(setId)).attributes; }

    // The look of the text without tags. The formats of all buffers change with it
    void set_base_font(const QFont& font);
    const QFont& get_base_font() const { return _baseFont; }
    const QTextCharFormat& set_format(int setId);
    int formats_revision() const { return _formatsRevision; }
    // After a change of a property of a tag
    void formats_changed();
    CtSignal<void()>& signal_formats_changed() { return _signalFormatsChanged; }

    static QString monospace_family();

private:
    struct Set {
        std::vector<int> idxs;
        std::vector<CtTextTagPtr> tags;    // by priority, the strongest last
        std::map<std::string, std::string> attributes;
        std::optional<QTextCharFormat> format;
    };
    int _set_id(std::vector<int> idxs);
    void _sort_set(Set& set) const;
    const CtConfig& _config() const;
    void _init_tag(CtTextTag& tag, const std::string& propertyName, const std::string& propertyValue) const;

    const CtConfig* const _pCtConfig;
    QFont _baseFont;
    std::vector<CtTextTagPtr> _tags;
    std::map<std::string, CtTextTagPtr> _byName;
    std::vector<Set> _sets;
    std::map<std::vector<int>, int> _setIds;
    std::map<std::pair<int, int>, int> _withCache, _withoutCache, _commonCache;
    std::map<std::map<std::string, std::string>, int> _attributesCache;
    int _formatsRevision{1};
    CtSignal<void()> _signalFormatsChanged;
};
using CtTextTagTablePtr = std::shared_ptr<CtTextTagTable>;

// What the text knows of an object that is shown in it
class CtEmbeddedObject
{
public:
    virtual ~CtEmbeddedObject() = default;
    virtual CtWidgetDesc to_widget_desc(int charOffset) const = 0;
};

// The place of an object in the text. The object is one character
class CtChildAnchor
{
public:
    explicit CtChildAnchor(const int id) : _id{id} {}
    bool get_deleted() const { return _deleted; }

    std::shared_ptr<CtEmbeddedObject> pObject;  // the widget, while a view shows the text
    CtWidgetDesc desc;                          // the object, while there is no widget for it
    CtWidgetDesc widget_desc(const int charOffset) const {
        CtWidgetDesc ret = pObject ? pObject->to_widget_desc(charOffset) : desc;
        ret.setProperty("char_offset", std::to_string(charOffset));
        return ret;
    }
    QSizeF size{16, 16};                 // of the widget

private:
    friend class CtTextBuffer;
    const int _id;
    bool _deleted{false};
};
using CtChildAnchorPtr = std::shared_ptr<CtChildAnchor>;

// A position in the text of a buffer: a QString position. It does not follow changes of the text.
// The methods keep the names and the results of the iterators of GTK
class CtTextIter
{
public:
    CtTextIter() = default;
    CtTextIter(CtTextBuffer* pBuffer, const int offset) : _pBuffer{pBuffer}, _offset{offset} {}

    explicit operator bool() const { return _pBuffer and not is_end(); }
    CtTextBuffer* get_buffer() const { return _pBuffer; }
    int  get_offset() const { return _offset; }
    int  get_line() const;
    int  get_line_offset() const;
    void set_line_offset(int offset);
    bool is_end() const;
    bool starts_line() const;
    bool ends_line() const;

    // A whole character, also outside the basic plane. 0 at the end, U+FFFC on an object
    char32_t get_char() const;
    CtChildAnchorPtr get_child_anchor() const;

    // True if it moved and is not at the end
    bool forward_char();
    bool forward_chars(int count);    // positions, never inside a character
    bool forward_line();
    bool forward_to_line_end();
    bool forward_word_end();
    // True if it moved
    bool backward_char();
    bool backward_chars(int count);
    bool backward_line();
    bool backward_word_start();

    std::vector<CtTextTagPtr> get_tags() const;
    // The attributes of the document, such as weight: heavy
    std::map<std::string, std::string> get_attributes() const;
    std::vector<CtTextTagPtr> get_toggled_tags(bool toggled_on) const;
    bool has_tag(const CtTextTagPtr& pTag) const;
    bool toggles_tag(const CtTextTagPtr& pTag = {}) const;
    bool forward_to_tag_toggle(const CtTextTagPtr& pTag = {});

    bool backward_to_tag_toggle(const CtTextTagPtr& pTag = {});
    bool forward_search(const CtString& text, CtTextIter& match_start, CtTextIter& match_end) const;

    int compare(const CtTextIter& other) const { return _offset < other._offset ? -1 : (_offset > other._offset ? 1 : 0); }
    void order(CtTextIter& second) { if (second._offset < _offset) std::swap(*this, second); }
    friend bool operator==(const CtTextIter& a, const CtTextIter& b) { return a._offset == b._offset; }
    friend bool operator!=(const CtTextIter& a, const CtTextIter& b) { return a._offset != b._offset; }
    friend bool operator<(const CtTextIter& a, const CtTextIter& b) { return a._offset < b._offset; }
    friend bool operator>(const CtTextIter& a, const CtTextIter& b) { return a._offset > b._offset; }
    friend bool operator<=(const CtTextIter& a, const CtTextIter& b) { return a._offset <= b._offset; }
    friend bool operator>=(const CtTextIter& a, const CtTextIter& b) { return a._offset >= b._offset; }

private:
    int _set_here() const;
    int _set_before() const;

    CtTextBuffer* _pBuffer{nullptr};
    int _offset{0};
};

struct CtTextRange
{
    CtTextIter iter_start;
    CtTextIter iter_end;
    int leading_chars_num{0};
};

// A position that follows the changes of the text
class CtTextMark
{
public:
    CtTextIter get_iter() const;
    const CtString& get_name() const { return _name; }
private:
    friend class CtTextBuffer;
    enum class Kind { Insert, SelectionBound, Other };
    CtTextMark(CtTextBuffer* pBuffer, const Kind kind, const CtString& name) : _pBuffer{pBuffer}, _kind{kind}, _name{name} {}
    CtTextBuffer* const _pBuffer;
    const Kind _kind;
    const CtString _name;
    QTextCursor _cursor;
};
using CtTextMarkPtr = std::shared_ptr<CtTextMark>;

// A signal of a change of the text. By default a function is called after the change. With
// after=false it is called before, and sees the text as it was
template<class ...Args>
class CtEditSignal
{
public:
    CtConnection connect(std::function<void(Args...)> func, const bool after = true) { return after ? _after.connect(std::move(func)) : _before.connect(std::move(func)); }
private:
    friend class CtTextBuffer;
    CtSignal<void(Args...)> _before, _after;
};

// The text of a page or of a table cell. All its changes go through this class: Qt gives
// one signal for a change, afterwards, and the undo needs the exact insertions and deletions.
// It holds a QTextDocument, that any number of views can show
class CtTextBuffer : public std::enable_shared_from_this<CtTextBuffer>
{
public:
    static constexpr int PROP_TAG_SET   = QTextFormat::UserProperty + 1;
    static constexpr int PROP_ANCHOR_ID = QTextFormat::UserProperty + 2;
    static constexpr int OBJECT_TYPE    = QTextFormat::UserObject + 1;
    static constexpr char32_t OBJECT_CHAR = 0xFFFC;

    static CtTextBufferPtr create(const CtTextTagTablePtr& pTagTable = {});
    explicit CtTextBuffer(const CtTextTagTablePtr& pTagTable);
    ~CtTextBuffer();
    CtTextBuffer(const CtTextBuffer&) = delete;
    CtTextBuffer& operator=(const CtTextBuffer&) = delete;

    QTextDocument* document() const { return _pDoc.get(); }
    const CtTextTagTablePtr& get_tag_table() const { return _pTagTable; }
    // Calculates the look of the text again if the tags or the font changed since the last time
    void update_formats();
    // Line that goes on below its first line starts this many pixels more to the right
    void set_wrapping_indent(int pixels);

    CtTextIter begin() { return CtTextIter{this, 0}; }
    CtTextIter end() { return CtTextIter{this, get_char_count()}; }
    CtTextIter get_iter_at_offset(int offset);           // a negative offset is the end
    CtTextIter get_iter_at_line(int line);
    CtTextIter get_iter_at_mark(const CtTextMarkPtr& pMark) { return pMark->get_iter(); }
    CtTextIter get_iter_at_child_anchor(const CtChildAnchorPtr& pAnchor);
    int get_char_count() const { return _pDoc->characterCount() - 1; }
    int get_line_count() const { return _pDoc->blockCount(); }
    // Positions in the files count characters
    CtFileOffset to_file_offset(int offset) const;
    int from_file_offset(CtFileOffset offset) const;

    // The text without the objects
    CtString get_text(const CtTextIter& start, const CtTextIter& end) const;
    CtString get_text() const;
    // The text with U+FFFC for each object: the positions are the ones of the buffer
    CtString get_slice(const CtTextIter& start, const CtTextIter& end) const;

    // Calls f_run for each part of the text with the same tags, or an object, between two offsets
    using RunFunc = std::function<void(int offset, const CtString& text, const std::map<std::string, std::string>& attributes, const CtChildAnchorPtr& pAnchor)>;
    void for_each_run(int start, int end, const RunFunc& f_run) const;

    // They return the end of the new text. It takes the tags that are on both sides of it. What insert() puts at the start
    // of a line also takes the format of the line
    CtTextIter insert(const CtTextIter& pos, const CtString& text);
    CtTextIter insert(const CtTextIter& pos, const char32_t c) { return insert(pos, CtString(1u, c)); }
    CtTextIter insert_with_tags_by_name(const CtTextIter& pos, const CtString& text, const std::vector<CtString>& tag_names);
    // Only with these, whatever the text around it has
    CtTextIter insert_with_only_attributes(const CtTextIter& pos, const CtString& text, const std::map<std::string, std::string>& attributes);
    CtTextIter insert_with_attributes(const CtTextIter& pos, const CtString& text, const std::map<std::string, std::string>& attributes);
    // The heading, alignment and indentation of the line that starts here. Nothing inside of a line, or when the line has none
    const std::map<std::string, std::string>& line_attributes_at(int offset) const { return _pTagTable->set_attributes(_with_line_format(0, offset)); }
    // Of the text that signal_insert() is about
    const std::map<std::string, std::string>& inserted_attributes() const { return _pTagTable->set_attributes(_insertedSetId); }
    CtTextIter insert_at_cursor(const CtString& text);
    CtTextIter erase(const CtTextIter& start, const CtTextIter& end);
    bool erase_selection();
    void set_text(const CtString& text);
    // A view that shows the text makes the widget. Without attributes it takes the tags that are on both sides
    CtChildAnchorPtr create_child_anchor(const CtTextIter& pos, const CtWidgetDesc& desc = {}, const std::map<std::string, std::string>* pAttributes = nullptr);
    CtChildAnchorPtr anchor_by_id(int id) const;
    std::vector<CtChildAnchorPtr> get_child_anchors() const;     // in the order of the text
    // After a change of its size or of its place in the line
    void child_anchor_resized(const CtChildAnchorPtr& pAnchor);

    CtTextTagPtr create_tag(const CtString& name);
    void apply_tag(const CtTextTagPtr& pTag, const CtTextIter& start, const CtTextIter& end);
    void apply_tag_by_name(const CtString& name, const CtTextIter& start, const CtTextIter& end);
    void remove_tag(const CtTextTagPtr& pTag, const CtTextIter& start, const CtTextIter& end);
    void remove_tag_by_name(const CtString& name, const CtTextIter& start, const CtTextIter& end);
    void remove_all_tags(const CtTextIter& start, const CtTextIter& end);

    CtTextMarkPtr get_insert() const { return _pMarkInsert; }
    CtTextMarkPtr get_selection_bound() const { return _pMarkBound; }
    CtTextMarkPtr create_mark(const CtTextIter& pos, bool left_gravity = true) { return create_mark("", pos, left_gravity); }
    CtTextMarkPtr create_mark(const CtString& name, const CtTextIter& pos, bool left_gravity = true);
    void move_mark(const CtTextMarkPtr& pMark, const CtTextIter& pos);
    void place_cursor(const CtTextIter& pos) { select_range(pos, pos); }
    void select_range(const CtTextIter& insert, const CtTextIter& bound);
    bool get_has_selection() const { return _cursor.hasSelection(); }
    bool get_selection_bounds(CtTextIter& start, CtTextIter& end);
    int property_cursor_position() const { return _cursor.position(); }
    // The view has moved its cursor
    void cursor_moved_by_view(const QTextCursor& cursor);
    // The attributes of the document in the format of some of its text
    const std::map<std::string, std::string>& attributes_of(const QTextCharFormat& format) const { return get_tag_table()->set_attributes(format.intProperty(PROP_TAG_SET)); }
    const QTextCursor& cursor() const { return _cursor; }

    void begin_user_action();
    void end_user_action();
    bool get_modified() const { return _modified; }
    void set_modified(bool modified = true);

    CtEditSignal<const CtTextIter&, const CtString&, int>& signal_insert() { return _signalInsert; }
    CtEditSignal<const CtTextIter&, const CtTextIter&>& signal_erase() { return _signalErase; }
    CtEditSignal<const CtTextIter&, const CtChildAnchorPtr&>& signal_insert_child_anchor() { return _signalInsertAnchor; }
    CtEditSignal<const CtTextTagPtr&, const CtTextIter&, const CtTextIter&>& signal_apply_tag() { return _signalApplyTag; }
    CtEditSignal<const CtTextTagPtr&, const CtTextIter&, const CtTextIter&>& signal_remove_tag() { return _signalRemoveTag; }
    // Text is about to be inserted or erased. It comes before signal_insert() and signal_erase()
    CtSignal<void()>& signal_will_change() { return _signalWillChange; }
    CtSignal<void()>& signal_changed() { return _signalChanged; }
    CtSignal<void()>& signal_modified_changed() { return _signalModifiedChanged; }
    CtSignal<void(const CtTextIter&, const CtTextMarkPtr&)>& signal_mark_set() { return _signalMarkSet; }
    // Our code has moved the cursor or the selection
    CtSignal<void()>& signal_cursor_set() { return _signalCursorSet; }

private:
    friend class CtTextIter;
    friend class CtTextMark;
    // One paragraph, with its line end. Reading character by character is fast with it
    struct Line {
        int start{-1};
        QString text;                                    // with \n unless it is the last one
        struct Run { int end; int setId; int anchorId; };  // end: offset in the line
        std::vector<Run> runs;
    };
    const Line& _line_at(int offset) const;
    const Line::Run* _run_at(int offset) const;
    int _set_at(int offset) const;                       // 0 outside the text
    int _with_line_format(int setId, int offset) const;
    CtTextIter _insert(const CtTextIter& pos, const CtString& text, int setId);
    void _set_tag(const CtTextTagPtr& pTag, const CtTextIter& start, const CtTextIter& end, bool on);
    void _change_sets(int start, int end, const std::function<int(int)>& f_new_set);
    QTextCharFormat _format(int setId, int anchorId) const;
    void _update_lines(int start, int end);              // alignment, indentation
    void _touched();

    CtTextTagTablePtr _pTagTable;
    std::unique_ptr<QTextDocument> _pDoc;
    QTextCursor _cursor;                                 // the insert mark and the selection bound
    CtTextMarkPtr _pMarkInsert, _pMarkBound;
    std::map<int, CtChildAnchorPtr> _anchors;
    int _nextAnchorId{1};
    int _wrappingIndent{0};
    int _formatsRevision{0};
    int _insertedSetId{0};
    bool _modified{false};
    mutable Line _lines[2];
    mutable int _lineLast{0};

    CtEditSignal<const CtTextIter&, const CtString&, int> _signalInsert;
    CtEditSignal<const CtTextIter&, const CtTextIter&> _signalErase;
    CtEditSignal<const CtTextIter&, const CtChildAnchorPtr&> _signalInsertAnchor;
    CtEditSignal<const CtTextTagPtr&, const CtTextIter&, const CtTextIter&> _signalApplyTag, _signalRemoveTag;
    CtSignal<void()> _signalWillChange, _signalChanged, _signalModifiedChanged, _signalCursorSet;
    CtSignal<void(const CtTextIter&, const CtTextMarkPtr&)> _signalMarkSet;
};
