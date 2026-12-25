# Step 4 design: the shell

nerdistmonk's early draft, in their words. The part under "Tech" is speculative.

## Command set

- `go` = change directory
- `dex` = list directory contents with icons and colors
- `copy` = copy file/folder (example: `copy "filename" "destination"`)
- `move` = move file/folder
- `trash` = trashcan file/folder (asks for confirmation if the folder is full)
- `destroy` = outright destroys file/folder (asks for confirmation every time)
- `rename` = rename file/folder
- `shutdown` = shutdown the mac
- `restart` = restart the mac
- `resolution` = select a screen resolution (listed as a 1-0 list of options to pick from)
- `depth` = select a color depth (similar to resolution's layout)
- `start` = start a given (program), terminal is free'd up to use after it starts
- `new` = offers two choices, new file or new folder, depending on extension, a creator code is set
- `date` = displays time/date
- `help` = displays the command set/controls
- `calc` = basic terminal calculator, it's technically always on, just type a math problem (like 4+4, 4*4, 4/4, 4-4, etc)
- `ask` = a linux cat like thing
- `<` `>` `>>` = that pipe thingy linux can do where you route stuff around?
- `proc` = display running programs, show's their cpu/memory usage/activity, a program can be exited/force quited by highlighting it and hitting either e or E (shift+e)
- `lock` = locks the macintosh by disabling the mouse and will only answer to the keys set as the mac's locking code (a 4 digit code that is set the first time lock is ran)
- `info` = gives information about this macintosh, software/hardware/etc sort of like inxi does (have a cute ascii rendition of the picasso mac image?)
- `net` = gives network status information?
- `print` = Would print a file to a given printer, printers are listed like how resolutions were, it will also print whatever you type into quotes like `print "this stuff"`?
  Print with nothing after it would send the terminals buffer to the printer once the printer is picked.
- `arrange` = cascades windows on screen
- `grid` = tiles windows into a grid on screen (both of these window commands have to keep in mind that macos can do multimonitor)
- `nuke` = closes every running program except termy (if a program isn't closing normally, nuke will force it to quit if normal exit doesn't work)

## Added later

- `trash` asks (y/n) only for a folder with things in it. `destroy` always asks,
  and only `yes` goes ahead; any other answer cancels. Both act on the selection.
- `trash` takes locked items, as the Mac does; `destroy` refuses them. `trash`
  with nothing selected offers to empty the Trash.
- `select Name` = pick a file or folder; `rename`, `move`, `copy`, `trash` and
  the like then act only on it (`rename New Name.txt`).
- `select` on its own lets go. The selection stays wherever you `go`, and the
  prompt shows it, so `move` or `copy` by itself brings it to where you are.
- Only `move` and `copy` also take a destination (`move Games`).
- `lock` and `type` work on the selection, or still take a name when nothing is
  selected.
- `file Name` = make a new file, its extension setting the codes; `folder Name` =
  make a new folder. Both replace the draft's `new`.
- `file` makes a SimpleText document when there is no extension, or one Termy
  doesn't know.
- `alias` = make an alias
- `lock` = turn a file's lock on or off, straight from the prompt, and say which
  it is now
- `mem` = set a program's memory partition
- `type` = set a file's type/creator codes, picked from a list of known codes
- The draft's `lock` (locking the Mac) is now called `away`.
- `hide` = show or stop showing hidden files (hidden at launch)
- `dex` is a detailed text list without icons (too slow on a 68030)
- `clear` = clear the buffer
- `online` = enable networking?
- `offline` = disable networking?
- `find` = find files/folders

### Common shortcuts

- `control` = open the Control Panels folder
- `finder` = alias for `start`

### Scripts

- A `.sarge` file is Termy's version of a Linux `.sh`: running it carries out
  its commands in Termy.
- Scripts run with `start`, like anything else: any file ending in `.sarge`.
  Double-clicking one in the Finder should run it too, so it needs Termy's
  creator code.
- Code for scripts: type `TEXT`, so SimpleText can still edit them, with creator
  `ArLT` (Termy's own, not in the Type/Creator Database 3.1).
- The first time you `start` a script, Termy stamps that code on it, so it
  double-clicks from then on.

### Codes for `type`

- Codes are public facts, like a phonebook. Write our own short list of the ones
  we need, using the Type/Creator Database 3.1 as a reference; don't copy the
  database itself.
- `type` accepts any code you give it. Run by itself, it lists about the top 20
  common ones.
- `type 1 My Letter` uses number 1 from that list; `type TEXT ttxt My Letter`
  gives both codes. The name comes last, so spaces need no quotes.

## Behavior

- Default color scheme black background/green text
  (But I want the terminal to use an array of colors for it's texts when internal commands are ran since i like color)
- We should have tab autocompletion too if it's not too hard,
- page up/page down scroll terminal output, with a setting for how much output is kept (defaults to 500 assuming it isn't too memory hungry)
- Fullscreen toggle in the menu (the menu shows at the top of the screen, have it hide if the mouse isn't up there if that's not complicated to do)
- Save output to text = menu option that saves entire terminal buffer to a text file
- Print = it's the menu version of the print buffer command
- The delete key would wipe the entire line in the prompt, backspace is backspace. (assuming this doesn't conflict with python)

## Tech (this stuff is speculative since idk if it's even possible)

- ncurses
- chime/beep
- edme = (our in house variant of nano)
- clock = (maybe we can port ttyclock?)
- bsdgames ported into it?
- basic = drops into an apple II basic type experience?
- telnet/ssh maybe? idk, i hate messing with networking/security.
- serial support? i have no idea what this would entail
- sftp client?
- ping/netstat/whois/etc?
- wget/curl?

## Notes since the draft

- `go` and `start` are built, with `path` (not in the draft); see
  [`completed.md`](completed.md). Plan each command together before building it.
- `start` runs a real Mac program, so program names never clash with built-in
  commands.

First impressions of difficulty, not yet tested:

- Straightforward: file commands, `start`, `calc`, `date`, `help`,
  shutdown/restart, scrollback, saving output, green-on-black, clock, serial.
- Moderate: tab completion, `>` and pipes, `resolution`, `depth`, `info`,
  printing, real icons in `dex`, hiding the menu, `edme`, games, telnet,
  ping/wget.
- Hard or limited: force-quitting a chosen program (System 7 has no call for it),
  per-program CPU use, arranging other programs' windows, a truly secure `lock`,
  SSH (slow on 68k).

AppleBridge (MIT, credit Pit Förster if code is borrowed) has code for launching
programs, Apple events between programs, shutdown and restart, polite quit,
listing processes with memory use, MacTCP/Open Transport networking and HTTPS on
68k. Its force-quit trick only ends a frozen program.
