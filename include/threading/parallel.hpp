/***************************************************************************
 *            parallel.hpp
 *
 *  Copyright  2026  Luca Geretti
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
 */

/** @file threading/parallel.hpp
 *  @brief Declarations and utilities for parallel.
 */

#ifndef THREADING_PARALLEL_HPP
#define THREADING_PARALLEL_HPP

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <stdexcept>
#include <stop_token>
#include <utility>
#include <vector>

#include "threading/concurrency_budget.hpp"
#include "threading/floating_point_environment.hpp"
#include "threading/task_group.hpp"
#include "threading/thread_pool.hpp"

namespace Ariadne {

//! \ingroup ThreadingSubModule
//! A stopped parallel operation never returns a partial result as complete.
//! An application callback exception takes precedence over cancellation.
class ParallelOperationCancelled : public std::runtime_error {
  public:
    ParallelOperationCancelled()
        : std::runtime_error("Parallel operation cancelled") {}
};

//! Limits for CPU data parallelism. max_tasks counts the caller as one lane.
//! Zero max_tasks uses at most pool.num_threads()+1 lanes. A lane owns a
//! contiguous partition, keeping task count bounded even for huge ranges.
//! Without spawn_budget, this is a per-call limit, not a reservation
//! against nested submissions. An optional shared spawn_budget provides
//! nonblocking permits for additional queued lanes; the caller never needs
//! a permit and always executes when no permit is available. It does not
//! constrain external threads, physical cores, or other scheduler clients.
//! \ingroup ThreadingSubModule
struct ParallelOptions {
    std::size_t grain_size = 256u;
    std::size_t max_tasks = 0u;
    std::optional<int> rounding_mode = std::nullopt;
    ConcurrencyBudget* spawn_budget = nullptr;
};

namespace parallel_detail {

inline std::size_t lane_count(const ThreadPool& scheduler,
                              std::size_t count, ParallelOptions options) {
    if (options.grain_size == 0u)
        throw std::invalid_argument("parallel grain_size must be positive");
    if (count == 0u)
        return 0u;
    const std::size_t chunks = 1u + (count - 1u) / options.grain_size;
    const std::size_t workers = scheduler.num_threads();
    const std::size_t available = workers + 1u; // caller participates
    const std::size_t requested = options.max_tasks == 0u
                                    ? available
                                    : std::min(options.max_tasks, available);
    return std::min(chunks, requested);
}

//! Keep one permit for every additional lane until its task has joined.
//! No worker waits to acquire a permit: under contention callers reduce
//! the number of lanes, down to fully serial execution if necessary.
//! The optional budget must outlive this operation.
class LaneReservation {
  public:
    LaneReservation(const ThreadPool& scheduler, std::size_t count,
                    const ParallelOptions& options)
        : _lanes(lane_count(scheduler, count, options)) {
        if (options.spawn_budget && _lanes > 1u) {
            _permits.reserve(_lanes - 1u);
            for (std::size_t i = 1u; i < _lanes; ++i) {
                auto permit = options.spawn_budget->try_acquire();
                if (!permit)
                    break;
                _permits.push_back(std::move(*permit));
            }
            _lanes = 1u + _permits.size();
        }
    }

    std::size_t lanes() const noexcept { return _lanes; }

  private:
    std::size_t _lanes;
    std::vector<ConcurrencyBudget::Permit> _permits;
};

inline std::pair<std::size_t, std::size_t>
    lane_interval(std::size_t count, std::size_t lanes, std::size_t lane) {
    const std::size_t base = count / lanes;
    const std::size_t extra = count % lanes;
    const std::size_t begin = lane * base + std::min(lane, extra);
    return {begin, begin + base + (lane < extra ? 1u : 0u)};
}

//! Run the caller lane and join every submitted lane even if either fails.
template<class F>
void execute_lanes(ThreadPool& scheduler, std::size_t lanes, F&& run_lane) {
    if (lanes == 1u) {
        run_lane(0u);
        return;
    }
    TaskGroup group(scheduler);
    for (std::size_t lane = 1u; lane < lanes; ++lane)
        group.fork([&run_lane, lane] { run_lane(lane); });
    std::exception_ptr failure;
    try {
        run_lane(0u);
    } catch (...) {
        failure = std::current_exception();
    }
    try {
        group.join();
    } catch (...) {
        if (!failure)
            failure = std::current_exception();
    }
    if (failure)
        std::rethrow_exception(failure);
}

} // namespace parallel_detail

//! Apply fn(index) to indices in [first,last) until completion or stop.
//! A shared fn instance is invoked concurrently: it must be thread-safe.
//! On a stop request, no partial completion is reported: all active lanes
//! join and ParallelOperationCancelled is thrown. An exception from any
//! callback asks other lanes to stop, then propagates after all join.
//! Callbacks already running cannot be interrupted. Partitions are static.
template<class F>
void parallel_for(ThreadPool& scheduler, std::size_t first,
                  std::size_t last, F&& fn, ParallelOptions options = {},
                  std::stop_token stop = {}) {
    if (first > last)
        throw std::invalid_argument("parallel_for: first exceeds last");
    const auto count = last - first;
    parallel_detail::LaneReservation reservation(scheduler, count, options);
    const auto lanes = reservation.lanes();
    if (lanes == 0u)
        return;
    if (stop.stop_requested())
        throw ParallelOperationCancelled();
    std::atomic<bool> failed{false};
    auto run_lane = [&](std::size_t lane) {
        try {
            ScopedRoundingMode rounding(options.rounding_mode);
            const auto [a, b] = parallel_detail::lane_interval(count, lanes, lane);
            for (std::size_t i = a; i < b; ++i) {
                if (failed.load(std::memory_order_relaxed) ||
                    stop.stop_requested())
                    break;
                std::invoke(fn, first + i);
            }
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            throw;
        }
    };
    parallel_detail::execute_lanes(scheduler, lanes, run_lane);
    if (stop.stop_requested())
        throw ParallelOperationCancelled();
}

//! Transform each index with map(index), then combine partial results.
//! identity must be a two-sided identity for reduce. Each lane reduces a
//! fixed contiguous partition, and lane results combine in index order.
//! The reduction is deterministic for a fixed lane count, subject to the
//! map/reduce functions and their side effects. Floating-point answers may
//! change with lane count because regrouping changes rounding.
//! Optional rounding_mode applies independently to each execution lane and
//! the final combination, restoring each calling thread on scope exit.
//! Strict floating-point compilation is still required for rigor.
//! map and reduce may be used concurrently: both must be thread-safe.
//! On cancellation, all active lanes join and ParallelOperationCancelled
//! is thrown: a partially accumulated value is never returned. Exceptions
//! from map/reduce take precedence over cancellation and stop other lanes.
template<class T, class Map, class Reduce>
T parallel_reduce(ThreadPool& scheduler, std::size_t first,
                  std::size_t last, T identity, Map&& map, Reduce&& reduce,
                  ParallelOptions options = {}, std::stop_token stop = {}) {
    if (first > last)
        throw std::invalid_argument("parallel_reduce: first exceeds last");
    const auto count = last - first;
    parallel_detail::LaneReservation reservation(scheduler, count, options);
    const auto lanes = reservation.lanes();
    if (lanes == 0u)
        return identity;
    if (stop.stop_requested())
        throw ParallelOperationCancelled();
    std::vector<T> partials(lanes, identity);
    std::atomic<bool> failed{false};
    auto run_lane = [&](std::size_t lane) {
        try {
            ScopedRoundingMode rounding(options.rounding_mode);
            const auto [a, b] = parallel_detail::lane_interval(count, lanes, lane);
            T result = identity;
            for (std::size_t i = a; i < b; ++i) {
                if (failed.load(std::memory_order_relaxed) ||
                    stop.stop_requested())
                    break;
                result = std::invoke(reduce, std::move(result),
                                     std::invoke(map, first + i));
            }
            partials[lane] = std::move(result);
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            throw;
        }
    };
    parallel_detail::execute_lanes(scheduler, lanes, run_lane);
    if (stop.stop_requested())
        throw ParallelOperationCancelled();
    ScopedRoundingMode rounding(options.rounding_mode);
    T result = std::move(partials[0u]);
    for (std::size_t lane = 1u; lane < lanes; ++lane) {
        if (stop.stop_requested())
            throw ParallelOperationCancelled();
        result = std::invoke(reduce, std::move(result), std::move(partials[lane]));
    }
    if (stop.stop_requested())
        throw ParallelOperationCancelled();
    return result;
}

//! Reduce in a fixed sequence of blocks, independent of worker count.
//! grain_size specifies the BLOCK size, not merely a scheduling hint.
//! Each block applies map/reduce in increasing index order; block results
//! are combined in increasing block order. The grouping is invariant when
//! max_tasks or the scheduler's worker count changes.
//! This can make floating-point results bitwise repeatable on one platform
//! under strict FP compilation if callbacks are pure and the rounding
//! environment is identical. It does NOT guarantee correctly rounded
//! whole sums, identical results on different architectures, or strict
//! arithmetic for a backend that ignores dynamic rounding.
//! Storage is O(ceil(elements/grain_size)), which can be expensive with
//! very small grains. map/reduce must be safe under concurrent invocation.
//! A stop aborts block processing or final combination without returning
//! a partial answer; already-running callbacks are never interrupted.
template<class T, class Map, class Reduce>
T parallel_reduce_fixed_blocks(ThreadPool& scheduler, std::size_t first,
                               std::size_t last, T identity, Map&& map,
                               Reduce&& reduce, ParallelOptions options = {},
                               std::stop_token stop = {}) {
    if (first > last)
        throw std::invalid_argument("parallel_reduce_fixed_blocks: first exceeds last");
    if (options.grain_size == 0u)
        throw std::invalid_argument("parallel_reduce_fixed_blocks: grain_size must be positive");
    const auto count = last - first;
    if (count == 0u)
        return identity;
    if (stop.stop_requested())
        throw ParallelOperationCancelled();
    const auto blocks = 1u + (count - 1u) / options.grain_size;
    std::vector<T> partials(blocks, identity);
    // Parallelise the blocks, not the individual elements. The assignment
    // of blocks to execution lanes never changes arithmetic grouping.
    auto block_options = ParallelOptions{1u, options.max_tasks, options.rounding_mode,
                                         options.spawn_budget};
    parallel_for(scheduler, 0u, blocks, [&](std::size_t block) {
        const auto offset=block*options.grain_size;
        const auto end=offset+std::min(options.grain_size,count-offset);
        T subtotal=identity;
        for(std::size_t i=offset;i<end;++i) {
            if(stop.stop_requested())throw ParallelOperationCancelled();
            subtotal=std::invoke(reduce,std::move(subtotal),
                                 std::invoke(map,first+i));
        }
        partials[block]=std::move(subtotal); }, block_options, stop);
    ScopedRoundingMode rounding(options.rounding_mode);
    T total = std::move(partials[0u]);
    for (std::size_t block = 1u; block < blocks; ++block) {
        if (stop.stop_requested())
            throw ParallelOperationCancelled();
        total = std::invoke(reduce, std::move(total), std::move(partials[block]));
    }
    if (stop.stop_requested())
        throw ParallelOperationCancelled();
    return total;
}

} // namespace Ariadne

#endif // THREADING_PARALLEL_HPP
