# ccs - call your Mac from Linux

`ccs` calls a Mac that is waiting with ArLeeTermy's `answer`. It only calls; the
Mac can't call Linux.

## Build

    cmake -S linux -B build-ccs
    cmake --build build-ccs
    sudo cmake --install build-ccs

It needs only a C compiler, CMake and glibc.

## First call

On the Mac, set a number and security question in **Preferences > Calling...**,
then type `answer`. In a Linux terminal:

    $ ccs
    ccs ~> rolodex 555-0199
    IP address: 192.168.1.20
    ccs ~> dial 555-0199

The first `dial` asks for your own number, which the Mac is shown. Answer the
Mac's question, and what you type then runs on the Mac, as in Termy. `hangup`
brings you back.

## Typing

Tab finishes a command or the name of a file or folder, as in Termy: press it
again for the next one that fits, or Shift+Tab to go back. Control-U wipes the
line and Control-W the last word. There is no command history.

## Before dialing

| Command | What it does |
|---|---|
| `go Folder`, `go ..`, `go` | change folder; alone, home |
| `dex`, `dex Folder` | list files |
| `select File`, `select` | pick a file for `telex`, or let go |
| `path` | show where you are |
| `rolodex` | save or delete a number |
| `dial 555-0199` | call |
| `telex File 555-0199`, `telex 555-0199` | send a file, or the selection |
| `spike 555-0199` | close the Mac's Termy |
| `ping 555-0199`, `ping 10.0.0.5` | is it there? `q` stops |
| `help`, `clear`, `quit` | |

`ccs` never changes, moves or removes your files.

## During a call

- `telex` fetches the file selected on the Mac, into the Linux folder you were
  in when you dialled. Nothing is replaced: a second copy is `Name 2`.
- `telex File` sends your file to the `Telex` folder on the Mac's Desktop. Tab
  finishes its name; the Mac's own names can't be finished from here.
- Control-C gives up while the Mac is busy; `hangup` ends the call.

## What happens to files

- Sending: the name's ending sets the Mac type and creator, as `bless` does.
- `.txt`, `.text`, `.htm`, `.html` and `.sarge` have line endings and accented
  letters converted both ways. Characters a Mac doesn't have become `?`.
- A Mac `TEXT` document arrives as plain text, without its styles or window
  settings. One with no ending gets `.txt`.
- Any other Mac file with a resource fork, such as a program, arrives as
  `Name.bin` (MacBinary). Sending a `.bin` unpacks it on the Mac.
- The rest arrive as they are.

Numbers are kept in `~/.config/ccs`.
