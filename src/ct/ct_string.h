/*
 * ct_string.h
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

#include <QString>
#include <QHash>
#include <cstddef>
#include <functional>
#include <iterator>
#include <ostream>
#include <string>
#include <string_view>

// Result of CtString::c_str(): UTF-8 text that lives until the end of the full expression
class CtCStr
{
public:
    explicit CtCStr(std::string s) : _s{std::move(s)} {}
    operator const char*() const { return _s.c_str(); }
private:
    std::string _s;
};

// A QString that converts from and to the UTF-8 std::string used in most of the code, and
// has std::string style methods. Positions and lengths are QString positions: a character
// outside the basic plane (an emoji) counts as two, as in QTextDocument.
class CtString : public QString
{
public:
    static constexpr size_t npos = static_cast<size_t>(-1);
    using size_type = size_t;
    using value_type = char32_t;

    class const_iterator
    {
    public:
        using iterator_category = std::random_access_iterator_tag;
        using value_type = char32_t;
        using difference_type = std::ptrdiff_t;
        using pointer = const char32_t*;
        using reference = char32_t;
        const_iterator() = default;
        explicit const_iterator(const QChar* p) : _p{p} {}
        char32_t operator*() const { return _p->unicode(); }
        char32_t operator[](difference_type n) const { return _p[n].unicode(); }
        const_iterator& operator++() { ++_p; return *this; }
        const_iterator operator++(int) { auto t = *this; ++_p; return t; }
        const_iterator& operator--() { --_p; return *this; }
        const_iterator operator--(int) { auto t = *this; --_p; return t; }
        const_iterator& operator+=(difference_type n) { _p += n; return *this; }
        const_iterator& operator-=(difference_type n) { _p -= n; return *this; }
        friend const_iterator operator+(const_iterator a, difference_type n) { a += n; return a; }
        friend const_iterator operator-(const_iterator a, difference_type n) { a -= n; return a; }
        friend difference_type operator-(const const_iterator& a, const const_iterator& b) { return a._p - b._p; }
        friend bool operator==(const const_iterator& a, const const_iterator& b) { return a._p == b._p; }
        friend bool operator!=(const const_iterator& a, const const_iterator& b) { return a._p != b._p; }
        friend bool operator<(const const_iterator& a, const const_iterator& b) { return a._p < b._p; }
        const QChar* base() const { return _p; }
    private:
        const QChar* _p{nullptr};
    };
    using iterator = const_iterator;

    CtString() = default;
    CtString(const CtString&) = default;
    CtString(CtString&&) noexcept = default;
    CtString(const QString& s) : QString{s} {}
    CtString(QString&& s) noexcept : QString{std::move(s)} {}
    CtString(const char* s) : QString{QString::fromUtf8(s)} {}
    CtString(const std::string& s) : QString{QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()))} {}
    explicit CtString(std::string_view s) : QString{QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()))} {}
    CtString(const size_t n, const char32_t c) { const QString one = QString::fromUcs4(&c, 1); QString::operator=(one.repeated(static_cast<qsizetype>(n))); }
    CtString(const const_iterator& b, const const_iterator& e) : QString{b.base(), static_cast<qsizetype>(e - b)} {}
    CtString& operator=(const CtString&) = default;
    CtString& operator=(CtString&&) noexcept = default;

    operator std::string() const { return raw(); }
    std::string raw() const { const QByteArray u = toUtf8(); return std::string{u.constData(), static_cast<size_t>(u.size())}; }
    CtCStr c_str() const { return CtCStr{raw()}; }
    size_t bytes() const { return static_cast<size_t>(toUtf8().size()); }

    size_t size() const { return static_cast<size_t>(QString::size()); }
    size_t length() const { return static_cast<size_t>(QString::size()); }
    bool empty() const { return isEmpty(); }
    const_iterator begin() const { return const_iterator{constData()}; }
    const_iterator end() const { return const_iterator{constData() + QString::size()}; }

    char32_t operator[](const size_t i) const { return i < size() ? QString::at(static_cast<qsizetype>(i)).unicode() : 0; }
    char32_t at(const size_t i) const { return operator[](i); }
    char32_t front() const { return operator[](0); }
    char32_t back() const { return empty() ? 0 : operator[](size() - 1); }

    CtString substr(const size_t pos, const size_t n = npos) const { return pos >= size() ? CtString{} : CtString{mid(static_cast<qsizetype>(pos), npos == n ? -1 : static_cast<qsizetype>(n))}; }
    size_t find(const CtString& s, const size_t pos = 0) const { return pos > size() ? npos : _res(indexOf(s, static_cast<qsizetype>(pos))); }
    size_t find(const char32_t c, const size_t pos = 0) const { return find(CtString{1u, c}, pos); }
    size_t rfind(const CtString& s, const size_t pos = npos) const { return _res(lastIndexOf(s, npos == pos ? -1 : static_cast<qsizetype>(pos))); }
    size_t rfind(const char32_t c, const size_t pos = npos) const { return rfind(CtString{1u, c}, pos); }
    CtString& replace(const size_t pos, const size_t n, const CtString& s) { QString::replace(static_cast<qsizetype>(pos), static_cast<qsizetype>(std::min(n, size())), s); return *this; }
    CtString& erase(const size_t pos = 0, const size_t n = npos) { if (pos < size()) QString::remove(static_cast<qsizetype>(pos), static_cast<qsizetype>(std::min(n, size() - pos))); return *this; }
    CtString& insert(const size_t pos, const CtString& s) { QString::insert(static_cast<qsizetype>(pos), s); return *this; }
    CtString& append(const CtString& s) { QString::append(s); return *this; }
    void push_back(const char32_t c) { QString::append(CtString{1u, c}); }
    int compare(const CtString& s) const { return QString::compare(s); }

    CtString lowercase() const { return toLower(); }
    CtString uppercase() const { return toUpper(); }
    CtString casefold() const { return toCaseFolded(); }

    CtString& operator+=(const CtString& s) { QString::append(s); return *this; }
    CtString& operator+=(const char* s) { QString::append(QString::fromUtf8(s)); return *this; }
    CtString& operator+=(const std::string& s) { return operator+=(CtString{s}); }
    CtString& operator+=(const char c) { QString::append(QLatin1Char{c}); return *this; }
    CtString& operator+=(const char32_t c) { push_back(c); return *this; }

    friend CtString operator+(const CtString& a, const CtString& b) { CtString r{a}; r += b; return r; }
    friend CtString operator+(const CtString& a, const char* b) { CtString r{a}; r += b; return r; }
    friend CtString operator+(const char* a, const CtString& b) { CtString r{a}; r += b; return r; }
    friend CtString operator+(const CtString& a, const std::string& b) { CtString r{a}; r += b; return r; }
    friend CtString operator+(const std::string& a, const CtString& b) { CtString r{a}; r += b; return r; }
    friend CtString operator+(const CtString& a, const char b) { CtString r{a}; r += b; return r; }
    friend CtString operator+(const CtString& a, const char32_t b) { CtString r{a}; r += b; return r; }
    friend CtString operator+(const char32_t a, const CtString& b) { CtString r{1u, a}; r += b; return r; }

    friend bool operator==(const CtString& a, const CtString& b) { return static_cast<const QString&>(a) == static_cast<const QString&>(b); }
    friend bool operator!=(const CtString& a, const CtString& b) { return not (a == b); }
    friend bool operator<(const CtString& a, const CtString& b) { return static_cast<const QString&>(a) < static_cast<const QString&>(b); }
    friend bool operator>(const CtString& a, const CtString& b) { return b < a; }
    friend bool operator<=(const CtString& a, const CtString& b) { return not (b < a); }
    friend bool operator>=(const CtString& a, const CtString& b) { return not (a < b); }
#define CT_STRING_CMP(T) \
    friend bool operator==(const CtString& a, T b) { return a == CtString{b}; } \
    friend bool operator==(T a, const CtString& b) { return CtString{a} == b; } \
    friend bool operator!=(const CtString& a, T b) { return not (a == CtString{b}); } \
    friend bool operator!=(T a, const CtString& b) { return not (CtString{a} == b); }
    CT_STRING_CMP(const char*)
    CT_STRING_CMP(const std::string&)
    CT_STRING_CMP(const QString&)
#undef CT_STRING_CMP

    friend std::ostream& operator<<(std::ostream& os, const CtString& s) { return os << s.raw(); }
    // how the tests show it
    friend void PrintTo(const CtString& s, std::ostream* pOs) { *pOs << '"' << s.raw() << '"'; }

private:
    static size_t _res(const qsizetype i) { return i < 0 ? npos : static_cast<size_t>(i); }
};

template<> struct std::hash<CtString>
{
    size_t operator()(const CtString& s) const noexcept { return qHash(static_cast<const QString&>(s)); }
};

// A position or a length as it is written in files, where each Unicode character counts as
// one. It does not convert to int by itself, so that a missing conversion does not compile.
struct CtFileOffset
{
    explicit CtFileOffset(const int v) : value{v} {}
    int value;
    friend bool operator==(const CtFileOffset a, const CtFileOffset b) { return a.value == b.value; }
};

// Properties of one character
namespace CtChar {
inline bool is_space(const char32_t c) { return QChar::isSpace(c); }
inline bool is_alnum(const char32_t c) { return QChar::isLetterOrNumber(c); }
inline bool is_alpha(const char32_t c) { return QChar::isLetter(c); }
inline bool is_lower(const char32_t c) { return QChar::isLower(c); }
inline bool is_upper(const char32_t c) { return QChar::isUpper(c); }
inline char32_t to_lower(const char32_t c) { return QChar::toLower(c); }
inline char32_t to_upper(const char32_t c) { return QChar::toUpper(c); }
inline int digit_value(const char32_t c) { return QChar::digitValue(c); }
} // namespace CtChar

namespace CtOffset {

inline bool is_low_surrogate(const char32_t c) { return c >= 0xDC00 and c <= 0xDFFF; }

// Number of Unicode characters in the text, which is the length used in files
inline int num_chars(const QString& text)
{
    int n{0};
    for (const QChar c : text) if (not c.isLowSurrogate()) ++n;
    return n;
}

inline CtFileOffset to_file(const QString& text, const int pos)
{
    return CtFileOffset{num_chars(text.left(pos))};
}

inline int from_file(const QString& text, const CtFileOffset off)
{
    int n{0};
    qsizetype i{0};
    for (; i < text.size() and n < off.value; ++i) {
        if (not text.at(i).isHighSurrogate()) ++n;
        else if (i + 1 < text.size() and text.at(i + 1).isLowSurrogate()) { ++i; ++n; }
        else ++n;
    }
    return static_cast<int>(i) + (off.value - n); // past the end: keep the distance
}

} // namespace CtOffset
