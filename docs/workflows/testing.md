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
