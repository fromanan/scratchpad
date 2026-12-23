# Sandboxed desktop tests — design

Date: 2026-12-22 · Status: approved

## Intent

Tests that open windows, take focus or capture the screen (Snapper's
`native_desktop` and `tray_recovery` today; Scratchpad's future UI tests)
interrupt whoever is using the machine. Run them inside Windows Sandbox so the
full suite can run in the background — by the developer or by Claude — without
stealing windows, focus or input.

## Goals

- One shared PowerShell script, reusable by any of the C/C++ projects
  (Snapper first, Scratchpad next).
- Pass/fail and ctest output come back to the host; the script's exit code
  matches ctest's.
- Desktop-touching tests are labeled `desktop` in CMake; everything else keeps
  running directly on the host (`ctest -LE desktop`).

## Non-goals

- Replacing CI (GitHub `windows-latest` runners stay as they are).
- Building inside the sandbox — it only runs binaries already built on the host.
- Running multiple sandboxes in parallel (Windows allows only one at a time).

## Anti-goals

- Anything that still shows or focuses windows on the host desktop.
- Tests that "pass" in the sandbox because capture returns black — the sandbox
  must be a real interactive desktop (it is), not a hidden desktop.

## Constraints

- Windows Sandbox (`Containers-DisposableClientVM`) must be enabled once, with
  admin rights and a reboot. Not enabled on this machine as of today.
- Sandbox starts from a clean Windows image: test binaries must carry their
  runtime (static CRT or DLLs alongside). ctest itself must be available inside —
  map the host's CMake install folder read-only.
- ~20–30 s startup per run (accepted).

## Approaches

1. **Windows Sandbox per run** — real, separate desktop; screen capture and
   focus behave as on a user machine. Cost: startup time, one at a time,
   one-time feature enablement. **Chosen.**
2. **Hidden second desktop (`CreateDesktop`)** — instant, but screen capture of a
   non-input desktop returns black and foreground rules differ, so Snapper's
   capture tests would break or pass falsely. Rejected.
3. **CI only** — already isolated, but far too slow a loop for local work.
   Rejected as the main path.

## Design

- `Invoke-SandboxTests.ps1 -BuildDir <dir> [-Label desktop | -Regex <pattern>] [-Config Release] [-TimeoutSec 600]`
- Generates a temporary `.wsb`:
  - maps `BuildDir` (and source dir if tests need it) **read-only**,
  - maps the CMake bin folder read-only (for `ctest`),
  - maps a fresh results folder **writable**,
  - networking disabled, vGPU default, `LogonCommand` runs an inner script.
- Inner script (runs in sandbox): `ctest --test-dir <mapped build> -C <Config> -L desktop --output-on-failure`,
  writes `ctest.log` and `exitcode.txt` to the results folder, then
  `shutdown /s /t 0`.
- Host side: launches the sandbox minimized, waits for `exitcode.txt` (or
  timeout → kill `WindowsSandboxClient`/`WindowsSandbox` processes it started,
  report failure), prints the log, exits with ctest's code.
- Serialization: a named mutex / lock file so a second invocation waits instead
  of failing.
- Results folder kept under the build dir (`sandbox-results/<timestamp>/`) so
  artifacts like `self-test.png` survive the run.

## Left to the builder

- Where the shared script lives (a shared tools folder vs. copied per repo).
- Exact way to keep the sandbox window minimized/unfocused at launch.
- Whether Snapper's tests write outputs that must be redirected from the
  read-only build dir to the results folder (e.g. `self-test.png`).
