# TraceX Viewer

[![Build](https://github.com/jbrozy/tracex-viewer/actions/workflows/build.yml/badge.svg)](https://github.com/jbrozy/tracex-viewer/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/jbrozy/tracex-viewer?include_prereleases&sort=semver)](https://github.com/jbrozy/tracex-viewer/releases)

A small, fast viewer for **ThreadX trace files** (`.trx`): the trace buffer that Eclipse ThreadX (formerly Azure RTOS) records with `tx_trace_enable`. It shows which thread had the CPU when, what every event did, and how often the scheduler switched in any time range you mark with the mouse.

One self-contained binary for Windows, Linux and macOS, written in C with [raylib](https://www.raylib.com). No runtime, no installer, no account.

![Zooming and panning the timeline, switching to the time axis and selecting an event](docs/timeline.gif)

## Features

- **Timeline** with one lane per thread, plus interrupt and initialization. Bars show which thread has the CPU, markers show every event, an overview strip shows the event density of the whole trace.
- **Automatic axis**: dense bursts are drawn by event order, sparse parts on real time. You can also fix either axis.
- **Event table** with object names resolved from the registry, search, and a details pane that decodes the info fields (thread states, wait options, flags).
- **Metrics for any range**: drag across the time ruler and get context switches (total, per second, mean interval), interrupts, idle share and per-thread CPU time, activations and longest run.
- **Statistics** for the whole trace: CPU time per context and counts per event type.
- Real units once you enter the clock of your time source (`200 MHz`, `32.768 kHz`, …); ticks otherwise.
- Handles wrapped ring buffers, 32-bit timestamp overflow, little- and big-endian targets.
- Two themes taken from the gf2 debugger, JetBrains Mono embedded.

![Selecting a range on the time ruler and reading its metrics](docs/metrics.gif)

## Download

Prebuilt binaries are on the [Releases](https://github.com/jbrozy/tracex-viewer/releases) page:

| Platform | Archive |
|---|---|
| Windows x64, x86, ARM64 | `tracex-viewer-windows-*.zip` |
| Linux x64, ARM64 | `tracex-viewer-linux-*.tar.gz` |
| macOS (Apple Silicon and Intel) | `tracex-viewer-macos-universal.tar.gz` |

`nightly` always holds the latest state of the default branch.

The macOS binaries are not signed. If macOS refuses to open them, run `xattr -d com.apple.quarantine tracex_viewer gen_trx` once.

## Quick start

**1. Record a trace on the target.** Build ThreadX with `TX_ENABLE_EVENT_TRACE` and point `TX_TRACE_TIME_SOURCE` at a free-running counter (on Cortex-M usually `DWT->CYCCNT`). Then enable tracing early in `tx_application_define`:

```c
static UCHAR trace_buf[32 * 1024];
tx_trace_enable(trace_buf, sizeof trace_buf, 32 /* registry entries */);
```

**2. Dump the buffer** from your debugger as a raw binary file, for example with GDB:

```
dump binary memory trace.trx trace_buf trace_buf+sizeof(trace_buf)
```

**3. Open it:**

```sh
./tracex_viewer trace.trx --hz 200M
```

You can also drop a `.trx` file onto the window. To try the viewer without hardware, `make example` (or `./gen_trx`) writes a synthetic `example.trx`.

### Which clock to enter

The file stores raw counter values, not how fast the counter runs. Enter that rate in the **Clock** field (or with `--hz`). If you are unsure, look at the gaps between timer interrupts in the event table: they are whole multiples of one ThreadX tick, so

```
clock = counter steps per tick × TX_TIMER_TICKS_PER_SECOND
```

Commas are read as digit grouping (`200,000,000`). Without a clock everything is shown in ticks. If the timestamps are all equal or only count 1, 2, 3, the time source was not running; the viewer then stays on the sequence axis and says so in the status bar.

## Usage

```
tracex_viewer [file.trx] [--hz CLOCK] [--time | --sequence] [--light]
```

| Input | Action |
|---|---|
| Mouse wheel over the timeline | zoom around the pointer |
| Drag, Shift + mouse wheel | pan |
| Drag on the time ruler, Shift + drag in the lanes | select a range for the metrics |
| Click on the time ruler | clear the range |
| Click on an event or table row | select it |
| Click on a lane name | show only this context in the table |
| ↑ ↓ ← →, Page Up/Down | previous / next event |
| Z | zoom to the selected event |
| Home | show the whole trace |
| M | axis: auto, time, sequence |
| `/` or Ctrl/Cmd+F | search (event name, thread, object name) |
| Esc | clear the range, then filter and search |
| 1 / 2 / 3 / 4 | Events, Objects, Statistics, Metrics |
| T | light or dark theme |
| F1 | list of all shortcuts |

### How the numbers are computed

- **CPU time**: who has the CPU between two events follows from the next thread that ThreadX records with each scheduling event (THREAD_SUSPEND/RESUME: info 4, TIME_SLICE: info 1, RELINQUISH: info 2; 0 means idle). Events in interrupt context have no measurable duration without ISR_ENTER/ISR_EXIT.
- **Context switch**: the scheduler gives the CPU to a different thread. Switches to idle are counted separately.
- **Range**: an event belongs to the range if it lies after its start and before its end. Time between two events counts proportionally. On the sequence axis a range snaps to whole events.
- **Rates** are per second with a clock, per million ticks without one, and per 1,000 events without a time source.
- **Interrupts** are counted at ISR_ENTER when the trace contains it, otherwise at each change into interrupt context.
- **Auto axis**: once the view has rested for 0.35 s, the viewer checks how many visible events would be less than 3 px apart on the time axis. Above 45 % it uses the sequence axis, below 20 % the time axis.

## Building from source

You need a C compiler and `git`. raylib 5.5 is fetched and linked statically.

```sh
# CMake, all platforms (Visual Studio 2022 on Windows)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release

# or make, on macOS and Linux
make
```

Linux additionally needs `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`; macOS needs the Xcode Command Line Tools.

raylib has to be linked statically: macOS trackpads with "tap to click" deliver press and release in the same frame, which raylib loses ([raylib#4749](https://github.com/raysan5/raylib/issues/4749)). The viewer hooks in front of raylib's GLFW mouse callback to catch those, and GLFW is only reachable when raylib is linked in.

## Project layout

| Path | Contents |
|---|---|
| `src/trx.c`, `src/trx.h` | parser: header, object registry, ring buffer, timestamp unwrapping, scheduler model |
| `src/main.c` | the whole UI: timeline, tables, metrics, input handling |
| `src/fonts_embedded.h` | JetBrains Mono, embedded as C arrays |
| `tools/gen_trx.c` | generates synthetic traces for testing |
| `.github/workflows/build.yml` | CI builds for all platforms and the releases |
| `docs/` | screenshots and GIFs for this page |

### File format

`src/trx.c` reads the 48-byte control header (`TXTB`, which also gives the byte order), the object registry (16 bytes plus the name per entry) and the ring buffer (32 bytes per event; the oldest entry is at `buffer_current`). Event IDs and the meaning of the info fields follow `tx_trace.h`. Unknown IDs are shown raw, IDs from 4096 up as `USER_<id>`. NetX, FileX and USBX events are shown by ID only.

## Contributing

Contributions are welcome: bug reports with a trace file are just as useful as pull requests. See [CONTRIBUTING.md](CONTRIBUTING.md) for how to build, test and submit changes.

Good first topics:

- names and info-field labels for NetX, FileX and USBX events
- exporting the metrics of a range as CSV
- finer ticks and labels on the time ruler

## Credits

- Colours and layout follow [gf2](https://github.com/nakst/gf) by nakst.
- [JetBrains Mono](https://www.jetbrains.com/lp/mono/), SIL Open Font License (`fonts/OFL.txt`).
- [raylib](https://github.com/raysan5/raylib) by Ramon Santamaria, zlib license.
