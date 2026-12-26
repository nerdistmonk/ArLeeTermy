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
- `bless` (designed, not built): marks the selected file's type from the ending
  of its name: txt, text, sarge, htm, html, pdf, doc, xls, cwk, pict, pct, jpg,
  jpeg, gif, png, bmp, mov, mpg, mpeg, aif, aiff, wav, mp3, mid, midi, sit,
  zip, img. A file marked as a program, control panel or extension is warned
  about and asks y/n first; a script can answer with `$y`, and a `do script` program with `y`.
  Other endings:
  `bless: mystery.xyz is beyond salvation. Try "type" instead.`

- `pray` (designed, not built): re-registers one program's `BNDL`/`FREF` icons
  in the Desktop database, to cure "application could not be found" without a
  full rebuild. Takes the selection or a name or path, like `lock` and `mem`.
  Repairs only, so no y/n. Untested: whether icons refresh straight away.

- `saveme` (designed, not built): rescues a damaged file, programs included.
  Readable text goes to a `.txt` file and intact resources to a new copy; the
  original is never changed. A program can be rebuilt only if its code is intact
  and the resource map is only partly damaged, so promise nothing.

- CCS (Collect Calling System): remote control of one Mac from another over
  TCP/IP. Our own simple take on SSH, carrying what RCS does. Not built. Off by
  default; internet use isn't blocked.
  - "Dial" the other Mac with a 7-digit number, like a phone number.
  - A key exchange, so a recorded session can't be used to guess the number,
    then ChaCha20 with a tamper check, using Monocypher (BSD/CC0). Timed on an
    emulated 25 MHz IIci: 1.1s per key-exchange step (about 2s to connect), 6ms
    to scramble a line, 0.1s for 4K.
  - Then a security question and answer, set in Preferences. A wrong answer
    hangs up at once. Capitals in the answer don't matter.
  - A wrong answer, or a third wrong number, also ends the listening command on
    the receiving Mac, so it can't be retried.
  - Commands: `answer` (wait for a call), `dial` (call the other Mac) and
    `hangup` (end the call).
  - `rolodex` (saved phone book): asks for a number, then its IP address, and
    saves the pair. Entering a saved number offers to delete it. `dial` looks
    the address up there.
  - Each Mac's own number is set in Preferences, with the security question.
  - Built so far: the handshake and scrambling (`call.c`), `rolodex` and the
    Preferences settings. Still to do: the network connection, `answer`, `dial`,
    `hangup` and the red bar.
  - `answer` refuses until a number and security question are set.
  - As with RCS, a caller can't use `destroy`, `clean` or empty the Trash.
  - A caller can't use `start` (or `finder`), so can't launch programs or run
    scripts.
  - The receiving Mac shows what the caller types, under a red bar across the
    top: the caller's phone number and elapsed time.
  - A Linux client for CCS (idea).
  - `telex 555-5555` (idea): sends the selected file (`select` first, no path) to
    that Mac, which must be running `answer`. It arrives in a `Telex` folder on
    the receiver's Desktop, never overwriting anything. During a call, plain
    `telex` sends the other Mac's selected file back to the caller's `Telex`
    folder.
  - `spike 555-5555` (idea): after the security question is answered, makes the
    other Mac's Termy quit. It must be running `answer`. The caller then sees
    `SPIKE SENT - I AM INVINCIBLE!` It also works during a call, to close the
    door for good: there it is just `spike`, and the joke line shows once the
    other end confirms it is quitting.
  - `answer` stays on after a normal hang-up. The red bar shows only while a
    caller is connected.
  - The spiked Mac's Termy just closes, with no message.
  - In a script, every line after `dial` runs on the other Mac; after `spike`
    or `hangup`, lines run locally again. If `dial` or `spike` fails, the script
    stops, even without `$stop`.
  - `$ping` bang: from that line down, a ping goes to the other Mac before each
    command; with no pong the call is dropped as an error. In a script, lines
    meant for the other Mac are skipped, not run anywhere, unless `$ping` is
    set above them.
  - No time limit on commands sent over the line: if it dies mid-command, the
    caller waits and presses Control-C to give up.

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

### Script format (designed with nerdistmonk, not built)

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

- `$y` and `$yes` mean the same, as do `$n` and `$no`, except that `destroy`
  needs `$yes`, matching the full `yes` a person types.
- A bang is one whole answer, not typed letters: `$yes` at a single-key
  question (`proc`'s "Quit it?") gives one `y`, with nothing left over.
- If Termy asks a question and no bang follows, the script pauses and asks the
  person.
- `$1`, `$2`… pick a number, for questions that want one (`mem`, `depth`,
  `resolution`).
- Other bangs: `$say text` (show a message), `$pause` (wait for Return),
  `$wait 5` (seconds), `$beep`, and `$stop`.

Running a script:

- It shows only results, not the commands, as in Linux.
- It carries on after errors unless `$stop` is in force. `$stop` covers only the
  lines below it, so at the top it covers the whole script.
- Answering no to a question is not a failure, so scripts that expect the person
  to choose (a cleaning script, say) work. Real problems, such as a missing
  file, do count.
- Control-C stops everything, including at a question, `$wait` or `$pause`.
  Anything already done stays done.
- A script can run another with `start`; the first resumes when the second ends.
  Nesting depth is limited, so a script that starts itself can't loop forever.
- A script's `$stop` reaches into scripts it starts: with `$stop` above the
  `start` line, a failure anywhere in the second script stops everything.
  Otherwise a second script's own `$stop` ends only that script and the first
  carries on. With neither, nothing stops.
- A script started by another program with `do script` must not be a way round
  the things a program can't do (`destroy`, emptying the Trash, `away`).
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
- sftp client?
- ping/netstat/whois/etc?
- wget/curl?

## Difficulty

First impressions, not yet tested:

- Straightforward: clock.
- Moderate: hiding the menu, `edme`, games, telnet, ping/wget.
- Hard or limited: force-quitting a chosen program (System 7 has no call for it),
  per-program CPU use, SSH (slow on 68k).

AppleBridge (MIT, credit Pit Förster if code is borrowed) has code for launching
programs, Apple events between programs, shutdown and restart, polite quit,
listing processes with memory use, MacTCP/Open Transport networking and HTTPS on
68k. Its force-quit trick only ends a frozen program.
