# ArLeeTermy plan

A Linux-shell-style experience on a 68k Macintosh, in its own terminal window.

The goal further out is to run `nerdistmonk/python68k` (Python 1.5 for classic
MacOS) inside it. Programs in the terminal read and write Mac Roman, the Mac's own
text format, through `shell_input` and `terminal_write`.

## Outline

1. ~~**Make it build.** Cut the SSH leftovers, and have the window echo typing as a
   placeholder.~~ Done. `echo.c` (`shell_input`) is where the shell plugs in.
2. **Test it** on the emulator: typing, colours, copy/paste, quitting at shutdown.
   Typing, Backspace, Return and shutdown with the app open have been checked.
3. **Make it reusable,** so other programs can plug into it.
4. **Give it a shell:** Linux-style commands, run on the Mac itself.
5. **Polish:** scrollback, name, icon.
