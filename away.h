#pragma once

/* Asks for the screen to be covered once the typing has been dealt with. */
void away_start(void);

/*
 * If asked to, covers every screen with a drifting clock, returning when
 * woken: by the code from Preferences, or by any key or click without one.
 */
void away_run(void);

/* The screen is covered now. */
int away_is_on(void);

/* It has been asked for, and will be covered in a moment. */
int away_is_wanted(void);
