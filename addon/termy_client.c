#include "termy_client.h"
#include "termy_line.h"
#include "termy_protocol.h"

#include <AppleEvents.h>
#include <Events.h>
#include <Fonts.h>
#include <Menus.h>
#include <Processes.h>
#include <Quickdraw.h>
#include <Windows.h>

#include <stdlib.h>
#include <string.h>

#define SEND_EVERY     10 // ticks that text may wait
#define YIELD_EVERY    4  // ticks between turns given to other programs
#define CONFIRM_EVERY  4  // chunks between waits for ArLeeTermy to catch up
#define REPLY_TIMEOUT  (60 * 30)

static int connected;
static long window_number;
static ProcessSerialNumber termy;
static AEAddressDesc termy_address;

static char out[TERMY_CHUNK];
static long out_len;
static UInt32 last_send, last_yield;
static int unconfirmed;

static char* typed;
static long typed_len, typed_pos, typed_size;
static struct termy_line line;
static long line_taken;

static int asked_to_quit, window_gone;

// Control-C not yet reported by termy_interrupted(), and by termy_read()
static int interrupted, break_read;

// ends the program once the Apple event that asked for it has been handled
static void leave_if_asked(void)
{
	if (window_gone) connected = 0; // nothing more can be shown
	if (asked_to_quit || window_gone)
	{
		asked_to_quit = window_gone = 0;
		exit(0);
	}
}

static pascal OSErr handle_keys(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)reply;
	(void)refcon;

	Size size = 0;
	DescType type;
	OSErr err = AESizeOfParam(event, keyDirectObject, &type, &size);
	if (err != noErr) return err;

	if (typed_pos == typed_len) typed_pos = typed_len = 0;
	if (typed_len + size > typed_size)
	{
		char* bigger = realloc(typed, (size_t)(typed_len + size));
		if (bigger == NULL) return memFullErr;
		typed = bigger;
		typed_size = typed_len + size;
	}

	err = AEGetParamPtr(event, keyDirectObject, typeChar, &type, typed + typed_len, size, &size);
	if (err != noErr) return err;
	typed_len += size;

	// Control-C throws away what was typed up to it
	for (long i = typed_len - 1; i >= typed_pos; i--)
	{
		if (typed[i] == 0x03)
		{
			typed_pos = i + 1;
			interrupted = break_read = 1;
			break;
		}
	}
	return noErr;
}

static pascal OSErr handle_gone(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)event;
	(void)reply;
	(void)refcon;
	window_gone = 1;
	return noErr;
}

static pascal OSErr handle_quit(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)event;
	(void)reply;
	(void)refcon;
	asked_to_quit = 1;
	return noErr;
}

// gives other programs a turn and handles any Apple event for this one
static void pump(long sleep)
{
	EventRecord event;

	if (WaitNextEvent(highLevelEventMask, &event, sleep, NULL) && event.what == kHighLevelEvent)
		AEProcessAppleEvent(&event);

	last_yield = TickCount();
	leave_if_asked();
}

static pascal Boolean reply_idle(EventRecord* event, long* sleep, RgnHandle* region)
{
	(void)event;
	*sleep = 1;
	*region = NULL;
	return false;
}

// sends an event about our window. reply may be NULL when none is wanted
static OSErr send_event(AEEventID id, const void* data, long len, AppleEvent* reply)
{
	static AEIdleUPP idle_upp;
	AppleEvent event, unused;
	OSErr err;

	if (idle_upp == NULL) idle_upp = NewAEIdleUPP(reply_idle);

	err = AECreateAppleEvent(TERMY_EVENT_CLASS, id, &termy_address,
			kAutoGenerateReturnID, kAnyTransactionID, &event);
	if (err != noErr) return err;

	if (len > 0) err = AEPutParamPtr(&event, keyDirectObject, typeChar, data, len);
	if (err == noErr && window_number != 0)
		err = AEPutParamPtr(&event, keyTermyWindow, typeLongInteger, &window_number, sizeof(window_number));
	if (err == noErr && id == TERMY_EVENT_OPEN)
	{
		ProcessSerialNumber me = { 0, kCurrentProcess };
		err = GetCurrentProcess(&me);
		if (err == noErr)
			err = AEPutParamPtr(&event, keyTermyProgram, typeProcessSerialNumber, &me, sizeof(me));
	}

	if (err == noErr)
		err = AESend(&event, reply != NULL ? reply : &unused,
				reply != NULL ? kAEWaitReply : kAENoReply, kAENormalPriority,
				REPLY_TIMEOUT, reply != NULL ? idle_upp : NULL, NULL);

	AEDisposeDesc(&event);
	return err;
}

// the error ArLeeTermy's handler returned
static OSErr reply_error(const AppleEvent* reply)
{
	long code = 0;
	DescType type;
	Size size;

	if (AEGetParamPtr(reply, keyErrorNumber, typeLongInteger, &type, &code, sizeof(code), &size) != noErr)
		return noErr;
	return (OSErr)code;
}

static int find_termy(void)
{
	ProcessSerialNumber psn = { 0, kNoProcess };
	ProcessInfoRec info;

	while (GetNextProcess(&psn) == noErr)
	{
		memset(&info, 0, sizeof(info));
		info.processInfoLength = sizeof(info);
		if (GetProcessInformation(&psn, &info) == noErr
				&& info.processSignature == TERMY_EVENT_CLASS && info.processType == 'APPL')
		{
			termy = psn;
			return 1;
		}
	}
	return 0;
}

static void program_name(Str31 name)
{
	ProcessSerialNumber me = { 0, kCurrentProcess };
	ProcessInfoRec info;

	memset(&info, 0, sizeof(info));
	info.processInfoLength = sizeof(info);
	info.processName = name;
	name[0] = 0;
	GetProcessInformation(&me, &info);
}

int termy_connect(const char* title)
{
	if (connected) return 1;
	if (!find_termy()) return 0;

	InitGraf(&qd.thePort);
	InitFonts();
	InitWindows();
	InitMenus();
	InitCursor();

	if (AEInstallEventHandler(TERMY_EVENT_CLASS, TERMY_EVENT_KEYS,
				NewAEEventHandlerUPP(handle_keys), 0, false) != noErr
			|| AEInstallEventHandler(TERMY_EVENT_CLASS, TERMY_EVENT_GONE,
				NewAEEventHandlerUPP(handle_gone), 0, false) != noErr
			|| AEInstallEventHandler(kCoreEventClass, kAEQuitApplication,
				NewAEEventHandlerUPP(handle_quit), 0, false) != noErr
			|| AECreateDesc(typeProcessSerialNumber, &termy, sizeof(termy), &termy_address) != noErr)
		return 0;

	Str31 name;
	program_name(name);
	const char* text = title != NULL ? title : (const char*)&name[1];
	long len = title != NULL ? (long)strlen(title) : name[0];

	AppleEvent reply;
	if (send_event(TERMY_EVENT_OPEN, text, len, &reply) != noErr) return 0;

	DescType type;
	Size size;
	if (reply_error(&reply) != noErr
			|| AEGetParamPtr(&reply, keyDirectObject, typeLongInteger, &type,
				&window_number, sizeof(window_number), &size) != noErr)
		window_number = 0;
	AEDisposeDesc(&reply);

	connected = window_number != 0;
	if (connected) SetFrontProcess(&termy);
	return connected;
}

static void lost(void)
{
	window_gone = 1;
	leave_if_asked();
}

void termy_flush(void)
{
	if (!connected || out_len == 0) return;

	long len = out_len;
	out_len = 0;
	last_send = TickCount();

	if (++unconfirmed < CONFIRM_EVERY)
	{
		if (send_event(TERMY_EVENT_TEXT, out, len, NULL) != noErr) lost();
	}
	else
	{
		// waiting now and then stops events piling up, and finds a closed window
		AppleEvent reply;
		OSErr err = send_event(TERMY_EVENT_TEXT, out, len, &reply);
		unconfirmed = 0;

		if (err == noErr)
		{
			err = reply_error(&reply);
			AEDisposeDesc(&reply);
		}
		// a timeout only means ArLeeTermy is busy, in a dialog for instance
		if (err != noErr && err != errAETimeout) lost();
	}

	if (connected) pump(0);
}

void termy_write(const char* s, size_t len)
{
	for (size_t i = 0; i < len && connected; i++)
	{
		// room for "\r\n"
		if (out_len > TERMY_CHUNK - 2) termy_flush();
		if (s[i] == '\n') out[out_len++] = '\r';
		out[out_len++] = s[i];
	}

	// the first text after a pause goes at once, what follows is collected
	if (TickCount() - last_send >= SEND_EVERY) termy_flush();
}

void termy_idle(void)
{
	if (!connected) return;

	UInt32 now = TickCount();
	if (now - last_yield < YIELD_EVERY) return;

	if (now - last_send >= SEND_EVERY) termy_flush();
	pump(0);
}

long termy_read(char* buffer, long max)
{
	UInt32 last_check = TickCount();

	while (connected)
	{
		if (break_read)
		{
			break_read = 0;
			line.len = 0;
			line.escape = 0;
			line_taken = 0;
			// no new line: the program prints what it likes after this
			termy_write("^C", 2);
			termy_flush();
			return -1;
		}

		// the rest of a line too long for the last call
		if (line.len > 0 && line.text[line.len - 1] == '\n' && line_taken < (long)line.len)
		{
			long count = (long)line.len - line_taken;
			if (count > max) count = max;
			memcpy(buffer, line.text + line_taken, (size_t)count);
			line_taken += count;
			if (line_taken == (long)line.len)
			{
				line.len = 0;
				line_taken = 0;
			}
			return count;
		}

		int result = TERMY_LINE_MORE;
		while (result == TERMY_LINE_MORE && typed_pos < typed_len)
			result = termy_line_key(&line, (unsigned char)typed[typed_pos++], termy_write);

		termy_flush();
		if (result == TERMY_LINE_END) return 0;
		if (result == TERMY_LINE_DONE) continue;

		pump(30);

		// ArLeeTermy may have crashed, and would then never send anything
		if (TickCount() - last_check >= 120)
		{
			ProcessInfoRec info;
			memset(&info, 0, sizeof(info));
			info.processInfoLength = sizeof(info);
			if (GetProcessInformation(&termy, &info) != noErr) lost();
			last_check = TickCount();
		}
	}

	return 0;
}

int termy_interrupted(void)
{
	if (!interrupted) return 0;
	interrupted = 0;

	// at a prompt termy_read() has already shown it
	if (break_read)
	{
		break_read = 0;
		termy_write("^C\n", 3);
	}
	return 1;
}

void termy_disconnect(void)
{
	if (!connected) return;

	termy_flush();
	if (!connected) return;

	// waiting makes sure it arrives before this program is gone
	AppleEvent reply;
	if (send_event(TERMY_EVENT_DONE, NULL, 0, &reply) == noErr) AEDisposeDesc(&reply);
	connected = 0;
}
