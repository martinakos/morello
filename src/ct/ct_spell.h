/*
 * ct_spell.h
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

#include "ct_filesystem.h"
#include "ct_signal.h"
#include "ct_text_buffer.h"
#include <QHash>
#include <QSet>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QSyntaxHighlighter>
#include <memory>
#include <vector>

class Hunspell;

// The dictionary in use, the same one for all the windows
class CtSpell
{
public:
    static CtSpell& get();
    ~CtSpell();

    struct Language { std::string code; CtString name; fs::path path; /* without .aff or .dic */ };
    // The ones that are installed, by name
    static const std::vector<Language>& languages();

    // An empty code is no dictionary. False when it is not installed
    bool set_language(const std::string& code);
    const std::string& get_language() const { return _code; }
    bool is_on() const { return static_cast<bool>(_uHunspell); }

    bool is_correct(const QString& word) const;
    std::vector<CtString> suggestions(const CtString& word) const;
    // Until the program ends
    void ignore(const CtString& word);
    // In a file of the user, for all the languages
    void add_to_dictionary(const CtString& word);

    // Another dictionary, or another known word
    CtSignal<void()>& signal_changed() { return _signalChanged; }

private:
    CtSpell();
    static fs::path _user_words_path();
    std::unique_ptr<Hunspell> _uHunspell;
    std::string _code;
    mutable std::optional<QStringEncoder> _encoder;
    mutable std::optional<QStringDecoder> _decoder;
    QSet<QString> _knownWords;
    mutable QHash<QString, bool> _cache;
    CtSignal<void()> _signalChanged;
};

// Underlines the words of a text that are not in the dictionary. Links and monospace text are not
// checked. The text and its formats do not change, so there is nothing to undo or to save
class CtSpellHighlighter : public QSyntaxHighlighter
{
public:
    explicit CtSpellHighlighter(const CtTextBufferPtr& pBuffer);
    ~CtSpellHighlighter() override;

    // Start and end of the misspelled word at a position
    std::optional<std::pair<int, int>> misspelled_at(int position) const;
    std::vector<std::pair<int, int>> misspelled_in(const QTextBlock& block) const;

protected:
    void highlightBlock(const QString& text) override;
private:
    void _cursor_moved();
    CtTextBuffer* const _pBuffer; // it lives longer: the view that has both deletes this one first
    CtConnection _connCursor, _connSpell;
    int _writingAt{-1};            // the end of the word that is being written: it is not finished
};
