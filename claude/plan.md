# ArLeeTermy plan

A Linux-shell-style experience on a 68k Macintosh, in its own terminal window.

The goal further out is to run `nerdistmonk/python68k` (Python 1.5 for classic
MacOS) inside it. Programs in the terminal read and write Mac Roman, the Mac's own
text format, through `shell_input` and `terminal_write`.

ArLeeTermy must work on real 68k Macs as well as emulators.

## Outline

Steps 1 and 2 are finished: see [`completed.md`](completed.md).

3. **Connect other programs.** ArLeeTermy and a program such as `python68k` stay
   separate applications that pass text with Apple events. The program gets its
   own ArLeeTermy window, so the shell prompt stays usable.
   1. The add-on a program uses to talk to ArLeeTermy, then use it in `python68k`.

   Rules from the speed test (see [`completed.md`](completed.md)):
   - The add-on collects output into chunks and rarely waits for a reply.
   - Once ArLeeTermy takes Apple events it must answer "quit", or it blocks
     Shut Down.
   - A connected program must not hang if its terminal window is closed.
4. **Give it a shell:** Linux-style commands, run on the Mac itself. See
   [`design.md`](design.md).
   - Let the user open new windows.
5. **Polish:** scrollback, name, icon.
