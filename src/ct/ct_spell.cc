/*
 * ct_spell.cc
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

#include "ct_spell.h"
#include "ct_const.h"
#include "ct_logging.h"
#include "ct_misc_utils.h"
#include <QDir>
#include <QLocale>
#include <QTextBoundaryFinder>
#include <QTextDocument>
#include <algorithm>
#include <hunspell.hxx>

namespace {

std::vector<CtSpell::Language> find_languages()
{
    std::vector<fs::path> folders{fs::get_cherrytree_datadir() / "hunspell"};
    if (const QByteArray fromEnv = qgetenv("DICPATH"); not fromEnv.isEmpty()) folders.emplace_back(fromEnv.toStdString());
#if defined(__APPLE__)
    folders.emplace_back(fs::path{fs::get_home_dir()} / "Library" / "Spelling");
    folders.emplace_back("/Library/Spelling");
    folders.emplace_back("/opt/homebrew/share/hunspell");
#endif
#if !defined(_WIN32)
    folders.emplace_back("/usr/share/hunspell");
    folders.emplace_back("/usr/local/share/hunspell");
    folders.emplace_back("/usr/share/myspell/dicts");
#endif
    std::vector<CtSpell::Language> languages;
    for (const fs::path& folder : folders) {
        if (not fs::is_directory(folder)) continue;
        for (const fs::path& path : fs::get_dir_entries(folder)) {
            if (".dic" != path.extension()) continue;
            CtSpell::Language language;
            language.code = path.stem();
            language.path = path.parent_path() / language.code;
            if (str::startswith(language.code, "hyph_") or not fs::exists(fs::path{language.path.string() + ".aff"})) continue;
            if (std::any_of(languages.begin(), languages.end(), [&](const auto& other) { return other.code == language.code; })) continue;
            const QLocale locale{QString::fromStdString(language.code)};
            if (QLocale::C == locale.language()) language.name = language.code;
            else {
                language.name = CtString{QLocale::languageToString(locale.language())};
                if (std::string::npos != language.code.find('_')) language.name += CtString{" ("} + CtString{QLocale::territoryToString(locale.territory())} + ")";
            }
            languages.push_back(std::move(language));
        }
    }
    std::sort(languages.begin(), languages.end(), [](const auto& a, const auto& b) { return a.name < b.name or (a.name == b.name and a.code < b.code); });
    return languages;
}

// The path is without .aff or .dic
std::unique_ptr<Hunspell> open_dictionary(const fs::path& path)
{
    std::string name = path.string();
#if defined(_WIN32)
    // Hunspell opens the files with the code page of the system, which may not have the letters of the
    // folder. It reads all of them here, so it gets only their name, from within the folder
    const QString currentFolder = QDir::currentPath();
    const bool inFolder = QDir::setCurrent(QString::fromStdString(path.parent_path().string()));
    if (inFolder) name = path.filename().string();
#endif // _WIN32
    auto uHunspell = std::make_unique<Hunspell>((name + ".aff").c_str(), (name + ".dic").c_str());
#if defined(_WIN32)
    if (inFolder) QDir::setCurrent(currentFolder);
#endif // _WIN32
    return uHunspell;
}

} // namespace

CtSpell& CtSpell::get()
{
    static CtSpell spell;
    return spell;
}

CtSpell::CtSpell()
{
    if (const fs::path path = _user_words_path(); fs::is_regular_file(path)) {
        try {
            for (const CtString& line : str::split(CtString{fs::file_get_contents(path.string())}, "\n")) {
                if (const QString word = QString{line}.trimmed(); not word.isEmpty()) _knownWords.insert(word);
            }
        }
        catch (const CtError& e) { ctlog::error("{}: {}", __FUNCTION__, e.what()); }
    }
}

CtSpell::~CtSpell() = default;

fs::path CtSpell::_user_words_path()
{
    return fs::get_cherrytree_configdir() / "my_words.txt";
}

const std::vector<CtSpell::Language>& CtSpell::languages()
{
    static const std::vector<Language> languages = find_languages();
    return languages;
}

bool CtSpell::set_language(const std::string& code)
{
    if (code == _code) return is_on() or code.empty();
    _code = code;
    _cache.clear();
    _uHunspell.reset();
    if (not code.empty()) {
        const auto it = std::find_if(languages().begin(), languages().end(), [&](const Language& language) { return language.code == code; });
        if (it == languages().end()) ctlog::warn("no dictionary for {}", code);
        else {
            std::unique_ptr<Hunspell> uHunspell = open_dictionary(it->path);
            const std::string encoding = uHunspell->get_dict_encoding();
            if ("UTF-8" == encoding) {
                _encoder.emplace(QStringEncoder::Utf8);
                _decoder.emplace(QStringDecoder::Utf8);
            }
            else {
                _encoder.emplace(encoding.c_str());
                _decoder.emplace(encoding.c_str());
            }
            if (_encoder->isValid() and _decoder->isValid()) {
                _uHunspell = std::move(uHunspell);
                ctlog::info("dictionary: {}", it->path.string());
            }
            else ctlog::warn("the dictionary {} has an unknown encoding: {}", code, encoding);
        }
    }
    _signalChanged.emit();
    return is_on() or code.empty();
}

bool CtSpell::is_correct(const QString& word) const
{
    if (not _uHunspell) return true;
    if (const auto it = _cache.constFind(word); it != _cache.constEnd()) return it.value();
    // The dictionaries have the straight apostrophe
    QString plain = word;
    plain.replace(QChar{0x2019}, '\'');
    bool correct = _knownWords.contains(plain);
    if (not correct) {
        _encoder->resetState();
        const QByteArray encoded = _encoder->encode(plain);
        // A letter that the dictionary cannot write is of another language. The encoder can say that
        // there was an error when there was none, so the word is read back
        _decoder->resetState();
        const QString readBack = _decoder->decode(encoded);
        correct = readBack == plain and _uHunspell->spell(encoded.toStdString());
    }
    if (_cache.size() > 200000) _cache.clear();
    _cache.insert(word, correct);
    return correct;
}

std::vector<CtString> CtSpell::suggestions(const CtString& word) const
{
    std::vector<CtString> words;
    if (not _uHunspell) return words;
    QString plain = word;
    plain.replace(QChar{0x2019}, '\'');
    _encoder->resetState();
    const QByteArray encoded = _encoder->encode(plain);
    for (const std::string& suggestion : _uHunspell->suggest(encoded.toStdString())) {
        _decoder->resetState();
        words.push_back(CtString{QString{_decoder->decode(QByteArray::fromStdString(suggestion))}});
    }
    return words;
}

void CtSpell::ignore(const CtString& word)
{
    _knownWords.insert(QString{word}.replace(QChar{0x2019}, '\''));
    _cache.clear();
    _signalChanged.emit();
}

void CtSpell::add_to_dictionary(const CtString& word)
{
    const fs::path path = _user_words_path();
    try {
        std::string words = fs::is_regular_file(path) ? fs::file_get_contents(path.string()) : std::string{};
        if (not words.empty() and '\n' != words.back()) words += '\n';
        words += CtString{QString{word}.replace(QChar{0x2019}, '\'')}.raw() + "\n";
        if (not fs::file_set_contents(path.string(), words)) ctlog::error("cannot write {}", path.string());
    }
    catch (const CtError& e) { ctlog::error("{}: {}", __FUNCTION__, e.what()); } // the words in it stay
    ignore(word);
}

// CtSpellHighlighter

CtSpellHighlighter::CtSpellHighlighter(const CtTextBufferPtr& pBuffer)
 : QSyntaxHighlighter{pBuffer->document()}
 , _pBuffer{pBuffer.get()}
{
    _connCursor = _pBuffer->signal_mark_set().connect([this](const CtTextIter&, const CtTextMarkPtr&) { _cursor_moved(); });
    _connSpell = CtSpell::get().signal_changed().connect([this]() { rehighlight(); });
}

CtSpellHighlighter::~CtSpellHighlighter()
{
    _connCursor.disconnect();
    _connSpell.disconnect();
}

void CtSpellHighlighter::_cursor_moved()
{
    if (_writingAt < 0) return;
    const int before = _writingAt;
    if (_pBuffer->cursor().position() == before) return;
    _writingAt = -1;
    rehighlightBlock(document()->findBlock(std::min(before, document()->characterCount() - 1)));
}

std::vector<std::pair<int, int>> CtSpellHighlighter::misspelled_in(const QTextBlock& block) const
{
    std::vector<std::pair<int, int>> found;
    const CtSpell& spell = CtSpell::get();
    if (not spell.is_on()) return found;
    const QString text = block.text();
    // What is not checked: links, monospace, and addresses that are not links yet
    std::vector<std::pair<int, int>> skipped;
    for (auto it = block.begin(); not it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const auto& attributes = _pBuffer->attributes_of(fragment.charFormat());
        if (attributes.count(CtConst::TAG_LINK) or attributes.count(CtConst::TAG_FAMILY)) {
            const int start = fragment.position() - block.position();
            skipped.emplace_back(start, start + fragment.length());
        }
    }
    for (int start = 0; start < text.size();) {
        if (text.at(start).isSpace()) { ++start; continue; }
        int end = start;
        while (end < text.size() and not text.at(end).isSpace()) ++end;
        const QStringView part = QStringView{text}.mid(start, end - start);
        if (part.contains(QLatin1String{"://"}) or part.contains(QLatin1Char{'@'}) or part.startsWith(QLatin1String{"www."})) skipped.emplace_back(start, end);
        start = end;
    }
    QTextBoundaryFinder finder{QTextBoundaryFinder::Word, text};
    int start{0};
    for (int end = static_cast<int>(finder.toNextBoundary()); end >= 0; start = end, end = static_cast<int>(finder.toNextBoundary())) {
        const QStringView word = QStringView{text}.mid(start, end - start);
        if (word.isEmpty() or not word.front().isLetter()) continue;
        if (std::any_of(word.begin(), word.end(), [](const QChar c) { return c.isDigit() or '_' == c; })) continue;
        if (std::any_of(skipped.begin(), skipped.end(), [&](const auto& range) { return start < range.second and end > range.first; })) continue;
        if (not spell.is_correct(word.toString())) found.emplace_back(start, end);
    }
    return found;
}

void CtSpellHighlighter::highlightBlock(const QString& /*text*/)
{
    const QTextBlock block = currentBlock();
    const QTextCursor& cursor = _pBuffer->cursor();
    static const QTextCharFormat wavy = []() {
        QTextCharFormat format;
        format.setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
        format.setUnderlineColor(Qt::red);
        return format;
    }();
    for (const auto& [start, end] : misspelled_in(block)) {
        // The word that the user is writing
        if (not cursor.hasSelection() and cursor.position() == block.position() + end and _pBuffer->get_modified()) {
            _writingAt = cursor.position();
            continue;
        }
        setFormat(start, end - start, wavy);
    }
}

std::optional<std::pair<int, int>> CtSpellHighlighter::misspelled_at(const int position) const
{
    const QTextBlock block = document()->findBlock(position);
    for (const auto& [start, end] : misspelled_in(block)) {
        if (position >= block.position() + start and position <= block.position() + end) return std::make_pair(block.position() + start, block.position() + end);
    }
    return std::nullopt;
}
