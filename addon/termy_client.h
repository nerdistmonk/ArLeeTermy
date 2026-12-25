/*
 * Lets a program use an ArLeeTermy window as its terminal.
 *
 * The program's SIZE resource must say canBackground and
 * isHighLevelEventAware. A Retro68 console program needs no calls of its own:
 * see termy_console.c.
 */

#pragma once

#include <stddef.h>

/*
 * Opens a window in a running ArLeeTermy. Initialises the Toolbox if the window
 * can be asked for. Returns 0 if there is no ArLeeTermy to use.
 * A NULL title means the program's name.
 */
int termy_connect(const char* title);

/* Shows Mac Roman text. '\n' starts a new line. Sent in chunks. */
void termy_write(const char* s, size_t len);

/* Sends any text still waiting. */
void termy_flush(void);

/* Waits for a line of typing. Returns its length, 0 for end of input, or -1
   if Control-C was pressed. */
long termy_read(char* buffer, long max);

/*
 * 1 if Control-C has been pressed since the last call. Keys typed before it are
 * thrown away. A program that ignores this cannot be interrupted.
 */
int termy_interrupted(void);

/*
 * Call often while busy: it gives ArLeeTermy time to run, sends waiting text
 * and notices a closed window. Costs little, and nothing when not connected.
 */
void termy_idle(void);

/* The window stays, marked as finished. */
void termy_disconnect(void);

/*
 * If the window is closed, ArLeeTermy quits or the Mac shuts down, these
 * functions end the program with exit().
 */
