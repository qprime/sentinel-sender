"""Reconcile reviewed CTest selections, built executables and individual results."""

import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

MANIFEST = Path(__file__).with_name("cases.json")
CONFIGURATIONS = {
    "dev": "Debug OFF",
    "sanitize": "Debug ON",
    "tooling-performance": "RelWithDebInfo OFF",
}
CLI = {"cli_help": "--help", "cli_version": "--version"}


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def check_binary(program, revision, config):
    value = digest(program)
    if f"{value} {revision} {config}" != Path(f"{program}.sha256").read_text().strip():
        raise ValueError(f"Stale executable {program}. Rebuild from a clean directory.")
    return value


def check_results(expected, discovered, report):
    remaining = {name: target for target, names in expected.items() for name in names}
    if not remaining or len(remaining) != sum(map(len, expected.values())):
        raise ValueError("Empty or ambiguous reviewed selection")
    for test in discovered:
        name = test["name"]
        command = test.get("command", [])
        if not command or remaining.pop(name, None) != command[0]:
            raise ValueError(f"Unknown, duplicate or misdirected test {name}")
        args = [CLI[name]] if name in CLI else [name.replace(",", r"\,"), "--order decl"]
        if command[1:] != args:
            raise ValueError(f"Wrong command for {name}")
    if remaining:
        raise ValueError(f"Missing registrations {sorted(remaining)}")
    pending = {test["name"] for test in discovered}
    suite = report.getroot()
    if suite.tag != "testsuite" or suite.get("tests") != str(len(pending)):
        raise ValueError("Unexpected JUnit suite or test count")
    for attr in ("failures", "disabled", "skipped", "errors"):
        if suite.get(attr, "0" if attr == "errors" else None) != "0":
            raise ValueError(f"Unexpected suite count for {attr}")
    assertions = {}
    for case in report.findall(".//testcase"):
        name = case.get("name")
        if name not in pending or case.get("status") != "run":
            raise ValueError(f"Unexpected, repeated or inactive case {name}")
        pending.remove(name)
        if any(case.find(tag) is not None for tag in ("skipped", "failure", "error")):
            raise ValueError(f"Non-passing test {name}")
        if name not in CLI:
            output = case.findtext("system-out") or ""
            filters = re.findall(r'^Filters: "(.*)"$', output, re.MULTILINE)
            if filters != [name.replace(",", r"\,")]:
                raise ValueError(f"Catch2 did not run the expected filter for {name}")
            summary = re.findall(
                r"^All tests passed \(([1-9]\d*) assertions? in 1 test case\)$",
                output,
                re.MULTILINE,
            )
            if len(summary) != 1:
                raise ValueError(f"No single passing Catch2 case with assertions for {name}")
            assertions[name] = int(summary[0])
    if pending:
        raise ValueError(f"Missing results {sorted(pending)}")
    return assertions


def audit(build, report):
    build = build.resolve()
    inventory = json.loads(MANIFEST.read_text())
    expected = {str(build / target): cases for target, cases in inventory.items()}
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    config = CONFIGURATIONS[build.name]
    binaries = {
        name: check_binary(build / name, revision, config)
        for name in [*inventory, "service/sentinel-service"]
    }
    if any((build / name).stat().st_mtime_ns > report.stat().st_mtime_ns for name in binaries):
        raise ValueError("A tested executable changed after the results were written")
    listing = subprocess.check_output(
        ["ctest", "--test-dir", build, "--show-only=json-v1"], text=True
    )
    discovered = json.loads(listing)["tests"]
    assertions = check_results(expected, discovered, ET.parse(report))
    return dict(
        revision=revision,
        configuration=config,
        binaries=binaries,
        selection=digest(MANIFEST),
        junit=digest(report),
        count=len(discovered),
        assertions=assertions,
    )


if __name__ == "__main__":
    print(json.dumps(audit(Path(sys.argv[1]), Path(sys.argv[2])), indent=2))
