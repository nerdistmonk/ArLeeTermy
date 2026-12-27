# Sarge scripts

A `.sarge` file is a list of ArLeeTermy commands, one to a line. Lines starting
with `$` are **bangs**: they answer questions and control the script.

```
$sarge
# Say hello, then show the date.
$say Good morning
date
$beep
$end
```

## Making and running one

1. `file morning.sarge` makes an empty script. Edit it in SimpleText.
2. `start morning.sarge` runs it.

After that first `start`, a double-click in the Finder works too. So does a
double-click on a script made with `file`.

A script made elsewhere, such as on a PC, is fine: run it once with `start`.

## The rules

- The very first line must be `$sarge`. Not even a blank line or a note may
  come before it.
- One command to a line, typed just as at the prompt. The commands themselves
  aren't shown when the script runs, only what they print.
- Blank lines are skipped. Spaces and tabs around a line are ignored.
- A line starting with `#` is a note. Notes can't go after a command: in
  `go Games # my games`, the whole of `Games # my games` is the folder name.
- Bangs can be in capitals or not.
- `$end` ends the script early. Without it, the script ends at the last line.
- A script can be up to 32K, and a line up to 4095 characters.

## All the bangs

### Answers

| Bang | Answers |
|---|---|
| `$y` or `$yes` | yes to a yes/no question |
| `$n` or `$no` | no to a yes/no question |
| `$1`, `$2`, `$16`... | a number, for `mem`, `depth`, `resolution` or `rolodex` |
| `$e`, `$q` | the keys of `info` and `proc` |

`destroy` takes only `$yes`; `$y` leaves the item alone.

### Everything else

| Bang | Does |
|---|---|
| `$say text` | shows the text; `$say` alone leaves a blank line |
| `$pause` | shows `Press Return to go on` and waits |
| `$wait 5` | waits 5 seconds (whole seconds, 0 to 3600) |
| `$beep` | beeps |
| `$stop` | from here on, a failure ends the script |
| `$end` | ends this script |

Any other `$` word prints `script: no such bang`, which counts as a failure.

## Answering questions

Put the answer on the line right after the command that asks:

```
select Old Stuff
trash
$y
```

- `move`, `copy` and `xerox` can ask too: replacing something, or before a
  `xerox` starts.
- Only notes and blank lines may come between. With anything else there, even
  `$say`, the script stops and you are asked.
- With no answer bang, you are asked too. The script goes on once you answer.
- An answer to a question that never comes up is skipped. `trash` only asks
  about a folder with things in it, so the `$y` above is safe either way.
- An answer is the whole line: `$y please` is not a bang.

Some questions want something a bang can't give, such as the IP address
`rolodex` asks for with a new number. You are asked for those.

## When something fails

A script normally carries on after a failure, such as a file that isn't there.
After `$stop`, the first failure ends it and prints `Script stopped`. Answering
no to a question is not a failure.

**Use `$stop` before trashing or destroying anything.** If a `select` fails,
whatever was selected before stays selected, and the next command acts on that.

```
$sarge
$stop
go Games
select Old Saves
trash
$y
$say all done
```

If `Old Saves` is missing, the script stops there and nothing is trashed.

## Folders and selection

- `start` runs a script in the folder you are in, with your current selection.
- A double-clicked script runs in its own folder, in the front window if that
  is free, or else a new one.
- Either way, when it ends you are back in the folder you started from, with the
  same thing selected.

## Scripts inside scripts

A script can `start` another, up to 8 deep:

```
$sarge
$stop
start backup.sarge
start tidy.sarge
$say both done
```

- The inner script runs in the folder the outer one has reached. When it ends,
  that folder and selection are put back.
- The outer script's `$stop` covers the inner ones too: a failure in any of
  them ends the lot.
- An inner script's own `$stop` ends only that script.
- `$end` ends only the script it is in.

## Screens that wait for you

- `info`: `$e` shows more, `$q` leaves. With neither, you press the keys.
- `proc`: `$q` leaves the list. Scripts can't move the highlight, which starts
  on the front program, normally Termy itself (it can't be quit from here).
- `clock` and `ping`: there is no bang. The script waits until you press `q`.
- `away`: the script waits until you come back.

## Stopping a script

Press Control-C. Whatever has already been done stays done.

While a script runs, other typing is ignored, except to answer its questions or
a `$pause`.

## What scripts can't do

- `dial`, `telex` and `spike` never work in a script.
- A caller from another Mac can't run scripts.

## Scripts run from AppleScript

`do script "start tidy.sarge"` works (see [RCS](applescript.md)), with these
differences:

- It runs straight through, and `$pause` is skipped.
- `$wait` holds up the reply. AppleScript gives up after a minute unless told to
  wait longer. Command-period stops the script.
- Using a script doesn't unlock anything: `destroy`, `clean`, `away`, `clock`,
  `answer`, `dial`, `hangup`, `telex`, `spike`, `ping` and emptying the Trash
  are still refused.
- A question with no answer bang is left waiting; answer it with another
  `do script`.
- `info` prints everything at once, with no keys needed.
