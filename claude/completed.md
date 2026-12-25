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
events. No test code is kept. **Verdict: fast enough, if programs send text in
big chunks.** All figures are from the emulator, not a real 68k (1 tick = 1/60 s).

| Test | Result |
|---|---|
| 256 lines in four 4 KB messages, waiting for each reply | 100 ticks |
| 200 lines, one per message, mostly not waiting | about 1000 ticks (12 lines a second) |
| One small message, waiting for the reply | 13 to 30 ticks |

- Waiting for a reply is the slow part; message size matters little. AppleBridge
  and the emulator's idle wait add some of that delay, but not all of it.
- The slow line-by-line rate is probably the window redrawing for each message
  (not proven).

## Step 3.2: second window

ArLeeTermy can run more than one terminal window. Each has its own screen,
cursor and selection; Preferences apply to all. Closing one leaves the others,
closing the last quits. The first click on a background window only brings it
forward.

Nothing opens a second window yet (the add-on will). Tested on the emulator with
a throwaway build that opened two.
