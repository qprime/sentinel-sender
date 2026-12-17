# Project verification

The [pin](pin.json) locks the Tooling Profiles revision and contents. The project
owns the [plan](default.json) and local evidence. Run from the project root.
Read the command exit status and `build/tooling/default.latest`, which names the
directory inside `build/tooling/` containing `iteration.json`, `collection.log`,
and each bundle's report and evidence. Exit 1 indicates a failed check, 2 a gap
or invalid run. An interrupted run can leave no pointer. Check the
printed directory and revision. Keep curated runs separately and prune unused
directories. No viewer or network service is needed for local verification.

To restore a missing profile cache, use Python 3.11+ and run
`python3 -B tooling/verify.py --install-from /path/to/Tooling-Profiles`
with [qprime/tooling-profiles](https://github.com/qprime/tooling-profiles)
checked out at the pinned SHA. Verification requires jsonschema 4.

## Sentinel Sender · cpp-cmake

From the clean local commit run `python3 -B tooling/verify.py` on Skytech
(Linux x86-64). Use the existing GCC C++20 dev and sanitize presets, CTest,
Clang 18 formatting and tidy, and build/polc-venv. This covers the host build,
tests, ASan/UBSan, lint, policy, RelWithDebInfo workloads, simulated service
and parser diagnostics. Keep existing [CI checks](../docs/cpp-build.md).

Run the [Pi plan](pi.json) with `python3 -B tooling/verify.py --target pi`
on the same clean commit in the isolated Raspberry Pi 5 Debian 13 ARM64
checkout when the target is available and idle. Its pointer is `pi.latest`.
Use the existing dev dependencies in build/dev/_deps. The Pi runs native GCC
C++20 RelWithDebInfo CTest, workloads, service and parser diagnostics. Host
sanitizers, static analysis and policy stay on Skytech. Check the read-only
service status first. Defer a busy target. Never deploy, restart the service,
open the real controller or run motion or recovery as part of this verification.

The [collector](collect.py) uses strace, GNU Time, perf, heaptrack and
FlameGraph scripts. Use PATH or locally extracted tools in build/tools/fg,
ht/usr and perf-local/root/usr. On the Pi also stage GNU Time under
build/tools/time-local/root/usr. Preserve private traces locally.

## Reviewed test selection

Use [the test review workflow](../docs/workflows/testing.md) before changing
[the active inventory](cases.json). The selection bundle matches each CTest
registration to a command and the individual results in that iteration's JUnit
file. Each Catch2 invocation must report a single passing test with assertions.
The help and version checks use CLI exit status. Each preset configure captures HEAD. A fresh link records the
executable digest, revision, build type and sanitizer setting. Reconfigure
after changing revisions. A report predating a binary is rejected. The audit checks the service, CLI and test executables
against their recorded digests and records the observed hashes. A missing
stamp requires rebuilding the corresponding executable. These checks detect
accidental substitutions and omissions. They assume a trusted build directory.

The verifier clears the target's previous pointer when starting a new
verification. Only read the pointer for the completed invocation and compare
its revision and path with the command output. Inspect the decision even when
a pointer exists. A failure can also have a complete evidence record.
