# RCS - The AppleScript Interconnect

With RCS, AppleScript can give ArLeeTermy a command and get back what it prints.
There is one word to learn, `do script`:

```applescript
tell application "ArLeeTermy"
    do script "info"
end tell
```

It works from programs on the same Mac. See the
[command guide](command-guide.md) for the commands themselves, and
[`examples/showcase.applescript`](../examples/showcase.applescript) for a
demonstration.

## Getting started

1. Open **Script Editor** (usually in `Apple Extras:AppleScript`).
2. Type or paste a script and click **Run**.
3. If it asks "Where is ArLeeTermy?", pick the application.

To try the showcase, open it on any computer, copy all of it, and paste it into
Script Editor. It works in a new Desktop folder called `Termy Demo`, and offers
to put that in the Trash at the end.

## A handy shortcut

Put this at the top of a script, then each command is one short line:

```applescript
on termy(cmd)
    tell application "ArLeeTermy"
        return do script cmd
    end tell
end termy

termy("go")
termy("folder Projects")
termy("go Projects")
```

The other examples here use it.

## The window

Your commands run in their own window, titled **ArLeeTermy: other programs**.
It remembers its folder and selection from one `do script` to the next, and even
from one script to the next. Start with `termy("go")` if you need to begin at the
Desktop. Closing the window starts it afresh.

Commands wait while Preferences or the About box is open.

## Several commands at once

Put one command on each line, joined with `return`:

```applescript
set listing to termy("go" & return & "go Projects" & return & "dex")
```

## What comes back

You get the text the command printed, without the prompt or the command itself.
Some commands, such as `go`, print nothing when they work.

To go through a listing line by line:

```applescript
repeat with oneLine in paragraphs of termy("dex")
    -- do something with oneLine
end repeat
```

A very long reply stops at 30,000 characters and ends with `[cut short]`. The
text you send can be up to 4,096 characters.

## Checking that it worked

**A command that fails does not stop your script.** The reason comes back as
ordinary text, so check it:

```applescript
if termy("go Projects") contains "not found" then
    display dialog "There is no Projects folder here."
end if
```

AppleScript reports a real error only when:

- commands from other programs are turned off in Preferences;
- ArLeeTermy is in `away` mode;
- the text you sent is too long;
- there isn't enough memory for the window;
- AppleScript gives up waiting (see [Long jobs](#long-jobs)).

## Answering questions

When a command asks something, the reply ends with the question. Your next
`do script` is the answer.

```applescript
termy("select Old Stuff")
set said to termy("trash")
if said ends with "(y/n) " then set said to termy("y")
```

`trash` only asks about a folder with things in it. A file or an empty folder
goes straight to the Trash. `move` and `copy` ask when the name is already taken
where the item is going (on yes, the old one goes to the Trash), and `xerox`
always asks before it starts.

- For **yes or no**, send `y` or `yes`. Anything else leaves things alone.
- For **a numbered list** (`depth`, `resolution`), send the number, or `""` to
  cancel.
- After a new `resolution`, you have 10 seconds to send `y` and keep it.
- `termy(ASCII character 3)` is Control-C: it cancels a question.

## Folders and files

Names with spaces need no quotes, and capitals don't matter. You can also give a
full path with colons, which is how AppleScript writes them:

```applescript
termy("go " & (path to system folder as string))
```

To work on what is selected in the Finder:

```applescript
tell application "Finder"
    set picked to (item 1 of (get selection)) as string
end tell
termy("select " & picked)
```

Select something in the Finder before running it.

Writing a text file:

```applescript
termy("file Diary")
termy("select Diary")
termy("tell Backup done at " & ((current date) as string))
set diary to termy("ask")
```

## `proc` and `info`

`info` sends its full report in one go.

`proc` lists the running programs, with `>` marking the chosen one. Send `q` to
leave, `e` to ask the chosen program to quit (then answer the question), or move
with `ASCII character 30` (up) and `ASCII character 31` (down).

## Sarge scripts

`start` runs a `.sarge` script, and the reply is what it printed. You can even
write one first; its first line must be `$sarge`:

```applescript
termy("file hello.sarge")
termy("select hello.sarge")
termy("tell $sarge")
termy("tell $say Hello!")
termy("tell $end")
termy("start hello.sarge")
```

When AppleScript starts a script, `$pause` is skipped, and `$wait` delays the
reply until the script is done.

## Long jobs

AppleScript gives up after one minute. For slow jobs, such as searching a big
disk, allow longer:

```applescript
with timeout of 600 seconds
    set found to termy("find Holiday")
end timeout
```

## What only a person can do

These are refused when AppleScript asks:

- `destroy`, `clean` and emptying the Trash;
- `away` and `clock`;
- `answer`, `dial`, `hangup`, `telex`, `spike` and `ping`.

Take care with `shutdown` and `restart`: AppleScript **can** use them, and they
don't ask first.

## Preferences

Commands from other programs are on to begin with. In Preferences you can turn
them off, or run them silently with no window.

## Script Editor traps

- Some ordinary words are taken by AppleScript and can't name your own things.
  `reply` and `note` are two.
- The Desktop is `path to desktop`, not `path to desktop folder`.

## For programmers

The Apple event is `misc`/`dosc`. The text is the direct object of both the
event and the reply.
