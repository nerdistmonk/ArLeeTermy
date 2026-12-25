/* The terminal windows used by other programs. See addon/termy_protocol.h. */

#pragma once

#include <stddef.h>

struct console;

void programs_setup(void);

/* 1 once the Mac has asked ArLeeTermy to quit. */
int programs_quit_requested(void);

/* Typing for the selected window: to its program, or to the shell. */
void console_input(const char* s, size_t len);

/* Tells a window's program, if it has one, that the window is going away. */
void programs_window_closing(struct console* c);
