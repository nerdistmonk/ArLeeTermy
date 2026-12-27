/*
 * The line being typed, with Tab completion as Termy does it: Tab finishes a
 * command or a name, Tab again takes the next that fits, Shift+Tab goes back.
 */

#pragma once

// what Tab may finish
enum completing
{
	COMPLETE_NOTHING, // the answer to a question
	COMPLETE_ALL,
	COMPLETE_TELEX // during a call, only the Linux file after "telex"
};

enum { EDIT_MORE, EDIT_DONE, EDIT_END };

/* Takes over the typing from the terminal, until the program ends. */
void edit_start(void);

/*
 * Takes one byte typed. EDIT_DONE: *line is what was typed, good until the next
 * call. EDIT_END: Control-D on an empty line.
 */
int edit_key(unsigned char c, enum completing completing, char** line);

/* Control-C: shows it and forgets the line. */
void edit_interrupt(void);
