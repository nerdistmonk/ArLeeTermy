# Finished work

What is left to do is in [`plan.md`](plan.md).

## Step 1: make it build

The SSH leftovers are gone and the window echoes typing as a placeholder.
`shell.c` (`shell_input`) is where the shell plugs in.

## Step 2: test it on the emulator

Tested: typing, colours, copy/paste, Preferences, quitting and shutdown with the
app open. Fixed along the way:

- Text selection and copying, including drags that leave the window.
- 256-colour and RGB text was invisible. It is now rounded to the 8 basic colours.
- Accented and other Mac Roman characters showed as the wrong symbol.
- Colour changes in Preferences now apply immediately.
- White border and leftover bits of text at the window edges.

## Step 3.1: connection speed test

A throwaway dummy program sent text to a throwaway copy of ArLeeTermy by Apple
events. No test code is kept. **Verdict: the connection works, but printing is
too slow on a IIci.** Programs must send text in big chunks and rarely wait for
a reply, and ArLeeTermy itself needs speeding up.

Measured with the emulator's speed governor on, Color mode, no AppleBridge:

| Test | IIci, 25 MHz | Quadra 650, 33 MHz |
|---|---|---|
| 256 lines in four 4 KB messages, waiting for each reply | 20 s (13 lines a second) | 5 s (50 lines a second) |
| 256 lines in sixteen 1 KB messages, waiting for each reply | 24 s | 9 s |
| 200 lines, one per message, mostly not waiting | 58 s (3.5 lines a second) | 18 s (11 lines a second) |
| One small message, waiting for the reply | 0.6 s | 0.4 s |

- Where the time went, and the fix, is in "Faster printing" below. The table
  above is from before that fix.

## Faster printing

The time went into recording a redraw for every character, and repainting the
whole screen when anything changed. ArLeeTermy now repaints only the characters
that changed, and slides text up when it scrolls (not when the window is partly
covered or text is selected). The new code is in `damage.c`. libvterm's own
scroll batching (`VTERM_DAMAGE_SCROLL`) is not used: it can leave stale text.

Measured on a IIci at 25 MHz, governor on, Color mode, calling the terminal
directly and repainting after each write:

| Test | Before | After |
|---|---|---|
| 40 typed characters | 11 s | 2 s |
| 40 lines, one at a time | 74 s | 12 s |
| 256 lines in four 4 KB blocks | 24 s | 13 s |

The connection tests above have not been run again, so the advice to send big
blocks and rarely wait for a reply still stands.

Checked: 100,000 random inputs on a Linux host left no stale text, and on the
emulator 24 cases looked the same, pixel for pixel, as a full repaint. The test
code is not kept. Not tried on a physical Mac.

## Step 3.2: second window

ArLeeTermy can run more than one terminal window. Each has its own screen,
cursor and selection; Preferences apply to all. Closing one leaves the others,
closing the last quits. The first click on a background window only brings it
forward.

Nothing opens a second window yet (the add-on will). Tested on the emulator with
a throwaway build that opened two.

## Step 3.3: other programs

A program such as `python68k` stays a separate application and uses its own
ArLeeTermy window. The two pass text by Apple events
(`addon/termy_protocol.h`). The add-on in `addon/` takes over a Retro68
program's console; without a running ArLeeTermy the old console window appears.

- The program does its own line editing: Return, Backspace, Tab (shown as four
  spaces), Control-C and Control-D for end of input. No arrow keys or history.
- A finished program's window stays, marked `[finished]`.
- Closing the window, or quitting ArLeeTermy, ends the program.
- Output is sent in chunks of up to 4 KB.

Tested on the emulated Quadra, unthrottled, with a throwaway program and with
`python68k`, including closing an endless loop's window and Shut Down while
printing. Not tested at real speed or on a physical Mac.

## Step 4: `go` and `path`

The shell has its first two commands. Each shell command is planned with
nerdistmonk before it is built.

- `go Games`: a folder here, otherwise a disk. `go Games:` forces the disk.
- `go untitled:Apps`: longer routes, so a pasted `path` works.
- `go ..`: up one, ending at the Desktop. `go` alone: the Desktop, which holds the
  disks, the Trash and what is on the desktop.
- Spaces need no quotes, capitals don't matter, aliases of folders are followed.
- `path`: shows the full Mac path and copies it.

The prompt shows only the folder's name (`Games>`), and a new window starts at
the Desktop. Control-C drops the line being typed. The code is in `places.c` and
`shell.c`. Tested on the emulated Quadra, unthrottled.

`start` runs a real Mac program, so program names never clash with built-in
commands.

## Step 4: `start`

`start Read Me` opens a file, program, folder or disk the way a double-click
would, by asking the Finder (its "open selection" Apple event). The Finder
comes forward and does its own complaining if nothing can open a file. Names are
found as `go` finds folders, a file here coming before a disk. Tested on the
emulated Quadra with a document, an unknown file type, a program, a folder, a
disk and the Trash.

## Step 4: `dex` and `hide`

`dex` lists the shell's folder, one item per line: name, kind, size (none for
folders, adding them up is too slow), and modification date and time in the Mac's
own format. There are no icons, for the sake of a 68030. `dex Games` peeks into a
folder without going there, finding it as `go` would.

- Folders come first, folder aliases among them, then files; each A to Z.
- Folders are bold blue, programs green, documents plain, aliases italic purple.
- `#` marks a locked item and `*` a hidden one.
- The Desktop lists the disks, the Trash and what is on the desktop.
- Document kinds ("SimpleText document") come from the Desktop database.

`hide` shows or hides hidden files. They are hidden at launch.

Black-and-white (Fastest) mode now draws bold and italic too. The code is in
`dex.c`. Tested on the emulated Quadra, unthrottled, in color and Fastest modes.
Not tested at real speed, on System 7.1 or 8.1, or on a physical Mac.

## Step 4: `clear`, `control`, `finder` and `lock`

- `clear` wipes the window and puts the prompt at the top.
- `control` opens the Control Panels folder in the Finder.
- `finder` is another name for `start`.
- `lock My Letter` turns a file's lock on or off and says which it is now.
  Folders and disks can't be locked this way.

Tested on the emulated Quadra, unthrottled.

## Step 4: `file` and `folder`

These replace the early draft's single `new` command.

`file Name` and `folder Name` make things in the shell's folder; on the Desktop
that means the startup disk's desktop. `file` makes a SimpleText document, or for
a name ending in `.sarge` a Termy script (scripts don't run yet). Neither
replaces anything that exists. Tested on the emulated Quadra, unthrottled.

## Step 4: `select`, `rename`, `move` and `copy`

`select Name` holds a file or folder, shown in the prompt, until `select` alone
lets go. It stays wherever the shell goes, and each window has its own. Disks,
the System Folder, the Desktop Folder and the Trash can't be selected. If the
item is moved or removed outside the shell, the selection is dropped.

- `rename New Name` renames it.
- `move` and `copy` bring it to the current folder; `move Games` sends it there.
- Nothing is replaced without asking: if the name is taken, `move` and `copy`
  ask y/n, and on a yes the old item goes to the Trash first. Programs and
  callers may answer. `copy` first checks there is room.
- `move` to another disk copies, compares both forks byte for byte, and only then
  removes the original. It refuses beforehand if the disk is locked or a file is
  open. (The comparison skips the reserved part of a resource fork, where the Mac
  notes the file's name.)
- A copy that stops leaves the original alone, and an unfinished folder behind.
- "Desktop" and "Trash" mean the ones on the selected item's disk.
- `lock` with something selected toggles that file.
- `xerox` copies all of the current folder, hidden items too, after a y/n showing
  their number and size: alone as `Name copy` beside them, or into another
  folder, skipping names taken there. It leaves a disk's desktop files and the
  Mac's own folders. Refused on the Desktop.

The code is in `fileops.c`. Tested on the emulated Quadra, unthrottled,
including copies of a program and a folder tree, to the same disk and another.
Kept: type and creator, both forks, dates, lock, hidden and alias flags, and Get
Info comments. An alias still opened its original after a rename and move, and a
copied alias worked.
Not tried: labels, folder comments, moving from a locked disk or with a file open,
or very large folders. Names with unusual characters were kept.

At the shell's prompt Option types the Mac's symbols (`ƒ`, `•`). Inside running
programs it still works as a terminal's Alt key.

## Step 4: `trash` and `destroy`

- `trash` puts the selection in its disk's Trash, asking y/n first only if it is a
  folder with things in it. Locked items go too. A name already in the Trash gets
  a number, as in the Finder.
- `trash` with nothing selected offers to empty the Trash of every disk. Locked
  and open files stay.
- `destroy` removes the selection for good. It always asks, only `yes` goes
  ahead, and it refuses anything holding a locked file.

Tested on the emulated Quadra, unthrottled. Not tried: open files, locked disks,
or a shared disk's Trash.

## Step 4: `help`, `calc`, `date`, `shutdown` and `restart`

- `help` lists each command with a short description on one screen, and
  `help mem` (or any other) explains that one with examples. The text is in
  `help.c`; a new command needs an entry there.
- A line of numbers is a sum: `+ - * /`, brackets and decimals. `calc` in front
  is allowed. The code is in `calc.c`.
- `date` shows the date and time in the Mac's own wording.
- `shutdown` and `restart` don't ask first. They send the Finder's Shut Down and
  Restart, so open programs can still ask to save.

The build uses the FPU: `-m68020 -m68881` is given to both the compiler and the
linker. Tested on the emulated Quadra, unthrottled.

## Step 4: `alias`

- `alias` makes an alias of the selection in the current folder; `alias Games`
  makes it in Games. Places are read as `move` and `copy` read them.
- Named as the Finder does: "Name alias", numbered if that is taken.
- Aliasing an alias copies it, so it still points at the original.
- Custom icons are not carried over to the alias.

Tested on the emulated Quadra, unthrottled, with a document, a folder, a program
and an alias. Not tried: another disk, a locked disk, or a shared disk.

## Step 4: `find`

- `find holiday photo` lists every file, folder and disk with those words, as
  written, anywhere in its name. Capitals are ignored.
- It looks in the current folder and everything inside; from the Desktop, every
  disk. Each result is printed with its folder path as it is found.
- Aliases are listed but never followed, so they can't cause a loop. Folders are
  searched at most 64 deep.
- Hidden items follow `hide`; the Desktop and Trash are always searched.
- Command-period stops it. Other programs wait while it searches, and other
  typing is thrown away.

The code is in `find.c`. Tested on the emulated Quadra, unthrottled. Not tried:
speed with the governor on, or a shared disk.

## Step 4: `type`

A file's type code says what it is, its creator code what opens it. Changing
them leaves the contents alone.

- `type` lists 20 common codes, showing the selected file's codes first.
- With a file selected: `type 8` uses a number from the list, `type TEXT ttxt`
  gives both codes, and `type Folder:Other` offers to copy another file's codes,
  asking y/n. It warns if the two names' extensions differ.
- With nothing selected the name comes last: `type 8 My Picture`.
- The old codes are shown after a change, so they can be put back.
- The Finder is told to redraw the file's icon, so no desktop rebuild is needed.
- Folders, disks and aliases are refused.

This helps a document that lost its codes. It can't restore a program or font
that lost its resource fork.

The code is in `filetype.c`. Tested on the emulated Quadra, unthrottled. A text
file retyped as JPEG was refused by SimpleText, and opened intact once retyped
back. Not tried: a shared disk.

## Scrollback

- Page Up and Page Down, or Option-Up and Option-Down, scroll a screen at a time.
  Typing or pasting comes back to the bottom; `clear` wipes the history.
- Preferences keeps 100, 500 (the default), 1000 or 2000 lines per window.
- History is limited to 2 MB for all windows together; past that, a window drops
  its oldest lines. Termy's memory partition is now 4 MB.
- Text scrolled back to can be selected and copied, one screen at a time.
- Programs no longer receive Page Up, Page Down, Option-Up or Option-Down.

The code is in `scrollback.c` and `console.c`. Tested on the emulated Quadra,
unthrottled, in Color mode. Not tried: Monochrome mode, several full windows, or
speed with the governor on.

## New windows

- File > New Window, or Command-N, opens another terminal starting at the
  Desktop, with its own folder, selection and history.
- libvterm crashes if memory runs out, so ArLeeTermy beeps instead of opening a
  window, or making one bigger, when memory is low (about 35 windows of 80 by
  24 fit). Scrollback now also leaves 512 KB spare.
- The cascade starts again at the top before a window would leave the screen.

Tested on the emulated Quadra, unthrottled, at 800 by 600 and 9 point.

## libvterm: warnings and eight bugs

libvterm now builds with the same warning checks as the rest, without
warnings. Fixed, each first shown happening in ArLeeTermy:

- a cursor saved before the window shrank was restored outside it;
- a scroll area set before the window shrank led to a negative-length copy;
- more than 16 numbers in one escape code overran a list (crashed the emulator);
- huge numbers in codes and titles overflowed;
- a status request holding an accented letter did invalid arithmetic;
- a left margin past the last column put the cursor off screen;
- erasing, and scrolling, past the middle of a double-width line.

Tested on the emulated Quadra, unthrottled. Not tried on a physical Mac.

## Window titles

- A title arriving in pieces, as happens in long output, was cut off or blank.
  It is now collected and set once complete.
- Esc followed by a control character inside a title made libvterm report a
  length of about a billion, filling the title bar with junk.

Both shown on the emulated Quadra before fixing and checked there after.

## Green on black, and saving output

- A new setup on a color screen with 16 or more colors starts green on black,
  and any other screen white on black.
- While a window is on a black-and-white or gray screen, saved colors other
  than black and white are shown as white on black. Preferences are not
  changed, so the colors return with a color screen. The `depth` command must
  have all windows repainted after switching.
- Preferences picks the color of folders and headings (cyan), programs and
  command names (yellow) and aliases (magenta). Text already on screen keeps the
  color it was printed in. Programs using a window choose their own colors.
- File > Save Output writes the scrollback and screen to a SimpleText document,
  joining wrapped lines and leaving off blank space at the ends.

Tested on the emulated Quadra in color, unthrottled. Not tried on a gray or
black-and-white screen, or a physical Mac.

Names in messages (created, moved, locked, `mem` and so on) are colored by
kind, as `dex` colors them. Errors and the prompt are left as they were.

## Tab completion

- At the start of a line Tab finishes a command; after one, a name. Pressed
  again it steps to the next that fits, and Shift+Tab steps back.
- Only what suits the command is offered: folders and disks for `go`, `dex`,
  `move`, `copy` and `alias`; files for `lock` and `type`; no disks for
  `select`; anything for `start`.
- Names come in "dex" order, hidden ones only when `hide` has shown them, and
  may follow a route such as `untitled:`.
- Programs using a window get Tab as before.
- Preferences can turn completion off (Tab then spaces), and give the prompt its
  own color. It starts the same as the text.

Tested on the emulated Quadra, unthrottled. Not tried on a physical Mac, or in
very large folders.

## depth and resolution

- Both list choices with numbers for the screen holding most of the window;
  Return cancels. `depth` switches at once.
- `resolution` asks "Keep this?" and goes back after 10 seconds, or on any
  answer but yes, Control-C, closing that window or quitting. Only sizes the
  monitor calls safe are listed. It needs Display Manager 2.0 (System 7.5);
  without it, it says so.
- Termy repaints the screen after switching, and brings its windows back onto a
  smaller screen. The code is in `monitor.c`.

Tested on the emulated Quadra (640 x 480 and 800 x 600), unthrottled. Not tried
with two monitors, without the Display Manager, or on a physical Mac.

## proc

- Lists every running program, background helpers included, with memory used and
  given, then the Mac's free memory. It updates every two seconds.
- `e` asks "Quit it? (y/n)", warning if it is a background helper, then sends a
  polite quit, so the program can still ask to save. If it is still open after
  five seconds, Termy says how to get to it.
- Termy and the Finder are protected. Anything else can be quit, helpers too.
- No CPU column: in a test, the Mac counted a program's waiting as time used.
- No force quit: System 7 gives programs no call that ends another one.
- The code is in `procs.c`.

Tested on the emulated Quadra in color, unthrottled. Not tried on a gray or
black-and-white screen, with a frozen program, or on a physical Mac.

## info

- Shows the computer, System, processor, memory, startup disk and main screen.
- `e` adds every disk and screen, virtual memory and 32-bit addressing,
  QuickDraw, QuickTime and AppleScript versions, TCP/IP, IP address and
  AppleTalk, sound and serial ports. `q` leaves; the report stays in the window.
- The IP address is only asked for when networking is already running (Open
  Transport loaded, or MacTCP's driver open), so it cannot start a connection.
- The computer's name comes from a list of 68030 and 68040 models in `info.c`, since System
  7.6's own says only "Macintosh"; it is the fallback for unknown IDs.
- No picture, by choice. The code is in `info.c`.

Tested on the emulated Quadra. Not tried with two monitors, with MacTCP, without
QuickTime or AppleScript, or on a physical Mac.

## away

- Blacks out every monitor and hides the pointer. A clock and date drift around
  in the text color (white if that would not show).
- With a code set in Preferences (4 digits), typing or clicking shows four boxes
  that fill with dots. A wrong code shakes and clears, Delete takes back a digit,
  Escape or 8 seconds of nothing hides the boxes.
- With no code it is a screensaver: any key or click wakes it.
- It is not real security. A restart gets past it, and so does
  Command-Option-Escape: the Force Quit box names whichever program had the
  processor at that moment, and in testing that was often Termy.
- The menu bar is painted over, not hidden, so a force quit leaves nothing
  broken. The code is in `away.c`, and is saved unhidden in the Preferences.

Tested on the emulated Quadra in color, unthrottled. Not tried with two monitors,
on a gray or black-and-white screen, or on a physical Mac.

## mem

- `mem Name`, or `mem` after `select`, shows the memory a program opens with and
  its maker's suggestion, then asks for a new size in whole MB, 1 to 512.
  Return leaves it.
- The number becomes both Get Info's minimum and preferred sizes, so the program
  gets exactly that or does not open. It takes effect next time it opens.
- A size under the maker's minimum, or over the Mac's memory, is confirmed first.
- Running programs, locked files and disks, and files without a memory setting
  are refused. An alias changes its program.
- The maker's setting (`SIZE` -1) is kept; `mem` writes `SIZE` 0 and 1, as Get
  Info does. The code is in `mem.c`.

Tested on the emulated Quadra: Get Info showed the new sizes and the program
opened with that much. Not tried on a locked disk or a physical Mac.

## Version 1.0

- The icon is a sergeant major's stripes around a star, in `appicon.r`.
- `.sarge` scripts show a page carrying the same stripes and star, in
  `scripticon.r`.
- **About ArLeeTermy** draws it at four times the size, with the version, the
  memory in use and the GitHub address. ssheven is still credited in Get Info.

## Commands from other programs

- `do script` (`misc`/`dosc`) runs its text in a window titled "other
  programs", and replies with what was printed, without the escape codes. An
  `aete` resource lets AppleScript use the words.
- Each window is its own shell, so this one keeps its folder and selection.
  Closing it starts afresh.
- A program can't `destroy`, empty the Trash, use `away`, or say yes to a
  question a person was asked about destroying or emptying. Nothing runs while
  the Mac is away.
- In `proc`, a whole word leaves the list and runs as a command, so that its
  letters can't quit anything.
- On by default. Preferences (now wider) turns it off or silent.
- Commands wait while Preferences or the About box is open.
- The code is in `remote.c` and `shell_remote` in `shell.c`.

Tested on the emulated Quadra with AppleScript in Script Editor and with events
sent by AppleBridge. Not tried: a compact Mac's screen, a black-and-white or gray
screen, or a physical Mac.

## ask, tell and push

- `ask` shows the selected text file, `tell text` adds a line to it, and
  `push text` replaces what is in it, asking y/n first unless it is empty.
  With no text, `tell` adds a blank line and `push` empties the file.
- Only files of type `TEXT`, whatever their names.
- `tell` ends lines as the file already does (Mac or PC). `ask` shows control
  codes as `?`; Command-period stops a long file.
- A program may answer y to `push`.
- The code is in `textfile.c` and `shell.c`.

Tested on the emulated Quadra: locked and open files, folders, programs, a
3000-line PC file and `do script`. The file handling was fuzzed on Linux with
ASan and UBSan. Not tried on a full or locked disk, or a physical Mac.

## clean

- A y/n warning, then: empties the Trash, rebuilds the Desktop, tidies memory,
  flushes the disks and restarts after 5 seconds.
- Stops if another program is open (the Finder and background ones aside).
- The Desktop is rebuilt by moving `Desktop DB`, `Desktop DF` and `Desktop` to
  the Trash of each local, unlocked disk, only if the system made them. The old
  ones stay there until the Trash is next emptied. Get Info comments are lost.
  The idea comes from Daniel Muller's Trash•Desktop; the code is our own.
- No search for PC junk files (too slow); temporary files are left alone.
- Only a person can run it or say yes to it.
- The code is in `shell.c` and `fileops.c`.

Tested on the emulated Quadra with one and two disks. Not tried with a locked
or shared disk, or a physical Mac.

## bless

- Gives the selected file the type and creator codes its name's ending calls
  for: txt, text, sarge, htm, html, pdf, doc, xls, cwk, pict, pct, jpg, jpeg,
  gif, png, bmp, mov, mpg, mpeg, aif, aiff, wav, mp3, mid, midi, sit, zip, img.
  Capitals don't matter.
- A file marked as a program, control panel or extension asks y/n first; a
  `do script` program may answer y.
- Like `type`, it also works on a locked file, since only the codes change.
- The code is in `shell.c` and `filetype.c`.

Tested on the emulated Quadra through `do script`. Not tried on a physical Mac.

## CCS calls

CCS (Collect Calling System) is remote control of one Mac from another over
TCP/IP: our own simple take on SSH, carrying what RCS does. Off by default;
internet use isn't blocked.

- "Dial" the other Mac with a 7-digit number, like a phone number. `rolodex`
  saves number and IP address pairs; entering a saved number offers to delete
  it.
- A key exchange, so a recorded session can't be used to guess the number, then
  ChaCha20 with a tamper check, using Monocypher (BSD/CC0). Timed on an emulated
  25 MHz IIci: 1.1s per key-exchange step (about 2s to connect), 6ms to scramble
  a line, 0.1s for 4K.
- Then a security question and answer, set in Preferences with the Mac's own
  number; `answer` refuses until they are set. Capitals in the answer don't
  matter. A wrong answer hangs up at once. A wrong answer, or a third wrong
  number, also ends `answer`, so it can't be retried. It stays on after a normal
  hang-up.
- Two-player: the receiving Mac's window stays usable, under a red bar saying
  `Waiting for phone call`, then the caller's number and elapsed time. Both
  control the same window, folder and selection. A caller joining mid-command
  sees it from there on. The caller's line appears all at once on Return.
- While a `destroy`, `clean` or empty-Trash question is up, only the receiving
  Mac can answer it; the caller is told `Waiting for them to answer`.
- As with RCS, a caller can't use `destroy`, `clean` or empty the Trash, nor
  `start` or `finder`, so can't launch programs or run scripts. Scripts stay on
  their own Mac, and a script can't `dial`.
- No time limit on commands sent over the line: if it dies mid-command, the
  caller presses Control-C to give up.
- `answer`, `dial` and `hangup` run over MacTCP (or Open Transport standing in
  for it), TCP port 5555. One call at a time.
- Each sealed record from `call.c` starts with a letter saying what it is; the
  list is at the top of `ccs.c`.
- Randomness for the keys comes from the microsecond timing of events, mixed
  into a seed kept in Preferences as "ArLeeTermy Seed". A first run on a fresh
  Mac has the least to go on.
- Each end says "still here" every 20s; the answerer drops a caller silent for
  90s. A caller has 2 minutes to answer the question.
- A long command on the answering Mac holds up the line until it finishes.
- The code is in `ccs.c`, `line.c`, `entropy.c`, `call.c` and `shell.c`.

Tested on the emulated Quadra against a Linux stand-in for the other Mac (built
from `call.c`), both calling and answering, and then between two emulated Macs,
each with its own disk and emulator config: the second had `redir
tcp:5555::5555`, a copy of AppleBridge's prefs with `TCPPORT=9002`, and its own
server (`APPLEBRIDGE_DAEMON_PORT=9002 APPLEBRIDGE_CTRL_PORT=9003`).

## ccs, the Linux client

- `linux/` builds `ccs`, designed with nerdistmonk: call only, a prompt of its
  own, and after `dial` the Mac's commands. It never changes local files; `go`,
  `dex` and `select` only look.
- It shares `call.c`, `rolodex.c`, `telexhead.c` and Monocypher with the Mac.
  `linux/phone.c` is the calling half of `ccs.c`, so change both together. The
  endings table in `linux/files.c` copies the one in `filetype.c`.
- `linux/edit.c` is its own line editor, for Tab as `shell_tab()` does it. A
  call sends no Mac names, so during one only `telex File` completes. Checked on
  a simulated screen (pyte), wrapping included, and on a live call.
- Tested against Termy 1.2 on the emulated Quadra (port 5555 forwarded with
  `redir tcp:5555::5555`), with ASan and UBSan: dial, commands, telex both ways,
  a program there and back as MacBinary, text conversion, spike, ping, wrong
  number, Control-C while connecting. Not tried: wrong answer, a full disk, a
  physical network.

## telex

- `telex 555-5555` sends the selected file to a Mac running `answer`. It arrives
  in a `Telex` folder on the receiver's Desktop, never overwriting anything.
  During a call, plain `telex` fetches the other Mac's selected file.
- A call only to send a file is an ordinary call that sends the file instead of
  lines, then hangs up. The extra record letters are listed in `ccs.c`.
- `telex.c` reads and writes both forks and the Finder info; `telexhead.c` checks
  what arrives. A file that doesn't finish is removed.
- Tested between the two emulated Macs: a text file, a 352K program (all its
  resources matched), both directions, a repeated name, a folder, and an 8MB file
  cancelled partway. That last one reports "The line went dead" on the receiver,
  not "They hung up".

## spike

- `spike 555-5555`, or `spike` during a call, closes the door for good: after
  the security question, the other Mac's Termy just closes, and the caller sees
  `SPIKE SENT - I AM INVINCIBLE!`
- A caller's `spike` makes the answering ArLeeTermy quit without asking about
  anything, even with a question or script waiting. Scripts and other programs
  can't send one.
- Tested between the two emulated Macs: from outside a call, and during one with
  a `destroy` question waiting (nothing was destroyed).

## ping

- `ping 555-0199` (address from the rolodex) or `ping 10.0.0.5` repeats each
  second until `q`, then tallies, such as `10 sent, 9 answered`.
- MacTCP's ICMP echo (Open Transport stands in for it). No reply after about 2
  seconds counts as none.
- MacTCP reports success when an ICMP error message comes back too, so only data
  starting with what was sent counts as a reply.
- Scripts wait for `q`, as with `clock`; other programs can't use it.
- Tested on the emulated Quadra: answered, unanswered, a rolodex number, inside
  a script, and quitting mid-ping. Not tried from a caller during a call.

## .sarge scripts

A `.sarge` file is Termy's version of a Linux `.sh`, designed with
nerdistmonk. It runs with `start` or a double-click. It is type `TEXT`, so
SimpleText can edit it, with creator `ArLT`; `file` makes it that way, and
`start` stamps one made elsewhere.

His example:

```
$sarge
# Comments start with #. The line above confirms this is a sarge script.
select example file.text
move Apps:Docs
select Apps
destroy
$yes
# A bang answers only if the question comes up; otherwise it is skipped.
$end
```

- `$sarge` is the first line, `$end` ends the script.
- Answer bangs: `$y`/`$yes`, `$n`/`$no`, and `$e`, `$q` for the keys of `proc`
  and `info`. `destroy` needs `$yes`. A bang fires only if Termy is asking, and
  is one whole answer, not typed letters. With no bang, the person is asked.
- `$1`, `$2`… pick a number (`mem`, `depth`, `resolution`).
- Other bangs: `$say text`, `$pause`, `$wait 5` (seconds), `$beep` and `$stop`.
- It shows only results, not the commands.
- It carries on after errors unless `$stop` is in force, which covers the lines
  below it, including scripts they start. A second script's own `$stop` ends
  only that script. Answering no to a question is not a failure.
- Control-C stops everything; anything already done stays done.
- `do script` can't use a script to get round what a program can't do.
- A script leaves the folder and selection as it found them, and a
  double-clicked one runs in its own folder.
- Limits: 32K a script, 8 scripts inside one another.
- `do script` runs one straight through; `$pause` is skipped. Commands that only
  a person may use still refuse inside it.
- The code is in `sarge.c` (reading), `script.c` (running) and `shell.c`.

Tested on the emulated Quadra, both through `do script` and by hand, including
double-click and Control-C. The reader was fuzzed on Linux with ASan and UBSan.
`$e` answering `proc`'s "Quit it?" was not tried. Not tried on a physical Mac.

## clock

- Big block digits (12-hour, with seconds) in a box, the date and AM/PM in a
  smaller one underneath. `q` or Control-C leaves; the text comes back.
- The boxes are dim on odd seconds. On a pure black-and-white screen they stay
  solid.
- In color: green numbers, white colons, yellow date, cyan boxes. Otherwise,
  and in the fast display mode, everything is in the text color.
- It is scaled to the window and follows resizing. Only a person can run it.
- It is drawn off screen, not as text, because the terminal has only the eight
  basic colors and so no darker shade.
- The code is in `clock.c`, `console.c` and `shell.c`.

Tested on the emulated Quadra in millions of colors, 4 grays and black and
white. Not tried on a physical Mac.

## saveme

- `select` a file, then `saveme`. New files go beside it; nothing is replaced
  and the original is only read.
- `Name.txt`: the data as it is if it's all text, otherwise its readable
  stretches, skipping what looks like packed data (pictures, sound). Not made
  for programs, control panels or extensions.
- A resource fork that has been thrown away (a file passed through Linux bare)
  can't be brought back, so a 68k program in that state is gone.
- `Name saved`: a file of the same type and creator with every resource the map
  still leads to, and the data. Made only if a resource could be saved.
- The damaged resource fork is read byte by byte, not through the Resource
  Manager, which can crash on it. Parts of the disk that can't be read are
  skipped.
- There are no checksums, so a resource whose contents are wrong but whose size
  makes sense is kept as it is. No promise that a rescued program runs.
- The code is in `saveme.c`, `salvage.c` and `shell.c`.

Tested on the emulated Quadra: a damaged text file, and a SimpleText with two
resources wrecked (159 saved, and the copy ran). The map and text readers were
fuzzed on Linux with ASan and UBSan. Not tried with a bad disk block or a
physical Mac.

## pray

- Takes the selection, or a name or path. Programs only; no y/n, as it only
  repairs.
- Tells the disk's Desktop database where the program is, and adds the icons its
  `BNDL` and `FREF` resources list. The program itself is not changed.
- Opening documents and their icons are fixed at once. (The Finder draws a
  running program's icon as a shaded outline; that is not a fault.)
- The code is in `pray.c`, `bundle.c` and `shell.c`.

Tested on the emulated Quadra with a program the Finder had never seen: its
document gave "could not find the application program" before `pray` and opened
after. The bundle reader was fuzzed on Linux with ASan and UBSan. Not tried on a
physical Mac.
