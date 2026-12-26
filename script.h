/*
 * Running .sarge scripts in a window. A script stops to wait whenever a person
 * is wanted, and goes on from shell_idle().
 */

#pragma once

#include "places.h"
#include "fileops.h"

struct console;

struct script
{
	struct script_frame* top; // the script running now, or NULL
	int depth; // how many are waiting on one another
	int by_program; // another program started it, so it may do no more than that
	int paused; // at "$pause"
	int waiting; // at "$wait"
	unsigned long until;
};

/*
 * Starts a script in the selected window, saying why if it can't. When it ends,
 * the window is put back in the folder "back" and its selection is restored.
 */
void script_start(const FSSpec* file, const struct place* back);

/* Carries the selected window's script on as far as it can go for now. */
void script_step(void);

/* Is it ready to do more without anything from a person? */
int script_is_ready(void);

/* A command failed: ends whatever "$stop" says must end. */
void script_failed(void);

/* Ends every script in the selected window. */
void script_stop_all(void);

/* Listens for the Finder opening a script. */
void script_setup(void);

/* The Finder has asked for a script to be run. */
int script_asked_for(void);

/* Forgets the oldest, when there is nowhere to run it. */
void script_drop_asked(void);

/* Runs it in the selected window, which must be idle at its prompt. */
void script_open_asked(void);
