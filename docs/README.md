# Operation and verification

This document describes how to build and run every deliverable of the AIM 2627
C++ OOP Coursework 02 warehouse dispatch system, and records the exact output
each command produced on a verification machine. It covers the Q1 core library,
the Q4 debugging task and the Q2 ROS 2 demo.

The C++ core (Q1, Q3, Q4) is portable and was verified on macOS with Apple
clang 21.0.0 and CMake 4.4.5. The ROS 2 demo (Q2) requires Ubuntu 24.04 with
ROS 2 Jazzy; the exact commands are given in the section below.

## 1. Build and test the C++ core

All commands run from the repository root.

### 1.1 One-shot check script

```bash
tools/check.sh
```

The script configures, builds and runs `ctest`. It is the primary checkpoint
and must pass before running anything else. Observed output:

```text
1/2 Test #1: public_tests .....................   Passed
2/2 Test #2: debug_task .......................   Passed

100% tests passed, 0 tests failed out of 2
```

### 1.2 Manual CMake build

```bash
cmake -S . -B build
cmake --build build --parallel 4
```

The build produces four executables. It must complete with no errors and no
warnings; the core library is compiled with `-Wall -Wextra -Wpedantic`.

### 1.3 Public tests

```bash
./build/public_tests
```

Expected output `PUBLIC 2/2`. A failure prints `FAIL: <message>` on stderr and
exits with a non-zero code.

### 1.4 Core demonstration

```bash
./build/core_demo
```

Expected output `AIM OOP CW2 1.0`. This is the Q1 demonstration program: it
builds an inventory, a trace and a scheduler over the real core library.

### 1.5 Structure validation

```bash
python3 tools/validate_structure.py
```

Expected output `Structure OK`. The check verifies the required file layout,
the include guards, the absence of `using namespace` in headers, that
`warehouse/domain.hpp` has no dependency on `dispatch/` or ROS, and that the
ROS 2 package compiles the shared core sources.

## 2. Debugging task output (Q4)

```bash
./build/debug_task
```

The task requires the program to move from the faulty baseline output to the
target output below.

| Build state | Output |
| --- | --- |
| Baseline at commit `b375398` | `S1 no -1 yes 0` |
| Current `main` | `S1 no 5 yes 0` |

The target output is `S1 no 5 yes 0`, which the current build produces. The
single field that differs in the baseline is the third one: the rejected
`O2` order left station `S2` at `-1` instead of the untouched `5`. The cause
and the fix are documented in `docs/DESIGN.md`.

Reproduce the baseline for comparison:

```bash
git show b375398:src/debug/main.cpp > /tmp/baseline_debug.cpp
c++ -std=c++17 /tmp/baseline_debug.cpp -o /tmp/baseline_debug
/tmp/baseline_debug    # prints S1 no -1 yes 0
```

## 3. ROS 2 demo (Q2)

The ROS 2 package lives in `ros2_ws/` and reuses `include/` and `src/` directly
through the `warehouse_core` library, so the dispatch behaviour is identical to
the Q1 core. The demo is software only and needs no hardware.

Prerequisites: Ubuntu 24.04 with ROS 2 Jazzy installed.

### 3.1 Build the workspace

```bash
source /opt/ros/jazzy/setup.bash
cd ros2_ws
colcon build --symlink-install
source install/setup.bash
```

`colcon build --symlink-install` must succeed from a clean checkout.

### 3.2 Run the launch file

```bash
ros2 launch warehouse_dispatch warehouse_demo.launch.py
```

The launch file starts both nodes:

- `warehouse_simulator` publishes one event to `/warehouse_events` every
  300 ms, drawn from a fixed six-event script.
- `warehouse_dispatcher` holds the initial state `S1=3`, `S2=2`, both idle,
  and uses the `priority` policy. It consumes `/warehouse_events` and
  publishes to `/dispatch_results`.

Both topics use `std_msgs/String`.

### 3.3 Expected output

The node log must contain these six lines, in order:

```text
ACCEPT O1 S1
ACCEPT O2 S2
REJECT O3
COMPLETE O1
REJECT O4
WAITED 1
```

The demo terminates itself after `WAITED 1`.

### 3.4 Verification status

The dispatcher event handling, the six-event sequence and the expected
transcript were verified without a ROS installation by compiling the same
`handle_event` logic against the real `aim_oop_core` library; the generated
transcript matched the expected six lines exactly. The `colcon build` and
`ros2 launch` steps above require an Ubuntu 24.04 host and have not been
executed on the macOS development machine, which cannot run ROS 2 Jazzy
natively. Run commands 3.1 and 3.2 on such a host to complete the runtime
verification.

## 4. Failure notes

Symptoms and causes encountered while bringing the project up.

**`ERROR: TODO: implement ...` from `public_tests`.** An unimplemented stub
was reached at runtime. The message names the missing function. Search for
`TODO: implement` under `src/` and `include/`.

**`terminating due to uncaught exception of type std::runtime_error`.** The
same cause as above: a stub throws instead of returning. A binary built from
older sources can also show this after the sources were fixed; rebuild before
running.

**`error: use of undeclared identifier 'app'`.** A source file called into the
`app` namespace without including `app/cli.hpp`, or used a symbol from another
layer without its header.

**`error: use of undeclared identifier 'valid_text'` / stray closing brace.**
A helper was used without being defined, or a brace closed a namespace early,
which makes every following definition land outside its namespace and produces
a cascade of `unknown type name` errors. Check brace balance and confirm every
called helper exists in an anonymous namespace in the same translation unit.

**`debug_task` prints a negative stock value.** The transaction order is wrong:
inventory was mutated before the stock check. Validate first, then mutate once.
See `docs/DESIGN.md` for the full analysis.

**`ctest` reports `No tests were found`.** The build directory is stale or
`enable_testing()` did not run. Delete `build/` and re-run `tools/check.sh`.

**ROS 2: `Package 'warehouse_dispatch' not found`.** `source install/setup.bash`
was not run after `colcon build`, or `colcon build` was run from the repository
root instead of `ros2_ws/`.

**ROS 2: no messages from `/warehouse_events`.** `source /opt/ros/jazzy/setup.bash`
was skipped in the current shell, so the ROS 2 runtime is not on the path.

**ROS 2: the dispatcher exits immediately.** The `WAIT` event ends the demo by
design; see `warehouse_dispatcher`'s handling of `WAITED 1`.
