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

## Step 3.1: connection speed test

A throwaway dummy program sent text to a throwaway copy of ArLeeTermy by Apple
events. No test code is kept. **Verdict: the connection works, but printing is
too slow on a IIci.** Programs must send text in big chunks and rarely wait for
a reply, and ArLeeTermy itself needs speeding up.

Measured with the emulator's speed governor on, Color mode, no AppleBridge:

| Test | IIci, 25 MHz | Quadra 650, 33 MHz |
|---|---|---|
| 256 lines in four 4 KB messages, waiting for each reply | 20 s (13 lines a second) | 5 s (50 lines a second) |
| 256 lines in sixteen 1 KB messages, waiting for each reply | 24 s | 9 s |
| 200 lines, one per message, mostly not waiting | 58 s (3.5 lines a second) | 18 s (11 lines a second) |
| One small message, waiting for the reply | 0.6 s | 0.4 s |

- Where the time goes is not proven. A suspect is that ArLeeTermy records what
  needs redrawing once for every character.

## Step 3.2: second window

ArLeeTermy can run more than one terminal window. Each has its own screen,
cursor and selection; Preferences apply to all. Closing one leaves the others,
closing the last quits. The first click on a background window only brings it
forward.

Nothing opens a second window yet (the add-on will). Tested on the emulator with
a throwaway build that opened two.
