#include "termy.h"
#include "console.h"
#include "shell.h"

#include <Aliases.h>
#include <AppleEvents.h>
#include <Scrap.h>

#include <ctype.h>
#include <stdio.h>

static void print(const char* s)
{
	terminal_write(s, strlen(s));
}

// the line editor ends lines with '\n'; the terminal wants "\r\n"
static void echo(const char* s, size_t len)
{
	if (len == 1 && s[0] == '\n') terminal_write("\r\n", 2);
	else terminal_write(s, len);
}

static void prompt(void)
{
	char name[64];
	place_name(&con.place, name, sizeof(name));
	print(name);
	print("> ");
}

// quotes are not needed, but are taken off
static char* unquoted(char* s)
{
	size_t len = strlen(s);
	if (len >= 2 && s[0] == '"' && s[len - 1] == '"')
	{
		s[len - 1] = '\0';
		s++;
	}
	return s;
}

static void go(char* where)
{
	where = unquoted(where);

	int result = place_go(&con.place, where);
	if (result == PLACE_OK) return;

	print(where);
	print(result == PLACE_NOT_FOLDER ? ": not a folder\r\n" : ": not found\r\n");
}

static int find_finder(ProcessSerialNumber* finder)
{
	ProcessSerialNumber psn = { 0, kNoProcess };
	ProcessInfoRec info;

	while (GetNextProcess(&psn) == noErr)
	{
		memset(&info, 0, sizeof(info));
		info.processInfoLength = sizeof(info);
		if (GetProcessInformation(&psn, &info) == noErr
				&& info.processSignature == 'MACS' && info.processType == 'FNDR')
		{
			*finder = psn;
			return 1;
		}
	}
	return 0;
}

static OSErr alias_desc(const FSSpec* file, AEDesc* desc)
{
	AliasHandle alias = NULL;
	OSErr err = NewAlias(NULL, file, &alias);
	if (err != noErr) return err;

	HLock((Handle)alias);
	err = AECreateDesc(typeAlias, *alias, GetHandleSize((Handle)alias), desc);
	DisposeHandle((Handle)alias);
	return err;
}

/*
 * Asks the Finder to open an item, as a double-click would: it takes the folder
 * the item is in and a list of what to open there.
 */
static OSErr finder_open(const ProcessSerialNumber* finder, const FSSpec* item)
{
	AEAddressDesc address;
	AppleEvent event, reply;
	AEDesc folder_alias, item_alias;
	AEDescList items;
	FSSpec folder;

	// a disk has no folder around it, so it stands in for one
	if (item->parID == fsRtParID) folder = *item;
	else
	{
		OSErr err = FSMakeFSSpec(item->vRefNum, item->parID, (ConstStr255Param)"\p", &folder);
		if (err != noErr) return err;
	}

	OSErr err = AECreateDesc(typeProcessSerialNumber, finder, sizeof(*finder), &address);
	if (err != noErr) return err;
	err = AECreateAppleEvent('FNDR', 'sope', &address, kAutoGenerateReturnID, kAnyTransactionID, &event);
	AEDisposeDesc(&address);
	if (err != noErr) return err;

	err = alias_desc(&folder, &folder_alias);
	if (err == noErr)
	{
		err = AEPutParamDesc(&event, keyDirectObject, &folder_alias);
		AEDisposeDesc(&folder_alias);
	}
	if (err == noErr) err = AECreateList(NULL, 0, false, &items);
	if (err == noErr)
	{
		err = alias_desc(item, &item_alias);
		if (err == noErr)
		{
			err = AEPutDesc(&items, 0, &item_alias);
			AEDisposeDesc(&item_alias);
		}
		if (err == noErr) err = AEPutParamDesc(&event, 'fsel', &items);
		AEDisposeDesc(&items);
	}

	if (err == noErr)
		err = AESend(&event, &reply, kAENoReply, kAENormalPriority, kAEDefaultTimeout, NULL, NULL);

	AEDisposeDesc(&event);
	return err;
}

static void start(char* what)
{
	ProcessSerialNumber finder;
	FSSpec item;

	what = unquoted(what);
	if (*what == '\0')
	{
		print("start what? Name a file, program or folder.\r\n");
		return;
	}

	if (place_item(&con.place, what, &item) != PLACE_OK)
	{
		print(what);
		print(": not found\r\n");
		return;
	}

	if (!find_finder(&finder))
	{
		print("start: the Finder is not running\r\n");
		return;
	}

	// the Desktop is already open; showing the Finder is enough
	if (item.vRefNum != 0 && finder_open(&finder, &item) != noErr)
	{
		print(what);
		print(": could not be opened\r\n");
		return;
	}

	SetFrontProcess(&finder);
}

static void path(void)
{
	char full[1024];

	if (!place_path(&con.place, full, sizeof(full)))
	{
		print("path: too long, or the folder is gone\r\n");
		return;
	}

	print(full);
	print("\r\n");

	if (ZeroScrap() != noErr || PutScrap((long)strlen(full), 'TEXT', full) != noErr)
		print("path: could not copy to the clipboard\r\n");
}

// splits off the first word; commands ignore capitals
static void run(char* command)
{
	while (*command == ' ' || *command == '\t') command++;

	char* end = command + strlen(command);
	while (end > command && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
	if (*command == '\0') return;

	char* argument = command;
	while (*argument != '\0' && *argument != ' ' && *argument != '\t')
	{
		*argument = (char)tolower((unsigned char)*argument);
		argument++;
	}
	if (*argument != '\0') *argument++ = '\0';
	while (*argument == ' ' || *argument == '\t') argument++;

	if (strcmp(command, "go") == 0) go(argument);
	else if (strcmp(command, "path") == 0) path();
	else if (strcmp(command, "start") == 0) start(argument);
	else
	{
		print(command);
		print(": no such command\r\n");
	}
}

void shell_start(void)
{
	// a new window's place is all zeroes: the Desktop
	prompt();
}

void shell_input(const char* s, size_t len)
{
	for (size_t i = 0; i < len; i++)
	{
		int result;

		if (s[i] == 0x03)
		{
			con.line.len = 0;
			con.line.escape = 0;
			print("^C\r\n");
			prompt();
			continue;
		}

		result = termy_line_key(&con.line, (unsigned char)s[i], echo);
		if (result == TERMY_LINE_DONE)
		{
			con.line.text[con.line.len - 1] = '\0';
			run(con.line.text);
			con.line.len = 0;
			prompt();
		}
	}
}
