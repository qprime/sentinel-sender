# Sentinel Sender

I developed Sentinel Sender to automate the operations I normally perform in a graphical G-code sender. From a script or another application, I can home the router, set work coordinates, probe the material surface, configure the controller and run a program.

I run Sender as a headless service on a Raspberry Pi connected to a GRBL 1.1 controller over USB. The service keeps track of the machine’s configuration and operating state. It uses that information to decide whether a requested operation can proceed, then checks the result against feedback from GRBL.

I’m using Sender to build a voice interface to my CNC router. In [Sentinel Live](https://github.com/qprime/sentinel-live), I describe the parts I want to cut. I review the drawing and approve the program for a particular machine. Live submits the job to Sender, and a separate application can follow its progress and watch for controller alarms.

[Interactive carving example](https://qprime.github.io/SentinelSender/#automation) · [Engineering decisions and techniques](https://qprime.github.io/SentinelSender/#engineering)

## What you can do

| Operation | Commands | What Sender checks or reports |
| --- | --- | --- |
| [Home and jog the router](docs/contracts/commands.md#command-catalog) | `home`, `jog`, `jog-cancel` | After homing, Sender waits for a fresh machine position. Before a jog, it checks the requested move against the travel limits. |
| [Set work coordinates](docs/contracts/commands.md#work-zero-and-managed-runs) | `zero`, `work-xy`, `probe-z` | Sender reads back work coordinates, verifies a saved fixture origin or sets work Z using a touch plate. |
| [Configure GRBL](docs/contracts/commands.md#controller-settings) | `settings`, `settings-write` | Sender reads the controller settings. On the supported Genmitsu controller, it can also change approved travel and soft limit settings and verify the result. |
| [Run a program](docs/contracts/commands.md#work-zero-and-managed-runs) | `run` | Sender checks the entire toolpath before streaming it. For a managed carving job, it also plans and verifies the moves to the entry point and back above work zero. |
| [Follow a job](docs/contracts/commands.md#events) | `status`, `events`, `operation` | Clients can read the reported position, controller alarms, job progress and the result of a specific request. |
| [Control a job](docs/contracts/commands.md#command-catalog) | `hold`, `resume`, `stop`, `abort` | For a feed hold, Sender waits for GRBL to report `Hold:0` before confirming the hold to the caller. |

## How it works

The `sentinel-sender` command-line client and other applications on the Pi use the same [JSON API](docs/contracts/commands.md#json-and-retry-behavior) over a Unix socket. A client can use `discover` to read the command catalog. I can also run the CLI over SSH. Only the service opens the serial port.

I can start a job from one terminal and check its progress from another. Once Sender accepts the job, closing the first terminal leaves the program running. A jog depends on the client that requested it. If that client disconnects, Sender requests cancellation of the jog.

GRBL can acknowledge a line of G-code while the router is still executing an earlier move. Sender tracks how many lines it has sent, how many GRBL has accepted and how many it can confirm as complete. After an interruption, I can select an [eligible checkpoint](docs/contracts/recovery.md) from the [job journal](docs/contracts/journal.md) and approve a restart.

### Setting work zero with a touch plate

When I use a touch plate to set work Z, the tool can travel a little farther after the probe trips. I need the position at contact to locate the material surface and the position where the axis stopped to set the current work coordinate.

In the [simulated probe test](https://github.com/qprime/sentinel-sender/blob/a3bc69810d2ec3ace6882e6cbd47027eb73095c9/tests/service_process_test.cpp#L1657-L1677), the plate is 1.5 mm thick and the axis travels another 0.1 mm after contact. Sender sets the tool’s current work Z to 1.4 mm and reads the offset back from GRBL. If the reported offset falls outside the allowed tolerance, Sender leaves the work reference unverified.

## Getting started

Build and run the tests on a development machine with Git, a C++20 compiler, CMake 3.28 or newer, and Ninja. The test suite uses simulated controllers and runs without a connected CNC. The first configure downloads the pinned dependencies.

```sh
git clone https://github.com/qprime/sentinel-sender.git
cd sentinel-sender
cmake --preset dev
cmake --build --preset dev --parallel 2
ctest --preset dev
```

See the [build guide](docs/cpp-build.md) for toolchain setup and the sanitizer build. If Apple Clang reports missing standard headers, use the [macOS SDK workaround](docs/cpp-build.md#macos-sdk-headers). The [architecture map](docs/contracts/architecture.md) traces a request through the service and links to the implementation. For hardware, follow the [Pi deployment guide](docs/pi-deployment.md) to configure the serial device, machine profile and service account, then use the [command guide](docs/contracts/commands.md).

## Controllers and machines

I tested homing, jogging, work zero, program execution, feed hold and resume on a Genmitsu 4040-PRO with the spindle off. The [acceptance report](docs/validation/issue-22.md) records the controller responses, operator observations and tested revision.

| Machine | Controller | Support |
|---|---|---|
| Genmitsu 4040-PRO | Stock controller with GRBL 1.1f | USB serial motion and job execution |
| Sienci AltMill 4×4 | SLB-EXT with grblHAL | Capability detection only. Motion and Ethernet transport remain future work. |

The [machine fixtures](fixtures/machines/) record reference connection and travel details. Verify the installed machine's signed travel envelope before running a program or using generated jog or recovery motion.

## Genmitsu lab notes

These observations are from supervised tests on the lab Genmitsu with the spindle removed. Use them as a baseline for the [Pi hardware acceptance tests](https://github.com/qprime/sentinel-sender/issues/22).

- **Connection.** The lab adapter used `/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0` at **115200 baud, 8N1** and enumerated as `/dev/ttyUSB0`. The controller reported `Grbl 1.1f` and build `GD32 V2.1.20220827`. Status reports included four position values (X, Y, Z, A).
- **Axis directions and home.** The operator confirmed **+X right**, **+Y toward the back**, and **−Z down** using 10 mm jogs at 120 mm/min. Home ends left/front/top after 2 mm pull-off; this OEM build reports machine `(0,0,0)` there. A later spindle-off 50 mm square at Z top completed hold/resume and returned to that start. See the [acceptance record](docs/validation/issue-22.md) for controller evidence and operator observations.
- **Travel and position.** The controller was configured for 400 mm of Y travel and 80 mm of Z travel, with hard limits enabled and soft limits disabled. It reported Z machine position as zero after the operator physically moved Z midway. For remote jogs, report the controller's before and after positions and final state. Physical clearance, homing, and actual axis motion need independent evidence. See the [command contract](docs/contracts/commands.md#execution-evidence).
- **Arc acknowledgement.** A 20 mm diameter XY circle at a programmed 500 mm/min returned to its start. The first arc was already moving when the test harness hit a two-second acknowledgement timeout. Real-time status still worked and reported a full planner. After a verified feed hold, the test resumed the same arc and completed the circle. Session tests cover delayed acknowledgments and realtime controls. Ambiguous motion lines require reconciliation before further motion. See the [controller contract](docs/contracts/controller.md).
- **Power and stop button.** The lab button is momentary. In the stationary C++ test it restarted the controller; Sender reconnected without automatic motion. With CNC main power off, USB power kept the controller responsive and it reported `Idle`. Earlier, an E-stop message appeared even though later polls said `Idle`; the successful jog followed an operator power cycle and fresh status checks. Treat serial connectivity, controller state, and drive power as separate signals. The input-loss workflow during a run has been exercised in simulation. See [optional UPS monitoring](docs/contracts/power.md).

### Travel measured after cleaning

On 2026-11-23 and 2026-11-24, the operator supervised spindle-off travel on the lab machine. Positions below are machine coordinates measured from left/front/top home.

| Axis | Travel observed | Limit approach | Spindle-off feed tested |
| --- | --- | --- | --- |
| X | 0 to +435 mm. X435 was the last completed 1 mm step. | The next step, toward X436, was interrupted by controller alarm 3. The operator reported likely contact with the right limit switch. | Outbound at 1,000 and 1,500 mm/min. Return from X435 at 2,000 mm/min. |
| Y | 0 to +400 mm, completed without alarm. | In a separate relative approach from the Y390 park position, 12 full 1 mm steps completed and the operator observed rear contact during step 13. The home reference was unverified during that approach, so the step count is the useful evidence. | Full round trips at 500, 1,000, 1,500, and 2,000 mm/min. |
| Z | 0 to −76 mm at X0, Y40. The operator selected −75 mm as the working limit. | Z−76 completed without an alarm. The bottom limit switch was not tripped. Check spindle, tool, stock, and clamp clearance for each setup. | Supervised approach at 60 mm/min near the bottom. Three round trips between Z0 and Z−75 at 500 mm/min. |

Sender's [lab profile](deploy/pi/commissioning-window.toml) sets machine-coordinate bounds of X 0 to +430 mm, Y 0 to +400 mm, and Z −75 to 0 mm. The X working limit leaves 5 mm to the last completed commissioning point at X435. GRBL's configured X/Y travel is 400 mm per axis, and its configured Z travel is 80 mm. Firmware hard limits are on and firmware soft limits are off.

Sender preflights the entire staged G-code program against the installed profile's verified XYZ travel envelope before sending the first program block. The same envelope applies to generated jog and recovery moves. See the [run contract](docs/contracts/commands.md#execution-evidence).

## License

Copyright © 2026 Stephen S. Quinlan.

Sentinel Sender is licensed under the [Apache License, Version 2.0](LICENSE).

The `policy/` directory includes material from [cpp-policy-compiler](https://github.com/qprime/cpp-policy-compiler) under its [Apache 2.0 license](https://github.com/qprime/cpp-policy-compiler/blob/50c974060401916ad8a3dacc658496fb2295f453/LICENSE).
