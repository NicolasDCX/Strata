# SculptEngine: notes for agents

Build and test with `.\scripts\test.ps1` (PowerShell, from the repository root). Run the smallest tier that covers the change:

| Change | Command | Time |
|---|---|---|
| While iterating on anything | `.\scripts\test.ps1` | ~2 s |
| Geometry, sculpting, `AppController`, threading (before finishing) | `.\scripts\test.ps1 unit` | ~9 s |
| Editor, renderer, shaders, stroke input (before finishing) | `.\scripts\test.ps1 editor` (or `-Scenario <names>` for the relevant self-tests only) | ~47 s |

- Look at the PNG captures a self-test writes to `selftest-output\<scenario>` when the change is visual, not only at PASS.
- Level 10 / 11 runs (`--subdivisions 10|11`), `--selftest-perf`, the `pressure`, `latency`, `history` and `startup` scenarios and `se_bench` measure performance or GPU budgets. Run them only when the task is about performance, culling, residency, undo/redo timing or input latency, and only the runs `docs/Development.md` ("Tests") names for that change. At level 11 always add `--sphere-cache cache` (12 s to ready instead of 37 s).
- Self-tests run in the background (no focus, no taskbar button, window just beyond the desktop edge) and ignore real mouse and keyboard input, so they can run while the user works. Add `--selftest-visible` only to runs whose timings are compared (`--selftest-perf`, `latency`, `history`, `startup`). Run self-tests one at a time (they share the GPU).
- A new unit-test suite that sweeps helper counts or repeats strokes through the controller goes into the slow tier: add its name to the `release-quick` / `release-slow` filters in `CMakePresets.json`.
- Tests that use `AppController` must call `waitUntilIdle()` before reading results.
