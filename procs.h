/*
 * "proc": a list of the running programs below the prompt, from which they can
 * be asked to quit. It works on the selected window.
 */

#pragma once

#include <Processes.h>

/* what is remembered for a window showing the list */
struct procs
{
	int on;
	int escape; // how far into an arrow key's escape sequence
	ProcessSerialNumber chosen;
	int index; // of the chosen program, should it go away
	int top; // the first row shown

	ProcessSerialNumber asked; // the program to be asked to quit, or just asked
	Str31 asked_name;
	int helper; // it works only in the background
	enum { PROCS_QUIET, PROCS_NOTE, PROCS_CONFIRM, PROCS_WAITING, PROCS_STILL_OPEN } state;
	char note[80];
	unsigned long patience; // when to say it is still open

	unsigned long next; // when to look again
	int lines; // on the screen
	int columns, rows; // of the window when drawn
	unsigned long sum; // of what was drawn
};

void procs_start(void);

/* A typed character. Returns 0 once the list has been left and erased. */
int procs_key(unsigned char c);

/* Writes the list out again even if nothing in it has changed. */
void procs_redraw(void);

/* Call often: keeps the list up to date. */
void procs_idle(void);
