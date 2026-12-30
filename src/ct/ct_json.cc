/*
 * ct_json.cc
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

#include "ct_json.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

struct CtJsonConverter
{
    static CtJson from_qt(const QJsonValue& value)
    {
        switch (value.type()) {
            case QJsonValue::Bool: return value.toBool();
            case QJsonValue::Double: {
                const double number = value.toDouble();
                // 2^63 does not fit
                const bool isInt = std::floor(number) == number and std::abs(number) < 9.2e18;
                // with braces it would be a list
                return isInt ? CtJson(static_cast<int64_t>(value.toInteger())) : CtJson(number);
            }
            case QJsonValue::String: return CtString{value.toString()};
            case QJsonValue::Array: {
                CtJson ret = CtJson::array();
                for (const QJsonValue& item : value.toArray()) ret._array.push_back(from_qt(item));
                return ret;
            }
            case QJsonValue::Object: {
                CtJson ret = CtJson::object();
                const QJsonObject object = value.toObject();
                for (auto it = object.begin(); it != object.end(); ++it) ret._object[it.key().toStdString()] = from_qt(it.value());
                return ret;
            }
            default: return {};
        }
    }
    static QJsonValue to_qt(const CtJson& json)
    {
        switch (json._type) {
            case CtJson::Type::Null: return QJsonValue::Null;
            case CtJson::Type::Bool: return json._bool;
            case CtJson::Type::Int: return static_cast<qint64>(json._int);
            case CtJson::Type::Double: return json._double;
            case CtJson::Type::String: return QString::fromStdString(json._string);
            case CtJson::Type::Array: {
                QJsonArray array;
                for (const CtJson& item : json._array) array.append(to_qt(item));
                return array;
            }
            case CtJson::Type::Object: {
                QJsonObject object;
                for (const auto& [key, value] : json._object) object.insert(QString::fromStdString(key), to_qt(value));
                return object;
            }
        }
        return {};
    }
};

CtJson::CtJson(std::initializer_list<CtJson> values)
 : _type{Type::Array}
 , _array(values)
{
    for (const CtJson& value : _array) {
        if (not value.is_array() or 2u != value._array.size() or not value._array.front().is_string()) return;
    }
    if (_array.empty()) return;
    _type = Type::Object;
    for (CtJson& value : _array) _object[value._array[0]._string] = std::move(value._array[1]);
    _array.clear();
}

/*static*/CtJson CtJson::array(std::initializer_list<CtJson> values)
{
    CtJson ret;
    ret._type = Type::Array;
    ret._array = values;
    return ret;
}

/*static*/CtJson CtJson::object()
{
    CtJson ret;
    ret._type = Type::Object;
    return ret;
}

/*static*/CtJson CtJson::parse(const std::string& text)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray::fromStdString(text), &error);
    if (QJsonParseError::NoError != error.error) throw CtJsonError{error.errorString().toStdString()};
    return CtJsonConverter::from_qt(document.isArray() ? QJsonValue{document.array()} : QJsonValue{document.object()});
}

std::string CtJson::dump() const
{
    // a document is an object or an array: another value goes into an array, which is taken away
    const QJsonValue value = CtJsonConverter::to_qt(*this);
    if (value.isObject()) return QJsonDocument{value.toObject()}.toJson(QJsonDocument::Compact).toStdString();
    if (value.isArray()) return QJsonDocument{value.toArray()}.toJson(QJsonDocument::Compact).toStdString();
    const std::string inArray = QJsonDocument{QJsonArray{value}}.toJson(QJsonDocument::Compact).toStdString();
    return inArray.substr(1, inArray.size() - 2);
}

void CtJson::push_back(CtJson value)
{
    if (is_null()) _type = Type::Array;
    _expect(is_array(), "a list");
    _array.push_back(std::move(value));
}

const CtJson& CtJson::operator[](const size_t index) const
{
    _expect(is_array(), "a list");
    if (index >= _array.size()) throw CtJsonError{"the list has " + std::to_string(_array.size()) + " items"};
    return _array[index];
}

CtJson& CtJson::operator[](const char* key)
{
    if (is_null()) _type = Type::Object;
    _expect(is_object(), "an object");
    return _object[key];
}

const CtJson& CtJson::at(const std::string& key) const
{
    _expect(is_object(), "an object");
    const auto it = _object.find(key);
    if (it == _object.end()) throw CtJsonError{"'" + key + "' is missing"};
    return it->second;
}

void CtJson::_expect(const bool ok, const char* what) const
{
    if (not ok) throw CtJsonError{dump().substr(0, 100) + " is not " + what};
}

bool operator==(const CtJson& a, const CtJson& b)
{
    if (a.is_number() and b.is_number()) {
        return CtJson::Type::Int == a._type and CtJson::Type::Int == b._type ? a._int == b._int : a.get<double>() == b.get<double>();
    }
    if (a._type != b._type) return false;
    return a._bool == b._bool and a._string == b._string and a._array == b._array and a._object == b._object;
}
