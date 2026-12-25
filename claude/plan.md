# ArLeeTermy plan

A Linux-shell-style experience on a 68k Macintosh, in its own terminal window.

The goal further out is to run `nerdistmonk/python68k` (Python 1.5 for classic
MacOS) inside it. Programs in the terminal read and write Mac Roman, the Mac's own
text format, through `shell_input` and `terminal_write`.

ArLeeTermy must work on real 68k Macs as well as emulators.

## Outline

Steps 1, 2 and 3 (connecting other programs) are finished. Step 4 is under way:
see [`completed.md`](completed.md) for what the shell can already do.

4. **Give it a shell:** Linux-style commands, run on the Mac itself. Plan each
   command together before building it.
   - Let the user open new windows.
5. **Polish:** scrollback, name, icon.

The ideas below are nerdistmonk's, mostly in their words.

## Commands still to build

- `help` = displays the command set/controls
- `date` = displays time/date
- `calc` = basic terminal calculator, it's technically always on, just type a math problem (like 4+4, 4*4, 4/4, 4-4, etc)
- `shutdown` = shutdown the mac
- `restart` = restart the mac
- `alias` = make an alias
- `mem` = set a program's memory partition
- `type` = set a file's type/creator codes (details below)
- `find` = find files/folders
- `ask` = a linux cat like thing
- `<` `>` `>>` = that pipe thingy linux can do where you route stuff around?
- `resolution` = select a screen resolution (listed as a 1-0 list of options to pick from)
- `depth` = select a color depth (similar to resolution's layout)
- `proc` = display running programs, show's their cpu/memory usage/activity, a program can be exited/force quited by highlighting it and hitting either e or E (shift+e)
- `away` = locks the macintosh by disabling the mouse and will only answer to the keys set as the mac's locking code (a 4 digit code that is set the first time it is ran). The draft called this `lock`.
- `info` = gives information about this macintosh, software/hardware/etc sort of like inxi does (have a cute ascii rendition of the picasso mac image?)
- `net` = gives network status information?
- `online` = enable networking?
- `offline` = disable networking?
- `print` = Would print a file to a given printer, printers are listed like how resolutions were, it will also print whatever you type into quotes like `print "this stuff"`?
  Print with nothing after it would send the terminals buffer to the printer once the printer is picked.
- `arrange` = cascades windows on screen
- `grid` = tiles windows into a grid on screen (both of these window commands have to keep in mind that macos can do multimonitor)
- `nuke` = closes every running program except termy (if a program isn't closing normally, nuke will force it to quit if normal exit doesn't work)

### `type`

- It works on the selection, or takes a name when nothing is selected.
- `type` on its own lists about the top 20 common codes.
- `type 1 My Letter` uses number 1 from that list; `type TEXT ttxt My Letter`
  gives both codes, and any code is accepted. The name comes last, so spaces need
  no quotes.
- Codes are public facts, like a phonebook. Write our own short list of the ones
  we need, using the Type/Creator Database 3.1 as a reference; don't copy the
  database itself.

## Scripts

- A `.sarge` file is Termy's version of a Linux `.sh`: running it carries out
  its commands in Termy.
- Scripts run with `start`, like anything else: any file ending in `.sarge`.
  Double-clicking one in the Finder should run it too.
- Code for scripts: type `TEXT`, so SimpleText can still edit them, with creator
  `ArLT` (Termy's own, not in the Type/Creator Database 3.1). `file` already
  makes them this way.
- The first time you `start` a script, Termy stamps that code on it, so it
  double-clicks from then on.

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

## Difficulty

First impressions, not yet tested:

- Straightforward: `calc`, `date`, `help`, shutdown/restart, scrollback, saving
  output, green-on-black, clock, serial.
- Moderate: tab completion, `>` and pipes, `resolution`, `depth`, `info`,
  printing, hiding the menu, `edme`, games, telnet, ping/wget.
- Hard or limited: force-quitting a chosen program (System 7 has no call for it),
  per-program CPU use, arranging other programs' windows, a truly secure `away`,
  SSH (slow on 68k).

AppleBridge (MIT, credit Pit Förster if code is borrowed) has code for launching
programs, Apple events between programs, shutdown and restart, polite quit,
listing processes with memory use, MacTCP/Open Transport networking and HTTPS on
68k. Its force-quit trick only ends a frozen program.
