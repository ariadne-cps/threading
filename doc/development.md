# Ariadne Threading development guide

This guide records the repository-specific development checks. Configure
from the repository root; CMake initializes the pinned dependencies needed
by the selected targets.

## C++ tests

```bash
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug -DWARNINGS_AS_ERRORS=ON
cmake --build build-debug --parallel --target tests
ctest --test-dir build-debug --output-on-failure
```

The test suite includes pool scheduling, work-stealing policy, structured
task groups, task graphs, parallel algorithms, cancellation, channels,
concurrency budgets and workload observation.

## Sanitizers

The Sanitizers workflow runs the repository's AddressSanitizer,
UndefinedBehaviorSanitizer and ThreadSanitizer checks in its configured
platform matrix. See the GitHub Actions workflow for the exact compiler
and platform combinations.

## Coverage

Configure a separate Debug build with coverage enabled:

```bash
cmake -S . -B build-coverage -DCMAKE_BUILD_TYPE=Debug -DCOVERAGE=ON
cmake --build build-coverage --parallel --target coverage
```

On Ubuntu, coverage is generated with GCC and lcov. On macOS, it is generated
with AppleClang and LLVM coverage tools.

## API documentation

Generate hierarchical HTML and XML documentation, including the module
bibliography, with:

```bash
cmake -S . -B build-docs -DDOXYFILE_LATEX=OFF
cmake --build build-docs --target doc-html
```

For examples and design details, see [threading design](threading_design.md).
