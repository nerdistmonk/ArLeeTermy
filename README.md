# ArLeeTermy - Always follows orders, like a good soldier.
## Terminal environment for 68k Macintosh. 
### It provides both a terminal and a full command set to operate your MacOS via terminal.

Every command is explained in the [command guide](docs/command-guide.md), and
`.sarge` scripts in the [Sarge guide](docs/sarge-guide.md). To call your Mac
from a Linux terminal, see [ccs](linux/ccs-linux.md).

## Release

- [ArLeeTermy.dsk](release/ArLeeTermy.dsk?raw=true): a floppy image with Termy,
  its Read Me, the command guide, the AppleScript manual, the Sarge guide and
  licenses
- [ArLeeTermy.bin](release/ArLeeTermy.bin?raw=true): just the application
  (MacBinary)
- [ccs-linux-x86_64.tar.bz2](release/ccs-linux-x86_64.tar.bz2?raw=true): `ccs`
  for calling your Mac from 64-bit Linux, with its manual and licenses

My main project thread can be found on the garden, all my active projects are on in the first post:
https://macintoshgarden.org/forum/basilisk68k-modernized-variant-of-basilisk-ii-64bit-linux

---

## Features

- Tab finishes a command or the name of a file or folder; press it again for the
  next one that fits, or Shift+Tab to go back (Preferences can turn this off);
- Customizable color scheme, pick from 8 colors for the various elements. It auto
  switches to a black/white color scheme for B/W Macs.
- the Delete key (⌦, not Backspace) wipes the line being typed at Termy's
  prompt;
- Page Up and Page Down (or Option with the up and down arrows) scroll back
  through earlier text; Preferences sets how much is kept;
- **File > New Window** (Command-N) opens another terminal, starting at the
  Desktop; it beeps if there isn't enough memory;
- **File > Fill Screen** covers the screen, leaving only the menu bar; choose it
  again to put the window back;
- **File > Save Output...** saves a window's scrollback and screen as a text
  file;

---

### RCS - The AppleScript Interconnect

The [AppleScript manual](docs/applescript.md) has the details, and
[`examples/showcase.applescript`](examples/showcase.applescript) shows it off.

AppleScript, or any program on the same Mac, can have ArLeeTermy run a command
and hand back what it prints:

    tell application "ArLeeTermy"
        do script "info"
    end tell

- The commands run in a window of their own, which keeps its folder and
  selection from one `do script` to the next.
- One command to a line. If a command asks a question, the reply ends with it,
  and the next line or `do script` answers it (`resolution` waits only 10
  seconds).
- `info` sends the full report. In `proc`, send `e`, `q`, `y`, `n` or an arrow
  key (`ASCII character 30` is up, `31` down); `>` marks the chosen row.
- A program can't use `destroy`, `clean`, empty the Trash or use `away`.
- Preferences turns this off, or does it silently, with no window.

As an Apple event it is `misc`/`dosc`, with the text as the direct object of
both the event and the reply.

### Borrowing a window

The files in `addon/` let a program use an ArLeeTermy window as its terminal.
For a Retro68 console program:

- add `addon/termy_client.c`, `termy_console.c` and `termy_line.c` to it;
- link with `-Wl,--wrap=_consolewrite -Wl,--wrap=_consoleread`;
- set `canBackground` and `isHighLevelEventAware` in its `SIZE` resource.

If ArLeeTermy is not running, the program uses its usual console window. A
program that computes for long should call `termy_idle()` often, and
`termy_interrupted()` to see whether Control-C was pressed (see
`addon/termy_client.h`).

---

## System Requirements

- Basilisk68k or Macintosh Computer equipped with a Motorola 68030/68040 CPU, FPU is required.
- System 7.6 recommended as it was the dev platform, basic testing only on 7.0, 7.1, 7.5.3 and 8.1.
- Uses 4MB of System Memory, so a Macintosh with 8MB Minimum is recommended.
- Works in any color mode/resolution.

---

## Building

You need [Retro68](https://github.com/autc04/Retro68) built with Apple's Universal
Interfaces, and CMake.

    cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<Retro68 build>/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
    cmake --build build

The application is `build/ArLeeTermy.bin` (MacBinary).

---

## Portions of code are based on 
- SSHeven by cy384, BSD 2-Clause (`LICENSE`), [ssheven](https://github.com/cy384/ssheven)
- libvterm by cy384, BSD 2-Clause (`LICENSE`)
- Monocypher 4.0.3 by Loup Vaillant and others, BSD 2-Clause or CC0
  (`monocypher/LICENCE.md`), [monocypher](https://github.com/LoupVaillant/Monocypher)

### Designed by nerdistmonk (R.Shaklfrd) and programmed by Claude
