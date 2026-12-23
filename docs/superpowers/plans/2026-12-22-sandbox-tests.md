# Sandboxed Desktop Tests Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One PowerShell command runs a project's `desktop`-labeled ctest tests inside Windows Sandbox and returns ctest's log and exit code to the host.

**Architecture:** A small module (`SandboxTests.psm1`) builds the sandbox config and the script that runs inside it, launches the sandbox, waits for a result file and tears down. A thin entry script wraps it. Inside the sandbox the build folder is copied from a read-only mapping to the **same absolute path** on the sandbox's own C: drive, so CTest's absolute paths resolve and CTest can write `Testing/` freely.

**Tech Stack:** PowerShell 7, Windows Sandbox (`.wsb` XML and/or the `wsb` CLI), CMake/CTest, Pester 5.

**Spec:** `docs/superpowers/specs/2026-12-22-sandbox-tests-design.md` (in the Scratchpad repo)

**Where the code lives (decided here):** the shared tool goes in the personal tools repo `C:\Users\fromanan\.bin` under `dev\SandboxTests\`, on a branch `agents/sandbox-tests`, following that repo's `AGENTS.md`. The Snapper changes go in `C:\Users\fromanan\Dev\Source\MythicFoundry\Tools\Snapper` on a branch `agents/sandbox-tests`. Scratchpad has no tests yet, so it gets nothing beyond this spec and plan.

## Global Constraints

- The build folder is mapped into the sandbox **read-only**. Only the results folder is writable.
- Networking is disabled in the sandbox (`<Networking>Disable</Networking>`).
- Only one sandbox runs at a time. A second invocation waits on the lock and does not fail.
- The exit code is ctest's exit code. A timeout, or no result file, exits with `124`.
- The default timeout is 600 s (`-TimeoutSec 600`). The default config is `Release`.
- Results go to `<BuildDir>\sandbox-results\<yyyyMMdd-HHmmss>\`: `ctest.log`, `exitcode.txt` and a copy of the sandbox's `Testing\` folder plus any new files in the build folder (such as `self-test.png`).
- The host desktop never shows or focuses a test window.
- Enabling the Windows Sandbox feature needs admin rights and a reboot. Per `.bin\AGENTS.md`, any command that enables it must request UAC itself. The user approves the prompt; Claude never does.

## Review Focus

1. **Paths with spaces** (`C:\Program Files\CMake\bin`, a build folder under a spaced path): the generated XML and the inner script still work. Pinned by `New-SandboxConfig quotes and escapes spaced paths` in Task 1.
2. **No tests match the label:** report failure, not a silent pass. ctest returns 0 by default. Pinned by passing `--no-tests=error` and the test `inner script passes --no-tests=error` in Task 1.
3. **A sandbox is already open** (the user started one by hand): fail fast with a clear message, not a hang until timeout. Pinned by `Invoke-SandboxTests fails fast when a sandbox is already running` in Task 2.
4. **A test hangs in the sandbox:** the timeout stops only the sandbox this run started, then exits 124. Pinned by `Wait-SandboxResult returns 124 on timeout` in Task 2 and the hang fixture in Task 3.
5. **A stale result from an earlier run:** each run gets a new timestamped results folder, so an old `exitcode.txt` is never read. Pinned by `New-SandboxRun creates a fresh results folder` in Task 1.

---

### Task 1: Config and inner-script generation

**Files:**
- Create: `C:\Users\fromanan\.bin\dev\SandboxTests\SandboxTests.psm1`
- Test: `C:\Users\fromanan\.bin\dev\SandboxTests\SandboxTests.Tests.ps1`

**Interfaces:**
- Produces:
  - `New-SandboxRun -BuildDir <string> -Label <string> -Regex <string> -Config <string> -CMakeBinDir <string>`. Returns a `[pscustomobject]` with `BuildDir`, `ResultsDir`, `WsbPath`, `InnerScriptPath`, `Label`, `Regex`, `Config`. It creates `ResultsDir` and writes both files into it.
  - `New-SandboxConfig -Run <object>`. Returns the `.wsb` XML string.
  - `New-SandboxInnerScript -Run <object>`. Returns the inner `.ps1` text.
  - Fixed in-sandbox paths: the build is mapped at `C:\SandboxIn\build` (read-only), CMake at its **host path** (read-only), results at `C:\SandboxOut` (writable).

- [ ] **Step 1: Install Pester 5 for the current user.** Run `Install-Module Pester -MinimumVersion 5.5 -Scope CurrentUser -SkipPublisherCheck -Force`. Only 3.4.0 ships today. Check with `Get-Module -ListAvailable Pester`, which should list 5.x.
- [ ] **Step 2: Write the failing tests** in `SandboxTests.Tests.ps1`:
  - `New-SandboxConfig maps build read-only and results writable`: the parsed XML has a `MappedFolder` with `HostFolder`=BuildDir, `SandboxFolder`=`C:\SandboxIn\build` and `ReadOnly`=`true`, and one with `SandboxFolder`=`C:\SandboxOut` and `ReadOnly`=`false`.
  - `New-SandboxConfig disables networking`: `Configuration.Networking` is `Disable`.
  - `New-SandboxConfig maps CMake at its host path read-only`.
  - `New-SandboxConfig quotes and escapes spaced paths`: with BuildDir `TestDrive:\a b & c\build`, the XML parses and the `LogonCommand` text calls `C:\SandboxOut\inner.ps1` with the path quoted.
  - `inner script copies build to its host absolute path`: the text contains `robocopy "C:\SandboxIn\build" "<BuildDir>" /E`.
  - `inner script passes --no-tests=error`, and `-L desktop` when Label is set or `-R <regex>` when Regex is set, plus `-C <Config> --output-on-failure`.
  - `inner script writes ctest.log and exitcode.txt to C:\SandboxOut, then shuts down`: it contains `shutdown /s /t 0` after the `exitcode.txt` write.
  - `New-SandboxRun creates a fresh results folder`: two runs one second apart give different `ResultsDir` values, and both exist.
- [ ] **Step 3:** Run `Invoke-Pester .\dev\SandboxTests\SandboxTests.Tests.ps1`. Expected: all fail (the module isn't found).
- [ ] **Step 4: Implement the three functions.** Build the XML with `[xml]`/`XmlWriter`, not string concatenation, so escaping is correct. The inner script copies the build tree (exit codes 0–7 from robocopy mean success). It runs `& "<CMakeBinDir>\ctest.exe" --test-dir "<BuildDir>" ...` and pipes `*>&1 | Tee-Object C:\SandboxOut\ctest.log`. It copies `<BuildDir>\Testing` and files newer than the copy step into `C:\SandboxOut\artifacts`, writes `$LASTEXITCODE` to `exitcode.txt`, then shuts down.
- [ ] **Step 5:** Run Pester. Expected: all pass.
- [ ] **Step 6:** Commit `dev/SandboxTests/*` with the message "Add sandbox test config generation".

### Task 2: Launch, wait, lock and the entry script

**Files:**
- Modify: `C:\Users\fromanan\.bin\dev\SandboxTests\SandboxTests.psm1`
- Create: `C:\Users\fromanan\.bin\dev\Invoke-SandboxTests.ps1`
- Test: `SandboxTests.Tests.ps1`

**Interfaces:**
- Consumes: `New-SandboxRun` from Task 1.
- Produces:
  - `Wait-SandboxResult -ResultsDir <string> -TimeoutSec <int>`. Returns `[int]`: the content of `exitcode.txt`, or `124` on timeout. Polls every 1 s.
  - `Start-SandboxRun -Run <object>`. Returns a handle object with a `Stop()` script method, built on the launch mechanism Task 3 confirms. Until then, use `Start-Process -FilePath $Run.WsbPath -PassThru -WindowStyle Minimized`.
  - `Invoke-SandboxTests -BuildDir -Label -Regex -Config -TimeoutSec`. Writes `ctest.log` to the host output and returns the exit code. The entry script calls it and passes the code to `exit`.
  - Lock: the named mutex `Global\SandboxTests`. Waiting on it prints `Waiting for another sandbox run...`.

- [ ] **Step 1: Write the failing tests:**
  - `Wait-SandboxResult returns the exit code once exitcode.txt appears`: a background job writes `3` after 2 s, and the function returns `3`.
  - `Wait-SandboxResult returns 124 on timeout` (TimeoutSec 2, no file).
  - `Invoke-SandboxTests fails fast when a sandbox is already running`: mock `Get-Process` to return `WindowsSandboxRemoteSession`. The function throws `A Windows Sandbox is already open; close it and retry.` and never calls `Start-SandboxRun`.
  - `Invoke-SandboxTests stops the sandbox on timeout`: mock `Start-SandboxRun` to return a handle whose `Stop()` sets a flag, and mock `Wait-SandboxResult` to return 124. The flag is set and the result is 124.
  - `Invoke-SandboxTests requires exactly one of -Label or -Regex`.
  - `Invoke-SandboxTests waits on a held lock`: the mutex is held by a job for 2 s, then the run proceeds.
- [ ] **Step 2:** Run Pester. Expected: the new tests fail.
- [ ] **Step 3: Implement.** Also check that the sandbox feature exists (`WindowsSandbox.exe` or `wsb.exe` in System32). If it doesn't, throw `Windows Sandbox is not enabled. Run Enable-SandboxFeature.ps1 (needs admin + reboot).`
- [ ] **Step 4: Add `C:\Users\fromanan\.bin\dev\Enable-SandboxFeature.ps1`.** It runs `Enable-WindowsOptionalFeature -Online -FeatureName Containers-DisposableClientVM -All -NoRestart`, requests UAC through `system/ToggleElevation.psm1` per `AGENTS.md`, and prints that a reboot is needed. No unit test: it's a one-line admin call.
- [ ] **Step 5:** Run Pester. Expected: all pass.
- [ ] **Step 6:** Commit with the message "Add sandbox test runner and feature enable helper".

### Task 3: Real-sandbox check (spike, then lock in the launch mechanism)

Needs the user to run `Enable-SandboxFeature.ps1`, approve UAC and reboot first. Stop and ask for that if `Invoke-SandboxTests` reports the feature missing.

**Files:**
- Create: `C:\Users\fromanan\.bin\dev\SandboxTests\fixture\CMakeLists.txt` and `fixture\probe.c`
- Modify: `SandboxTests.psm1` (`Start-SandboxRun` only)

**Interfaces:**
- Consumes: `Invoke-SandboxTests` from Task 2.
- Produces: the final `Start-SandboxRun` launch mechanism, with no change to its signature.

- [ ] **Step 1: Write the fixture project.** `probe.c` is a static-CRT console exe with three modes. `--pass` exits 0. `--capture` creates a window, paints it red, `BitBlt`s from `GetDC(NULL)`, and exits 0 only if the captured pixel is red: this proves an interactive desktop. `--hang` sleeps forever. Register three tests labeled `desktop`: `pass`, `capture` and `hang`. Give `hang` the extra label `hang` so normal runs can exclude it with `-Regex "pass|capture"`.
- [ ] **Step 2: Decide the launch mechanism, based on evidence.** If `wsb.exe` exists, try `wsb start --config <xml>` without `wsb connect`. Record whether the `LogonCommand` runs and whether `capture` passes. If either fails, fall back to launching the `.wsb` file minimized. Write the finding in a comment at the top of `Start-SandboxRun`. The window must not take focus on the host.
- [ ] **Step 3:** Build the fixture with `cmake -B build -A x64` and `cmake --build build --config Release`. Then run `Invoke-SandboxTests.ps1 -BuildDir fixture\build -Regex "pass|capture"`. Expected: exit 0, the log shows `2 tests passed`, and the user confirms they weren't interrupted.
- [ ] **Step 4:** Run `-Regex hang -TimeoutSec 90`. Expected: exit 124, and no Windows Sandbox processes remain afterwards (`Get-Process *Sandbox*` is empty).
- [ ] **Step 5:** Run `-Label nosuchlabel`. Expected: a non-zero exit, and the log says no tests were found.
- [ ] **Step 6:** Commit the fixture and the final `Start-SandboxRun` with the message "Confirm sandbox launch against a real sandbox".

### Task 4: Snapper uses it

**Files:**
- Modify: `C:\Users\fromanan\Dev\Source\MythicFoundry\Tools\Snapper\CMakeLists.txt`
- Modify: `C:\Users\fromanan\Dev\Source\MythicFoundry\Tools\Snapper\README.md`

**Interfaces:**
- Consumes: `Invoke-SandboxTests.ps1 -BuildDir <dir> -Label desktop`.

- [ ] **Step 1:** Label `native_desktop` and `tray_recovery` with `set_tests_properties(native_desktop tray_recovery PROPERTIES LABELS desktop)`.
- [ ] **Step 2:** Reconfigure and build `build` (`cmake -B build`, then `cmake --build build --config Release`). Run `ctest --test-dir build -C Release -LE desktop`. Expected: `image_roundtrip` and `installer_roundtrip` pass, and no window appears.
- [ ] **Step 3:** Run `& "$HOME\.bin\dev\Invoke-SandboxTests.ps1" -BuildDir build -Label desktop`. Expected: exit 0, the log shows `2 tests passed`, and nothing pops up on the host. If a test fails only in the sandbox, use superpowers:systematic-debugging. Don't change the test to make it pass.
- [ ] **Step 4:** Add a README "Running tests" section with the two commands above, plus a one-line prerequisite pointing to `Enable-SandboxFeature.ps1`.
- [ ] **Step 5:** Commit `CMakeLists.txt` and `README.md` with the message "Run desktop self-tests in Windows Sandbox".
