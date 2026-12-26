#include "termy.h"
#include "away.h"
#include "programs.h"
#include "shell.h"

#include <AppleEvents.h>
#include <DateTimeUtils.h>
#include <Menus.h>
#include <Sound.h>
#include <TextUtils.h>

// the clock, date and code boxes are drawn off screen, then copied as one
#define WIDTH 400
#define HEIGHT 128
#define ROW_BYTES (((WIDTH + 15) / 16) * 2)

#define DRIFT_TICKS 4 // between one-pixel moves
#define BOXES_TICKS (8 * 60) // boxes go away when typing stops

// the system's count of HideCursor calls: 0 while the pointer shows
static pascal short cursor_state(void) TWOWORDINLINE(0x3EB8, 0x08D0);

static int asked;
static int on;

void away_start(void)
{
	asked = 1;
}

int away_is_on(void)
{
	return on;
}

int away_is_wanted(void)
{
	return asked;
}

struct lock
{
	WindowPtr cover;
	GrafPort clock; // off screen
	GrafPort bar; // for painting out the menu bar
	Rect screen; // the main screen
	Point at; // top left of the clock, on the main screen
	Point step;
	Str255 time;
	Str255 date;
	int boxes; // shown or not
	char typed[4];
	int count;
	uint32_t last_typed;
};

static uint8_t bits[ROW_BYTES * HEIGHT];

static void centered(const unsigned char* s, short baseline)
{
	MoveTo((short)((WIDTH - StringWidth(s)) / 2), baseline);
	DrawString(s);
}

static void render(struct lock* lock)
{
	SetPort(&lock->clock);
	EraseRect(&lock->clock.portRect);

	TextFont(kFontIDGeneva);
	TextSize(48);
	centered(lock->time, 54);
	TextSize(12);
	centered(lock->date, 76);

	if (!lock->boxes) return;
	for (int i = 0; i < 4; i++)
	{
		Rect box;
		SetRect(&box, (short)(WIDTH / 2 - 51 + i * 28), 92, (short)(WIDTH / 2 - 33 + i * 28), 114);
		FrameRect(&box);
		if (i >= lock->count) continue;
		InsetRect(&box, 4, 6);
		PaintOval(&box);
	}
}

// the text color of the terminal, where it would show on black
static long clock_color(void)
{
	GDHandle screen = GetMainDevice();
	int color = TestDeviceAttribute(screen, gdDevType) && (**(**screen).gdPMap).pixelSize >= 4;
	return color && prefs.fg_color != blackColor ? prefs.fg_color : whiteColor;
}

static void show_clock(struct lock* lock, short shift)
{
	Rect from = lock->clock.portRect;
	Rect to = from;
	OffsetRect(&to, (short)(lock->at.h + shift - lock->cover->portRect.left), lock->at.v);

	SetPort(lock->cover);
	// the window's corner need not be the main screen's
	Point corner = { 0, 0 };
	GlobalToLocal(&corner);
	OffsetRect(&to, corner.h, corner.v);

	ForeColor(clock_color());
	BackColor(blackColor);
	CopyBits(&lock->clock.portBits, &lock->cover->portBits, &from, &to, srcCopy, NULL);
}

static void paint_menu_bar(struct lock* lock)
{
	Rect r = lock->screen;
	r.bottom = (short)(r.top + GetMBarHeight());

	SetPort(&lock->bar);
	PaintRect(&r);
}

static void paint_all(struct lock* lock)
{
	SetPort(lock->cover);
	ForeColor(blackColor);
	PaintRect(&lock->cover->portRect);
	show_clock(lock, 0);
}

static void refresh(struct lock* lock)
{
	unsigned long now;
	Str255 time, date;
	GetDateTime(&now);
	// both follow the Mac's own settings, such as 12 or 24 hours
	TimeString((long)now, false, time, NULL);
	DateString((long)now, longDate, date, NULL);

	if (memcmp(time, lock->time, time[0] + 1) == 0 && memcmp(date, lock->date, date[0] + 1) == 0) return;
	memcpy(lock->time, time, time[0] + 1);
	memcpy(lock->date, date, date[0] + 1);
	render(lock);
}

static void drift(struct lock* lock)
{
	short right = (short)(lock->screen.right - WIDTH);
	short bottom = (short)(lock->screen.bottom - HEIGHT);

	if (lock->at.h + lock->step.h < lock->screen.left || lock->at.h + lock->step.h > right)
		lock->step.h = (short)-lock->step.h;
	if (lock->at.v + lock->step.v < lock->screen.top || lock->at.v + lock->step.v > bottom)
		lock->step.v = (short)-lock->step.v;

	lock->at.h = (short)(lock->at.h + lock->step.h);
	lock->at.v = (short)(lock->at.v + lock->step.v);
	show_clock(lock, 0);
}

static void set_boxes(struct lock* lock, int boxes, int count)
{
	lock->boxes = boxes;
	lock->count = count;
	render(lock);
	show_clock(lock, 0);
}

static void shake(struct lock* lock)
{
	static const short shifts[] = { -10, 10, -8, 8, -4, 4, 0 };
	for (size_t i = 0; i < sizeof(shifts) / sizeof(shifts[0]); i++)
	{
		UInt32 ticks;
		show_clock(lock, shifts[i]);
		Delay(3, &ticks);
	}
}

// returns 1 if this key wakes the Mac
static int key(struct lock* lock, char c)
{
	if (prefs.away_code < 0) return 1;

	lock->last_typed = TickCount();
	int count = lock->count;

	if (c == kEscapeCharCode)
	{
		set_boxes(lock, 0, 0);
		return 0;
	}
	if (c == kBackspaceCharCode && count > 0) count--;
	if (c >= '0' && c <= '9') lock->typed[count++] = c;
	set_boxes(lock, 1, count);
	if (count < 4) return 0;

	int code = 0;
	for (int i = 0; i < 4; i++) code = code * 10 + lock->typed[i] - '0';
	if (code == prefs.away_code) return 1;

	shake(lock);
	set_boxes(lock, 1, 0);
	return 0;
}

static void cover_screens(struct lock* lock)
{
	// the desktop spans every monitor, all but the menu bar
	Rect all;
	UnionRect(&(**GetGrayRgn()).rgnBBox, &qd.screenBits.bounds, &all);
	lock->screen = qd.screenBits.bounds;

	lock->cover = NewCWindow(NULL, &all, (ConstStr255Param)"\p", true, plainDBox, (WindowPtr)-1, false, 0);
	if (lock->cover == NULL) return;

	OpenPort(&lock->bar);

	OpenPort(&lock->clock);
	BitMap map = { (Ptr)bits, ROW_BYTES, { 0, 0, HEIGHT, WIDTH } };
	SetPortBits(&map);
	lock->clock.portRect = map.bounds;
	RectRgn(lock->clock.visRgn, &map.bounds);
	ClipRect(&map.bounds);
}

void away_run(void)
{
	if (!asked) return;
	asked = 0;

	// a resolution still being tried is not kept
	shell_closing(NULL);

	struct lock lock;
	memset(&lock, 0, sizeof(lock));
	cover_screens(&lock);
	if (lock.cover == NULL)
	{
		SysBeep(30);
		return;
	}

	lock.at.h = (short)(lock.screen.left + (long)TickCount() % (lock.screen.right - lock.screen.left - WIDTH));
	lock.at.v = (short)(lock.screen.top + (long)TickCount() % (lock.screen.bottom - lock.screen.top - HEIGHT));
	lock.step.h = lock.step.v = 1;
	refresh(&lock);

	ProcessSerialNumber self;
	GetCurrentProcess(&self);
	HideCursor();
	// such as the Return that asked for this, still held down
	FlushEvents(mDownMask | mUpMask | keyDownMask | autoKeyMask, 0);

	uint32_t moved = TickCount();
	int woken = 0;
	on = 1;
	while (!woken && !programs_quit_requested())
	{
		EventRecord event;
		WaitNextEvent(everyEvent, &event, DRIFT_TICKS, NULL);

		switch (event.what)
		{
			case updateEvt:
				BeginUpdate((WindowPtr)event.message);
				if ((WindowPtr)event.message == lock.cover) paint_all(&lock);
				EndUpdate((WindowPtr)event.message);
				break;

			case keyDown:
				woken = key(&lock, (char)(event.message & charCodeMask));
				break;

			case mouseDown:
				// with a code, a click brings up the boxes to type it into
				if (prefs.away_code < 0) woken = 1;
				else
				{
					lock.last_typed = TickCount();
					set_boxes(&lock, 1, lock.count);
				}
				break;

			case osEvt:
				// stay in front if something else opens
				if ((event.message >> 24) == suspendResumeMessage && !(event.message & resumeFlag))
					SetFrontProcess(&self);
				break;

			case kHighLevelEvent:
				AEProcessAppleEvent(&event);
				break;
		}

		if (TickCount() - moved >= DRIFT_TICKS)
		{
			moved = TickCount();
			refresh(&lock);
			drift(&lock);
			// system boxes, such as Force Quit, bring the pointer back
			if (cursor_state() >= 0) HideCursor();
		}
		paint_menu_bar(&lock);

		if (lock.boxes && TickCount() - lock.last_typed > BOXES_TICKS) set_boxes(&lock, 0, 0);
	}

	on = 0;
	ClosePort(&lock.clock);
	ClosePort(&lock.bar);
	DisposeWindow(lock.cover);
	DrawMenuBar();
	FlushEvents(mDownMask | mUpMask | keyDownMask | autoKeyMask, 0);
	InitCursor();
}
