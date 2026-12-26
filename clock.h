/*
 * "clock": big digits over the selected window until "q". The text underneath
 * is left alone, to come back afterwards.
 */

#pragma once

struct clockface
{
	int on;
	unsigned long shown; // the second last asked to be drawn
};

void clock_start(void);

/* A typed character. Returns 0 once the clock has been left. */
int clock_key(unsigned char c);

/* Call often: asks for a repaint as each second passes. */
void clock_idle(void);

/* Paints it, in place of the text, when the window is being repainted. */
void clock_draw(void);
