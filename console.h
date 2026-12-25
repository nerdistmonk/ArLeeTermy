/* 
 * ssheven
 * 
 * Copyright (c) 2020 by cy384 <cy384@cy384.com>
 * See LICENSE file for details
 */

#pragma once

#include "MacTypes.h"
#include "Windows.h"

struct console;

void console_setup(void);

/* Opens a terminal window and selects it. Returns NULL if out of memory. */
struct console* console_new(void);

/* The terminal shown in a window, or NULL if the window is not a terminal. */
struct console* console_for_window(WindowPtr w);

/* Makes this the terminal that the other functions work on. */
void console_select(struct console* c);

/* Closes the window. No terminal is selected afterwards if it was this one. */
void console_close(struct console* c);

/* Shows Mac Roman text, escape sequences included, in the terminal. */
void terminal_write(const char* s, size_t len);

void draw_screen(Rect* r);

void printf_i(const char* c, ...);

void check_cursor(void);

void mouse_click(Point p, int click);

void update_console_colors(void);

size_t get_selection(char** selection);

void clear_selection(void);

void font_size_change(void);

/* Tells the terminal that size_x and size_y have changed. */
void console_resize(void);

/* Scrolls back through the history, or with a negative number towards the present. */
void console_scroll(int lines);
