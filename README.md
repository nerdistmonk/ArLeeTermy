# ArLeeTermy - Always follows orders, like a good soldier.

## A WIP Terminal environment for 68k Macintosh. 
### It provides both a terminal and a full command set to operate your MacOS via terminal.

- `go Folder` moves into a folder or disk, `go ..` goes up, `go` returns to the
  Desktop;
- `path` shows where you are and copies it;
- `dex` lists the folder you're in, with kind, size, date and time (`#` marks a
  locked item, `*` a hidden one), and `dex Folder` peeks into another without
  going there;
- `hide` shows or hides hidden files (hidden at launch);
- `find holiday` lists everything with "holiday" in its name, here and in the
  folders inside (on every disk, from the Desktop); Command-period stops it;
- `start Name` opens a file, program or folder, like a double-click (`finder
  Name` does the same);
- `file Name` makes a new file (a SimpleText document, or a Termy script for
  `.sarge`), and `folder Name` a new folder;
- `select Name` picks a file or folder, shown in the prompt wherever you go, and
  `select` alone lets go. Then `rename New Name`, `move` and `copy` (to where you
  are, or `move Folder`) act on it, never replacing anything, and `alias` (or
  `alias Folder`) makes an alias of it, named as the Finder would;
- `type` lists common type and creator codes; `type 1`, `type TEXT ttxt` or
  `type Other File` (copy its codes) change the selected file's, or name the file
  last (`type 1 My Letter`);
- `bless` gives the selected file the codes its name's ending calls for
  (`.txt`, `.jpg`, `.sit` and so on), asking first about a program;
- `lock File` locks or unlocks a file (or plain `lock` for the selected one);
- `ask` shows the selected text file, `tell Some text` adds a line to it, and
  `push Some text` replaces everything in it, asking first if it isn't empty
  (only files of type `TEXT`);
- `trash` puts the selection in the Trash, or with nothing selected offers to
  empty it; `destroy` removes the selection for good;
- `pray Program` (or plain `pray` for the selected one) registers a program and
  its icons with the disk again, for "application could not be found" or a
  blank icon (a restart may be needed to see the icon);
- `clean` empties the Trash, rebuilds the Desktop, tidies memory and restarts,
  after a y/n. Get Info comments are lost, and other programs must be closed;
- `rolodex` saves a phone number and the IP address it is at (for calling
  another Mac, which isn't built yet). Preferences > Calling... sets this Mac's
  own number and security question;
- `control` opens the Control Panels folder;
- `clear` wipes the window;
- Tab finishes a command or the name of a file or folder; press it again for the
  next one that fits, or Shift+Tab to go back (Preferences can turn this off);
- the prompt can have its own color, chosen in Preferences;
- Page Up and Page Down (or Option with the up and down arrows) scroll back
  through earlier text; Preferences sets how much is kept;
- **File > New Window** (Command-N) opens another terminal, starting at the
  Desktop; it beeps if there isn't enough memory;
- **File > Save Output...** saves a window's scrollback and screen as a text
  file;
- on a color screen, text starts out green on black, with folders and headings
  in cyan, programs and commands in yellow and aliases in magenta (Preferences
  changes each of these);
- black-and-white and gray screens get white on black (or black on white, if
  that is what Preferences says);
- `help` lists the commands, and `help mem` (or any other) explains one;
- a sum such as `(2+3)*4` is worked out;
- `depth` lists the colors and grays the screen offers, and `resolution` its
  sizes (needs System 7.5 or Apple's Display Manager); a new size goes back
  after 10 seconds unless you keep it;
- `proc` lists the running programs and the memory each uses: arrows choose one,
  `e` asks it to quit (after checking with you), `q` leaves the list;
- `away` covers the screen with a drifting clock; with a 4-digit code set in
  Preferences, only the code brings the Mac back (a nosy-coworker lock, not
  real security);
- `mem Name` shows and sets how much memory a program opens with, in MB;
- `info` describes this Mac; `e` shows more and `q` leaves;
- `date` shows the date and time, and `shutdown` and `restart` do what they say.

## System Requirements

- Basilisk68k or Macintosh Computer equipped with a Motorola 68030/68040 CPU, FPU is required.
- Uses 4MB of System Memory, so a Macintosh with 8MB Minimum is recommended.
- Works in any color mode/resolution.

## Building

You need [Retro68](https://github.com/autc04/Retro68) built with Apple's Universal
Interfaces, and CMake.

    cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<Retro68 build>/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
    cmake --build build

The application is `build/ArLeeTermy.bin` (MacBinary).

## Using it from another program

### RCS (Remote Command System)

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

## Portions of code are based on 
- SSHeven by cy384, BSD 2-Clause (`LICENSE`), [ssheven](https://github.com/cy384/ssheven)
- libvterm by cy384, BSD 2-Clause (`LICENSE`)
- Monocypher 4.0.3 by Loup Vaillant and others, BSD 2-Clause or CC0
  (`monocypher/LICENCE.md`), [monocypher](https://github.com/LoupVaillant/Monocypher)

### Designed by nerdistmonk (R.Shaklfrd) and programmed by Claude
