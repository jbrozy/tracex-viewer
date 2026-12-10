# Contributing to TraceX Viewer

Thanks for helping. This page explains how to report problems and how to get a change merged.

## Reporting a bug

Open an issue and include:

- what you did, what you expected and what you saw (a screenshot helps a lot),
- your OS and how you got the viewer (release archive, nightly, own build),
- for wrong numbers: the clock you entered, `TX_TIMER_TICKS_PER_SECOND` and what `TX_TRACE_TIME_SOURCE` points to,
- the `.trx` file if you can share it. If it is confidential, check whether `./gen_trx` or a trimmed trace from a demo project shows the same problem.

## Building

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

or `make` on macOS and Linux. Both fetch raylib 5.5 and link it statically; see the README for the system packages Linux needs.

## Testing your change

There is no automated UI test suite yet, so please check your change by hand:

1. Generate test traces, including a wrapped and a big-endian one:
   ```sh
   ./gen_trx -o small.trx -n 2000
   ./gen_trx -o wrapped.trx -s 1024 -n 6000
   ./gen_trx -o be.trx -b
   ```
2. Open them with and without `--hz`, on the time and the sequence axis, in both themes (`T`).
3. For UI changes, render screenshots without clicking through the app:
   ```sh
   ./tracex_viewer example.trx --hz 1M --screenshot out.png --size 1440x900 --tab 3
   ```
   The image is written to the current directory under the given file name. `--tab` picks the tab (0 Events, 1 Objects, 2 Statistics, 3 Metrics), `--keys` opens the shortcut dialog, `--search TEXT` fills the search field, `--full` shows the whole trace.
4. Mouse input should work with a normal click, a drag and a quick trackpad tap (press and release in the same frame).

If you change the parser (`src/trx.c`), check a real trace from hardware too if you have one, and say in the pull request which target and ThreadX version it came from.

## Code style

- C99, compiled with `/W3` on MSVC and without warnings on GCC and Clang. CI builds Windows (x64, x86, ARM64), Linux (x64, ARM64) and macOS; please keep all of them green.
- No new dependencies beyond raylib and the C standard library.
- Keep the existing structure: parsing in `src/trx.c`, everything on screen in `src/main.c`.
- UI text, comments and documentation are in English. Numbers use `.` as decimal point and `,` for grouping.
- Size things in characters (`CW`) and rows (`ROW`), not fixed pixels, so the layout follows the font and HiDPI scaling.
- Colours come from the theme (`T->...`); do not hard-code new ones.

## Pull requests

- One topic per pull request, with a short description of what changed and why.
- Add a screenshot or GIF for visible changes.
- Update `README.md` when you add a feature, a shortcut or a command-line option.
- Make sure CI passes. Releases are created from `v*` tags by the maintainer.
