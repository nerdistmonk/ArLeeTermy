#include "termy.h"
#include "console.h"
#include "procs.h"

#include <AppleEvents.h>
#include <MacMemory.h>

#include <stdio.h>

#define LIST_MAX 40
#define REFRESH_TICKS (2 * 60)
#define PATIENCE_TICKS (5 * 60)

struct program
{
	ProcessSerialNumber psn;
	ProcessInfoRec info;
	Str31 name;
};

static struct program list[LIST_MAX];
static int count;

static int same(const ProcessSerialNumber* a, const ProcessSerialNumber* b)
{
	Boolean result = false;
	return SameProcess(a, b, &result) == noErr && result;
}

static void look(void)
{
	ProcessSerialNumber psn = { 0, kNoProcess };

	count = 0;
	while (count < LIST_MAX && GetNextProcess(&psn) == noErr)
	{
		struct program* p = &list[count];
		memset(p, 0, sizeof(*p));
		p->info.processInfoLength = sizeof(p->info);
		p->info.processName = p->name;
		if (GetProcessInformation(&psn, &p->info) != noErr) continue;
		p->psn = psn;

		// a name must not be able to steer the terminal
		for (int i = 1; i <= p->name[0]; i++)
			if (p->name[i] < ' ' || p->name[i] == 0x7F) p->name[i] = ' ';
		count++;
	}
}

static int find(const ProcessSerialNumber* psn)
{
	for (int i = 0; i < count; i++)
		if (same(&list[i].psn, psn)) return i;
	return -1;
}

// keeps the choice on the same program, or the same row if it has gone
static void settle(struct procs* view)
{
	int i = find(&view->chosen);
	if (i >= 0) view->index = i;
	else if (view->index >= count) view->index = count - 1;
	if (view->index < 0) view->index = 0;
	if (count > 0) view->chosen = list[view->index].psn;
}

static void size_text(char* text, size_t len, unsigned long bytes)
{
	unsigned long k = bytes / 1024;
	if (k < 1024) snprintf(text, len, "%luK", k);
	else
	{
		unsigned long tenths = (k * 10 + 512) / 1024;
		snprintf(text, len, "%lu.%luMB", tenths / 10, tenths % 10);
	}
}

// the list being put together, cut to fit the window
static struct
{
	char text[8192];
	size_t len;
	int lines;
} frame;

static void add(const char* s, size_t len)
{
	if (len > sizeof(frame.text) - frame.len) len = sizeof(frame.text) - frame.len;
	memcpy(&frame.text[frame.len], s, len);
	frame.len += len;
}

static void add_text(const char* s)
{
	add(s, strlen(s));
}

// One line made of a styled start and a plain rest. Never as wide as the window,
// so that it cannot wrap and upset the count of lines.
static void add_line(const char* style, const char* start, const char* rest)
{
	if (frame.lines >= con.size_y) return;
	if (frame.lines > 0) add_text("\r\n");

	size_t room = (size_t)(con.size_x - 1);
	size_t len = strlen(start);
	if (len > room) len = room;
	add_text(style);
	add(start, len);
	add_text("\033[0m");

	room -= len;
	len = strlen(rest);
	add(rest, len > room ? room : len);
	add_text("\033[K");
	frame.lines++;
}

static int message_lines(const struct procs* view)
{
	switch (view->state)
	{
		case PROCS_NOTE: return 1;
		case PROCS_CONFIRM: return view->helper ? 2 : 1;
		case PROCS_STILL_OPEN: return 4;
		default: return 0;
	}
}

static void build(struct procs* view)
{
	char line[128];
	// header, gap, free memory, keys and any message
	int shown = con.size_y - 4 - message_lines(view);
	if (shown < 1) shown = 1;

	if (view->top > view->index) view->top = view->index;
	if (view->top <= view->index - shown) view->top = view->index - shown + 1;
	if (view->top > count - shown) view->top = count - shown;
	if (view->top < 0) view->top = 0;

	frame.len = 0;
	frame.lines = 0;

	snprintf(line, sizeof(line), "  %-31s %s", "NAME", "MEMORY USED / GIVEN");
	add_line(name_style(NAME_FOLDER), line, "");

	for (int i = view->top; i < count && i < view->top + shown; i++)
	{
		const struct program* p = &list[i];
		char name[34], memory[40], used[16], given[16];
		unsigned long size = p->info.processSize;
		unsigned long unused = p->info.processFreeMem;

		size_text(used, sizeof(used), size > unused ? size - unused : 0);
		size_text(given, sizeof(given), size);
		snprintf(name, sizeof(name), "%c %-31.*s", i == view->index ? '>' : ' ',
				p->name[0], (const char*)&p->name[1]);
		snprintf(memory, sizeof(memory), " %7s / %s", used, given);

		if (i == view->index)
		{
			snprintf(line, sizeof(line), "%s%-19s", name, memory);
			add_line("\033[7m", line, "");
		}
		else add_line(name_style(NAME_PROGRAM), name, memory);
	}

	add_line("", "", "");
	size_text(line + 2, sizeof(line) - 2, (unsigned long)TempFreeMem());
	line[0] = ':';
	line[1] = ' ';
	add_line(name_style(NAME_FOLDER), "Free Mem", line);
	add_line("", "", "Arrows choose   e quit   q leave");

	if (view->state == PROCS_NOTE) add_line("", "", view->note);
	else if (view->state == PROCS_CONFIRM && view->helper)
	{
		snprintf(line, sizeof(line), "%.*s works in the background and may",
				view->asked_name[0], (const char*)&view->asked_name[1]);
		add_line("", "", line);
		add_line("", "", "stay off until you restart. Quit it? (y/n)");
	}
	else if (view->state == PROCS_CONFIRM)
	{
		snprintf(line, sizeof(line), "Quit %.*s? (y/n)",
				view->asked_name[0], (const char*)&view->asked_name[1]);
		add_line("", "", line);
	}
	else if (view->state == PROCS_STILL_OPEN)
	{
		snprintf(line, sizeof(line), "%.*s is still open. Pick it from the",
				view->asked_name[0], (const char*)&view->asked_name[1]);
		add_line("", "", line);
		add_line("", "", "menu at the top right. Answer anything it's");
		add_line("", "", "asking. If it's stuck, press Command-Option-");
		add_line("", "", "Escape while you're there.");
	}
}

// back to the first line of what is on the screen
static void rewind_to_top(const struct procs* view)
{
	char up[16];
	if (view->lines > 1)
	{
		snprintf(up, sizeof(up), "\033[%dA", view->lines - 1);
		terminal_write(up, strlen(up));
	}
	terminal_write("\r", 1);
}

static void show(struct procs* view)
{
	build(view);

	unsigned long sum = 5381;
	for (size_t i = 0; i < frame.len; i++) sum = sum * 33 + (unsigned char)frame.text[i];

	// rewriting what is already there would only make it flicker
	if (view->lines > 0 && sum == view->sum && con.size_x == view->columns && con.size_y == view->rows) return;

	rewind_to_top(view);
	terminal_write(frame.text, frame.len);
	terminal_write("\033[J", 3);

	view->lines = frame.lines;
	view->sum = sum;
	view->columns = con.size_x;
	view->rows = con.size_y;
}

static void refresh(struct procs* view)
{
	look();
	settle(view);

	if (view->state >= PROCS_CONFIRM)
	{
		if (find(&view->asked) < 0) view->state = PROCS_QUIET;
		else if (view->state == PROCS_WAITING && (long)(TickCount() - view->patience) >= 0)
			view->state = PROCS_STILL_OPEN;
	}

	show(view);
	view->next = TickCount() + REFRESH_TICKS;
}

// shows "text", with the program's name where it has "%.*s"
static void note(struct procs* view, const char* text, const struct program* p)
{
	snprintf(view->note, sizeof(view->note), text, p->name[0], (const char*)&p->name[1]);
	view->state = PROCS_NOTE;
}

static OSErr send_quit(const ProcessSerialNumber* psn)
{
	AEAddressDesc address;
	AppleEvent event, reply;

	OSErr err = AECreateDesc(typeProcessSerialNumber, psn, sizeof(*psn), &address);
	if (err != noErr) return err;

	err = AECreateAppleEvent(kCoreEventClass, kAEQuitApplication, &address,
			kAutoGenerateReturnID, kAnyTransactionID, &event);
	AEDisposeDesc(&address);
	if (err != noErr) return err;

	// never wait: it may have a question of its own to ask
	err = AESend(&event, &reply, kAENoReply | kAEAlwaysInteract | kAECanSwitchLayer,
			kAENormalPriority, kAEDefaultTimeout, NULL, NULL);
	AEDisposeDesc(&event);
	return err;
}

// asks first, unless it is one that can't be quit
static void offer_quit(struct procs* view)
{
	if (view->index >= count) return;

	const struct program* p = &list[view->index];
	ProcessSerialNumber me = { 0, kCurrentProcess };

	if (same(&p->psn, &me)) note(view, "Termy can't be quit from here.", p);
	else if (p->info.processSignature == 'MACS' && p->info.processType == 'FNDR')
		note(view, "The Finder can't be quit from here.", p);
	else if (!(p->info.processMode & modeHighLevelEventAware))
		note(view, "%.*s can't be asked to quit from here.", p);
	else
	{
		view->asked = p->psn;
		memcpy(view->asked_name, p->name, p->name[0] + 1u);
		view->helper = (p->info.processMode & modeOnlyBackground) != 0;
		view->state = PROCS_CONFIRM;
	}
}

static void quit_asked(struct procs* view)
{
	look();
	int i = find(&view->asked);

	view->state = PROCS_QUIET;
	if (i < 0) return;
	if (send_quit(&view->asked) != noErr) note(view, "Couldn't ask %.*s to quit.", &list[i]);
	else
	{
		view->patience = TickCount() + PATIENCE_TICKS;
		view->state = PROCS_WAITING;
	}
}

static void move_choice(struct procs* view, int by)
{
	int i = view->index + by;
	if (i < 0 || i >= count) return;
	view->index = i;
	view->chosen = list[i].psn;
}

static void leave(struct procs* view)
{
	rewind_to_top(view);
	terminal_write("\033[J\033[?25h", 9);
	view->on = 0;
}

void procs_start(void)
{
	struct procs* view = &con.procs;
	ProcessSerialNumber me = { 0, kNoProcess };

	memset(view, 0, sizeof(*view));
	view->on = 1;
	GetFrontProcess(&me);
	view->chosen = me;

	terminal_write("\033[?25l", 6);
	refresh(view);
}

int procs_key(unsigned char c)
{
	struct procs* view = &con.procs;

	// "y" goes ahead; anything else leaves the program running
	if (view->state == PROCS_CONFIRM)
	{
		if (c == 'y' || c == 'Y')
		{
			quit_asked(view);
			refresh(view);
			return 1;
		}
		view->state = PROCS_QUIET;
		refresh(view);
		if (c != '\033' && c != 'q' && c != 'Q' && c != 0x03) return 1;
	}

	// the arrows arrive as Escape, "[" or "O", then "A" or "B"
	if (view->escape == 1 && (c == '[' || c == 'O'))
	{
		view->escape = 2;
		return 1;
	}
	if (view->escape == 2)
	{
		view->escape = 0;
		if (c == 'A' || c == 'B')
		{
			if (view->state == PROCS_NOTE) view->state = PROCS_QUIET;
			move_choice(view, c == 'A' ? -1 : 1);
			refresh(view);
		}
		return 1;
	}
	view->escape = c == '\033';
	if (view->escape) return 1;

	if (c == 'q' || c == 'Q' || c == 0x03)
	{
		leave(view);
		return 0;
	}
	if (c == 'e' || c == 'E')
	{
		// quit what is seen to be chosen, if it is still there
		ProcessSerialNumber seen = view->chosen;
		look();
		if (find(&seen) >= 0)
		{
			settle(view);
			offer_quit(view);
		}
		refresh(view);
	}
	return 1;
}

void procs_redraw(void)
{
	con.procs.sum = 0;
	refresh(&con.procs);
}

void procs_idle(void)
{
	struct procs* view = &con.procs;

	if (con.size_x != view->columns || con.size_y != view->rows || (long)(TickCount() - view->next) >= 0)
		refresh(view);
}
