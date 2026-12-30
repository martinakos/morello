/*
 * ct_signal.h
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

#include <functional>
#include <list>
#include <memory>
#include <type_traits>
#include <utility>

// Handle of a function connected to a CtSignal
class CtConnection
{
public:
    struct Slot {
        bool connected{true};
        int  blocked{0};
        std::function<void()> on_disconnect; // for connections to something else than a CtSignal
    };
    CtConnection() = default;
    explicit CtConnection(std::shared_ptr<Slot> pSlot) : _pSlot{std::move(pSlot)} {}
    void disconnect() {
        if (_pSlot and _pSlot->connected) {
            _pSlot->connected = false;
            if (_pSlot->on_disconnect) _pSlot->on_disconnect();
        }
        _pSlot.reset();
    }
    bool connected() const { return _pSlot and _pSlot->connected; }
    bool empty() const { return not connected(); }
    explicit operator bool() const { return connected(); }
    bool blocked() const { return _pSlot and _pSlot->blocked > 0; }
    void block(const bool should_block = true) { if (_pSlot) _pSlot->blocked = should_block ? 1 : 0; }
    void unblock() { block(false); }
private:
    std::shared_ptr<Slot> _pSlot;
};

template<class SIGNATURE> class CtSignal;

// A list of functions to call. A function may connect and disconnect others, or itself, while
// the signal is being emitted. For a bool result the emission stops at the first true.
template<class R, class ...Args>
class CtSignal<R(Args...)>
{
    struct Entry { std::shared_ptr<CtConnection::Slot> slot; std::function<R(Args...)> func; };
public:
    CtSignal() = default;
    CtSignal(const CtSignal&) = delete;
    CtSignal& operator=(const CtSignal&) = delete;

    CtConnection connect(std::function<R(Args...)> func, const bool after = true) {
        auto pEntry = std::make_shared<Entry>(Entry{std::make_shared<CtConnection::Slot>(), std::move(func)});
        if (after) _entries->push_back(pEntry); else _entries->push_front(pEntry);
        return CtConnection{pEntry->slot};
    }
    R emit(Args... args) const {
        const auto pEntries = _entries;   // the signal may be destroyed by a function it calls
        const std::list<std::shared_ptr<Entry>> now = *pEntries;
        if constexpr (std::is_void_v<R>) {
            for (const auto& e : now) if (e->slot->connected and 0 == e->slot->blocked) e->func(args...);
            pEntries->remove_if([](const std::shared_ptr<Entry>& e) { return not e->slot->connected; });
        }
        else {
            R ret{};
            for (const auto& e : now) {
                if (e->slot->connected and 0 == e->slot->blocked) {
                    ret = e->func(args...);
                    if constexpr (std::is_same_v<R, bool>) if (ret) break;
                }
            }
            pEntries->remove_if([](const std::shared_ptr<Entry>& e) { return not e->slot->connected; });
            return ret;
        }
    }
    R operator()(Args... args) const { return emit(args...); }
    void clear() { for (auto& e : *_entries) e->slot->connected = false; _entries->clear(); }
    bool empty() const { return _entries->empty(); }
private:
    std::shared_ptr<std::list<std::shared_ptr<Entry>>> _entries{std::make_shared<std::list<std::shared_ptr<Entry>>>()};
};

template<class T, class C, class R, class ...Args>
std::function<R(Args...)> ct_mem_fun(T& obj, R (C::*method)(Args...))
{
    return [pObj = &obj, method](Args... args) -> R { return (pObj->*method)(std::forward<Args>(args)...); };
}
template<class T, class C, class R, class ...Args>
std::function<R(Args...)> ct_mem_fun(T* pObj, R (C::*method)(Args...)) { return ct_mem_fun(*pObj, method); }
