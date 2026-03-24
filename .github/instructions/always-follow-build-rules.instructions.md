---
applyTo: "**"
---
# Non-Negotiable Build Rules (AxisGlam / LaserApp)

These rules are mandatory for every coding agent run in this repo.

1. Build command policy:
Use only this build command for Windows desktop app builds:
`cmake --build build --config Release --target LaserApp`

2. Build execution mode:
By default, run builds in the foreground so the user can observe live output.
If a background build is specifically requested, run it with `isBackground: true`.
When a background build is active, do not run foreground terminal commands in the shared terminal.

3. No log polling:
Do NOT call `get_terminal_output` or `await_terminal` to check build progress or results.
Do NOT parse build log files.
The user will report build errors — wait for them.
This saves tokens and avoids unreliable log capture.

4. No CMake Tools build flow:
Do not use VS Code CMake Tools build/list/run target commands for this repo.
Do not suggest using CMake Tools build commands.

5. Shared terminal safety:
Do not run foreground terminal commands while a background build is active.

6. On any rule conflict:
Follow the most restrictive rule in this file and `.github/copilot-instructions.md`.

7. If a rule is violated:
Acknowledge immediately and continue with the correct command path.
