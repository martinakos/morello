/*
 * ct_json.h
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

#pragma once

#include "ct_string.h"
#include <cstdint>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// Text that is not JSON, or a value of another type than the one asked for
class CtJsonError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// A JSON value. QJsonDocument reads and writes it; this class builds and changes it in place,
// as {{"id", 1}, {"tags", {"a", "b"}}}: a list of pairs that start with a text is an object
class CtJson
{
public:
    using Array = std::vector<CtJson>;
    using Object = std::map<std::string, CtJson>;

    CtJson() = default;
    CtJson(std::nullptr_t) {}
    CtJson(const bool value) : _type{Type::Bool}, _bool{value} {}
    template<typename T, std::enable_if_t<std::is_integral_v<T> and not std::is_same_v<T, bool>, int> = 0>
    CtJson(const T value) : _type{Type::Int}, _int{static_cast<int64_t>(value)} {}
    template<typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
    CtJson(const T value) : _type{Type::Double}, _double{static_cast<double>(value)} {}
    CtJson(const char* value) : _type{Type::String}, _string{value} {}
    CtJson(const std::string& value) : _type{Type::String}, _string{value} {}
    CtJson(const CtString& value) : _type{Type::String}, _string{value.raw()} {}
    CtJson(const std::vector<std::string>& values) : _type{Type::Array}, _array(values.begin(), values.end()) {}
    CtJson(std::initializer_list<CtJson> values);

    static CtJson array(std::initializer_list<CtJson> values = {});
    static CtJson object();

    // Both throw CtJsonError. The text must be an object or an array
    static CtJson parse(const std::string& text);
    std::string dump() const;

    bool is_null() const   { return Type::Null == _type; }
    bool is_boolean() const { return Type::Bool == _type; }
    bool is_number() const { return Type::Int == _type or Type::Double == _type; }
    bool is_string() const { return Type::String == _type; }
    bool is_array() const  { return Type::Array == _type; }
    bool is_object() const { return Type::Object == _type; }

    // Throws CtJsonError when the value has another type
    template<typename T> T get() const
    {
        if constexpr (std::is_same_v<T, CtJson>) return *this;
        else if constexpr (std::is_same_v<T, bool>) { _expect(is_boolean(), "true or false"); return _bool; }
        else if constexpr (std::is_arithmetic_v<T>) { _expect(is_number(), "a number"); return Type::Int == _type ? static_cast<T>(_int) : static_cast<T>(_double); }
        else { _expect(is_string(), "a text"); return T{_string}; }
    }

    // ---- arrays and objects. A null value turns into one when something is put into it
    size_t size() const { return is_array() ? _array.size() : is_object() ? _object.size() : is_null() ? 0u : 1u; }
    bool   empty() const { return 0u == size(); }
    void   push_back(CtJson value);
    const Array&  items() const   { return _array; }   // empty when it is not an array
    const Object& members() const { return _object; }  // empty when it is not an object
    Array::const_iterator begin() const { return _array.begin(); }
    Array::const_iterator end() const { return _array.end(); }
    CtJson&       operator[](size_t index)       { return const_cast<CtJson&>(std::as_const(*this)[index]); }
    const CtJson& operator[](size_t index) const;
    CtJson&       operator[](int index)       { return (*this)[static_cast<size_t>(index)]; }
    const CtJson& operator[](int index) const { return (*this)[static_cast<size_t>(index)]; }
    CtJson&       operator[](const char* key);
    const CtJson& operator[](const char* key) const { return at(key); }
    CtJson&       operator[](const std::string& key) { return (*this)[key.c_str()]; }
    const CtJson& at(const std::string& key) const;     // throws CtJsonError when it is not there
    bool          contains(const std::string& key) const { return 0u != _object.count(key); }
    // The value, or the other one when the key is not there or is null
    template<typename T> T value(const std::string& key, const T& other) const
    {
        const auto it = _object.find(key);
        return it == _object.end() or it->second.is_null() ? other : it->second.get<T>();
    }
    std::string value(const std::string& key, const char* other) const { return value<std::string>(key, other); }

    friend bool operator==(const CtJson& a, const CtJson& b);
    friend bool operator!=(const CtJson& a, const CtJson& b) { return not (a == b); }

private:
    enum class Type { Null, Bool, Int, Double, String, Array, Object };
    void _expect(bool ok, const char* what) const;

    friend struct CtJsonConverter;
    Type        _type{Type::Null};
    bool        _bool{false};
    int64_t     _int{0};
    double      _double{0};
    std::string _string;
    Array       _array;
    Object      _object;
};
