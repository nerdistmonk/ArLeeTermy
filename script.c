#include "termy.h"
#include "console.h"
#include "shell.h"
#include "script.h"
#include "sarge.h"
#include "away.h"
#include "info.h"

#include <AppleEvents.h>
#include <Files.h>
#include <Sound.h>

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define LONGEST 32768 // the biggest script taken
#define DEEPEST 8 // scripts inside scripts
#define SLICE_TICKS 6 // then the Mac gets a turn
#define ASKED_MOST 4

struct script_frame
{
	struct script_frame* under;
	long length;
	size_t pos;
	int stop; // "$stop" has been passed
	// to go back to
	struct place place;
	struct selection selection;
	char text[];
};

static void print(const char* s)
{
	terminal_write(s, strlen(s));
}

static void complain(const FSSpec* file, const char* why)
{
	con.failed = 1;
	terminal_write((const char*)&file->name[1], file->name[0]);
	print(": ");
	print(why);
	print("\r\n");
}

// reads the whole file into a new frame; NULL, having said why, if it won't do
static struct script_frame* load(const FSSpec* file)
{
	short ref;
	long length;

	if (FSpOpenDF(file, fsRdPerm, &ref) != noErr)
	{
		complain(file, "could not be read");
		return NULL;
	}

	OSErr err = GetEOF(ref, &length);
	if (err == noErr && length > LONGEST)
	{
		FSClose(ref);
		complain(file, "a script can be up to 32K");
		return NULL;
	}

	struct script_frame* f = NULL;
	if (err == noErr) f = (struct script_frame*)NewPtrClear((Size)sizeof(*f) + length);
	if (f != NULL && length > 0 && FSRead(ref, &length, f->text) != noErr)
	{
		DisposePtr((Ptr)f);
		f = NULL;
	}
	FSClose(ref);

	if (f == NULL)
	{
		complain(file, "could not be read");
		return NULL;
	}
	f->length = length;
	if (!sarge_begins(f->text, (size_t)length))
	{
		DisposePtr((Ptr)f);
		complain(file, "not a script: the first line must be $sarge");
		return NULL;
	}
	return f;
}

// gives it the codes that make it open here with a double-click
static void stamp(const FSSpec* file)
{
	struct codes codes;

	if (filetype_get(file, &codes) != noErr) return;
	if (codes.type == 'TEXT' && codes.creator == 'ArLT') return;
	codes.type = 'TEXT';
	codes.creator = 'ArLT';
	filetype_set(file, &codes); // a locked disk is no reason not to run it
}

void script_start(const FSSpec* file, const struct place* back)
{
	if (con.script.depth >= DEEPEST)
	{
		complain(file, "too many scripts inside one another");
		return;
	}

	struct script_frame* f = load(file);
	if (f == NULL) return;
	stamp(file);

	f->place = *back;
	f->selection = con.selection;
	f->under = con.script.top;
	if (con.script.top == NULL)
	{
		con.script.by_program = con.by_program;
		con.script.paused = 0;
		con.script.waiting = 0;
	}
	con.script.top = f;
	con.script.depth++;
}

// ends the innermost script, putting things back as it found them
static void pop(void)
{
	struct script_frame* f = con.script.top;

	con.script.top = f->under;
	con.script.depth--;
	con.place = f->place;
	con.selection = f->selection;
	DisposePtr((Ptr)f);
}

void script_stop_all(void)
{
	while (con.script.top != NULL) pop();
	con.script.paused = 0;
	con.script.waiting = 0;
}

void script_failed(void)
{
	// the outermost script with "$stop" in force takes all inside it along
	const struct script_frame* outermost = NULL;
	for (const struct script_frame* f = con.script.top; f != NULL; f = f->under)
		if (f->stop) outermost = f;
	if (outermost == NULL) return;

	int last;
	do
	{
		last = con.script.top == outermost;
		pop();
	} while (!last);
	print("Script stopped\r\n");
}

// a question, or a list waiting for its keys
static int is_asking(void)
{
	return con.asking != ASK_NOTHING || con.procs.on || con.info;
}

static int answers(const char* line)
{
	const char* rest;
	enum sarge_bang bang = sarge_bang(line, &rest);

	// lists take single keys, so only the first letter of "yes" or "no"
	if (con.procs.on || con.info)
		return bang == BANG_KEY || (bang == BANG_ANSWER && (*rest < '0' || *rest > '9'));
	return bang == BANG_ANSWER;
}

static void give_answer(const char* line)
{
	const char* rest;
	sarge_bang(line, &rest);
	char key = (char)tolower((unsigned char)*rest);

	if (con.procs.on) procs_key((unsigned char)key);
	else if (con.info) info_key((unsigned char)key);
	else
	{
		char reply[32];
		snprintf(reply, sizeof(reply), "%s", rest);
		print(reply);
		print("\r\n");
		shell_answer(reply);
	}
}

static void do_bang(enum sarge_bang bang, const char* rest)
{
	switch (bang)
	{
		case BANG_SAY:
			print(rest);
			print("\r\n");
			break;
		case BANG_PAUSE:
			// there is no one to wait for when a program is running it
			if (con.script.by_program) break;
			print("Press Return to go on\r\n");
			con.script.paused = 1;
			break;
		case BANG_WAIT:
		{
			char* end;
			long seconds = strtol(rest, &end, 10);
			if (*rest == '\0' || *end != '\0' || seconds < 0 || seconds > 3600)
			{
				con.failed = 1;
				print("$wait takes seconds, up to 3600\r\n");
				break;
			}
			con.script.until = TickCount() + (unsigned long)seconds * 60;
			con.script.waiting = 1;
			break;
		}
		case BANG_BEEP: SysBeep(30); break;
		case BANG_STOP: con.script.top->stop = 1; break;
		case BANG_UNKNOWN:
			con.failed = 1;
			print("script: no such bang\r\n");
			break;
		default: break; // an answer to a question that didn't come up
	}
}

int script_is_ready(void)
{
	if (con.script.top == NULL || con.script.paused || con.clock.on || con.ping.on || away_is_wanted())
		return 0;
	if (!is_asking()) return 1;

	char line[TERMY_LINE_MAX];
	size_t pos = con.script.top->pos;
	return sarge_line(con.script.top->text, (size_t)con.script.top->length, &pos, line,
			sizeof(line)) == 1 && answers(line);
}

void script_step(void)
{
	uint32_t began = TickCount();
	int by_program = con.by_program;

	while (con.script.top != NULL)
	{
		if (con.script.waiting)
		{
			// a program's reply isn't sent until the script is through
			while (con.script.by_program && (long)(TickCount() - con.script.until) < 0)
				if (user_cancelled()) script_stop_all();
			if (con.script.top == NULL || (long)(TickCount() - con.script.until) < 0) break;
			con.script.waiting = 0;
		}
		if (con.script.paused || con.clock.on || con.ping.on || away_is_wanted()) break;

		struct script_frame* f = con.script.top;
		char line[TERMY_LINE_MAX];
		size_t pos = f->pos;
		int got = sarge_line(f->text, (size_t)f->length, &pos, line, sizeof(line));
		const char* rest = line;
		enum sarge_bang bang = got == 1 ? sarge_bang(line, &rest) : BANG_NONE;

		con.failed = 0;
		con.by_program = con.script.by_program;

		if (is_asking())
		{
			// with no bang for it, the person is left to answer
			if (got != 1 || !answers(line)) break;
			f->pos = pos;
			give_answer(line);
		}
		else if (got == 0 || bang == BANG_END) pop();
		else
		{
			f->pos = pos;
			if (got < 0)
			{
				con.failed = 1;
				print("script: a line is too long\r\n");
			}
			else if (bang != BANG_NONE) do_bang(bang, rest);
			else shell_run(line);
		}

		if (con.failed) script_failed();

		if (!con.script.by_program)
		{
			if (con.script.top == NULL) shell_prompt();
			else if (TickCount() - began >= SLICE_TICKS) break;
		}
		else if (con.script.top != NULL && user_cancelled()) script_stop_all();
	}

	con.by_program = by_program;
}

// scripts the Finder has asked for, oldest first
static FSSpec asked[ASKED_MOST];
static int asked_count;

static pascal OSErr handle_documents(const AppleEvent* event, AppleEvent* reply, long refcon)
{
	(void)reply;
	(void)refcon;
	AEDescList files;
	long count;

	OSErr err = AEGetParamDesc(event, keyDirectObject, typeAEList, &files);
	if (err != noErr) return err;

	err = AECountItems(&files, &count);
	for (long i = 1; err == noErr && i <= count && asked_count < ASKED_MOST; i++)
	{
		AEKeyword keyword;
		DescType type;
		Size size;
		err = AEGetNthPtr(&files, i, typeFSS, &keyword, &type, &asked[asked_count],
				sizeof(asked[0]), &size);
		if (err == noErr) asked_count++;
	}
	AEDisposeDesc(&files);
	return err;
}

void script_setup(void)
{
	AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
			NewAEEventHandlerUPP(handle_documents), 0, false);
}

int script_asked_for(void)
{
	return asked_count > 0;
}

void script_drop_asked(void)
{
	if (asked_count > 0) memmove(asked, asked + 1, (size_t)--asked_count * sizeof(asked[0]));
}

void script_open_asked(void)
{
	if (asked_count == 0) return;
	FSSpec file = asked[0];
	script_drop_asked();

	print("start ");
	terminal_write((const char*)&file.name[1], file.name[0]);
	print("\r\n");

	// it runs in its own folder, and the window goes back to where it was
	struct place back = con.place;
	con.place.vref = file.vRefNum;
	con.place.dir = file.parID;
	con.failed = 0;
	script_start(&file, &back);
	if (con.script.top == NULL)
	{
		con.place = back;
		shell_prompt();
	}
}
