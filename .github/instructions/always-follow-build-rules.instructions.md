---
applyTo: "**"
---
# Non-Negotiable Build Rules (AxisGlam / LaserApp)

These rules are mandatory for every coding agent run in this repo.

1. Build command policy:
Use only this build command for Windows desktop app builds:
`cmake --build build --config Release --target LaserApp`

2. Build execution mode:
Always run builds as background terminal processes (`isBackground: true`).

3. No CMake Tools build flow:
Do not use VS Code CMake Tools build/list/run target commands for this repo.
Do not suggest using CMake Tools build commands.

4. Shared terminal safety:
Do not run foreground terminal commands while a background build is active.

5. Polling limit:
Use at most 2 total checks (`get_terminal_output` and/or `await_terminal`) per build.
If the build still has no final output after the second check, stop polling and report status.

6. On any rule conflict:
Follow the most restrictive rule in this file and `.github/copilot-instructions.md`.

7. If a rule is violated:
Acknowledge immediately and continue with the correct command path.
