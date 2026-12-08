# TraceX Viewer

A viewer for ThreadX trace files (`.trx`, recorded with `tx_trace_enable` and saved as a memory dump). It is written in C and uses raylib.

## Building

**Prebuilt binaries**: The GitHub Actions pipeline (`.github/workflows/build.yml`) builds every push and pull request for Windows x64, x86 and ARM64, Linux x64 and ARM64, and macOS (one universal binary for Apple Silicon and Intel). The archives are under "Artifacts" in each workflow run.

**Releases** (under "Releases" in the repository):

- **Versioned:** A `v*` tag creates a release with that name, generated release notes and all six archives. Tags with a hyphen (e.g. `v1.2.0-rc1`) are marked as pre-releases.
  ```sh
  git tag v1.0.0
  git push origin v1.0.0
  ```
- **Nightly:** Every push to the default branch replaces the `nightly` pre-release with the latest state.

A release is only created when all six builds succeed. Re-running a workflow for an existing tag replaces the archives in that release.

**With CMake** (all platforms, on Windows with Visual Studio 2022):

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

**With make** (macOS, Linux):

```sh
make
```

Both fetch raylib 5.5 from GitHub and link it statically. This needs `git` and a C compiler, on the Mac the Xcode Command Line Tools. Linux also needs the X11/OpenGL headers (`libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`). raylib is linked statically because "tap to click" on a macOS trackpad delivers press and release in the same frame, and raylib loses such clicks (raylib issue #4749). The viewer hooks in front of raylib's GLFW mouse callback, and it can only reach GLFW when raylib is linked statically.

The macOS builds from the pipeline are not signed. macOS blocks them on first launch; `xattr -d com.apple.quarantine tracex_viewer gen_trx` lifts that.

JetBrains Mono (OFL licence, see `fonts/OFL.txt`) is embedded in the binary through `src/fonts_embedded.h`, so the viewer runs from any folder.

## Running

```sh
./tracex_viewer file.trx                # times in ticks
./tracex_viewer file.trx --hz 200M      # clock of the time source → times in s/ms/µs
./tracex_viewer file.trx --time         # fixed time axis
./tracex_viewer file.trx --sequence     # fixed sequence axis
./tracex_viewer file.trx --light        # light theme (gf2 "Classic")
```

You can also drop files into the window.

To try it out, `make example` writes a synthetic `example.trx` with 6 threads, ISRs, queues, a mutex, a semaphore, pools and a wrapped ring buffer. `./gen_trx -b` writes a big-endian file.

## Times

The timestamps in the trace are counter values of the time source `TX_TRACE_TIME_SOURCE`, usually the DWT cycle counter. How fast this counter runs is not stored in the file, so you enter the clock yourself:

- in the **Clock** field in the toolbar: click it, type e.g. `200 MHz`, `200M`, `200000000` or `32.768 kHz`, Enter applies, Esc discards, and an empty field goes back to ticks,
- or at startup with `--hz`, in the same notations.

Commas are read as digit grouping (`200,000,000`). Without a clock the viewer works in ticks. If all timestamps are equal (e.g. 0 because the DWT counter was not enabled) or only count 1, 2, 3 (`TX_TRACE_TIME_SOURCE` not defined), it stays on the sequence axis and says so in the status bar.

**CPU time**: Who has the CPU between two events follows from the next thread that ThreadX records (THREAD_SUSPEND/RESUME: info 4, TIME_SLICE: info 1, RELINQUISH: info 2; 0 = idle). The bars in the timeline and the percentages show this CPU time; idle time is in Statistics. Events in interrupt context have no measurable duration without ISR_ENTER/ISR_EXIT.

## Axis: Auto, Time, Sequence

**Auto** is the default. After each zoom or pan, once the view has rested for 0.35 s, the viewer measures how many of the visible events would be less than 3 pixels apart on the time axis:

- Above 45 % it switches to the **sequence axis**, where every event gets the same space (typical for the full view or interrupt bursts).
- Below 20 % it switches back to the **time axis**, where real run times become visible.

The gap between the two thresholds keeps the axis from flipping back and forth. On a switch the visible event range stays the same. The top left of the timeline shows which axis is active, with "(auto)" when it was chosen automatically.

## What is shown

- **Timeline**: There is one lane per thread, plus one each for interrupt and initialization. The bars show which thread has the CPU. ▲/▼ mark resume and suspend of the affected thread. Above it, an overview strip shows the event density across the whole trace; clicking or dragging there jumps to that point.
- **Events**: The table shows all events. Object addresses in the info fields appear as names. Clicking a name filters by that object. The details on the right show named info fields, thread states and wait options.
- **Objects**: The table shows the object registry. A click filters the events.
- **Statistics**: CPU time per context including idle, and the count per event type. A click filters.
- **Metrics**: These values apply to the selected range, or to the whole trace when nothing is selected.
  - Duration and number of events.
  - Context switches in total, as a rate and as a mean interval, plus how many of them come from idle and how often the CPU goes idle.
  - Interrupts in total and as a rate.
  - Idle share, with its longest period.
  - Per thread: CPU time, share, how often it gets the CPU, and its longest uninterrupted run.

## Selecting a range

- Drag with the mouse button held on the time ruler (the scale above the lanes), or Shift+drag in the lanes.
- The edges of a selected range can be grabbed on the ruler and moved. Dragging past the edge of the timeline scrolls the view along.
- On the sequence axis the range snaps to whole events.
- The ruler shows the duration of the range and its context switches; the status bar also shows the rate.
- A click on the ruler or Esc clears the range. "Zoom to range" in the Metrics tab fits the view to it.

A **context switch** is counted when the scheduler gives the CPU to a different thread (same scheduler model as for CPU time). An event is in the range if it lies after its start and before its end. Time between two events counts proportionally. Rates are per second, per million ticks without a clock, and per 1,000 events without a time source. Interrupts are counted at ISR_ENTER when the trace contains it, otherwise at each change into interrupt context.

## Controls

The "Keys F1" dialog at the top right lists all shortcuts as well.

| Input | Action |
|---|---|
| Mouse wheel over the timeline | zoom around the pointer |
| Drag, Shift + mouse wheel | pan |
| Drag on the time ruler, Shift + drag in the lanes | select a range for the metrics |
| Click on the time ruler | clear the range |
| Click on an event / table row | select |
| Click on a lane name | only this context in the table |
| ↑ ↓ ← →, Page Up/Down | previous/next event (within the filter) |
| Z | zoom to the selected event |
| Home | show the whole trace |
| M | axis: auto, time, sequence |
| `/` or Ctrl/Cmd+F | search (event name, thread, object name) |
| Esc | clear the range, then filter and search |
| 1 / 2 / 3 / 4 | tabs |
| T | light or dark theme |
| F1 | keyboard shortcuts |

## Design

- **Look based on gf2**, nakst's GDB frontend: the colours come from `uiThemeDark` and `uiThemeClassic` in `luigi2.h`. Flat panels with 1 px edges, latched toggles in the selection colour, numbers and names in the gf2 syntax colours. One change in the dark theme: dimmed text is lightened (`#A0A6AB` instead of `#787D81`) to reach a 4.5:1 contrast.
- **Font**: JetBrains Mono at a single size, embedded and drawn with raylib's `DrawTextEx`. The font is loaded in physical pixels (Retina: doubled). raylib truncates the character advance to whole pixels; the viewer gives the remainder back as character spacing, also in whole pixels. Column widths are given in characters.

## Format

`src/trx.c` reads the control header (`TXTB`, which also gives the byte order), the object registry (16 bytes plus the name length per entry) and the ring buffer (32 bytes per event, the oldest entry is at `buffer_current`). Event IDs and the meaning of the info fields follow `tx_trace.h`. Unknown IDs are shown raw, IDs from 4096 up as `USER_<id>`. Timestamps are unwrapped with `timer_valid_mask`, so a 32-bit counter overflow is not a problem.

Limitation: NetX, FileX and USBX events are shown by their ID only, without a name.
