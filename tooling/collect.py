"""Offline Sender checks on the native host or an isolated Pi checkout."""

import json
import os
import platform
import shutil
import subprocess
import sys
from datetime import UTC, datetime
from pathlib import Path

tree = Path(os.environ["TOOLING_PROFILES"])
profile = tree / "profiles/build/cpp-cmake"
example = tree / "examples/sentinel-sender"
sys.path.insert(0, str(example))
from run import PERFORMANCE, Review, configure, performance

target = os.environ["TARGET"]
runtime = json.loads(Path(f"tooling/{target}.json").read_text())["runtime"]
pi = target == "pi"
run = Path(os.environ["RUN"])
tools = Path("build/tools").resolve()
arch = platform.machine()
if (arch, target) not in {("aarch64", "pi"), ("x86_64", "default")}:
    sys.exit("Wrong environment for Sender plan")
os.environ["PATH"] = (
    f"{tools}/perf-local/root/usr/bin:{tools}/ht/usr/bin:{tools}/fg:"
    + os.environ["PATH"]
)
os.environ["LD_LIBRARY_PATH"] = ":".join(
    str(tools / p / f"usr/lib/{arch}-linux-gnu") for p in ("perf-local/root", "ht")
)


def idle():
    if pi:
        state = json.loads(
            subprocess.check_output(
                ["/usr/local/bin/sentinel-sender", "--json", "status"]
            )
        )["state"]
        if state["controller"]["state"] != "Idle" or state["job"] is not None:
            sys.exit("Pi is busy. Defer verification.")


def view(folder, operation, scenario, **options):
    (folder / "views.json").write_text(
        json.dumps(
            {"report.json": dict(operation=operation, scenario=scenario, **options)}
        )
    )


def target_review():
    os.environ["TOOLING_GNU_TIME"] = str(tools / "time-local/root/usr/bin/time")
    r = Review("Sentinel Sender", ".", run / "pi", runtime)
    for tool in ["cmake", "c++", "ctest"]:
        r.version(tool)
    r.check(
        "tests",
        "Sender tests",
        [
            [*configure(Path.cwd(), PERFORMANCE), "-DCMAKE_BUILD_TYPE=RelWithDebInfo"],
            ["cmake", "--build", PERFORMANCE, "--parallel", "2"],
            [
                "ctest",
                "--test-dir",
                PERFORMANCE,
                "--output-on-failure",
                "--no-tests=error",
                "--output-junit",
                r.raw / "tests.xml",
            ],
        ],
        "Offline CTest on the Pi.",
        "Inspect the build and test log.",
        junit=True,
    )
    idle()
    performance(r)
    value = subprocess.check_output(["vcgencmd", "get_throttled"], text=True).strip()
    flags = int(value.split("=")[1], 16)
    detail = f"{datetime.now(UTC).isoformat()} · {value}. "
    detail += "Current flags set." if flags & 0xFFFF else "No current flags."
    if flags >> 16:
        detail += " Historical flags since boot do not date the event."
    r.record(
        "Power history",
        "Review" if flags else "Pass",
        detail,
        "Compare current flags during a repeat run." if flags else "",
    )
    view(r.output, "Pi workloads", "Normal operation")
    r.finish()


def check_selections():
    review = Review("Sentinel Sender", ".", run / "selection", runtime)
    jobs = (
        {"tooling-performance": run / "pi/evidence/tests.xml"}
        if pi
        else {p: run / f"host/evidence/{p}.xml" for p in ("dev", "sanitize")}
    )
    for preset, report in jobs.items():
        review.check(
            preset,
            f"Reviewed cases ({preset})",
            [[sys.executable, "-B", "tooling/check_cases.py", Path("build") / preset, report]],
            "Registered commands, binary digests and executed cases agree.",
            "Review the current build, case differences and assertion output.",
        )
    review.finish()


def traces():
    r = Review("Sentinel Sender", ".", run / "parser", runtime)
    for tool in ["perf", "heaptrack"]:
        r.version(tool)
    attached = False
    for job in ["dense", "sparse"]:
        for mode in ["cpu", "heap"]:
            idle()
            key = f"{job}-{mode}"
            destination = run / key
            command = ["bash", profile / "diagnose.sh", mode, destination]
            if mode == "cpu":
                command.append("10")
            command.extend([PERFORMANCE / "parser", job])
            if r.check(
                key,
                f"{job} {mode}",
                [command],
                "Parser trace collected.",
                "Inspect diagnostic dependencies and log.",
            ):
                name = "cpu.folded" if mode == "cpu" else "peak.folded"
                path = r.raw / f"{job}-{name}"
                shutil.copyfile(destination / name, path)
                r.data["checks"][-1]["evidence"].append("evidence/" + path.name)
                attached = True
    view(
        r.output,
        "Parser diagnostics",
        "Normal operation",
        graphs=attached,
        scope="CPU samples and live heap at peak for dense commands and comment-heavy lines. Separate instrumented runs.",
    )
    r.finish()


idle()
if pi:
    target_review()
else:
    subprocess.run(
        [sys.executable, example / "run.py", ".", "--output", run / "host"], check=False
    )
    if (run / "host/report.json").exists():
        view(run / "host", "Host checks and workloads", "Normal operation")
check_selections()
idle()
subprocess.run(
    [
        sys.executable,
        example / "service_probe.py",
        "--build",
        PERFORMANCE if pi else "build/dev",
        "--output",
        run / "service",
        "--revision",
        os.environ["REVISION"],
        "--runtime",
        runtime,
    ],
    check=False,
)
report = run / target / "report.json" if pi else run / "host/report.json"
if report.exists() and any(
    row["area"] == "Performance build" and row["status"] == "Pass"
    for row in json.loads(report.read_text())["checks"]
):
    traces()
