# ArLeeTermy plan

A Linux-shell-style experience on a 68k Macintosh, in its own terminal window.

A prototype of `nerdistmonk/python68k` (Python 1.5 for classic MacOS) already
runs inside it, through the add-on in `addon/`. Programs in the terminal read and
write Mac Roman, the Mac's own text format, through `shell_input` and
`terminal_write`.

ArLeeTermy must work on real 68k Macs as well as emulators.

## Outline

Steps 1, 2 and 3 (connecting other programs) are finished. Step 4 is under way:
see [`completed.md`](completed.md) for what the shell can already do.

4. **Give it a shell:** Linux-style commands, run on the Mac itself. Plan each
   command together before building it.
5. **Polish:** name, icon.

The ideas below are nerdistmonk's, mostly in their words.

## Commands still to build

- `online` = enable networking?
- `offline` = disable networking?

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

### Script format (being designed with nerdistmonk, not built)

His example, which shows the idea:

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
- Answer bangs: `$y`, `$n`, and `$e`, `$q` for the keys of `proc` (`e` quit a
  program, `q` leave) and `info` (`e` more, `q` leave). A bang fires only if
  Termy is asking, so no stray lines run as commands.
- `destroy` acts on the selection only, so `select` comes first.

Proposed, waiting for his answer:

- `$y` and `$yes` mean the same, as do `$n` and `$no`, except that `destroy`
  needs `$yes`, matching the full `yes` a person types.

Still to discuss:

- A question comes up and no bang follows: ask the person?
- Questions wanting a number (`mem`, `depth`, `resolution`).
- A script started by another program with `do script` must not be a way round
  the things a program can't do (`destroy`, emptying the Trash, `away`).
- Where a script's output shows, and whether it stops at the first error.
- Double-clicking needs Termy to handle the Finder's "open document" event,
  which it does not yet.

## Behavior

- Use an array of colors for text when internal commands are run.
- Fullscreen toggle in the menu (the menu shows at the top of the screen, have it hide if the mouse isn't up there if that's not complicated to do)
- The delete key would wipe the entire line in the prompt, backspace is backspace. (assuming this doesn't conflict with python)

## Tech (this stuff is speculative since idk if it's even possible)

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

- Straightforward: clock, serial.
- Moderate: hiding the menu, `edme`, games, telnet, ping/wget.
- Hard or limited: force-quitting a chosen program (System 7 has no call for it),
  per-program CPU use, SSH (slow on 68k).

AppleBridge (MIT, credit Pit Förster if code is borrowed) has code for launching
programs, Apple events between programs, shutdown and restart, polite quit,
listing processes with memory use, MacTCP/Open Transport networking and HTTPS on
68k. Its force-quit trick only ends a frozen program.
