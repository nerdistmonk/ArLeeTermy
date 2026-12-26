/*
 * Commands from other programs: the "do script" Apple event runs its text in a
 * window of its own, and the reply is what was printed.
 */

#include "termy.h"
#include "console.h"
#include "remote.h"
#include "shell.h"
#include "away.h"

#include <AppleEvents.h>

#include <string.h>

#define EVENT_CLASS 'misc'
#define EVENT_SCRIPT 'dosc'

#define COMMAND_MAX 4096
// AppleScript's text stops short of 32K
#define REPLY_MAX 30000

static const char cut_short[] = "\r[cut short]";

static struct console* window;

static struct
{
	char text[REPLY_MAX + sizeof(cut_short)];
	size_t len;
	int full;
	enum { PLAIN, ESCAPED, SEQUENCE } state;
} reply_text;

// keeps what is printed, less the escape codes, with Mac line breaks
static void collect(const char* s, size_t len)
{
	for (size_t i = 0; i < len; i++)
	{
		unsigned char c = (unsigned char)s[i];

		if (reply_text.state == ESCAPED) reply_text.state = c == '[' ? SEQUENCE : PLAIN;
		else if (reply_text.state == SEQUENCE)
		{
			if (c >= '@' && c <= '~') reply_text.state = PLAIN;
		}
		else if (c == '\033') reply_text.state = ESCAPED;
		else if (c >= ' ' || c == '\t' || c == '\n')
		{
			if (reply_text.len == REPLY_MAX) reply_text.full = 1;
			else reply_text.text[reply_text.len++] = c == '\n' ? '\r' : (char)c;
		}
	}
}

static struct console* command_window(void)
{
	if (window != NULL) return window;

	struct console* previous = current_console;
	window = console_new(prefs.remote_silent);
	if (window == NULL) return NULL;

	static const char title[] = "ArLeeTermy: other programs";
	set_window_title(window->win, title, sizeof(title) - 1);
	shell_start();

	if (previous != NULL) console_select(previous);
	return window;
}

static OSErr fail(AppleEvent* reply, const char* why)
{
	if (reply->descriptorType != typeNull)
		AEPutParamPtr(reply, keyErrorString, typeChar, why, (Size)strlen(why));
	return errAEEventFailed;
}

// each line of the text is a command, or the answer to a question
static void run_lines(char* text)
{
	struct console* previous = current_console;
	console_select(window);

	for (;;)
	{
		size_t len = strcspn(text, "\r\n");
		char* next = text + len;
		if (*next == '\r' && next[1] == '\n') next += 2;
		else if (*next != '\0') next++;
		text[len] = '\0';

		shell_remote(text, collect);
		if (*next == '\0') break;
		text = next;
	}

	if (previous != NULL) console_select(previous);
}

static pascal OSErr handle_script(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)refcon;

	static char command[COMMAND_MAX + 1];
	DescType type;
	Size size = 0;

	if (!prefs.remote) return fail(reply, "Commands from other programs are turned off in ArLeeTermy's Preferences.");
	if (away_is_on()) return fail(reply, "ArLeeTermy is away.");

	OSErr err = AEGetParamPtr(event, keyDirectObject, typeChar, &type, command, COMMAND_MAX, &size);
	if (err != noErr) return err;
	if (size > COMMAND_MAX) return fail(reply, "That command is too long.");
	command[size] = '\0';

	if (command_window() == NULL) return fail(reply, "ArLeeTermy does not have the memory for another window.");

	reply_text.len = 0;
	reply_text.full = 0;
	reply_text.state = PLAIN;
	run_lines(command);

	while (reply_text.len > 0 && reply_text.text[reply_text.len - 1] == '\r') reply_text.len--;
	if (reply_text.full)
	{
		memcpy(&reply_text.text[reply_text.len], cut_short, sizeof(cut_short) - 1);
		reply_text.len += sizeof(cut_short) - 1;
	}

	// the sender may not have asked for an answer
	if (reply->descriptorType == typeNull) return noErr;
	return AEPutParamPtr(reply, keyDirectObject, typeChar, reply_text.text, (Size)reply_text.len);
}

static int others_on_screen(void)
{
	for (WindowPtr w = FrontWindow(); w != NULL; w = (WindowPtr)((WindowPeek)w)->nextWindow)
	{
		struct console* c = console_for_window(w);
		if (c != NULL && c != window && ((WindowPeek)w)->visible) return 1;
	}
	return 0;
}

void remote_apply_prefs(int (*open_window)(void))
{
	if (window == NULL) return;

	int shown = ((WindowPeek)window->win)->visible;
	int wanted = prefs.remote && !prefs.remote_silent;
	if (prefs.remote && wanted == shown) return;

	// closing the last window on screen would quit
	if (shown && !wanted && !others_on_screen() && !open_window()) return;

	if (!prefs.remote)
	{
		struct console* c = window;
		window = NULL;
		console_select(c);
		shell_closing(c);
		console_close(c);
	}
	else if (wanted)
	{
		ShowWindow(window->win);
		SelectWindow(window->win);
	}
	else
	{
		HideWindow(window->win);
		SendBehind(window->win, NULL);
	}

	struct console* front = console_for_window(FrontWindow());
	if (front != NULL) console_select(front);
}

void remote_window_closing(const struct console* c)
{
	if (c == window) window = NULL;
}

void remote_setup(void)
{
	AEInstallEventHandler(EVENT_CLASS, EVENT_SCRIPT, NewAEEventHandlerUPP(handle_script), 0, false);
}
