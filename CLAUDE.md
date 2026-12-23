# Scratchpad

## Testing: never on the user's desktop

- Never launch the app, or any test that opens windows, takes focus, sends input or captures the screen, on the host desktop. This includes "quick checks", screenshots, minimized or background launches, and test copies with their own profile.
- Building, static checks and tests that open no window may run on the host.
- Run anything that needs a desktop inside Windows Sandbox. For CTest tests labeled `desktop`, use `Invoke-SandboxTests.ps1` (design: `docs/superpowers/specs/2026-12-22-sandbox-tests-design.md`).
- If Windows Sandbox is unavailable, do not fall back to the host. Skip the check and report it as not run.
- Only an explicit request from the user, for that specific run, overrides this.
