#include "termy.h"
#include "console.h"
#include "clock.h"

#include <DateTimeUtils.h>
#include <Fonts.h>
#include <QDOffscreen.h>

#include <stdio.h>

// three across and five down, from the top left
static const unsigned short digits[10] = {
	0x7B6F, 0x1249, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
};

// the sizes of things, in half blocks of a digit
#define DIGIT_WIDTH 6
#define DIGIT_HEIGHT 10
#define TIME_WIDTH 51

struct look
{
	int fg, bg; // classic colors
	int color; // show each part in its own color
	int can_dim;
};

struct shape
{
	short half; // pixels in half a block
	short pad; // between the digits and their box
	short text_size;
	short width, height; // of both boxes together
	short time_height, date_height; // of each box
};

static void clock_repaint(void)
{
	GrafPtr old;
	GetPort(&old);
	SetPort(con.win);
	InvalRect(&con.win->portRect);
	SetPort(old);
}

void clock_start(void)
{
	con.clock.on = 1;
	con.clock.shown = 0;
	clock_repaint();
}

int clock_key(unsigned char c)
{
	if (c != 'q' && c != 'Q' && c != 0x03) return 1;
	con.clock.on = 0;
	clock_repaint();
	return 0;
}

void clock_idle(void)
{
	unsigned long now;
	GetDateTime(&now);
	if (now == con.clock.shown) return;
	con.clock.shown = now;
	clock_repaint();
}

static struct shape fit(const Rect* window)
{
	struct shape s;
	int across = (window->right - window->left - 16) / (TIME_WIDTH + 2);
	int down = (window->bottom - window->top - 48) / (DIGIT_HEIGHT + 1);
	int half = across < down ? across : down;

	s.half = (short)(half < 2 ? 2 : half);
	s.pad = (short)(s.half / 2 + 1);
	s.text_size = (short)(s.half > 6 ? 18 : s.half > 4 ? 12 : 9);
	s.width = (short)(TIME_WIDTH * s.half + 2 * s.pad + 2);
	s.time_height = (short)(DIGIT_HEIGHT * s.half + 2 * s.pad + 2);
	s.date_height = (short)(s.text_size + 14);
	s.height = (short)(s.time_height + s.date_height);
	return s;
}

static void block(short left, short top, short half, int x, int y)
{
	Rect r;
	SetRect(&r, (short)(left + x * half), (short)(top + y * half),
			(short)(left + (x + 2) * half), (short)(top + (y + 2) * half));
	PaintRect(&r);
}

// the box lines, or a darker shade of them on every other second
static void box_color(const struct look* look, int dim)
{
	// cyan, as QuickDraw shows it, at half strength
	static const RGBColor dim_cyan = { 0x0155, 0x55AA, 0x752F };
	static const RGBColor gray = { 0x7FFF, 0x7FFF, 0x7FFF };

	if (dim && look->can_dim) RGBForeColor(look->color ? &dim_cyan : &gray);
	else ForeColor(look->color ? cyanColor : look->fg);
}

// a part's color, unless it would vanish into the background
static void part_color(const struct look* look, int color)
{
	ForeColor(look->color && color != look->bg ? color : look->fg);
}

static void paint(const struct look* look, const struct shape* s, short left, short top,
		const DateTimeRec* when, int dim)
{
	int hour = when->hour % 12 == 0 ? 12 : when->hour % 12;
	int figures[6] = { hour / 10, hour % 10, when->minute / 10, when->minute % 10,
			when->second / 10, when->second % 10 };
	// where each begins, in half blocks
	static const short at[6] = { 0, 7, 19, 26, 38, 45 };

	short x = (short)(left + 1 + s->pad);
	short y = (short)(top + 1 + s->pad);
	part_color(look, greenColor);
	for (int i = 0; i < 6; i++)
		for (int bit = 0; bit < 15; bit++)
			if (digits[figures[i]] & (0x4000 >> bit))
				block((short)(x + at[i] * s->half), y, s->half, bit % 3 * 2, bit / 3 * 2);

	part_color(look, whiteColor);
	for (int colon = 0; colon < 2; colon++)
	{
		short from = (short)(x + (15 + 19 * colon) * s->half);
		block(from, y, s->half, 0, 2);
		block(from, y, s->half, 0, 6);
	}

	char date[32];
	int length = snprintf(date, sizeof(date), "%04d-%02d-%02d [%s]",
			when->year, when->month, when->day, when->hour < 12 ? "AM" : "PM");
	TextFont(kFontIDMonaco);
	TextSize(s->text_size);
	TextFace(bold);

	Rect time_box, date_box;
	SetRect(&time_box, left, top, (short)(left + s->width), (short)(top + s->time_height));
	short date_width = (short)(TextWidth(date, 0, (short)length) + 12);
	short date_left = (short)(left + (s->width - date_width) / 2);
	SetRect(&date_box, date_left, (short)(time_box.bottom - 1),
			(short)(date_left + date_width), (short)(time_box.bottom - 1 + s->date_height));

	box_color(look, dim);
	FrameRect(&time_box);
	// a break in the line on each side of the date
	Rect gap;
	SetRect(&gap, (short)(date_box.left - 4), (short)(time_box.bottom - 1),
			(short)(date_box.right + 4), time_box.bottom);
	EraseRect(&gap);
	FrameRect(&date_box);

	part_color(look, yellowColor);
	MoveTo((short)(date_left + 6), (short)(date_box.top + (s->date_height + s->text_size) / 2 - 1));
	DrawText(date, 0, (short)length);
}

// everything around the clock, so that painting over it never flickers
static void erase_around(const Rect* window, const Rect* inside)
{
	Rect r = *window;
	r.bottom = inside->top;
	EraseRect(&r);
	r = *window;
	r.top = inside->bottom;
	EraseRect(&r);
	SetRect(&r, window->left, inside->top, inside->left, inside->bottom);
	EraseRect(&r);
	SetRect(&r, inside->right, inside->top, window->right, inside->bottom);
	EraseRect(&r);
}

void clock_draw(void)
{
	// most calls have nothing to repaint
	if (EmptyRgn(con.win->visRgn)) return;

	struct look look;
	int depth = console_look(&look.fg, &look.bg, &look.color);
	look.can_dim = depth > 1;

	Rect window = con.win->portRect;
	window.top = (short)(window.top + con.bar);
	struct shape s = fit(&window);
	Rect area;
	SetRect(&area, 0, 0, s.width, s.height);

	unsigned long now;
	DateTimeRec when;
	GetDateTime(&now);
	SecondsToDate(now, &when);

	short left = (short)((window.right + window.left - s.width) / 2);
	short top = (short)((window.bottom + window.top - s.height) / 2);
	Rect to = area;
	OffsetRect(&to, left, top);

	SetPort(con.win);
	short font = con.win->txFont, size = con.win->txSize;
	Style face = con.win->txFace;
	long fg = con.win->fgColor, bg = con.win->bkColor;

	BackColor(look.bg);
	erase_around(&window, &to);

	// drawn out of sight, which also allows more shades than the window has
	GWorldPtr world;
	if (NewGWorld(&world, 8, &area, NULL, NULL, useTempMem) == noErr
			|| NewGWorld(&world, 8, &area, NULL, NULL, 0) == noErr)
	{
		CGrafPtr port;
		GDHandle device;
		GetGWorld(&port, &device);
		SetGWorld(world, NULL);
		LockPixels(GetGWorldPixMap(world));
		ForeColor(look.fg);
		BackColor(look.bg);
		EraseRect(&area);
		paint(&look, &s, 0, 0, &when, when.second & 1);
		SetGWorld(port, device);

		ForeColor(blackColor);
		BackColor(whiteColor);
		CopyBits(&((GrafPtr)world)->portBits, &con.win->portBits, &area, &to, srcCopy, NULL);
		DisposeGWorld(world);
	}
	else
	{
		EraseRect(&to);
		paint(&look, &s, left, top, &when, when.second & 1);
	}

	TextFont(font);
	TextSize(size);
	TextFace(face);
	con.win->fgColor = fg;
	con.win->bkColor = bg;
}
