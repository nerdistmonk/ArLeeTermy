# ArLeeTermy command guide

In the app, `help` lists the commands, and `help mem` (or any other) explains
one.

## Files and folders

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
  are, or `move Folder`) act on it, and `alias` (or `alias Folder`) makes an
  alias of it, named as the Finder would. If `move` or `copy` finds the name
  taken, it asks, and on a yes the old one goes to the Trash. A folder is
  replaced whole, not merged;
- `xerox` copies everything in the folder you're in, hidden items too, after a
  y/n. Alone, it makes `Name copy` beside each one; `xerox Folder` copies them
  there, skipping names already taken. At the top of a disk it skips the System
  Folder, `Desktop Folder` and Trash, naming each, so files on that disk's
  desktop aren't copied. It also leaves the disk's own desktop files, and it
  doesn't work on the Desktop;
- the `Folder` for `move`, `copy`, `xerox` and `alias` can also be `..` (one
  level up) or a full path such as `Disk:Folder`;
- `type` lists common type and creator codes; `type 1`, `type TEXT ttxt` or
  `type Other File` (copy its codes) change the selected file's, or name the file
  last (`type 1 My Letter`);
- `bless` gives the selected file the codes its name's ending calls for
  (`.txt`, `.jpg`, `.sit` and so on), asking first about a program;
- `lock File` locks or unlocks a file (or plain `lock` for the selected one);
- `ask` shows the selected text file, `tell Some text` adds a line to it, and
  `push Some text` replaces everything in it, asking first if it isn't empty
  (only files of type `TEXT`);
- `saveme` rescues what it can from the selected damaged file into new files
  beside it: readable text to `Name.txt`, and whole resources (with the data) to
  `Name saved`. The original isn't changed, and there are no promises. It can't
  bring back parts that are gone altogether, such as a resource fork lost by
  copying a bare Mac file through Linux;
- `trash` puts the selection in the Trash, or with nothing selected offers to
  empty it; `destroy` removes the selection for good.

## The Mac

- `pray Program` (or plain `pray` for the selected one) registers a program and
  its icons with the disk again, for "application could not be found" or a
  blank icon;
- `clean` empties the Trash, rebuilds the Desktop, tidies memory and restarts,
  after a y/n. Get Info comments are lost, and other programs must be closed;
- `control` opens the Control Panels folder;
- `depth` lists the colors and grays the screen offers, and `resolution` its
  sizes (needs System 7.5 or Apple's Display Manager); a new size goes back
  after 10 seconds unless you keep it;
- `proc` lists the running programs and the memory each uses: arrows choose one,
  `e` asks it to quit (after checking with you), `q` leaves the list;
- `mem Name` shows and sets how much memory a program opens with, in MB;
- `info` describes this Mac; `e` shows more and `q` leaves;
- `date` shows the date and time, and `shutdown` and `restart` do what they say.

## Scripts

A file ending in `.sarge` is a script: your commands, one to a line. The
[Sarge guide](sarge-guide.md) covers every bang.

```
$sarge
# Lines starting with # are notes.
go Games
select Old Saves
trash
$y
$say all done
$end
```

- The first line must be `$sarge`. `$end` ends it.
- Run it with `start name.sarge`. After that first run, a double-click works
  too.
- When it ends, you are back in the folder you started from, with the same thing
  selected.
- `$y` `$n` `$yes` `$no` answer a yes/no question, `$1` `$2` pick a number, and
  `$e` `$q` work the keys of `proc` and `info`. `destroy` needs `$yes`. With no
  answer, the script waits for you.
- `$say text` shows a message, `$pause` waits for Return, `$wait 5` waits 5
  seconds, `$beep` beeps.
- It carries on after a failure, unless `$stop` is above that line.
- Control-C stops it.

## Calling another Mac

One Mac waits with `answer`; the other calls it with `dial`.

First, on each Mac, set its 7-digit number in Preferences > Calling... The one
that answers also needs a security question and answer. On the caller, save the
other Mac with `rolodex 555-0199` and its IP address.

- `answer` waits for a call under a red bar. You keep using the window, and the
  caller shares it: same folder, same selection. Their line appears when they
  press Return.
- `dial 555-0199` calls, then asks you their security question.
- `hangup` ends the call. The answering Mac then waits for the next one; a
  second `hangup` stops waiting.
- A caller can't use `destroy`, `clean`, `start`, `away`, `clock`, `dial` or
  `answer`, or empty the Trash. Questions about those can only be answered by
  the person sitting there.
- `telex 555-0199` sends the selected file to a Mac waiting with `answer`. It
  asks the security question, sends the file, and hangs up.
- During a call, plain `telex` sends the answering Mac's selected file to the
  caller.
- A sent file lands in a `Telex` folder on the Desktop. Nothing is replaced: a
  second `Notes` arrives as `Notes 2`. Only files can be sent, not folders.
- `spike 555-0199` makes Termy quit on the Mac that is waiting, after its
  security question, so it takes no more calls. During a call, plain `spike`
  does it.
- A wrong answer, or a third wrong number, stops the waiting.
- It uses TCP port 5555.

## Everything else

- a sum such as `(2+3)*4` is worked out (`calc 10/4` works too);
- `ping 10.0.0.5` or `ping 555-0199` shows whether a machine answers, once a
  second until `q`;
- `clock` fills the window with a big clock and the date; `q` leaves;
- `clear` wipes the window;
- `away` covers the screen with a drifting clock; with a 4-digit code set in
  Preferences, only the code brings the Mac back (a nosy-coworker lock, not
  real security);
- `rolodex` saves a phone number and the IP address it is at, for `dial`.
