/* The lines that have scrolled off the top of a window, stored compactly. */

#pragma once

#include <stdint.h>

#define HISTORY_MAX_LINES 2000

/* memory that history and new or larger windows leave free for everything else */
#define SPARE_MEMORY (512L * 1024)

struct history_cell
{
	uint8_t ch; // Mac Roman
	uint8_t color; // text in the low half, background in the high one
	uint8_t style;
};

struct history_line
{
	uint16_t len;
	uint8_t continued; // the next line is the rest of this one
	struct history_cell cells[];
};

// a ring; all zeroes is an empty history
struct history
{
	struct history_line* lines[HISTORY_MAX_LINES];
	int first;
	int count;
};

/*
 * Keeps a copy of a line, dropping the oldest beyond the limit. When memory runs
 * short, less is kept.
 */
void history_push(struct history* h, const struct history_cell* cells, int len, int continued, int limit);

/* Line 0 is the oldest; i must be below h->count. */
const struct history_line* history_at(const struct history* h, int i);

/* Drops the oldest lines beyond the limit; 0 frees everything. */
void history_trim(struct history* h, int limit);
