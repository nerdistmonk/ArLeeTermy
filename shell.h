#pragma once

#include <stddef.h>

/* Shows the first prompt in the selected window. */
void shell_start(void);

/* Receives everything typed or pasted into the window. */
void shell_input(const char* s, size_t len);

/*
 * The Tab key at the prompt: finishes the command or name being typed, and
 * pressed again steps on to the next that fits, or back.
 */
void shell_tab(int backwards);
