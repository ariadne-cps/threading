# Ariadne Threading

[![Format](https://github.com/ariadne-cps/threading/actions/workflows/format.yml/badge.svg)](https://github.com/ariadne-cps/threading/actions/workflows/format.yml)
[![macOS Status](https://github.com/ariadne-cps/threading/actions/workflows/macos.yml/badge.svg)](https://github.com/ariadne-cps/threading/actions/workflows/macos.yml)
[![Ubuntu Status](https://github.com/ariadne-cps/threading/actions/workflows/ubuntu.yml/badge.svg)](https://github.com/ariadne-cps/threading/actions/workflows/ubuntu.yml)
[![Windows](https://github.com/ariadne-cps/threading/actions/workflows/win.yml/badge.svg)](https://github.com/ariadne-cps/threading/actions/workflows/win.yml)
[![Sanitizers](https://github.com/ariadne-cps/threading/actions/workflows/sanitizers.yml/badge.svg)](https://github.com/ariadne-cps/threading/actions/workflows/sanitizers.yml)
[![Coverage](https://github.com/ariadne-cps/threading/actions/workflows/coverage.yml/badge.svg)](https://github.com/ariadne-cps/threading/actions/workflows/coverage.yml)
[![codecov](https://codecov.io/gh/ariadne-cps/threading/branch/main/graph/badge.svg)](https://codecov.io/gh/ariadne-cps/threading)

Ariadne Threading provides C++20 thread management, concurrent workloads,
structured task execution and CPU scheduling for Ariadne applications.
Although independently maintained and usable, this repository is also part
of the [Ariadne repository structure](https://github.com/ariadne-cps/ariadne/blob/main/doc/structure.md).

## Features

- Managed threads, buffered workers and synchronous or asynchronous workload processing.
- A work-stealing `ThreadPool` with worker-local queues, a global submission queue and adjustable worker count.
- `ThreadManager` for process-wide concurrency settings and integration with Logging.
- Structured fork/join through `TaskGroup` and `TaskHandle`, including cooperative waiting and exception propagation.
- Cooperative cancellation through `StopTaskGroup` and `std::stop_token`, plus first-result search coordination.
- CPU `parallel_for`, `parallel_reduce` and fixed-block reductions with bounded work partitioning and scoped per-lane rounding modes.
- Dependency-aware CPU task graphs through `TaskGraph`, dispatching nodes as their prerequisites finish.
- Bounded FIFO communication through `BoundedChannel` and shared nonblocking spawning limits through RAII `ConcurrencyBudget` permits.
- Thread-safe workload progress tracking and coherent, read-only workload snapshots.
- Public headers available individually or through `ariadne-threading.hpp`.

BDD, CDCL/SMT and DNN workloads are representative consumer use cases. Threading
provides common execution mechanisms rather than application-specific
symbolic, satisfiability or neural-network algorithms.

## Dependencies

- A C++20 compiler, CMake, Git and platform thread support are required.
- [Ariadne Logging](https://github.com/ariadne-cps/logging) is the direct production dependency and provides Utility transitively.
- [Ariadne Build](https://github.com/ariadne-cps/build) provides the shared CMake infrastructure; CMake initializes required submodules.
- [Ariadne Testing](https://github.com/ariadne-cps/testing) is used only by the standalone test suite.
- [Ariadne Benchmarking](https://github.com/ariadne-cps/benchmarking) is an optional development dependency for benchmark executables; it is not linked into the production Threading library.
- Doxygen is optional for API documentation; Python 3, BibTeX and Perl are required for citations.

## Build

```bash
git clone https://github.com/ariadne-cps/threading.git
cd threading
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --parallel --target ariadne-threading
```

CMake initializes the pinned dependencies; recursive submodule cloning is
unnecessary. A Debug test build, sanitizer and coverage instructions, and
Doxygen generation are described in the
[development guide](doc/development.md). The
[usage guide and architectural choices](doc/threading_design.md) describe
the public abstractions, cancellation and lifetime contracts, scheduler
behavior and benchmark observations.

## Scientific methods and attribution

TaskGraph validates dependency cycles with Kahn's topological sorting
algorithm. ThreadPool uses a project-specific work-stealing policy with
mutex-protected worker-local queues, deterministic victim probing and FIFO
steals. The work-stealing literature is cited as context; its randomized
scheduling algorithm and theoretical bounds are not claimed for this
implementation.

## Contribution guidelines

If you would like to contribute to Ariadne Threading, please contact the developer:

- Luca Geretti <luca.geretti@univr.it>
