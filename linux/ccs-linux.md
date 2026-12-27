# ccs manual

`ccs` lets you call a Mac running ArLeeTermy from a Linux terminal. Once you are
through, you type commands and they run on the Mac. You can also send files both
ways.

Calls go one way: Linux calls the Mac. The Mac can't call Linux.

## Getting it

**From the release:** it needs 64-bit Intel/AMD Linux with glibc 2.34 or newer.

    tar -xjf ccs-linux-x86_64.tar.bz2
    cd ccs-linux
    ./ccs

To run it from anywhere:

    sudo install ccs /usr/local/bin

**From source:** you need a C compiler, CMake and glibc. In the `linux` folder:

    sh build_release
    ./release/ccs

`build_release` empties `linux/release` first, then builds into it.

## Setting up the Mac

1. In ArLeeTermy, open **File > Preferences > Calling...**
2. Set **My number** (7 digits), a **Security question** and its **Answer**.
3. Type `answer`. A red bar says `Waiting for phone call`.

The Mac needs TCP/IP (MacTCP or Open Transport) and listens on port 5555.

If the Mac is Basilisk68k with `ether slirp`, the call can't get in until its
port is forwarded. This is needed even on the same computer. In Basilisk68k's
settings, on the **Ports** tab, next to **Port forwards**, leave `tcp`, `5555`
and `5555`, click **Add**, then **Start**. (On a version without that field, add
`redir tcp:5555::5555` to its prefs file while it isn't running.)

Then use `127.0.0.1` as its address from the same computer. To call it from
another computer, also add `redir_lan true`, and use the address of the computer
running Basilisk68k.

The Mac's TCP/IP must be set to DHCP (it then gets `10.0.2.15`), and Basilisk68k
restarted after changing its prefs.

## Your first call

    $ ccs
    ccs ~> rolodex 555-0199
    IP address: 192.168.1.20
    Saved 555-0199 at 192.168.1.20
    ccs ~> dial 555-0199

- `555-0199` must be the number set on **that Mac**. It is part of the lock on
  the call, not only a name for the address.
- The first time, `ccs` asks for **your** number. Make up any 7 digits; the Mac
  shows them while you are connected.
- Type the answer to the Mac's question. Capitals don't matter.

The prompt is now the Mac's, such as `Desktop>`. Type `hangup` to come back.

## Commands before you dial

The prompt shows the Linux folder you are in, and the selected file if there is
one: `ccs Documents [notes.txt]>`.

| Command | What it does |
|---|---|
| `go Folder` | move into a folder |
| `go ..` | go up |
| `go` | go home |
| `dex` | list this folder (hidden files are left out) |
| `dex Folder` | list another folder without going there |
| `path` | show where you are |
| `select File` | pick a file or folder; `telex` sends a selected file |
| `select` | let go of it |
| `rolodex` | save a number and its address |
| `rolodex 555-0199` | the same; a number already saved can be deleted |
| `dial 555-0199` | call |
| `telex 555-0199` | send the selected file, then hang up |
| `telex notes.txt 555-0199` | send that file, then hang up |
| `spike 555-0199` | close ArLeeTermy on that Mac |
| `ping 555-0199` or `ping 10.0.0.5` | is it there? `q` stops |
| `clear` | clear the screen |
| `help` | list the commands |
| `quit` | leave `ccs` (so does Control-D) |

Names can have spaces; no quotes are needed. `telex` and `spike` still ask the
Mac's security question.

`ccs` never changes, moves or deletes your files. Commands such as `copy`,
`move` and `destroy` are refused here.

## During a call

What you type runs on the Mac, as if you were sitting at it. See the
[command guide](https://github.com/nerdistmonk/ArLeeTermy/blob/main/docs/command-guide.md). You and the person at the Mac share
the same window, folder and selection.

A few things work differently:

| Command | What it does |
|---|---|
| `telex` | fetch the file selected on the Mac |
| `telex notes.txt` | send your Linux file to the Mac |
| `spike` | close ArLeeTermy on the Mac |
| `hangup` | end the call |

As a caller you can't use `destroy`, `clean`, `start` or `finder`, or empty the
Trash.

Control-C stops what you are doing on the Mac. If the Mac is busy, it hangs up
instead.

## Sending files

**To the Mac:** files land in the `Telex` folder on its Desktop.

**From the Mac:** `select` the file there, then `telex`. It lands in the Linux
folder you were in when you dialled.

Nothing is ever replaced. A second file of the same name gets a number, such as
`notes 2.txt`. Folders can't be sent, and the biggest file is 256MB.

### What happens to them

| You send | On the Mac |
|---|---|
| `.txt`, `.text`, `.htm`, `.html`, `.sarge` | converted to Mac text, ready to open |
| other known endings (`.jpg`, `.pdf`, `.sit`, `.zip` and so on) | given the type and creator, as `bless` does |
| `.bin` (MacBinary) | unpacked into the original Mac file |
| anything else | arrives as it is |

| You fetch | On Linux |
|---|---|
| a text document (Mac type `TEXT`) | plain text; `.txt` is added if it has no ending |
| a program, or anything else with a resource fork | `Name.bin` (MacBinary), nothing lost |
| anything else | arrives as it is |

A fetched text document loses its fonts, styles and window position. Converting
changes line endings and accented letters; characters a Mac doesn't have, such
as some symbols and emoji, become `?`.

Mac names are limited to 31 characters, so longer ones are shortened.

## Typing

- Tab finishes a command, or the name of a file or folder. Press it again for
  the next one that fits, or Shift+Tab to go back.
- During a call, Tab only finishes your Linux file after `telex`. The Mac's
  names can't be finished from here.
- Backspace rubs out a letter, Control-W a word and Control-U the line.
- There is no command history.

## Where things are kept

In `~/.config/ccs`:

- `rolodex`: your saved numbers
- `number`: your own number; edit or delete the file to change it

## If something goes wrong

| Message | What to check |
|---|---|
| `that number isn't in the rolodex` | save it with `rolodex` |
| `No answer` | is the Mac waiting with `answer`? Is the address right? |
| `Wrong number` | the number dialled isn't that Mac's own number |
| `Wrong answer` | the answer to the security question was wrong |
| `The line went dead` | the network dropped, or the Mac stopped responding |
| `this Linux doesn't let programs ping` | your system blocks it; see `net.ipv4.ping_group_range` |

After a wrong answer, or a third wrong number, the Mac stops answering. Someone
there has to type `answer` again.

## Safety

The call is encrypted, and both ends must know the Mac's number before anything
else happens. Anyone who knows the number and the answer can read and change
files on the Mac, so choose an answer that is hard to guess, especially if the
Mac can be reached from the internet.
