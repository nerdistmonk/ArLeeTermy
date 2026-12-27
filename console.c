/*
 * ssheven
 *
 * Copyright (c) 2020 by cy384 <cy384@cy384.com>
 * See LICENSE file for details
 */

#include "termy.h"
#include "console.h"
#include "monitor.h"
#include "programs.h"
#include "unicode.h"
#include "ccs.h"

#include <stdio.h>
#include <string.h>

#include <Files.h>
#include <Menus.h>
#include <Sound.h>

#include <vterm.h>

#define MAX(x, y) (((x) > (y)) ? (x) : (y))
#define MIN(x, y) (((x) < (y)) ? (x) : (y))


struct console* current_console = NULL;

char key_to_vterm[256] = { VTERM_KEY_NONE };

int font_offset = 0;

void setup_key_translation(void)
{
	// TODO: figure out how to translate the rest of these
	key_to_vterm[kEnterCharCode] = VTERM_KEY_ENTER;
	key_to_vterm[kTabCharCode] = VTERM_KEY_TAB;
	key_to_vterm[kBackspaceCharCode] = VTERM_KEY_BACKSPACE;
	key_to_vterm[kEscapeCharCode] = VTERM_KEY_ESCAPE;
	key_to_vterm[kUpArrowCharCode] = VTERM_KEY_UP;
	key_to_vterm[kDownArrowCharCode] = VTERM_KEY_DOWN;
	key_to_vterm[kLeftArrowCharCode] = VTERM_KEY_LEFT;
	key_to_vterm[kRightArrowCharCode] = VTERM_KEY_RIGHT;
	//key_to_vterm[0] = VTERM_KEY_INS;
	key_to_vterm[kDeleteCharCode] = VTERM_KEY_DEL;
	key_to_vterm[kHomeCharCode] = VTERM_KEY_HOME;
	key_to_vterm[kEndCharCode] = VTERM_KEY_END;
	key_to_vterm[kPageUpCharCode] = VTERM_KEY_PAGEUP;
	key_to_vterm[kPageDownCharCode] = VTERM_KEY_PAGEDOWN;
	//key_to_vterm[0] = VTERM_KEY_KP_0;
	//key_to_vterm[0] = VTERM_KEY_KP_1;
	//key_to_vterm[0] = VTERM_KEY_KP_2;
	//key_to_vterm[0] = VTERM_KEY_KP_3;
	//key_to_vterm[0] = VTERM_KEY_KP_4;
	//key_to_vterm[0] = VTERM_KEY_KP_5;
	//key_to_vterm[0] = VTERM_KEY_KP_6;
	//key_to_vterm[0] = VTERM_KEY_KP_7;
	//key_to_vterm[0] = VTERM_KEY_KP_8;
	//key_to_vterm[0] = VTERM_KEY_KP_9;
	//key_to_vterm[0] = VTERM_KEY_KP_MULT;
	//key_to_vterm[0] = VTERM_KEY_KP_PLUS;
	//key_to_vterm[0] = VTERM_KEY_KP_COMMA;
	//key_to_vterm[0] = VTERM_KEY_KP_MINUS;
	//key_to_vterm[0] = VTERM_KEY_KP_PERIOD;
	//key_to_vterm[0] = VTERM_KEY_KP_DIVIDE;
	//key_to_vterm[0] = VTERM_KEY_KP_ENTER;
	//key_to_vterm[0] = VTERM_KEY_KP_EQUAL;
}

inline Rect cell_rect(int x, int y, Rect bounds)
{
	// the cells start below the bar, if there is one
	bounds.top = (short)(bounds.top + con.bar);
	Rect r = { (short) (bounds.top + y * con.cell_height + 2), (short) (bounds.left + x * con.cell_width + 2),
		(short) (bounds.top + (y+1) * con.cell_height + 2), (short) (bounds.left + (x+1) * con.cell_width + 2) };
	return r;
}

static void write_vterm(const char* s, size_t len);

void print_string(const char* c)
{
	write_vterm(c, strlen(c));
}

inline void draw_char(int x, int y, Rect* r, char c)
{
	MoveTo((short)(r->left + 2 + x * con.cell_width), (short)(r->top + 2 - font_offset + ((y+1) * con.cell_height)));
	DrawChar(c);
}

static void invalidate_cursor(void)
{
	Rect cursor = cell_rect(con.cursor_x, con.cursor_y, con.win->portRect);
	InvalRect(&cursor);
}

void toggle_cursor(void)
{
	con.cursor_state = !con.cursor_state;
	invalidate_cursor();
}

// the cells of rows first..end-1
static Rect rows_rect(int first, int end)
{
	Rect r = cell_rect(0, first, con.win->portRect);
	Rect last = cell_rect(con.size_x, end - 1, con.win->portRect);
	r.bottom = last.bottom;
	r.right = last.left;
	return r;
}

// whether the screen holding most of the window can show our colors
static int on_color_screen(void)
{
	GDHandle screen = screen_of(con.win);
	return TestDeviceAttribute(screen, gdDevType) && (**(**screen).gdPMap).pixelSize >= 4;
}

// The text and background colors to draw with. On a black-and-white or gray
// screen, saved colors could vanish, so it gets white on black instead, unless
// black and white were what was chosen. The Preferences stay as they are.
static void shown_colors(int* fg, int* bg)
{
	*fg = prefs.fg_color;
	*bg = prefs.bg_color;
	if (on_color_screen()) return;

	int chosen = (*fg == blackColor && *bg == whiteColor) || (*fg == whiteColor && *bg == blackColor);
	if (!chosen)
	{
		*fg = whiteColor;
		*bg = blackColor;
	}
}

// The colors text is shown in, whether names and such get their own, and the
// depth of the screen holding most of the window
int console_look(int* fg, int* bg, int* color)
{
	GDHandle screen = screen_of(con.win);
	shown_colors(fg, bg);
	*color = prefs.display_mode != FASTEST && on_color_screen();
	return (**(**screen).gdPMap).pixelSize;
}

// moves the pixels of rows that have only scrolled, so they needn't be redrawn
static int slide_window(const struct damage* d)
{
	// the highlight stays where it is when text moves
	if (con.select_start_x != con.select_end_x || con.select_start_y != con.select_end_y) return 0;

	Rect area = rows_rect(d->top, d->bottom);
	RgnHandle area_rgn = NewRgn();
	RgnHandle other = NewRgn();
	RectRgn(area_rgn, &area);

	// the grow box, which doesn't count as visible once a window has been resized
	Rect corner = con.win->portRect;
	corner.top = (short)(corner.bottom - 15);
	corner.left = (short)(corner.right - 15);

	// pixels under another window or off screen can't be moved
	RectRgn(other, &corner);
	UnionRgn(con.win->visRgn, other, other);
	DiffRgn(area_rgn, other, other);
	int visible = EmptyRgn(other);

	if (visible)
	{
		short dy = (short)(-d->offset * con.cell_height);

		// the grow box must not leave a copy behind
		InvalRect(&corner);

		// whatever is still waiting to be repainted moves too
		Point origin = { 0, 0 };
		GlobalToLocal(&origin);
		CopyRgn(((WindowPeek)con.win)->updateRgn, other);
		OffsetRgn(other, origin.h, origin.v);
		SectRgn(other, area_rgn, other);
		OffsetRgn(other, 0, dy);
		InvalRgn(other);

		int fg, bg;
		shown_colors(&fg, &bg);
		long save_bg = qd.thePort->bkColor;
		BackColor(bg);
		ScrollRect(&area, 0, dy, other);
		qd.thePort->bkColor = save_bg;
		InvalRgn(other);
	}

	DisposeRgn(other);
	DisposeRgn(area_rgn);
	return visible;
}

// asks the window to repaint what has changed since the last flush
static void console_flush(void)
{
	struct damage* d = &con.changes;

	// collect the line libvterm is still holding back
	vterm_screen_flush_damage(con.vts);

	// nothing of the text shows under the clock
	if (con.clock.on)
	{
		memset(d, 0, sizeof(*d));
		return;
	}

	// while scrolled back, rows aren't where the screen says: repaint it all
	if (con.view > 0)
	{
		InvalRect(&con.win->portRect);
		memset(d, 0, sizeof(*d));
		return;
	}

	if (d->offset != 0)
	{
		int unchanged = 0;
		for (int r = d->top; r < d->bottom; r++)
			unchanged |= d->left[r] > 0 || d->right[r] < con.size_x;

		if (unchanged && !slide_window(d)) damage_cells(d, d->top, d->bottom, 0, con.size_x);
	}

	for (int row = 0; row < con.size_y; row++)
	{
		int right = d->right[row] < con.size_x ? d->right[row] : con.size_x;
		if (d->left[row] < right)
		{
			Rect r = cell_rect(d->left[row], row, con.win->portRect);
			r.right = cell_rect(right, row, con.win->portRect).left;
			InvalRect(&r);
		}
	}

	memset(d, 0, sizeof(*d));
	invalidate_cursor(); // where it is now
}

static void write_vterm(const char* s, size_t len)
{
	invalidate_cursor(); // where it was
	vterm_input_write(con.vterm, s, len);
	console_flush();
}

void console_resize(void)
{
	vterm_set_size(con.vterm, con.size_y, con.size_x);
	vterm_screen_flush_damage(con.vts);

	// the caller repaints the whole window
	memset(&con.changes, 0, sizeof(con.changes));
	con.view = 0;
}

int console_set_size(int width, int height)
{
	// as large as a window can be dragged
	int columns = MIN((width - 4) / con.cell_width, 200);
	int rows = MIN((height - 2 - con.bar) / con.cell_height, 100);

	if (!console_has_room(rows, columns, columns * rows > con.size_x * con.size_y))
	{
		SysBeep(30);
		return 0;
	}

	GrafPtr old;
	GetPort(&old);
	SetPort(con.win);
	SizeWindow(con.win, (short)width, (short)height, true);
	EraseRect(&con.win->portRect);
	InvalRect(&con.win->portRect);
	SetPort(old);

	con.size_x = (short)columns;
	con.size_y = (short)rows;
	console_resize();
	return 1;
}

/*
 * Moves the console into a new window of another kind, since a window can't
 * lose or gain its frame. "bounds" is where the text goes, on the desktop.
 */
static int change_window(const Rect* bounds, short kind)
{
	WindowPtr old = con.win;
	Str255 title;
	GetWTitle(old, title);

	// behind the old one, so that it takes its place once that has gone
	WindowPtr win = NewWindow(NULL, bounds, title, ((WindowPeek)old)->visible, kind, old,
			kind == documentProc, (long)current_console);
	if (win == NULL) return 0;

	SetPort(win);
	TextFont(old->txFont);
	TextSize(old->txSize);
	TextFace(old->txFace);
	TextMode(old->txMode);
	win->fgColor = old->fgColor;
	win->bkColor = old->bkColor;

	con.win = win;
	DisposeWindow(old);
	BackColor(prefs.bg_color);
	return console_set_size(bounds->right - bounds->left, bounds->bottom - bounds->top);
}

// where the selected window's screen is, below the menu bar
static Rect screen_area(void)
{
	GDHandle device = screen_of(con.win);
	Rect area = (**device).gdRect;
	if (device == GetMainDevice()) area.top = (short)(area.top + GetMBarHeight());
	return area;
}

int console_fit_screen(void)
{
	Rect area = screen_area();

	// moved first, so that the whole window is drawn in place
	MoveWindow(con.win, area.left, area.top, false);
	return console_set_size(area.right - area.left, area.bottom - area.top);
}

void console_fill_screen(void)
{
	clear_selection();

	Point at = { con.win->portRect.top, con.win->portRect.left };
	GrafPtr old;
	GetPort(&old);
	SetPort(con.win);
	LocalToGlobal(&at);
	SetPort(old);

	Rect bounds;
	if (con.filled)
	{
		SetRect(&bounds, con.windowed_at.h, con.windowed_at.v,
				(short)(con.windowed_at.h + con.cell_width * con.windowed_x + 4),
				(short)(con.windowed_at.v + con.cell_height * con.windowed_y + 4 + con.bar));
		con.filled = 0;
		if (!change_window(&bounds, documentProc))
		{
			con.filled = 1;
			SysBeep(30);
		}
		return;
	}

	bounds = screen_area();
	int columns = (bounds.right - bounds.left - 4) / con.cell_width;
	int rows = (bounds.bottom - bounds.top - 2 - con.bar) / con.cell_height;
	if (!console_has_room(rows, columns, 1))
	{
		SysBeep(30);
		return;
	}

	con.windowed_at = at;
	con.windowed_x = con.size_x;
	con.windowed_y = con.size_y;
	con.filled = 1;
	if (!change_window(&bounds, plainDBox))
	{
		con.filled = 0;
		SysBeep(30);
	}
}

void check_cursor(void)
{
	if (con.clock.on) return;

	uint32_t now = TickCount();
	if ((now - con.last_cursor_blink) > GetCaretTime())
	{
		toggle_cursor();
		con.last_cursor_blink = now;
	}
}

// convert Quickdraw colors into vterm's ANSI color indexes
uint8_t qd2idx(int qdc)
{
	switch (qdc)
	{
		case blackColor: return 0;
		case redColor: return 1;
		case greenColor: return 2;
		case yellowColor: return 3;
		case blueColor: return 4;
		case magentaColor: return 5;
		case cyanColor: return 6;
		case whiteColor: return 7;
		default: return 0;
	}
}

// convert vterm's ANSI color indexes into Quickdraw colors
int idx2qd[16] = { blackColor, redColor, greenColor, yellowColor, blueColor, magentaColor, cyanColor, whiteColor, blackColor, redColor, greenColor, yellowColor, blueColor, magentaColor, cyanColor, whiteColor };

const char* name_style(enum name_kind kind)
{
	static char styles[4][10];
	// folders are bold and aliases italic, which also shows without color
	static const char* attribute[] = { "1;", "", "3;", "" };
	const int colors[] = { prefs.folder_color, prefs.program_color, prefs.alias_color, prefs.prompt_color };

	// no color chosen: stay as the text is
	if (colors[kind] == 0) return "";

	snprintf(styles[kind], sizeof(styles[kind]), "\033[%s3%dm", attribute[kind], qd2idx(colors[kind]));
	return styles[kind];
}

void (*console_tap)(const char* s, size_t len);

// programs speak Mac Roman, vterm speaks UTF-8
void terminal_write(const char* s, size_t len)
{
	char utf8[256];
	size_t used = 0;

	if (console_tap != NULL) console_tap(s, len);
	ccs_mirror(s, len);
	invalidate_cursor(); // where it was

	for (size_t i = 0; i < len; i++)
	{
		unsigned char c = (unsigned char)s[i];
		uint16_t code = c < 0x80 ? c : mac_roman_high[c - 0x80];

		if (code < 0x80)
		{
			utf8[used++] = (char)code;
		}
		else if (code < 0x800)
		{
			utf8[used++] = (char)(0xC0 | code >> 6);
			utf8[used++] = (char)(0x80 | (code & 0x3F));
		}
		else
		{
			utf8[used++] = (char)(0xE0 | code >> 12);
			utf8[used++] = (char)(0x80 | (code >> 6 & 0x3F));
			utf8[used++] = (char)(0x80 | (code & 0x3F));
		}

		// write before the next character might not fit
		if (used > sizeof utf8 - 3 || i == len - 1)
		{
			vterm_input_write(con.vterm, utf8, used);
			used = 0;
		}
	}

	console_flush();
}

static int is_basic_color(const VTermColor* c)
{
	return VTERM_COLOR_IS_INDEXED(c) && c->indexed.idx < 8;
}

// QuickDraw only gives us the 8 ANSI colors, so pick the nearest one
static int nearest_color(VTermColor c)
{
	if (is_basic_color(&c)) return c.indexed.idx;

	vterm_state_convert_color_to_rgb(vterm_obtain_state(con.vterm), &c);

	return (c.rgb.red > 127) | (c.rgb.green > 127) << 1 | (c.rgb.blue > 127) << 2;
}

static void cell_colors(const VTermScreenCell* cell, int* fg, int* bg)
{
	VTermColor text = cell->fg;
	VTermColor back = cell->bg;

	// cells remember the default colors they were written with, but the
	// Preferences may have changed since
	if (VTERM_COLOR_IS_DEFAULT_FG(&text)) text.indexed.idx = qd2idx(prefs.fg_color);
	if (VTERM_COLOR_IS_DEFAULT_BG(&back)) back.indexed.idx = qd2idx(prefs.bg_color);

	*fg = nearest_color(text);
	*bg = nearest_color(back);

	// don't let rounding hide text that was in two different colors
	if (*fg == *bg
		&& !(is_basic_color(&text) && is_basic_color(&back))
		&& !vterm_color_is_equal(&text, &back))
	{
		// black on the backgrounds with green in them, white on the darker ones
		*fg = (*bg & 2) ? 0 : 7;
	}
}

#define DEFAULT_COLOR 8 // in a history cell; follows the Preferences

enum { STYLE_BOLD = 1, STYLE_ITALIC = 2, STYLE_UNDERLINE = 4, STYLE_REVERSE = 8 };

// the cell shown at a place in the window, which may be scrolled back
static void view_cell(VTermPos pos, VTermScreenCell* cell)
{
	if (pos.row >= con.view)
	{
		pos.row -= con.view;
		vterm_screen_get_cell(con.vts, pos, cell);
		return;
	}

	const struct history_line* line = history_at(&con.history, con.history.count - con.view + pos.row);
	struct history_cell stored = { 0, DEFAULT_COLOR | DEFAULT_COLOR << 4, 0 };
	if (pos.col < line->len) stored = line->cells[pos.col];

	memset(cell, 0, sizeof(*cell));
	cell->width = 1;
	cell->chars[0] = stored.ch < 0x80 ? stored.ch : mac_roman_high[stored.ch - 0x80];
	cell->attrs.bold = (stored.style & STYLE_BOLD) != 0;
	cell->attrs.italic = (stored.style & STYLE_ITALIC) != 0;
	cell->attrs.underline = (stored.style & STYLE_UNDERLINE) != 0;
	cell->attrs.reverse = (stored.style & STYLE_REVERSE) != 0;

	cell->fg.type = VTERM_COLOR_INDEXED;
	cell->fg.indexed.idx = stored.color & 0x0F;
	if (cell->fg.indexed.idx == DEFAULT_COLOR) cell->fg.type |= VTERM_COLOR_DEFAULT_FG;
	cell->bg.type = VTERM_COLOR_INDEXED;
	cell->bg.indexed.idx = stored.color >> 4;
	if (cell->bg.indexed.idx == DEFAULT_COLOR) cell->bg.type |= VTERM_COLOR_DEFAULT_BG;
}

// is this row of the window the rest of the line above it?
static int view_continues(int row)
{
	if (row >= con.view) return vterm_state_get_lineinfo(vterm_obtain_state(con.vterm), row - con.view)->continuation;

	int above = con.history.count - con.view + row - 1;
	return above >= 0 && history_at(&con.history, above)->continued;
}

// a line has left the top of the screen
static int sb_pushline(int cols, const VTermScreenCell* cells, void* user)
{
	(void)user;
	struct history_cell line[cols];
	int len = 0;

	for (int i = 0; i < cols; i++)
	{
		uint32_t glyph = cells[i].chars[0];
		if (glyph == 0 || glyph == (uint32_t)-1) glyph = ' ';
		if (glyph > 127) glyph = (uint32_t)(glyph <= 0xFFFF ? map_unicode(glyph) : MAC_ROMAN_LOZENGE);

		int fg, bg;
		cell_colors(&cells[i], &fg, &bg);
		if (VTERM_COLOR_IS_DEFAULT_FG(&cells[i].fg)) fg = DEFAULT_COLOR;
		if (VTERM_COLOR_IS_DEFAULT_BG(&cells[i].bg)) bg = DEFAULT_COLOR;

		line[i].ch = (uint8_t)glyph;
		line[i].color = (uint8_t)(fg | bg << 4);
		line[i].style = (uint8_t)((cells[i].attrs.bold ? STYLE_BOLD : 0)
				| (cells[i].attrs.italic ? STYLE_ITALIC : 0)
				| (cells[i].attrs.underline ? STYLE_UNDERLINE : 0)
				| (cells[i].attrs.reverse ? STYLE_REVERSE : 0));

		// blanks at the end needn't be stored
		if (line[i].ch != ' ' || line[i].color != (DEFAULT_COLOR | DEFAULT_COLOR << 4) || line[i].style != 0)
			len = i + 1;
	}

	// the screen has already moved up, so its top row is the line after this one
	int continued = vterm_state_get_lineinfo(vterm_obtain_state(con.vterm), 0)->continuation;
	history_push(&con.history, line, len, continued, prefs.scrollback);

	// stay on the same text while scrolled back
	if (con.view > 0) con.view++;
	if (con.view > con.history.count) con.view = con.history.count;

	return 1;
}

static int sb_clear(void* user)
{
	(void)user;
	history_trim(&con.history, 0);
	con.view = 0;
	return 1;
}

void console_scroll(int lines)
{
	int view = con.view + lines;
	view = MAX(0, MIN(view, con.history.count));
	if (view == con.view) return;

	con.view = view;
	clear_selection();
	InvalRect(&con.win->portRect);
}

void point_to_cell(Point p, int* x, int* y)
{
	*x = p.h / con.cell_width;
	*y = (p.v - con.bar) / con.cell_height;

	// a drag can leave the window: above it means the start of the screen,
	// below it means the end
	if (p.v < 0)
	{
		*x = 0;
		*y = 0;
	}
	else if (*y >= con.size_y)
	{
		*x = con.size_x;
		*y = con.size_y - 1;
	}
	else if (p.h < 0) *x = 0;
	else if (*x > con.size_x) *x = con.size_x;
}

void clear_selection(void)
{
	con.select_start_x = -1;
	con.select_start_y = -1;
	con.select_end_x = -1;
	con.select_end_y = -1;
}

void damage_selection(void)
{
	// damage all rows that have part of the selection (TODO make this better)
	Rect topleft = cell_rect(0, MIN(con.select_start_y, con.select_end_y), (con.win->portRect));
	Rect bottomright = cell_rect(con.size_x, MAX(con.select_start_y, con.select_end_y), (con.win->portRect));

	UnionRect(&topleft, &bottomright, &topleft);
	InvalRect(&topleft);
}

void update_selection_end(void)
{
	static int last_mouse_cell_x = -1;
	static int last_mouse_cell_y = -1;

	int new_mouse_cell_x;
	int new_mouse_cell_y;

	Point new_mouse;

	GetMouse(&new_mouse);
	point_to_cell(new_mouse, &new_mouse_cell_x, &new_mouse_cell_y);

	// only damage the selection if the mouse has moved outside of the last cell
	if (last_mouse_cell_x != new_mouse_cell_x || last_mouse_cell_y != new_mouse_cell_y)
	{
		// damage the old selection
		damage_selection();

		con.select_end_x = new_mouse_cell_x;
		con.select_end_y = new_mouse_cell_y;

		last_mouse_cell_x = new_mouse_cell_x;
		last_mouse_cell_y = new_mouse_cell_y;

		// damage the new selection
		damage_selection();
	}
}

inline void prev(int* x, int* y)
{
	if (*x == 0)
	{
		*x = con.size_x - 1;
		*y = (*y) - 1;
	}
	else
	{
		*x = (*x) - 1;
	}
}

inline void next(int* x, int* y)
{
	if (*x == con.size_x -1)
	{
		*x = 0;
		*y = (*y) + 1;
	}
	else
	{
		*x = (*x) + 1;
	}
}

void select_word(void)
{
	Point mouse;
	GetMouse(&mouse);

	VTermPos pos;
	point_to_cell(mouse, &pos.col, &pos.row);
	// the margin right of the last column belongs to it
	if (pos.col == con.size_x) pos.col--;
	pos.col++;

	char c;

	VTermScreenCell vtsc = {0};

	// scan backwards from mouse click point
	while (!(pos.col == 0 && pos.row == 0))
	{
		prev(&pos.col, &pos.row);

		view_cell(pos, &vtsc);

		// TODO FIXME not really unicode safe
		c = (char)vtsc.chars[0];
		if (c == '\0' || c == ' ')
		{
			next(&pos.col, &pos.row);
			break;
		}
	}

	con.select_start_x = pos.col;
	con.select_start_y = pos.row;

	// scan forwards from mouse click point
	point_to_cell(mouse, &pos.col, &pos.row);
	if (pos.col == con.size_x) pos.col--;
	pos.col--;

	int found_blank = 0;

	while (!(pos.col == con.size_x - 1 && pos.row == con.size_y -1))
	{
		next(&pos.col, &pos.row);

		view_cell(pos, &vtsc);

		// TODO FIXME not really unicode safe
		c = (char)vtsc.chars[0];
		if (c == '\0' || c == ' ')
		{
			found_blank = 1;
			break;
		}
	}

	// the end is exclusive, so a word touching the last cell ends past it
	if (!found_blank) pos.col = con.size_x;

	con.select_end_x = pos.col;
	con.select_end_y = pos.row;

	damage_selection();
}

// p is in window local coordinates
void mouse_click(Point p, int click)
{
	static Point last_click;
	static unsigned last_click_time = 0;
	static struct console* last_click_console = NULL;

	con.mouse_state = click;

	if (con.mouse_mode == CLICK_SEND)
	{
		int row = (p.v - con.bar) / con.cell_height;
		int col = p.h / con.cell_width;
		vterm_mouse_move(con.vterm, row, col, VTERM_MOD_NONE);
		vterm_mouse_button(con.vterm, 1, click, VTERM_MOD_NONE);
	}
	else if (con.mouse_mode == CLICK_SELECT)
	{
		if (click)
		{
			// damage the old selection so it gets wiped from the screen
			damage_selection();
			last_click = p;

			// if it's a double click
			if (last_click_console == current_console && TickCount() - last_click_time < GetDblTime())
			{
				select_word();
			}
			else
			{
				point_to_cell(p, &con.select_start_x, &con.select_start_y);
				point_to_cell(p, &con.select_end_x, &con.select_end_y);

				update_selection_end();
			}

			last_click_time = TickCount();
			last_click_console = current_console;
		}
		else
		{
			int a, b, c, d;
			point_to_cell(last_click, &a, &b);
			point_to_cell(p, &c, &d);

			// if in same cell, cancel the selection
			//if (a == c && b == d) clear_selection();

			//update_selection_end();
		}
	}
}

// a cell's character in Mac Roman; 0 for the second half of a double width one
static char cell_char(const VTermScreenCell* cell)
{
	uint32_t glyph = cell->chars[0];

	if (glyph == (uint32_t)-1) return 0;
	if (glyph == 0) return ' ';
	if (glyph > 127) glyph = (uint32_t)(glyph <= 0xFFFF ? map_unicode(glyph) : MAC_ROMAN_LOZENGE);
	return (char)(glyph & 0xFF);
}

OSErr console_save_text(short file)
{
	int view = con.view;
	// scrolled right back, row 0 is the oldest line kept
	con.view = con.history.count;

	OSErr err = noErr;
	int breaks = 0; // held back, so that empty lines at the end aren't saved

	for (int row = 0; row < con.view + con.size_y && err == noErr; row++)
	{
		int cols = con.size_x;
		// a line kept from when the window was wider is saved whole
		if (row < con.view) cols = MAX(cols, history_at(&con.history, row)->len);

		if (row > 0 && !view_continues(row)) breaks++;

		char line[cols];
		long len = 0;
		for (int col = 0; col < cols; col++)
		{
			VTermPos pos = {.row = row, .col = col};
			VTermScreenCell cell;
			view_cell(pos, &cell);
			char c = cell_char(&cell);
			if (c != 0) line[len++] = c;
		}

		int wraps = row + 1 < con.view + con.size_y && view_continues(row + 1);
		if (!wraps) while (len > 0 && line[len-1] == ' ') len--;
		if (len == 0) continue;

		for (; breaks > 0 && err == noErr; breaks--)
		{
			long one = 1;
			err = FSWrite(file, &one, "\r");
		}
		if (err == noErr) err = FSWrite(file, &len, line);
	}

	con.view = view;
	return err;
}

// returns the selected text in reading order, matching the highlight:
// screen rows are separated by Mac line breaks, except where a line wrapped
size_t get_selection(char** selection)
{
	*selection = NULL;
	if (con.select_start_x == -1 || con.select_start_y == -1) return 0;

	int a = con.select_start_x + con.select_start_y * con.size_x;
	int b = con.select_end_x + con.select_end_y * con.size_x;

	int first = MIN(a,b);
	int last = MAX(a,b); // exclusive
	if (first == last) return 0;

	// one char per cell, plus at most one line break per row
	char* output = malloc((size_t)(last - first + con.size_y));
	if (output == NULL) return 0;

	VTermScreenCell vtsc = {0};
	size_t len = 0;

	for (int i = first; i < last; i++)
	{
		VTermPos pos = {.row = i / con.size_x, .col = i % con.size_x};

		if (pos.col == 0 && i > first && !view_continues(pos.row))
		{
			// drop the blank cells at the end of the previous line
			while (len > 0 && output[len-1] == ' ') len--;
			output[len++] = '\r';
		}

		view_cell(pos, &vtsc);

		char c = cell_char(&vtsc);
		if (c != 0) output[len++] = c;
	}

	// trim the last line too if the selection runs to its end
	if (last % con.size_x == 0 && (last / con.size_x >= con.size_y
			|| !view_continues(last / con.size_x)))
	{
		while (len > 0 && output[len-1] == ' ') len--;
	}

	// a selection dragged to the bottom would otherwise end in empty lines
	if (last == con.size_x * con.size_y)
	{
		while (len > 0 && output[len-1] == '\r') len--;
	}

	if (len == 0)
	{
		free(output);
		return 0;
	}

	*selection = output;

	return len;
}

// TODO: find a way to render this once and then just paste it on
inline void draw_resize_corner(void)
{
	if (con.filled) return;
	// draw the grow icon in the bottom right corner, but not the scroll bars
	// yes, this is really awkward
	MacRegion bottom_right_corner = { 10, con.win->portRect};
	MacRegion* brc = &bottom_right_corner;
	MacRegion** old = con.win->clipRgn;

	bottom_right_corner.rgnBBox.top = bottom_right_corner.rgnBBox.bottom - 15;
	bottom_right_corner.rgnBBox.left = bottom_right_corner.rgnBBox.right - 15;

	con.win->clipRgn = &brc;
	DrawGrowIcon(con.win);
	con.win->clipRgn = old;
}

// paint the strip between the cells and the window edge in the current
// background color
static void erase_margins(void)
{
	Rect window = con.win->portRect;
	Rect past_grid = cell_rect(con.size_x, con.size_y, window);

	Rect top = window, left = window, bottom = window, right = window;
	top.top = (short)(window.top + con.bar);
	top.bottom = (short)(top.top + 2);
	left.right = (short)(window.left + 2);
	bottom.top = past_grid.top;
	right.left = past_grid.left;

	EraseRect(&top);
	EraseRect(&left);
	EraseRect(&bottom);
	EraseRect(&right);
}

// draws a run of cells at the pen, on an already erased background
static void draw_run(const char* text, short start, short length, short face, int may_copy)
{
	// drawing characters is slow, and blanks at the end wouldn't show
	if (!(face & underline))
		while (length > 0 && text[start + length - 1] == ' ') length--;
	if (length == 0) return;

	TextFace(face);
	// srcCopy is several times quicker than srcOr, but would cut off the
	// edges of styled letters
	TextMode(may_copy && face == normal ? srcCopy : srcOr);
	DrawText(text, start, length);
}

void draw_screen_color(Rect* r)
{
	// don't clobber font settings
	short save_font      = qd.thePort->txFont;
	short save_font_size = qd.thePort->txSize;
	short save_font_face = qd.thePort->txFace;
	short save_font_mode = qd.thePort->txMode;
	long save_font_fg   = qd.thePort->fgColor;
	long save_font_bg   = qd.thePort->bkColor;

	TextFont(kFontIDMonaco);
	TextSize(prefs.font_size); // fn takes short
	TextFace(normal);
	BackColor(prefs.bg_color);
	ForeColor(prefs.fg_color);

	int select_start = -1;
	int select_end = -1;
	int i = 0;

	// only draw selection if we're not in clicky mode
	if (con.mouse_mode == CLICK_SELECT)
	{
		if (con.mouse_state) update_selection_end();

		if (con.select_start_x != -1)
		{
			int a = con.select_start_x + con.select_start_y * con.size_x;
			int b = con.select_end_x + con.select_end_y * con.size_x;

			if (a < b)
			{
				select_start = a;
				select_end = b;
			}
			else
			{
				select_start = b;
				select_end = a;
			}
		}
	}

	VTermScreenCell vtsc = {0};
	VTermScreenCell run_start = {0};
	VTermPos pos = {.row = 0, .col = 0};

	char row_text[con.size_x];
	Rect run_rect;
	short vertical_offset = (short)(r->top + con.cell_height - font_offset + 2);
	short run_start_col, run_length;
	short run_face, next_face;
	int run_inverted;
	int run_fg, run_bg;
	int fg, bg;

	for (pos.row = 0; pos.row < con.size_y; pos.row++)
	{
		pos.col = 0;
		view_cell(pos, &run_start);
		run_length = 0;
		run_start_col = 0;

		run_rect = cell_rect(0, pos.row, con.win->portRect);

		Rect whole_row = rows_rect(pos.row, pos.row + 1);
		if (!RectInRgn(&whole_row, con.win->visRgn))
		{
			i += con.size_x;
			vertical_offset += con.cell_height;
			continue;
		}

		run_inverted = run_start.attrs.reverse ^ (i < select_end && i >= select_start);

		cell_colors(&run_start, &run_fg, &run_bg);

		run_face = normal;
		if (run_start.attrs.bold) run_face |= (condense|bold);
		if (run_start.attrs.italic) run_face |= (condense|italic);
		if (run_start.attrs.underline) run_face |= underline;

		for (pos.col = 0; pos.col < con.size_x; pos.col++)
		{
			view_cell(pos, &vtsc);

			uint32_t glyph = vtsc.chars[0];

			if (glyph == 0) glyph = ' ';

			// normalize some unicode
			if (glyph > 127)
			{
				if (glyph <= 0xFFFF)
				{
					glyph = (uint32_t)map_unicode(glyph);
				}
				else
				{
					glyph = (uint32_t)MAC_ROMAN_LOZENGE;
				}
			}

			row_text[pos.col] = (char)(glyph & 0xFF);

			next_face = normal;
			if (vtsc.attrs.bold) next_face |= (condense|bold);
			if (vtsc.attrs.italic) next_face |= (condense|italic);
			if (vtsc.attrs.underline) next_face |= underline;

			cell_colors(&vtsc, &fg, &bg);

			// if we cannot add this cell to the run
			if (fg != run_fg || bg != run_bg || next_face != run_face || (vtsc.attrs.reverse ^ (i < select_end && i >= select_start)) != run_inverted)
			{
				// draw what we've got so far
				if (run_inverted)
				{
					BackColor(idx2qd[run_fg]);
					ForeColor(idx2qd[run_bg]);
				}
				else
				{
					BackColor(idx2qd[run_bg]);
					ForeColor(idx2qd[run_fg]);
				}

				EraseRect(&run_rect);
				MoveTo(run_rect.left, vertical_offset);
				draw_run(row_text, run_start_col, run_length, run_face, 1);

				// then reset everything to start a new run
				run_inverted = vtsc.attrs.reverse ^ (i < select_end && i >= select_start);
				run_fg = fg;
				run_bg = bg;
				run_face = next_face;
				run_start_col = (short)pos.col;
				run_rect = cell_rect(pos.col, pos.row, con.win->portRect);
				run_length = 1;
			}
			else
			{
				run_length++;
			}

			// if we're at the last cell in the row, draw the run
			if (pos.col == con.size_x - 1)
			{
				if (run_inverted)
				{
					BackColor(idx2qd[run_fg]);
					ForeColor(idx2qd[run_bg]);
				}
				else
				{
					BackColor(idx2qd[run_bg]);
					ForeColor(idx2qd[run_fg]);
				}

				EraseRect(&run_rect);
				MoveTo(run_rect.left, vertical_offset);
				draw_run(row_text, run_start_col, run_length, run_face, 1);
			}
			else
			{
				run_rect.right += con.cell_width;
			}

			i++;
		}

		vertical_offset += con.cell_height;
	}

	BackColor(prefs.bg_color);
	erase_margins();

	// do the cursor if needed
	if (con.cursor_state && con.cursor_visible && con.view == 0)
	{
		Rect cursor = cell_rect(con.cursor_x, con.cursor_y, con.win->portRect);
		InvertRect(&cursor);
	}

	TextFont(save_font);
	TextSize(save_font_size);
	TextFace(save_font_face);
	TextMode(save_font_mode);
	qd.thePort->fgColor = save_font_fg;
	qd.thePort->bkColor = save_font_bg;

	draw_resize_corner();
}

void erase_row(int i)
{
	Rect row = cell_rect(0, i, (con.win->portRect));
	row.right = cell_rect(con.size_x, i, (con.win->portRect)).left;
	EraseRect(&row);
}

void draw_screen_fast(Rect* r)
{
	// don't clobber font settings
	short save_font      = qd.thePort->txFont;
	short save_font_size = qd.thePort->txSize;
	short save_font_face = qd.thePort->txFace;
	short save_font_mode = qd.thePort->txMode;
	long save_font_fg   = qd.thePort->fgColor;
	long save_font_bg   = qd.thePort->bkColor;

	TextFont(kFontIDMonaco);
	TextSize(prefs.font_size);
	TextFace(normal);
	int fg, bg;
	shown_colors(&fg, &bg);
	qd.thePort->bkColor = bg;
	qd.thePort->fgColor = fg;

	int select_start = -1;
	int select_end = -1;
	int i = 0;

	if (con.mouse_mode == CLICK_SELECT)
	{
		if (con.mouse_state) update_selection_end();

		if (con.select_start_x != -1)
		{
			int a = con.select_start_x + con.select_start_y * con.size_x;
			int b = con.select_end_x + con.select_end_y * con.size_x;

			if (a < b)
			{
				select_start = a;
				select_end = b;
			}
			else
			{
				select_start = b;
				select_end = a;
			}
		}
	}

	VTermPos pos = {.row = 0, .col = 0};

	char row_text[con.size_x];
	char row_invert[con.size_x];
	short row_face[con.size_x];
	Rect cr;

	VTermScreenCell here = {0};

	short vertical_offset = (short)(r->top + con.cell_height - font_offset + 2);

	for (pos.row = 0; pos.row < con.size_y; pos.row++)
	{
		Rect whole_row = rows_rect(pos.row, pos.row + 1);
		if (!RectInRgn(&whole_row, con.win->visRgn))
		{
			i += con.size_x;
			vertical_offset += con.cell_height;
			continue;
		}

		erase_row(pos.row);

		for (pos.col = 0; pos.col < con.size_x; pos.col++)
		{
			view_cell(pos, &here);

			uint32_t glyph = here.chars[0];

			if (glyph == 0) glyph = ' ';

			// normalize some unicode
			if (glyph > 127)
			{
				if (glyph <= 0xFFFF)
				{
					glyph = (uint32_t)map_unicode(glyph);
				}
				else
				{
					glyph = (uint32_t)MAC_ROMAN_LOZENGE;
				}
			}

			row_text[pos.col] = (char)(glyph & 0xFF);

			bool invert = here.attrs.reverse ^ (i < select_end && i >= select_start);
			row_invert[pos.col] = invert;

			// condense keeps bold and italic to the width of a cell
			short face = normal;
			if (here.attrs.bold) face |= (condense|bold);
			if (here.attrs.italic) face |= (condense|italic);
			row_face[pos.col] = face;

			i++;
		}

		// a plain row is still drawn in one go
		for (int start = 0, end = 1; end <= con.size_x; end++)
		{
			if (end < con.size_x && row_face[end] == row_face[start]) continue;

			MoveTo((short)(r->left + 2 + start * con.cell_width), vertical_offset);
			// past the first run, srcCopy could cut the edge of a styled letter before it
			draw_run(row_text, (short)start, (short)(end - start), row_face[start], start == 0);
			start = end;
		}

		for (int col = 0; col < con.size_x; col++)
		{
			if (row_invert[col])
			{
				cr = cell_rect(col, pos.row, con.win->portRect);
				InvertRect(&cr);
			}
		}
		vertical_offset += con.cell_height;
	}

	erase_margins();

	// do the cursor if needed
	if (con.cursor_state && con.cursor_visible && con.view == 0)
	{
		Rect cursor = cell_rect(con.cursor_x, con.cursor_y, con.win->portRect);
		InvertRect(&cursor);
	}

	TextFont(save_font);
	TextSize(save_font_size);
	TextFace(save_font_face);
	TextMode(save_font_mode);
	qd.thePort->fgColor = save_font_fg;
	qd.thePort->bkColor = save_font_bg;

	//draw_resize_corner();
}

// the strip across the top of a window that takes calls
static void draw_bar(void)
{
	int fg, bg, color;
	console_look(&fg, &bg, &color);

	GrafPtr port = qd.thePort;
	short font = port->txFont, size = port->txSize;
	Style face = port->txFace;
	long old_fg = port->fgColor, old_bg = port->bkColor;

	Rect r = con.win->portRect;
	r.bottom = (short)(r.top + con.bar);
	// without color it is the text's own colors the other way round
	BackColor(color ? redColor : fg);
	ForeColor(color ? whiteColor : bg);
	EraseRect(&r);
	TextFace(bold);

	const char* text = ccs_bar_text();
	short len = (short)strlen(text);
	short width = TextWidth(text, 0, len);
	MoveTo((short)((r.left + r.right - width) / 2), (short)(r.top + con.cell_height - font_offset + 4));
	DrawText(text, 0, len);

	TextFont(font);
	TextSize(size);
	TextFace(face);
	port->fgColor = old_fg;
	port->bkColor = old_bg;
}

void console_bar_changed(void)
{
	if (con.bar == 0) return;
	GrafPtr old;
	GetPort(&old);
	SetPort(con.win);
	Rect r = con.win->portRect;
	r.bottom = (short)(r.top + con.bar);
	InvalRect(&r);
	SetPort(old);
}

void console_bar(int on)
{
	short height = on ? (short)(con.cell_height + 4) : 0;
	if (height == con.bar) return;
	con.bar = height;

	// a filled screen keeps its size, with fewer rows under the bar
	if (con.filled)
	{
		console_fit_screen();
		return;
	}

	GrafPtr old;
	GetPort(&old);
	SetPort(con.win);
	SizeWindow(con.win, (short)(con.cell_width * con.size_x + 4),
			(short)(con.cell_height * con.size_y + 4 + con.bar), true);
	EraseRect(&con.win->portRect);
	InvalRect(&con.win->portRect);
	SetPort(old);
}

void draw_screen(Rect* r)
{
	if (con.bar != 0) draw_bar();
	if (con.clock.on)
	{
		clock_draw();
		return;
	}
	Rect grid = *r;
	grid.top = (short)(grid.top + con.bar);
	r = &grid;
	// the color drawing needs a color screen: names in color would vanish
	if (prefs.display_mode == FASTEST || !on_color_screen())
	{
		draw_screen_fast(r);
	}
	else
	{
		draw_screen_color(r);
	}
}

void ruler(Rect* r)
{
	char itoc[] = {'0','1','2','3','4','5','6','7','8','9'};

	for (int x = 0; x < con.size_x; x++)
		for (int y = 0; y < con.size_y; y++)
			draw_char(x, y, r, itoc[x%10]);
}

int is_printable(char c)
{
	if (c >= 32 && c <= 126) return 1; else return 0;
}

void print_int(int d)
{
	char itoc[] = {'0','1','2','3','4','5','6','7','8','9'};

	char buffer[12] = {0};
	int i = 10;
	int negative = 0;

	if (d == 0)
	{
		buffer[0] = '0';
		i = -1;
	}

	if (d < 0)
	{
		negative = 1;
		d *= -1;
	}

	for (; d > 0; i--)
	{
		buffer[i] = itoc[d % 10];
		d /= 10;
	}

	if (negative) buffer[i] = '-';

	print_string(buffer+i+1-negative);
}

void printf_i(const char* str, ...)
{
	va_list args;
	va_start(args, str);

	while (*str != '\0')
	{
		if (*str == '%')
		{
			str++;
			switch (*str)
			{
				case 'd':
					print_int(va_arg(args, int));
					break;
				case 's':
					print_string(va_arg(args, char*));
					break;
				case '\0':
					write_vterm(str-1, 1);
					break;
				default:
					va_arg(args, int); // ignore
					write_vterm(str-1, 2);
					break;
			}
		}
		else
		{
			write_vterm(str, 1);
		}

		str++;
	}

	va_end(args);
}

int bell(void* user)
{
	(void)user;
	SysBeep(30);

	return 1;
}

int movecursor(VTermPos pos, VTermPos oldpos, int visible, void *user)
{
	(void)oldpos; (void)visible; (void)user;
	// invalidated once per write: see cursor_moving and console_flush
	con.cursor_x = pos.col;
	con.cursor_y = pos.row;

	return 1;
}

int damage(VTermRect rect, void *user)
{
	(void)user;
	damage_cells(&con.changes, rect.start_row, rect.end_row, rect.start_col, rect.end_col);

	return 1;
}

static int moverect(VTermRect dest, VTermRect src, void *user)
{
	(void)user;
	// only whole rows are slid, anything else is repainted
	if (dest.start_col != 0 || dest.end_col != con.size_x || src.start_col != 0) return 0;

	int top = MIN(dest.start_row, src.start_row);
	int bottom = dest.end_row > src.end_row ? dest.end_row : src.end_row;
	int by = src.start_row - dest.start_row;

	if (damage_scroll(&con.changes, top, bottom, by)) return 1;

	console_flush();
	return damage_scroll(&con.changes, top, bottom, by);
}

int settermprop(VTermProp prop, VTermValue *val, void *user)
{
	(void)user;
	switch (prop)
	{
		case VTERM_PROP_TITLE: // string, possibly in pieces
		{
			if (val->string.initial) con.title_len = 0;

			size_t len = val->string.len;
			if (len > sizeof(con.title) - con.title_len) len = sizeof(con.title) - con.title_len;
			memcpy(&con.title[con.title_len], val->string.str, len);
			con.title_len += len;

			if (val->string.final) set_window_title(con.win, con.title, con.title_len);
			return 1;
		}
		case VTERM_PROP_CURSORVISIBLE: // bool
			con.cursor_visible = val->boolean;
			invalidate_cursor();
			return 1;
		case VTERM_PROP_MOUSE: // number
			// record whether or not the terminal wants mouse clicks
			con.mouse_mode = (val->number == VTERM_PROP_MOUSE_CLICK) ? CLICK_SEND : CLICK_SELECT;
			damage_selection();
			clear_selection();
			return 1;
		case VTERM_PROP_ALTSCREEN: // bool
		case VTERM_PROP_ICONNAME: // string
		case VTERM_PROP_REVERSE: //bool
		case VTERM_PROP_CURSORSHAPE: // number
		case VTERM_PROP_CURSORBLINK: // bool
		default:
			break;
	}

	return 0;
}

void output_callback(const char *s, size_t len, void *user)
{
	(void)user;
	console_input(s, len);
}

const VTermScreenCallbacks vtscrcb =
{
	.damage = damage,
	.moverect = moverect,
	.movecursor = movecursor,
	.settermprop = settermprop,
	.bell = bell,
	.resize = NULL,
	.sb_pushline = sb_pushline,
	.sb_popline = NULL,
	.sb_clear = sb_clear
};

void font_size_change()
{
	clear_selection();

	// don't clobber font settings
	short save_font = qd.thePort->txFont;
	short save_font_size = qd.thePort->txSize;
	short save_font_face = qd.thePort->txFace;
	// BackColor and ForeColor can't put back what a port held: they take color
	// names, not pixel values
	RGBColor save_fg, save_bg;
	GetForeColor(&save_fg);
	GetBackColor(&save_bg);

	BackColor(prefs.bg_color);
	ForeColor(prefs.fg_color);

	TextFont(kFontIDMonaco);
	TextSize(prefs.font_size);
	TextFace(normal);

	FontInfo fi = {0};
	GetFontInfo(&fi);

	con.cell_height = (short)(fi.ascent + fi.descent + fi.leading + 1);
	font_offset = fi.descent;

	// you'd think this would be the correct way to determine character size
	// but no
	//con.cell_width = fi.widMax;

	con.cell_width = CharWidth(' ');

	TextFont(save_font);
	TextSize(save_font_size);
	TextFace(save_font_face);

	if (con.bar != 0) con.bar = (short)(con.cell_height + 4);
	if (con.filled) console_fit_screen();
	else SizeWindow(con.win, (short)(con.cell_width * con.size_x + 4),
			(short)(con.cell_height * con.size_y + 4 + con.bar), true);
	EraseRect(&(con.win->portRect));
	InvalRect(&(con.win->portRect));

	RGBForeColor(&save_fg);
	RGBBackColor(&save_bg);
}

void console_setup(void)
{
	initialize_unicode_map();
	setup_key_translation();
}

struct console* console_for_window(WindowPtr w)
{
	if (w == NULL || ((WindowPeek)w)->windowKind != userKind) return NULL;
	return (struct console*)GetWRefCon(w);
}

void console_select(struct console* c)
{
	current_console = c;
	SetPort(c->win);
}

void console_close(struct console* c)
{
	history_trim(&c->history, 0);
	vterm_free(c->vterm);
	DisposeWindow(c->win);
	if (current_console == c) current_console = NULL;
	free(c);
}

// more than libvterm needs for each cell of the screen
#define BYTES_PER_CELL 80L

int console_has_room(int rows, int columns, int keep_spare)
{
	long needed = BYTES_PER_CELL * rows * columns + (keep_spare ? SPARE_MEMORY : 0);
	return FreeMem() > needed;
}

struct console* console_new(int hidden)
{
	if (!console_has_room(24, 80, 1)) return NULL;

	// windows after the first are offset so they don't hide each other
	short offset = 0;
	for (WindowPtr w = FrontWindow(); w != NULL; w = (WindowPtr)((WindowPeek)w)->nextWindow)
	{
		if (console_for_window(w) != NULL) offset = (short)(offset + 20);
	}

	struct console* previous = current_console;
	struct console* c = calloc(1, sizeof(*c));
	if (c == NULL) return NULL;

	c->cursor_visible = 1;
	c->mouse_mode = CLICK_SELECT;
	current_console = c;

	// don't clobber font settings
	short save_font = qd.thePort->txFont;
	short save_font_size = qd.thePort->txSize;
	short save_font_face = qd.thePort->txFace;

	con.size_x = 80;
	con.size_y = 24;

	TextFont(kFontIDMonaco);
	TextSize(prefs.font_size);
	TextFace(normal);

	FontInfo fi = {0};
	GetFontInfo(&fi);

	con.cell_height = (short)(fi.ascent + fi.descent + fi.leading + 1);
	font_offset = fi.descent;
	con.cell_width = CharWidth(' ');

	TextFont(save_font);
	TextSize(save_font_size);
	TextFace(save_font_face);

	Rect initial_window_bounds = qd.screenBits.bounds;

	InsetRect(&initial_window_bounds, 20, 20);
	initial_window_bounds.top += 40;

	Rect screen = qd.screenBits.bounds;
	short height = (short)(con.cell_height * con.size_y + 4);
	short width = (short)(con.cell_width * con.size_x + 4);

	// start the cascade again rather than run off the screen
	int room_down = screen.bottom - initial_window_bounds.top - height;
	int room_across = screen.right - initial_window_bounds.left - width;
	int room = room_down < room_across ? room_down : room_across;
	offset = room > 0 ? (short)(offset % (room / 20 * 20 + 20)) : 0;
	OffsetRect(&initial_window_bounds, offset, offset);

	initial_window_bounds.bottom = (short)(initial_window_bounds.top + height);
	initial_window_bounds.right = (short)(initial_window_bounds.left + width);

	ConstStr255Param title = (ConstStr255Param)"\pArLeeTermy";

	WindowPtr win = NewWindow(NULL, &initial_window_bounds, title, !hidden, documentProc,
			hidden ? NULL : (WindowPtr)-1, true, (long)c);
	c->vterm = win != NULL ? vterm_new(con.size_y, con.size_x) : NULL;
	if (c->vterm == NULL)
	{
		if (win != NULL) DisposeWindow(win);
		free(c);
		current_console = previous;
		return NULL;
	}

	Rect portRect = win->portRect;

	SetPort(win);
	EraseRect(&portRect);

	con.win = win;

	con.cursor_x = 0;
	con.cursor_y = 0;

	vterm_set_utf8(con.vterm, 1);
	VTermState* vtermstate = vterm_obtain_state(con.vterm);
	vterm_state_reset(vtermstate, 1);

	VTermColor fg = { .type = VTERM_COLOR_INDEXED };
	fg.indexed.idx = qd2idx(prefs.fg_color);

	VTermColor bg  = { .type = VTERM_COLOR_INDEXED };
	bg.indexed.idx = qd2idx(prefs.bg_color);

	vterm_state_set_default_colors(vtermstate, &fg, &bg);

	vterm_output_set_callback(con.vterm, output_callback, NULL);

	con.vts = vterm_obtain_screen(con.vterm);
	vterm_screen_reset(con.vts, 1);
	vterm_screen_set_callbacks(con.vts, &vtscrcb, NULL);
	// report a line's characters together. VTERM_DAMAGE_SCROLL loses changes.
	vterm_screen_set_damage_merge(con.vts, VTERM_DAMAGE_ROW);

	return c;
}

void update_console_colors(void)
{
	VTermState* vtermstate = vterm_obtain_state(con.vterm);

	VTermColor fg = { .type = VTERM_COLOR_INDEXED };
	fg.indexed.idx = qd2idx(prefs.fg_color);

	VTermColor bg  = { .type = VTERM_COLOR_INDEXED };
	bg.indexed.idx = qd2idx(prefs.bg_color);

	vterm_state_set_default_colors(vtermstate, &fg, &bg);

	InvalRect(&(con.win->portRect));
}

