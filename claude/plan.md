# ArLeeTermy plan

A Linux-shell-style experience on a 68k Macintosh, in its own terminal window.

The goal further out is to run `nerdistmonk/python68k` (Python 1.5 for classic
MacOS) inside it. Programs in the terminal read and write Mac Roman, the Mac's own
text format, through `shell_input` and `terminal_write`.

## Outline

Steps 1 and 2 are finished: see [`completed.md`](completed.md).

3. **Make it reusable,** so other programs can plug into it.
4. **Give it a shell:** Linux-style commands, run on the Mac itself.
5. **Polish:** scrollback, name, icon.
