/* Reading a .sarge script, a line at a time. */

#pragma once

#include <stddef.h>

/* Is the first line "$sarge"? */
int sarge_begins(const char* text, size_t len);

/*
 * Copies the next line that does something, without the spaces around it, and
 * moves *pos past it. Blank lines and # comments are passed over. Lines may end
 * as on a Mac, a PC or Linux. Returns 0 at the end of the script, -1 for a line
 * too long for room (which *pos is still moved past).
 */
int sarge_line(const char* text, size_t len, size_t* pos, char* line, size_t room);

enum sarge_bang
{
	BANG_NONE, // a command
	BANG_ANSWER, // $y $yes $n $no $1
	BANG_KEY, // $e $q
	BANG_SAY, BANG_PAUSE, BANG_WAIT, BANG_BEEP, BANG_STOP, BANG_END,
	BANG_SARGE,
	BANG_UNKNOWN
};

/* What kind of line it is; *rest is what follows the word, or the answer itself. */
enum sarge_bang sarge_bang(const char* line, const char** rest);
