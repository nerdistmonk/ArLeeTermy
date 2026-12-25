#pragma once

#include <stddef.h>

/* Shows the first prompt in the selected window. */
void shell_start(void);

/* Receives everything typed or pasted into the window. */
void shell_input(const char* s, size_t len);
