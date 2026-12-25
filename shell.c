#include "termy.h"
#include "console.h"
#include "shell.h"
#include "dex.h"

#include <Aliases.h>
#include <AppleEvents.h>
#include <Files.h>
#include <Folders.h>
#include <Script.h>
#include <Scrap.h>

#include <ctype.h>
#include <stdio.h>
#include <strings.h>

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

// place_go, saying why if it fails
static int find_folder(struct place* place, const char* where)
{
	int result = place_go(place, where);
	if (result == PLACE_OK) return 1;

	print(where);
	print(result == PLACE_NOT_FOLDER ? ": not a folder\r\n" : ": not found\r\n");
	return 0;
}

static void go(char* where)
{
	find_folder(&con.place, unquoted(where));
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

// shows the Finder, with an item opened; vref 0 is the Desktop, already open
static int show_in_finder(const FSSpec* item, const char* command, const char* what)
{
	ProcessSerialNumber finder;

	if (!find_finder(&finder))
	{
		print(command);
		print(": the Finder is not running\r\n");
		return 0;
	}

	if (item->vRefNum != 0 && finder_open(&finder, item) != noErr)
	{
		print(what);
		print(": could not be opened\r\n");
		return 0;
	}

	SetFrontProcess(&finder);
	return 1;
}

static void start(char* what)
{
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

	show_in_finder(&item, "start", what);
}

static void control(void)
{
	FSSpec folder;
	short vref;
	long dir;

	if (FindFolder(kOnSystemDisk, kControlPanelFolderType, kDontCreateFolder, &vref, &dir) != noErr
			|| FSMakeFSSpec(vref, dir, (ConstStr255Param)"\p", &folder) != noErr)
	{
		print("control: there is no Control Panels folder\r\n");
		return;
	}

	show_in_finder(&folder, "control", "Control Panels");
}

// turns a file's lock on if it is off, and off if it is on
static void lock(char* what)
{
	FSSpec item;
	CInfoPBRec info;
	Str255 name;

	what = unquoted(what);
	if (*what == '\0')
	{
		print("lock what? Name a file.\r\n");
		return;
	}

	if (place_item(&con.place, what, &item) != PLACE_OK)
	{
		print(what);
		print(": not found\r\n");
		return;
	}

	memset(&info, 0, sizeof(info));
	memcpy(name, item.name, item.name[0] + 1u);
	info.hFileInfo.ioNamePtr = name;
	info.hFileInfo.ioVRefNum = item.vRefNum;
	info.hFileInfo.ioDirID = item.parID;

	if (item.vRefNum == 0 || PBGetCatInfoSync(&info) != noErr || (info.hFileInfo.ioFlAttrib & ioDirMask))
	{
		print(what);
		print(": only files can be locked\r\n");
		return;
	}

	int locked = info.hFileInfo.ioFlAttrib & 0x01;
	OSErr err = locked ? FSpRstFLock(&item) : FSpSetFLock(&item);

	print(what);
	if (err != noErr) print(": its lock could not be changed\r\n");
	else print(locked ? " is now unlocked\r\n" : " is now locked\r\n");
}

// where "file" and "folder" make things; on the Desktop that is the startup disk's
static int new_item(const char* command, const char* name, FSSpec* item)
{
	size_t len = strlen(name);
	short vref = con.place.vref;
	long dir = con.place.dir;
	Str255 text;

	if (len == 0)
	{
		print(command);
		print(" what? Give it a name.\r\n");
		return 0;
	}

	if (len > 31 || strchr(name, ':') != NULL)
	{
		print(name);
		print(": a name can have up to 31 characters and no colons\r\n");
		return 0;
	}

	if (vref == 0 && FindFolder(kOnSystemDisk, kDesktopFolderType, kDontCreateFolder, &vref, &dir) != noErr)
	{
		print(command);
		print(": the Desktop could not be found\r\n");
		return 0;
	}

	text[0] = (unsigned char)len;
	memcpy(&text[1], name, len);

	OSErr err = FSMakeFSSpec(vref, dir, text, item);
	if (err == fnfErr) return 1;

	print(name);
	print(err == noErr ? ": already exists\r\n" : ": could not be created\r\n");
	return 0;
}

static void created(const char* name, const FSSpec* item, OSErr err)
{
	if (err == noErr)
	{
		FlushVol(NULL, item->vRefNum);
		print("Created ");
		print(name);
		print("\r\n");
		return;
	}

	print(name);
	print(err == wPrErr || err == vLckdErr ? ": the disk is locked\r\n" : ": could not be created\r\n");
}

static void file(char* name)
{
	FSSpec item;

	name = unquoted(name);
	if (!new_item("file", name, &item)) return;

	// a Termy script, otherwise a SimpleText document
	size_t len = strlen(name);
	int script = len >= 6 && strcasecmp(name + len - 6, ".sarge") == 0;

	created(name, &item, FSpCreate(&item, script ? 'ArLT' : 'ttxt', 'TEXT', smSystemScript));
}

static void folder(char* name)
{
	FSSpec item;
	long id;

	name = unquoted(name);
	if (!new_item("folder", name, &item)) return;

	created(name, &item, FSpDirCreate(&item, smSystemScript, &id));
}

// home, erase the screen and anything kept above it
static void clear(void)
{
	print("\033[H\033[2J\033[3J");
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

// the same in every window until ArLeeTermy quits
static int show_hidden;

// lists the folder the shell is in, or peeks into the one named
static void dex(char* where)
{
	struct place there = con.place;

	where = unquoted(where);
	if (*where != '\0' && !find_folder(&there, where)) return;

	dex_list(&there, show_hidden, terminal_write);
}

static void hide(void)
{
	show_hidden = !show_hidden;
	print(show_hidden ? "Hidden files are now shown\r\n" : "Hidden files are now hidden\r\n");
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
	else if (strcmp(command, "start") == 0 || strcmp(command, "finder") == 0) start(argument);
	else if (strcmp(command, "control") == 0) control();
	else if (strcmp(command, "lock") == 0) lock(argument);
	else if (strcmp(command, "file") == 0) file(argument);
	else if (strcmp(command, "folder") == 0) folder(argument);
	else if (strcmp(command, "clear") == 0) clear();
	else if (strcmp(command, "dex") == 0) dex(argument);
	else if (strcmp(command, "hide") == 0) hide();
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
