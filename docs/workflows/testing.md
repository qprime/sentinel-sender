# Reviewing a Sender test change

Use the [architecture](../contracts/architecture.md), [invariants](../invariants/README.md),
contracts and decisions before reading the current assertions. Review the affected
functions, including overloaded handlers, templates and headers in each build.
Give each required observation a stable name. Record its condition, reason,
independent expected result, assertion and run. A caller can prove a helper's
behavior when a wrong result is visible at that boundary. Record unresolved
decisions and gaps. Each exclusion needs an owner, reason and review trigger.

| Review | Evidence |
| --- | --- |
| Domain | Derive safety properties, units and reference frames independently. |
| Interfaces | Cover omission, invalid and valid partitions, neighbors of limits, side effects and error values. |
| Control flow | Check guards, exceptions, zero, one and many iterations, legal transitions, interruptions and recovery. |
| Data flow | Trace values and identities through the actual receiver. Use distinct axes, epochs, request IDs, source lines and send indices. |
| System | Exercise a simulated service and compare wire order, observer output and durable state. Check forbidden actions through a known end of observation. |

## Reconcile and verify

1. Compare planned observations with existing assertions. Name removed, moved,
   split and merged cases and their replacements in the issue. Keep cases that
   uniquely exercise process timing or persistence. Remove duplicates, unused
   helpers and discovery paths with their replacements. The
   [recovery tag](https://github.com/qprime/sentinel-sender/tree/pre-test-migration-da556838)
   retains the previous suite.
2. Follow the [Catch2 layout](../cpp-build.md#test-layout). Use the smallest boundary
   exposing the result. Demonstrate a plausible wrong result fails for the
   intended reason in a disposable copy. Record that observation separately
   from any product defect or harness error.
3. Compare `ctest --preset dev --show-only=json-v1` with the previous selection.
   Review new names, removed names, filters and owning binaries before editing
   [cases.json](../../tooling/cases.json). A count alone hides substitutions.
   Keep the CLI smoke checks. Review the parser for Catch2 summaries on upgrades.
4. Run [the full verification](../../tooling/README.md) on the current clean
   revision. Recheck all supported configurations, including [hosted checks](../../.github/workflows/build.yml).
   Review the selection reports, skipped cases, errors and diagnostics. Compare
   coverage only across equivalent builds. Report unavailable target evidence
   separately. Follow the [review and closeout rules](review.md).

## Observation owners

Use the invariant IDs in the [index](../invariants/README.md) for the
guarantee and the exact names in [cases.json](../../tooling/cases.json)
for execution. The phrases below locate the checks. A registration is a
Catch2 case including its sections. The two CLI smoke checks use process
exit status. A line hit identifies a possible caller. Inspect the assertion
before accepting that caller as proof.

| Behavior | Implementation and independently expected observation | Maintenance point |
| --- | --- | --- |
| Request identity | `core/commands.cpp` and `service/command_protocol.cpp` preserve command, both IDs and typed payload. Test missing, renamed and extra fields separately. Check the diagnostic category for invalid arguments, version, command or identity. | [Receiver examples](../../service/command_protocol_test.cpp). Update for every catalog change. |
| CO-1 through CO-6 | `io/job_config.cpp` separates reference bounds from enabled travel. `core/program.cpp` subtracts the signed offset. `core/preflight.cpp` checks intermediate extrema and rounding as well as endpoints. | [Frames](../../core/program_test.cpp), [sweeps](../../core/preflight_test.cpp) and the profile and source checks in [journal integration](../../tests/job_journal_test.cpp). |
| SE-1 through SE-7 | Protocol and command codecs preserve fragments and axes. The session charges the terminator once, charges no realtime bytes, pairs replies in order and drops obsolete callbacks. | [Session](../../machine/controller_session_test.cpp), adjacent codec cases and [recorded replies](../../tests/fixtures/controller/). Keep the delayed arc regression. |
| DI-1 through DI-7 | Unix framing uses the delimiter in both limits. Service dispatch deduplicates by identity. CLI progress is passive and cannot imply completion. | [Transport](../../tests/local_ipc_test.cpp), [CLI](../../cli/cli_test.cpp) and the two-client [process test](../../tests/service_process_test.cpp). |
| JN-1 through JN-8 | Journal I/O, worker and reader preserve the last complete boundary. Compare the independently calculated hash, source bytes, metadata and reopened records after a write failure. | [Journal integration](../../tests/job_journal_test.cpp). Linux wraps fsync in the integration executable only. The failed rename check is portable. A visible file after a failed directory sync has unknown crash durability. |
| SM-1 through SM-6 | `machine/job.cpp` and service job dispatch separate line offers, transmission, acknowledgment, correlated Idle and publication. M2 and M30 need a preceding drain and a new final observation. | [Controller integration](../../tests/job_controller_test.cpp), [journal integration](../../tests/job_journal_test.cpp) and [service](../../service/machine_service_test.cpp). Revisit the drain regression from 18e909c when changing polling. |
| CO-7, CO-9 and SE-8 | Manual commands, probing, work XY and settings use current readback. Distinguish an observer leaving from the jog issuer leaving. Compare all reported settings, changed values and the exact query trace. | [Process](../../tests/service_process_test.cpp). Preserve fresh retrieval from 6597826 separately from write reconciliation in 5ab2574. |
| CO-8 | `service/managed_run.cpp` confirms generated positions independently of file progress. Interrupt the initial raise, source stream and final retract separately. | Managed process cases compare the exact trace and on-disk outcome. Revisit changed marking or datum semantics before extending c38bf68. |
| PW-1 through PW-4 | NUT parsing, monitor, power policy and job interruption separate historical supply, controller Idle and available drive power. A late reply cannot create a checkpoint. | [Power](../../tests/power_test.cpp), job and process cases. Use simulated input and a deliberately stalled monitor. |
| Recovery | Journal assessment, recovery workflow, approvals and replay keep the saved frame, sequence, next physical line, spindle approval and feed. Challenge a superseded plan just before each legal approval. | [Workflow](../../service/recovery_workflow_test.cpp), [replay](../../core/recovery_test.cpp) and process tests. Check the reduced and restored feed and the absence of early motion. |

Keep build definitions, dependency pins, CI, test helpers, fixtures and the
verification scripts with the behavior they exercise. The build maintainer
checks generated policy against its inputs on every change. Include the
headers and real entry points in compilation and caller review. Review the
optimized parser and staged-job workload selectors on test renames. Keep
separate evidence for development, sanitizer, optimized and target builds.

The installation owner checks deployment files, machine-specific settings,
the physical probe and lab records at commissioning or a hardware change.
These stay outside simulated execution. A pseudo-terminal exercises serial
software only. The documentation owner checks examples and links when
interfaces change. License text and repository metadata have no runtime
path. Revisit the inventory on a layout, platform or dependency change.

## Two examples

**Add a boundary.** In `Program limits apply to sendable bytes after stripping
comments`, an empty input and a comment-only input have no sendable line.
The third physical line can be exactly four bytes (`G1X1`) after stripping.
An extra digit crosses the limit. Check the original line number on failure.
Run `ctest --preset dev -R 'Program limits' --output-on-failure`, inspect
the registered command, add the new name to its executable in the inventory
and run the full plans. A filtered pass alone cannot establish acceptance.

**Replace an assertion.** The former settings check counted 39 keys and
sampled ten values. In `CLI and socket settings read the full controller
report each time`, exact object equality now detects a missing key, a
substitute key or a changed value anywhere in the report. Remove the count
and sample loop. Keep the second changed read, controller identity, epoch
and the two-query trace. Keep the case ID. A count cannot catch an incorrect
value for setting 24. Change that value only in the simulator to challenge
the replacement, then restore it and confirm the clean run.

Use the same procedure for a move, split or merge. Record both sides of
the mapping and any remaining unsupported obligations on the ticket.
For an unchanged case retain its existing ID. For the old oversized block
assertion in the preparation test, the replacement is the adjacent four-
and five-byte pair above. Historical tests belong in the recovery tag.
