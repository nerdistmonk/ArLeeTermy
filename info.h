/*
 * "info": what this Mac is, printed below the prompt, with more on request. It
 * works on the selected window.
 */

#pragma once

/* Prints the short report. */
void info_start(void);

/*
 * A typed character: "e" adds the extended report. Returns 0 once "q" has left.
 */
int info_key(unsigned char c);
