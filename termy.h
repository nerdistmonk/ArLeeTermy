/*
 * ArLeeTermy, based on ssheven
 *
 * Copyright (c) 2020 by cy384 <cy384@cy384.com>
 * See LICENSE file for details
 */

#pragma once

#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <Events.h>
#include <Fonts.h>
#include <Processes.h>
#include <Quickdraw.h>
#include <Windows.h>

#include <vterm.h>
#include <vterm_keycodes.h>

#include "constants.r"
#include "damage.h"
#include "places.h"
#include "fileops.h"
#include "filetype.h"
#include "scrollback.h"
#include "procs.h"
#include "clock.h"
#include "ping.h"
#include "script.h"
#include "addon/termy_line.h"

// Tab's progress through the names that fit what was typed
struct completion
{
	int active; // the last key was Tab
	int want; // an enum dex_want, or -1 for a command
	struct place folder; // where the names are
	size_t start; // where in the line the name goes
	long pick;
	Str31 typed; // what there was of the name before the first Tab
};

// one terminal window
struct console
{
	WindowPtr win;

	short size_x;
	short filled; // the window fills the screen, and was this before:
	Point windowed_at;
	short windowed_x, windowed_y;
	short size_y;

	int cursor_x;
	int cursor_y;

	short cell_height;
	short cell_width;

	int cursor_state;
	uint32_t last_cursor_blink;
	int cursor_visible;

	int select_start_x;
	int select_start_y;

	int select_end_x;
	int select_end_y;

	int mouse_state; // 1 for down, 0 for up

	enum { CLICK_SEND, CLICK_SELECT } mouse_mode;

	VTerm* vterm;
	VTermScreen* vts;

	struct damage changes; // not yet passed on to the window

	struct history history;
	int view; // how many lines back the window is scrolled

	// a title being received, which can arrive in pieces
	char title[254];
	size_t title_len;

	// who the window's typing goes to
	enum { OWNER_SHELL, OWNER_PROGRAM, OWNER_FINISHED } owner;
	ProcessSerialNumber program;
	long program_window; // the number the program knows the window by

	// the shell's folder, what "select" holds and the line being typed
	struct place place;
	struct selection selection;
	// a question awaiting its answer
	enum { ASK_NOTHING, ASK_TRASH, ASK_EMPTY, ASK_DESTROY, ASK_TYPE, ASK_DEPTH, ASK_RESOLUTION, ASK_KEEP,
			ASK_MEM, ASK_MEM_SURE, ASK_PUSH, ASK_CLEAN, ASK_BLESS,
		ASK_CARD_NUMBER, ASK_CARD_ADDRESS, ASK_CARD_DELETE, ASK_REPLACE_MOVE, ASK_REPLACE_COPY,
			ASK_XEROX } asking;
	// where "move", "copy" or "xerox" were asked to put things, and what was in the way
	short asked_vref;
	long asked_dir, asked_number;
	char card[7]; // the number "rolodex" is asking about
	char pushing[TERMY_LINE_MAX]; // what "push" writes on a yes
	FSSpec sizing; // the program "mem" is asking about
	long sizing_mb; // the size awaiting a yes
	GDHandle asked_screen; // the screen a list of depths or resolutions is for
	struct codes offered; // what ASK_TYPE would put on the selection
	struct termy_line line;
	struct completion tab; // what Tab is stepping through
	struct procs procs; // the list "proc" shows
	struct clockface clock;
	struct pinger ping;
	struct script script;
	int failed; // the last command did not work, which "$stop" heeds
	int phone; // enum phone, see ccs.h
	int by_caller; // the command running came over the phone
	short bar; // height of the bar across the top, or 0
	int info; // "info" is waiting for its keys: 1 after the report, 2 extended
	int by_program; // the command running came from another program
};

// sinful globals: "con" is the window being worked on, see console_select()
extern struct console* current_console;
#define con (*current_console)

struct preferences
{
	enum { FASTEST, COLOR } display_mode;
	int fg_color;
	int bg_color;
	// what commands use for names and headings
	int folder_color;
	int program_color;
	int alias_color;
	int prompt_color; // 0 to match the text
	int completion; // Tab finishes names at the prompt
	int away_code; // 0 to 9999, or -1 for none
	int remote; // other programs may send commands
	int remote_silent; // and no window shows them

	// for CCS, each empty until set
	char number[8]; // this Mac's 7 digits
	char question[64];
	char answer[64];

	int font_size;
	int scrollback; // lines kept per window
};

extern struct preferences prefs;

extern char key_to_vterm[256];

void set_window_title(WindowPtr w, const char* c_name, size_t length);

/* For long jobs: repaints the window and says if Command-period was typed. */
int user_cancelled(void);
