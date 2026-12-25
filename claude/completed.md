# Finished work

What is left to do is in [`plan.md`](plan.md).

## Step 1: make it build

The SSH leftovers are gone and the window echoes typing as a placeholder.
`echo.c` (`shell_input`) is where the shell plugs in.

## Step 2: test it on the emulator

Tested: typing, colours, copy/paste, Preferences, quitting and shutdown with the
app open. Fixed along the way:

- Text selection and copying, including drags that leave the window.
- 256-colour and RGB text was invisible. It is now rounded to the 8 basic colours.
- Accented and other Mac Roman characters showed as the wrong symbol.
- Colour changes in Preferences now apply immediately.
- White border and leftover bits of text at the window edges.
