/*
 * Collects what has changed on a terminal screen since the last flush, so the
 * window can be slid and repainted once instead of after every character.
 *
 * To flush: slide rows top..bottom by offset, then repaint the marked cells.
 */

#pragma once

#define DAMAGE_MAX_ROWS 128
#define DAMAGE_MAX_COLS 255

struct damage
{
	// columns left..right-1 of each row must be repainted; right 0 means none
	unsigned char left[DAMAGE_MAX_ROWS];
	unsigned char right[DAMAGE_MAX_ROWS];

	// pending slide of rows top..bottom-1; positive offset moves text up
	int top;
	int bottom;
	int offset;
};

/* Marks columns left..right-1 of rows first..end-1 for repainting. */
void damage_cells(struct damage* d, int first, int end, int left, int right);

/*
 * Records that rows top..bottom-1 moved up by `by` rows, or down if negative.
 * Returns 0, recording nothing, if a slide of other rows must be flushed first.
 */
int damage_scroll(struct damage* d, int top, int bottom, int by);
