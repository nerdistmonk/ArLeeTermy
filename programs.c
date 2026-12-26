#include "termy.h"
#include "console.h"
#include "programs.h"
#include "shell.h"
#include "addon/termy_protocol.h"

#include <AppleEvents.h>

static int quit_requested;
static long last_number;

static OSErr send_to_program(const struct console* c, AEEventID id, const char* s, size_t len)
{
	AEAddressDesc address;
	AppleEvent event, reply;

	OSErr err = AECreateDesc(typeProcessSerialNumber, &c->program, sizeof(c->program), &address);
	if (err != noErr) return err;

	err = AECreateAppleEvent(TERMY_EVENT_CLASS, id, &address,
			kAutoGenerateReturnID, kAnyTransactionID, &event);
	AEDisposeDesc(&address);
	if (err != noErr) return err;

	if (len > 0) err = AEPutParamPtr(&event, keyDirectObject, typeChar, s, (Size)len);

	// never wait: a busy program would freeze every window
	if (err == noErr)
		err = AESend(&event, &reply, kAENoReply, kAENormalPriority, kAEDefaultTimeout, NULL, NULL);

	AEDisposeDesc(&event);
	return err;
}

static void finish(struct console* c)
{
	struct console* previous = current_console;

	console_select(c);
	if (con.cursor_x > 0) terminal_write("\r\n", 2);
	terminal_write("[finished]", 10);
	con.owner = OWNER_FINISHED;

	if (previous != NULL) console_select(previous);
}

void console_input(const char* s, size_t len)
{
	if (con.owner == OWNER_SHELL)
	{
		shell_input(s, len);
	}
	else if (con.owner == OWNER_PROGRAM)
	{
		// the program has gone without saying so
		if (send_to_program(current_console, TERMY_EVENT_KEYS, s, len) != noErr) finish(current_console);
	}
}

void programs_window_closing(struct console* c)
{
	if (c->owner == OWNER_PROGRAM) send_to_program(c, TERMY_EVENT_GONE, NULL, 0);
}

// the window an event is about, if a program is still using it
static struct console* event_window(const AppleEvent* event)
{
	long number = 0;
	DescType type;
	Size size;

	if (AEGetParamPtr(event, keyTermyWindow, typeLongInteger, &type, &number, sizeof(number), &size) != noErr)
		return NULL;

	for (WindowPtr w = FrontWindow(); w != NULL; w = (WindowPtr)((WindowPeek)w)->nextWindow)
	{
		struct console* c = console_for_window(w);
		if (c != NULL && c->owner == OWNER_PROGRAM && c->program_window == number) return c;
	}
	return NULL;
}

static pascal OSErr handle_open(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)refcon;

	ProcessSerialNumber program;
	char title[64];
	DescType type;
	Size size;

	OSErr err = AEGetParamPtr(event, keyTermyProgram, typeProcessSerialNumber, &type,
			&program, sizeof(program), &size);
	if (err != noErr) return err;

	Size title_len = 0;
	if (AEGetParamPtr(event, keyDirectObject, typeChar, &type, title, sizeof(title), &title_len) != noErr)
		title_len = 0;
	if (title_len > (Size)sizeof(title)) title_len = sizeof(title);

	struct console* previous = current_console;
	struct console* c = console_new(0);
	if (c == NULL) return memFullErr;

	c->owner = OWNER_PROGRAM;
	c->program = program;
	c->program_window = ++last_number;
	if (title_len > 0) set_window_title(c->win, title, (size_t)title_len);

	if (previous != NULL) console_select(previous);

	return AEPutParamPtr(reply, keyDirectObject, typeLongInteger,
			&c->program_window, sizeof(c->program_window));
}

static pascal OSErr handle_text(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)reply;
	(void)refcon;

	static char text[TERMY_CHUNK];
	DescType type;
	Size size = 0;

	struct console* c = event_window(event);
	if (c == NULL) return TERMY_NO_WINDOW;

	OSErr err = AEGetParamPtr(event, keyDirectObject, typeChar, &type, text, sizeof(text), &size);
	if (err != noErr) return err;
	if (size > (Size)sizeof(text)) size = sizeof(text);

	struct console* previous = current_console;
	console_select(c);
	terminal_write(text, (size_t)size);
	if (previous != NULL) console_select(previous);
	return noErr;
}

static pascal OSErr handle_done(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)reply;
	(void)refcon;

	struct console* c = event_window(event);
	if (c == NULL) return TERMY_NO_WINDOW;

	finish(c);
	return noErr;
}

// sent when the Finder starts an application; there is nothing to do
static pascal OSErr handle_start(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)event;
	(void)reply;
	(void)refcon;
	return noErr;
}

static pascal OSErr handle_quit(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)event;
	(void)reply;
	(void)refcon;
	quit_requested = 1;
	return noErr;
}

int programs_quit_requested(void)
{
	return quit_requested;
}

void programs_setup(void)
{
	AEInstallEventHandler(TERMY_EVENT_CLASS, TERMY_EVENT_OPEN, NewAEEventHandlerUPP(handle_open), 0, false);
	AEInstallEventHandler(TERMY_EVENT_CLASS, TERMY_EVENT_TEXT, NewAEEventHandlerUPP(handle_text), 0, false);
	AEInstallEventHandler(TERMY_EVENT_CLASS, TERMY_EVENT_DONE, NewAEEventHandlerUPP(handle_done), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, NewAEEventHandlerUPP(handle_start), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(handle_quit), 0, false);
}
