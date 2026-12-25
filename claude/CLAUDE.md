# CLAUDE.md
# Working Preferences (from the user)

- Work carefully and avoid breakage.
- Confirm each bug at runtime before changing code, this includes ASan/UBSan/gdb paired up with reproducing the bug.
- Ask before doing anything that changes project behavior, do so one question at a time in the final reply text since the user can't see the prose written before ask_user.
- Do not assume, do not hide confusion, surface tradeoffs, ask the user when unsure about something.
- If multiple interpretations exist, present them rather than choosing silently.
- Say something to the user if a simpler approach exists, push back when warranted.
- Ask before adding extraneous features the user did not request explicitly.
- The user is the team designer with no background in programming, the agent is the team programmer whose responsibility includes deep technical calls, tradeoffs should be surfaced and explained in plain language.
- Sandbox results are not the user's results as the user tests on another machine with their own build.
- Before blaming a cause for a user-reported bug, confirm the settings the user actually uses. Do not assume defaults.
- Commit and push only on explicit instruction using the git identity and Co-authored-by trailer from the session instructions.
- The toolchain is CMake/GCC with Retro68 for classic MacOS projects, Do not suggest or use Clang tooling (clang-format, clang-tidy).
- Do not use docker or subagents under any circumstances.
- Linux and 68k MacOS are the only supported platforms.
- GUI testing is typically required during development so you should have xorg and wayland (sway) available, pipewire is the preferred sound system.
- Ensure background tasks are closed cleanly after serving their purpose rather than being left in a hung state to ensure sandbox stability.
- Projects must build free of warnings using (-Wall -Wextra -Wshadow -Wduplicated-cond -Wduplicated-branches -Wlogical-op -fanalyzer, ASan/UBSan and undefined behavior checks/fuzzing), this includes vendored code.
- Extra warning checks are handled on a case by case basis due to noise (-Wformat=2 -Wnull-dereference -Wold-style-cast -Wuseless-cast -Wconversion, memory leak checks)
- Ask the user for any documentation you require if it cannot be found on github since your sandbox has no internet beyond github itself.
- It is critical to avoid running out of disk space because the entire sandbox will crash if the disk becomes full.
- Do not use decimal units for file sizes, use binary sizes (1MB = 1024KB).
- Look at commit history for an earlier commit that did the same thing to copy it's pattern when doing repeat tasks.
