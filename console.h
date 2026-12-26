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

/*
 * Opens a terminal window and selects it. A hidden one is not shown, and goes
 * behind the others. Returns NULL if out of memory.
 */
struct console* console_new(int hidden);

/* While set, is also given whatever terminal_write shows. */
extern void (*console_tap)(const char* s, size_t len);

/*
 * Says if there is memory for a terminal of this size, also leaving some spare
 * if asked. libvterm crashes when memory runs out, so ask first.
 */
int console_has_room(int rows, int columns, int keep_spare);

/* The terminal shown in a window, or NULL if the window is not a terminal. */
struct console* console_for_window(WindowPtr w);

/* Makes this the terminal that the other functions work on. */
void console_select(struct console* c);

/* Closes the window. No terminal is selected afterwards if it was this one. */
void console_close(struct console* c);

/* Shows Mac Roman text, escape sequences included, in the terminal. */
void terminal_write(const char* s, size_t len);

void draw_screen(Rect* r);

/* The colors text is shown in, whether parts get their own, and the depth. */
int console_look(int* fg, int* bg, int* color);

/* Makes room for the bar across the top of the selected window, or takes it back. */
void console_bar(int on);

/* What the bar says has changed. */
void console_bar_changed(void);

void printf_i(const char* c, ...);

void check_cursor(void);

void mouse_click(Point p, int click);

void update_console_colors(void);

size_t get_selection(char** selection);

enum name_kind { NAME_FOLDER, NAME_PROGRAM, NAME_ALIAS, NAME_PROMPT };

/*
 * The escape code that starts a folder, program or alias name, or the prompt,
 * in the color chosen in Preferences. It is overwritten by the next call for
 * the same kind.
 */
const char* name_style(enum name_kind kind);

/* Writes the scrollback and the screen to an open file, as Mac Roman text. */
OSErr console_save_text(short file);

void clear_selection(void);

void font_size_change(void);

/* Tells the terminal that size_x and size_y have changed. */
void console_resize(void);

/* Sizes the window in pixels. Beeps and returns 0 if memory is short. */
int console_set_size(int width, int height);

/*
 * Makes the window cover its screen below the menu bar, or puts it back. Its
 * title bar goes under the menu bar and its frame off the edges.
 */
void console_fill_screen(void);

/* For a window that fills the screen, after the screen or the text changes. */
int console_fit_screen(void);

/* Scrolls back through the history, or with a negative number towards the present. */
void console_scroll(int lines);
