/***************************************************************************
 *            thread_manager.hpp
 *
 *  Copyright  2022 Luca Geretti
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

/*! \file thread_manager.hpp
 *  \brief Singleton class for managing tasks across the library
 */

#ifndef THREADING_THREAD_MANAGER_HPP
#define THREADING_THREAD_MANAGER_HPP

#include <algorithm>
#include <atomic>

#include "logging/logging.hpp"
#include "logging/thread_registry_interface.hpp"
#include "threading/templates.hpp"
#include "threading/thread_pool.hpp"

namespace Ariadne {

using Ariadne::Logger;
using Ariadne::ThreadRegistryInterface;

//! \brief Manages threads based on concurrency availability.
class ThreadManager : public ThreadRegistryInterface {
  private:
    ThreadManager();

  public:
    /** @brief Disallow copying the singleton manager. */
    ThreadManager(const ThreadManager &) = delete;
    /** @brief Disallow assignment of the singleton manager. */
    void operator=(const ThreadManager &) = delete;

    /** @brief Destroy the manager with its owned scheduler state. */
    virtual ~ThreadManager() = default;

    //! \brief The singleton instance of this class
    static ThreadManager &instance();

    //! \brief Whether threads have already been registered
    bool has_threads_registered() const override;

    //! \brief Get the maximum concurrency allowed by this machine
    size_t maximum_concurrency() const;
    //! \brief Get the preferred concurrency to be used
    //! \details A concurrency of zero is allowed, meaning that a task
    //! will be run sequentially
    size_t concurrency() const;

    //! \brief Synchronised method for updating the preferred concurrency to be used
    void set_concurrency(size_t value);

    //! \brief Set the concurrency to the maximum allowed by this machine
    void set_maximum_concurrency();

    //! \brief Set the Logger scheduler to the immediate one
    //! \details Fails if the concurrency is not zero
    void set_logging_immediate_scheduler() const;
    //! \brief Set the Logger scheduler to the blocking one
    //! \details Fails if the concurrency is not zero
    void set_logging_blocking_scheduler() const;
    //! \brief Set the Logger scheduler to the nonblocking one
    //! \details Fails if the concurrency is not zero
    void set_logging_nonblocking_scheduler() const;

    //! \brief Execute one pending task from the managed pool on the caller.
    //! \details Supports cooperative waiting for nested fork/join workloads.
    //! This does not alter the configured concurrency.
    bool try_run_one_task();

    //! \brief Queue a tracked fork/join child, returning its pool handle.
    //! \details With concurrency zero it runs synchronously and returns empty.
    ThreadPool::Ticket enqueue_ticket(VoidFunction task);

    //! \brief Execute exactly this pending child if still queued.
    bool try_run_task(const ThreadPool::Ticket &ticket);

    //! \brief Enqueue a task for execution, returning the future handler
    //! \details The is no limits on the number of tasks to enqueue. If concurrency is zero,
    //! then the task is executed sequentially with no threads involved
    template<class F, class... AS>
    auto enqueue(F &&f, AS &&...args) -> future<ResultOf<F(AS...)>>;

  private:
    const size_t _maximum_concurrency;
    std::atomic<size_t> _concurrency;
    std::atomic<bool> _threads_registered;
    mutable mutex _concurrency_change_mutex;

    ThreadPool _pool;
};

template<class F, class... AS>
auto ThreadManager::enqueue(F &&f, AS &&...args) -> future<ResultOf<F(AS...)>> {
    if (_concurrency.load() == 0) {
        using ReturnType = ResultOf<F(AS...)>;
        auto task = packaged_task<ReturnType()>(std::bind(std::forward<F>(f), std::forward<AS>(args)...));
        future<ReturnType> result = task.get_future();
        task();
        return result;
    }
    return _pool.enqueue(std::forward<F>(f), std::forward<AS>(args)...);
}

} // namespace Ariadne

#endif // THREADING_THREAD_MANAGER_HPP
