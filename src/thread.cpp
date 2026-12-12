/***************************************************************************
 *            thread.cpp
 *
 *  Copyright  2022  Luca Geretti
 *
 ****************************************************************************/

/*
 *  This file is part of Ariadne Threading.
 *
 *  Ariadne Threading is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  Ariadne Threading is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with Ariadne Threading. If not, see <https://www.gnu.org/licenses/>.
 */

#include "threading/thread.hpp"

#include "logging/logging.hpp"

namespace Ariadne {

using Ariadne::Logger;
using Ariadne::to_string;

Thread::Thread(VoidFunction task, String name, bool active)
    : _name(std::move(name)), _active(active), _exception(nullptr) {
    _thread = std::thread([this, task = std::move(task)]() {
        {
            std::unique_lock<std::mutex> lock(_startup_mutex);
            _startup_changed.wait(lock, [this] { return _ready_for_task; });
        }
        if (_active) {
            try {
                task();
            } catch (...) {
                std::lock_guard<std::mutex> lock(_exception_mutex);
                _exception = std::current_exception();
            }
        }
    });
    // std::thread already publishes its id to the creating thread.
    // No worker-owned id or future shared-state handshake is necessary.
    _id = _thread.get_id();
    try {
        if (_name.empty())
            _name = to_string(_id);
        if (active) {
            Logger::instance().register_thread(_id, _name);
            this->_release_task();
        }
    } catch (...) {
        // A failed constructor must not leave a joinable or blocked worker.
        _active.store(false);
        this->_release_task();
        _thread.join();
        throw;
    }
}

void Thread::_release_task() {
    {
        std::lock_guard<std::mutex> lock(_startup_mutex);
        _ready_for_task = true;
    }
    _startup_changed.notify_one();
}

Thread::Thread(VoidFunction task, String name) : Thread(task, name, true) {}

thread::id Thread::id() const {
    return _id;
}

String Thread::name() const {
    return _name;
}

void Thread::activate() {
    bool expected = false;
    if (_active.compare_exchange_strong(expected, true)) {
        Logger::instance().register_thread(_id, _name);
        this->_release_task();
    }
}

exception_ptr Thread::exception() const {
    std::lock_guard<std::mutex> lock(_exception_mutex);
    return _exception;
}

Thread::~Thread() {
    auto active = _active.load();
    if (not active)
        this->_release_task();
    _thread.join();
    if (active)
        Logger::instance().unregister_thread(_id);
}

} // namespace Ariadne
