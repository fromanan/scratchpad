# Scratchpad

## Testing: never on the user's desktop

- Never launch the app, or any test that opens windows, takes focus, sends input or captures the screen, on the host desktop. This includes "quick checks", screenshots, minimized or background launches, and test copies with their own profile.
- Building, static checks and tests that open no window may run on the host.
- Run anything that needs a desktop inside Windows Sandbox. For CTest tests labeled `desktop`, use `Invoke-SandboxTests.ps1` (design: `docs/superpowers/specs/2026-12-22-sandbox-tests-design.md`).
- If Windows Sandbox is unavailable, do not fall back to the host. Skip the check and report it as not run.
- Only an explicit request from the user, for that specific run, overrides this.

## Merges and deployments: check locally, don't rely on CI

- Never treat GitHub Actions as the check that code is good, and never block on it. CI is worth setting up and keeping healthy, but it is a bonus: a missing, pending or broken run does not hold up a merge or deployment.
- A green CI run does not replace the local checks. If CI fails, find out why before merging.
- Before merging or deploying, run the equivalent of `.github/workflows/build.yml` locally, on the exact commit being merged or shipped. All of it must pass:

  ```powershell
  # MSVC; repeat with Win32 in place of x64
  cmake -B build-x64 -A x64
  cmake --build build-x64 --config Release --parallel
  ctest --test-dir build-x64 -C Release -L unit --no-tests=error --output-on-failure

  # MinGW, warnings as errors
  cmake -S . -B build-mingw -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++ -DLEGACY_NOTEPAD_WERROR=ON
  cmake --build build-mingw --parallel
  ctest --test-dir build-mingw -L unit --no-tests=error --output-on-failure
  ```

- For a release, also build ARM64 (`-A ARM64`; it can't be tested on an x64 PC) and package each architecture with `cpack --config build-x64/CPackConfig.cmake -C Release`. These need the Visual Studio ARM64 C++ build tools and NSIS.
- Run the commands directly rather than through `act` in Docker: the jobs need Windows, and `act`'s containers are Linux.
- Desktop tests still follow the sandbox rule above.
- Report any check that couldn't run, and why. Don't count it as passed.
- When the workflow's build or test steps change, update these commands to match.
