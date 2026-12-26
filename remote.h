#pragma once

struct console;

/* Starts listening for "do script" from other programs. */
void remote_setup(void);

/*
 * Shows, hides or closes the window their commands run in, to match the
 * Preferences. "open_window" is used so as not to leave no window on screen.
 */
void remote_apply_prefs(int (*open_window)(void));

void remote_window_closing(const struct console* c);
