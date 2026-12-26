/* Turns typed keys into lines, showing them as they are typed. */

#pragma once

#include <stddef.h>

#define TERMY_LINE_MAX 4096

// rubs out one column, going back up a line that has wrapped
#define TERMY_RUBOUT "\033[?45h\b \b\033[?45l"

struct termy_line
{
	char text[TERMY_LINE_MAX];
	size_t len;
	int escape; // how far into an escape sequence
	int after_return;
};

typedef void (*termy_echo)(const char* s, size_t len);

enum { TERMY_LINE_MORE, TERMY_LINE_DONE, TERMY_LINE_END };

/*
 * Takes one key. TERMY_LINE_DONE: text holds len bytes ending in '\n'; set len
 * to 0 before the next key. TERMY_LINE_END: Control-D on an empty line.
 */
int termy_line_key(struct termy_line* line, unsigned char c, termy_echo echo);
