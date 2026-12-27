#include "termy.h"
#include "console.h"
#include "shell.h"
#include "calc.h"
#include "dex.h"
#include "find.h"
#include "monitor.h"
#include "away.h"
#include "mem.h"
#include "pray.h"
#include "saveme.h"
#include "ccs.h"
#include "info.h"
#include "help.h"
#include "textfile.h"
#include "rolodex.h"
#include <Gestalt.h>

#include <Aliases.h>
#include <AppleEvents.h>
#include <Files.h>
#include <FinderRegistry.h>
#include <Folders.h>
#include <Script.h>
#include <Scrap.h>
#include <Sound.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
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

// the color "dex" would give the item, or "" for a document or one not there
static const char* item_style(const FSSpec* item)
{
	CInfoPBRec info;
	Str255 name;

	memset(&info, 0, sizeof(info));
	memcpy(name, item->name, item->name[0] + 1u);
	info.hFileInfo.ioNamePtr = name;
	info.hFileInfo.ioVRefNum = item->vRefNum;
	info.hFileInfo.ioDirID = item->parID;

	// vref 0 is the Desktop
	if (item->vRefNum == 0) return name_style(NAME_FOLDER);
	if (PBGetCatInfoSync(&info) != noErr) return "";
	if (info.hFileInfo.ioFlAttrib & ioDirMask) return name_style(NAME_FOLDER);
	if (info.hFileInfo.ioFlFndrInfo.fdFlags & kIsAlias) return name_style(NAME_ALIAS);

	OSType type = info.hFileInfo.ioFlFndrInfo.fdType;
	return type == 'APPL' || type == 'FNDR' ? name_style(NAME_PROGRAM) : "";
}

static void print_styled(const char* style, const char* name, size_t len)
{
	print(style);
	terminal_write(name, len);
	if (*style != '\0') print("\033[0m");
}

static void print_name(const FSSpec* item)
{
	print_styled(item_style(item), (const char*)&item->name[1], item->name[0]);
}

// lets go of the selection, saying so, if it has been moved or removed behind our back
static void check_selection(void)
{
	if (!con.selection.held || selection_is_there(&con.selection)) return;

	print_name(&con.selection.item);
	print(" is no longer where it was, so it is no longer selected\r\n");
	con.selection.held = 0;
}

static void prompt(void)
{
	char name[64];

	check_selection();
	place_name(&con.place, name, sizeof(name));
	print(name_style(NAME_PROMPT));
	print(name);
	if (con.selection.held)
	{
		print(" [");
		// the prompt keeps its one color
		terminal_write((const char*)&con.selection.item.name[1], con.selection.item.name[0]);
		print("]");
	}
	print("> \033[0m");
}

// says that a command did not work, which "$stop" in a script heeds
static void complain(const char* s)
{
	con.failed = 1;
	print(s);
}

// for what a program or a caller may not do
static void refuse(const char* command)
{
	complain(command);
	print(con.by_caller ? ": only someone at this Mac can do that\r\n" : ": only a person can do that\r\n");
}

static int is_proc_keys(const char* s);
static int send_proc_keys(const char* s);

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

	complain(where);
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

// asks the Finder to look at an item again, so that its icon is redrawn
static void finder_update(const FSSpec* item)
{
	ProcessSerialNumber finder;
	AEAddressDesc address;
	AppleEvent event, reply;
	AEDesc alias;

	// only the looks are at stake, so there is nothing to say if this fails
	if (!find_finder(&finder)
			|| AECreateDesc(typeProcessSerialNumber, &finder, sizeof(finder), &address) != noErr)
		return;
	OSErr err = AECreateAppleEvent(kAEFinderSuite, kAESync, &address, kAutoGenerateReturnID,
			kAnyTransactionID, &event);
	AEDisposeDesc(&address);
	if (err != noErr) return;

	if (alias_desc(item, &alias) == noErr)
	{
		if (AEPutParamDesc(&event, keyDirectObject, &alias) == noErr)
			AESend(&event, &reply, kAENoReply, kAENormalPriority, kAEDefaultTimeout, NULL, NULL);
		AEDisposeDesc(&alias);
	}
	AEDisposeDesc(&event);
}

// shows the Finder, with an item opened; vref 0 is the Desktop, already open
static int show_in_finder(const FSSpec* item, const char* command, const char* what)
{
	ProcessSerialNumber finder;

	if (!find_finder(&finder))
	{
		complain(command);
		print(": the Finder is not running\r\n");
		return 0;
	}

	if (item->vRefNum != 0 && finder_open(&finder, item) != noErr)
	{
		complain(what);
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
		complain("start what? Name a file, program or folder.\r\n");
		return;
	}

	if (place_item(&con.place, what, &item) != PLACE_OK)
	{
		complain(what);
		print(": not found\r\n");
		return;
	}

	// a script is run here; anything else is for the Finder
	size_t len = strlen(what);
	struct codes codes;
	if (len >= 6 && strcasecmp(what + len - 6, ".sarge") == 0 && item.vRefNum != 0
			&& filetype_get(&item, &codes) == noErr)
	{
		script_start(&item, &con.place);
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
		complain("control: there is no Control Panels folder\r\n");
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
	char label[64];

	what = unquoted(what);
	if (con.selection.held)
	{
		// only ever the selected file
		if (*what != '\0')
		{
			con.failed = 1;
			print_name(&con.selection.item);
			print(" is selected: \"lock\" alone locks it, \"select\" alone lets go\r\n");
			return;
		}
		item = con.selection.item;
		snprintf(label, sizeof(label), "%.*s", (int)item.name[0], (char*)&item.name[1]);
		what = label;
	}
	else if (*what == '\0')
	{
		complain("lock what? Name a file.\r\n");
		return;
	}
	else if (place_item(&con.place, what, &item) != PLACE_OK)
	{
		complain(what);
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
		complain(what);
		print(": only files can be locked\r\n");
		return;
	}

	int locked = info.hFileInfo.ioFlAttrib & 0x01;
	OSErr err = locked ? FSpRstFLock(&item) : FSpSetFLock(&item);

	print_styled(item_style(&item), what, strlen(what));
	if (err != noErr) complain(": its lock could not be changed\r\n");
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
		complain(command);
		print(" what? Give it a name.\r\n");
		return 0;
	}

	if (len > 31 || strchr(name, ':') != NULL)
	{
		complain(name);
		print(": a name can have up to 31 characters and no colons\r\n");
		return 0;
	}

	if (vref == 0 && FindFolder(kOnSystemDisk, kDesktopFolderType, kDontCreateFolder, &vref, &dir) != noErr)
	{
		complain(command);
		print(": the Desktop could not be found\r\n");
		return 0;
	}

	text[0] = (unsigned char)len;
	memcpy(&text[1], name, len);

	OSErr err = FSMakeFSSpec(vref, dir, text, item);
	if (err == fnfErr) return 1;

	complain(name);
	print(err == noErr ? ": already exists\r\n" : ": could not be created\r\n");
	return 0;
}

static void created(const char* name, const FSSpec* item, OSErr err)
{
	if (err == noErr)
	{
		FlushVol(NULL, item->vRefNum);
		print("Created ");
		print_styled(item_style(item), name, strlen(name));
		print("\r\n");
		return;
	}

	complain(name);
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

static void select_item(char* what)
{
	FSSpec item;

	what = unquoted(what);
	if (*what == '\0')
	{
		if (!con.selection.held)
		{
			complain("Nothing is selected\r\n");
			return;
		}
		con.selection.held = 0;
		print("Let go of ");
		print_name(&con.selection.item);
		print("\r\n");
		return;
	}

	if (place_item(&con.place, what, &item) != PLACE_OK)
	{
		complain(what);
		print(": not found\r\n");
	}
	else if (!selection_take(&con.selection, &item))
	{
		complain(what);
		print(": disks and the Mac's own folders can't be selected\r\n");
	}
}

static int have_selection(const char* command)
{
	check_selection();
	if (con.selection.held) return 1;

	complain(command);
	print(": \"select\" something first\r\n");
	return 0;
}

static void report(const char* command, OSErr err)
{
	const char* why;
	char number[32];

	switch (err)
	{
		case dupFNErr: why = "something with that name is already there"; break;
		case bdNamErr: why = "a name can have up to 31 characters and no colons"; break;
		case fLckdErr: why = "it is locked"; break;
		case wPrErr:
		case vLckdErr: why = "the disk is locked"; break;
		case dskFulErr: why = "the disk is full"; break;
		case opWrErr:
		case fBsyErr: why = "it is in use"; break;
		case badMovErr: why = "a folder can't go inside itself"; break;
		case memFullErr: why = "not enough memory"; break;
		case errCopyDiffers: why = "the copy did not check out, so it is left there and the original is untouched"; break;
		case errOriginalLeft: why = "copied, but not all of the original could be removed"; break;
		case errAlreadyTrashed: why = "it is already in the Trash"; break;
		case errNotProgram: why = "that is not a program"; break;
		case errNoSetting: why = "it has no memory setting"; break;
		case errRunning: why = "it is running; quit it first"; break;
		default:
			snprintf(number, sizeof(number), "Mac error %d", err);
			why = number;
	}

	complain(command);
	print(": ");
	print(why);
	print("\r\n");
}

static void done(const char* what_was_done)
{
	print(what_was_done);
	print(" ");
	print_name(&con.selection.item);
	print("\r\n");
}

static void rename_selection(char* name)
{
	if (!have_selection("rename")) return;

	name = unquoted(name);
	if (*name == '\0')
	{
		complain("rename to what? Give the new name.\r\n");
		return;
	}

	OSErr err = fileops_rename(&con.selection, name);
	if (err != noErr) report("rename", err);
}

// where "move" and "copy" put things: here, or the folder named
static int destination(const char* command, char* where, short* vref, long* dir)
{
	struct place there = con.place;

	where = unquoted(where);
	if (*where != '\0' && !find_folder(&there, where)) return 0;

	OSErr err = fileops_destination(&con.selection, &there, vref, dir);
	if (err != noErr) report(command, err);
	return err == noErr;
}

static void transfer(const char* command, const char* was_done, short vref, long dir, int across)
{
	int partial;

	// big folders take a while
	SetCursor(*GetCursor(watchCursor));
	OSErr err = across ? fileops_move_across(&con.selection, vref, dir, &partial)
			: fileops_copy(&con.selection, vref, dir, &partial);
	InitCursor();

	if (err != noErr)
	{
		report(command, err);
		if (partial)
		{
			print(command);
			print(": the original is safe; what did get copied is still there, incomplete\r\n");
		}
	}
	else done(was_done);
}

static void move_now(short vref, long dir)
{
	if (vref != con.selection.item.vRefNum)
		transfer("move", "Moved", vref, dir, 1);
	else if (dir == con.selection.item.parID)
		complain("move: it is already there\r\n");
	else
	{
		OSErr err = fileops_move(&con.selection, dir);
		if (err != noErr) report("move", err);
		else done("Moved");
	}
}

// the item of the selection's name in a folder, if it is one that could be replaced
static int in_the_way(short vref, long dir, struct selection* old)
{
	const FSSpec* item = &con.selection.item;
	FSSpec there;

	if (FSMakeFSSpec(vref, dir, item->name, &there) != noErr) return 0;
	// the item itself; and what is in the Trash is left to the Finder
	if (there.vRefNum == item->vRefNum && there.parID == item->parID) return 0;
	if (fileops_in_trash(vref, dir)) return 0;
	return selection_take(old, &there);
}

// replacing "old" must not take the item, or the place it is going, to the Trash
static int may_replace(const char* command, const struct selection* old, short vref, long dir)
{
	if (fileops_inside(&con.selection, vref, dir))
	{
		report(command, badMovErr);
		return 0;
	}
	if (fileops_inside(old, con.selection.item.vRefNum, con.selection.item.parID))
	{
		complain(command);
		print(": it is inside the folder it would replace\r\n");
		return 0;
	}
	return 1;
}

// asks first if "move" or "copy" would land on something; 0 if nothing is in the way
static int ask_to_replace(const char* command, short vref, long dir, int question)
{
	struct selection old;

	check_selection();
	if (!in_the_way(vref, dir, &old)) return 0;
	if (!may_replace(command, &old, vref, dir)) return 1;

	print("There is already a ");
	print(old.is_folder ? "folder " : "file ");
	print_name(&old.item);
	print(" there. Trash it and replace it? (y/n) ");
	con.asked_vref = vref;
	con.asked_dir = dir;
	con.asked_number = old.number;
	con.asking = question;
	return 1;
}

// everything that could stop the transfer, found out before anything is trashed
static int can_transfer(const char* command, short vref, int across)
{
	struct tally t = { 0 };
	unsigned long free_blocks;

	OSErr err = fileops_room(vref, &t.block, &free_blocks);
	if (err == noErr && across)
	{
		HParamBlockRec source;
		memset(&source, 0, sizeof(source));
		source.volumeParam.ioVRefNum = con.selection.item.vRefNum;
		err = PBHGetVInfoSync(&source);
		if (err == noErr && (source.volumeParam.ioVAtrb & 0x8080)) err = vLckdErr;
	}
	if (err == noErr) err = fileops_add_size(&con.selection, &t);
	if (err == noErr && across && t.open) err = fBsyErr;
	// a move on one disk needs no room
	if (err == noErr && (across || strcmp(command, "copy") == 0) && t.blocks > free_blocks) err = dskFulErr;

	if (err != noErr) report(command, err);
	return err == noErr;
}

static void replace_now(int question)
{
	const char* command = question == ASK_REPLACE_MOVE ? "move" : "copy";
	short vref = con.asked_vref;
	long dir = con.asked_dir;
	struct selection old;
	struct tally t;

	if (!have_selection(command)) return;

	int across = question == ASK_REPLACE_MOVE && vref != con.selection.item.vRefNum;
	int found = in_the_way(vref, dir, &old);
	if (found)
	{
		if (old.number != con.asked_number)
		{
			complain(command);
			print(": that changed while you were asked, so nothing was done\r\n");
			return;
		}
		if (!may_replace(command, &old, vref, dir) || !can_transfer(command, vref, across)) return;

		OSErr err = fileops_examine(&old, &t);
		if (err == noErr && t.open) err = fBsyErr;
		if (err == noErr) err = fileops_trash(&old);
		if (err != noErr)
		{
			report(command, err);
			return;
		}
		print("Moved the old one to the Trash\r\n");
	}

	con.failed = 0;
	if (question == ASK_REPLACE_MOVE) move_now(vref, dir);
	else transfer("copy", "Copied", vref, dir, 0);

	if (con.failed && found)
	{
		print(command);
		print(": the one it was to replace is in the Trash\r\n");
	}
}

static void move(char* where)
{
	short vref;
	long dir;

	if (!have_selection("move") || !destination("move", where, &vref, &dir)) return;

	if (!ask_to_replace("move", vref, dir, ASK_REPLACE_MOVE)) move_now(vref, dir);
}

static void copy(char* where)
{
	short vref;
	long dir;

	if (!have_selection("copy") || !destination("copy", where, &vref, &dir)) return;

	if (!ask_to_replace("copy", vref, dir, ASK_REPLACE_COPY)) transfer("copy", "Copied", vref, dir, 0);
}

static void print_count(unsigned long items);
static void print_size(unsigned long bytes);

enum xerox_verdict { XEROX_COPY, XEROX_THERE, XEROX_MACS_OWN, XEROX_DESTINATION, XEROX_GONE };

// what "xerox" is to do with one item here; "beside" means copies are made in place
static enum xerox_verdict xerox_judge(const Str63 name, short vref, long dir, int beside, struct selection* s)
{
	FSSpec item, there;

	if (FSMakeFSSpec(con.place.vref, con.place.dir, name, &item) != noErr) return XEROX_GONE;
	if (!selection_take(s, &item)) return XEROX_MACS_OWN;
	if (beside) return XEROX_COPY;
	if (fileops_inside(s, vref, dir)) return XEROX_DESTINATION;
	return FSMakeFSSpec(vref, dir, name, &there) == noErr ? XEROX_THERE : XEROX_COPY;
}

// the names here, to be freed with DisposePtr; NULL if there are none, or no memory
static Str63* xerox_list(long* count)
{
	*count = fileops_contents(con.place.vref, con.place.dir, NULL, 0);
	if (*count == 0) return NULL;

	long room = *count;
	Str63* names = (Str63*)NewPtr((Size)room * (Size)sizeof(*names));
	if (names == NULL)
	{
		report("xerox", memFullErr);
		return NULL;
	}
	*count = fileops_contents(con.place.vref, con.place.dir, names, room);
	if (*count > room) *count = room;
	return names;
}

static void xerox_skips(long there, long macs_own, long destination)
{
	char text[80];

	if (there > 0)
	{
		print("Skipping ");
		print_count((unsigned long)there);
		print(" already there\r\n");
	}
	if (macs_own > 0)
	{
		snprintf(text, sizeof(text), "Skipping %ld of the Mac's own folders\r\n", macs_own);
		print(text);
	}
	if (destination > 0) print("Skipping the folder the copies are going into\r\n");
}

static void xerox(char* where)
{
	short vref = con.place.vref;
	long dir = con.place.dir;

	where = unquoted(where);
	int beside = *where == '\0';

	if (con.place.vref == 0)
	{
		complain("xerox: \"go\" into a folder or disk first\r\n");
		return;
	}
	if (!beside)
	{
		struct place there = con.place;
		struct selection here = { 0 };
		here.item.vRefNum = con.place.vref;

		if (!find_folder(&there, where)) return;
		OSErr err = fileops_destination(&here, &there, &vref, &dir);
		if (err != noErr)
		{
			report("xerox", err);
			return;
		}
		if (vref == con.place.vref && dir == con.place.dir)
		{
			complain("xerox: you are there already; \"xerox\" alone makes copies here\r\n");
			return;
		}
	}

	long count;
	Str63* names = xerox_list(&count);
	if (names == NULL)
	{
		if (count == 0) print("xerox: there is nothing here to copy\r\n");
		return;
	}

	struct tally t = { 0 };
	unsigned long free_blocks;
	long wanted = 0, there = 0, macs_own = 0, destination = 0;

	SetCursor(*GetCursor(watchCursor));
	OSErr err = fileops_room(vref, &t.block, &free_blocks);
	for (long i = 0; i < count && err == noErr; i++)
	{
		struct selection s;
		switch (xerox_judge(names[i], vref, dir, beside, &s))
		{
			case XEROX_COPY:
				wanted++;
				err = fileops_add_size(&s, &t);
				break;
			case XEROX_THERE: there++; break;
			case XEROX_MACS_OWN: macs_own++; break;
			case XEROX_DESTINATION: destination++; break;
			case XEROX_GONE: break;
		}
	}
	InitCursor();
	DisposePtr((Ptr)names);

	if (err == noErr && t.blocks > free_blocks) err = dskFulErr;
	if (err != noErr)
	{
		report("xerox", err);
		return;
	}

	xerox_skips(there, macs_own, destination);
	if (wanted == 0)
	{
		print("xerox: there is nothing to copy\r\n");
		return;
	}

	print(beside ? "Make copies here of " : "Copy ");
	print_count((unsigned long)wanted);
	print(" (");
	print_size(t.blocks * t.block);
	print(")? (y/n) ");
	con.asked_vref = vref;
	con.asked_dir = dir;
	con.asking = ASK_XEROX;
}

static void xerox_now(void)
{
	short vref = con.asked_vref;
	long dir = con.asked_dir;
	int beside = vref == con.place.vref && dir == con.place.dir;
	unsigned long copied = 0;

	if (con.place.vref == 0) return;

	// taken before copying starts, so that no copy is copied again
	long count;
	Str63* names = xerox_list(&count);
	if (names == NULL) return;

	SetCursor(*GetCursor(watchCursor));
	for (long i = 0; i < count; i++)
	{
		struct selection s;
		Str63 name;
		int partial = 0;

		if (user_cancelled())
		{
			complain("xerox: stopped\r\n");
			break;
		}
		if (xerox_judge(names[i], vref, dir, beside, &s) != XEROX_COPY) continue;

		OSErr err = noErr;
		if (beside) err = fileops_duplicate_name(vref, dir, s.item.name, name);
		else memcpy(name, s.item.name, s.item.name[0] + 1u);
		if (err == noErr) err = fileops_copy_as(&s, vref, dir, name, &partial);

		if (err == noErr) copied++;
		else
		{
			char label[64];
			snprintf(label, sizeof(label), "%.*s", (int)s.item.name[0], (char*)&s.item.name[1]);
			report(label, err);
			if (partial) print("xerox: what did get copied of it is still there, incomplete\r\n");
			if (err == dskFulErr) break;
		}
	}
	InitCursor();
	DisposePtr((Ptr)names);

	print("Copied ");
	print_count(copied);
	print("\r\n");
}

static void alias(char* where)
{
	short vref;
	long dir;
	FSSpec made;

	if (!have_selection("alias") || !destination("alias", where, &vref, &dir)) return;

	OSErr err = fileops_alias(&con.selection, vref, dir, &made);
	if (err != noErr)
	{
		report("alias", err);
		return;
	}

	print("Made ");
	print_name(&made);
	print("\r\n");
}

static void report_type(const char* command, const FSSpec* item, OSErr err)
{
	if (err != errFolder && err != errAlias)
	{
		report(command, err);
		return;
	}

	complain(command);
	print(": ");
	print_name(item);
	print(err == errFolder ? " is a folder or disk, so has no codes\r\n"
			: " is an alias; use the original\r\n");
}

static void show_codes(const FSSpec* item, const struct codes* codes)
{
	char text[10];
	filetype_text(codes, text);
	print_name(item);
	print(": ");
	print(text);
	print("\r\n");
}

static void set_type(const char* command, const FSSpec* item, const struct codes* codes)
{
	struct codes old;
	char text[10];

	OSErr err = filetype_get(item, &old);
	if (err == noErr) err = filetype_set(item, codes);
	if (err != noErr)
	{
		report_type(command, item, err);
		return;
	}
	finder_update(item);

	// the old codes are shown so that they can be put back
	print_name(item);
	filetype_text(codes, text);
	print(" is now ");
	print(text);
	filetype_text(&old, text);
	print(" (was ");
	print(text);
	print(")\r\n");
}

// offers to put the codes of another file on the selection
static void offer_type(const FSSpec* from)
{
	struct codes old, codes;
	char text[10];

	OSErr err = filetype_get(&con.selection.item, &old);
	if (err != noErr)
	{
		report_type("type", &con.selection.item, err);
		return;
	}
	err = filetype_get(from, &codes);
	if (err != noErr)
	{
		report_type("type", from, err);
		return;
	}

	show_codes(&con.selection.item, &old);
	show_codes(from, &codes);
	if (filetype_extensions_differ(con.selection.item.name, from->name))
		print("Their names look like different kinds of file.\r\n");

	filetype_text(&codes, text);
	print("Put ");
	print(text);
	print(" on ");
	print_name(&con.selection.item);
	print("? (y/n) ");
	con.offered = codes;
	con.asking = ASK_TYPE;
}

// takes a word of 1 to 4 characters off the front, as a code
static int take_code(char** s, OSType* code)
{
	char* p = *s;
	unsigned long value = 0;
	int len = 0;

	for (; *p != '\0' && *p != ' '; p++, len++)
		value = value << 8 | (unsigned char)*p;
	if (len < 1 || len > 4) return 0;
	for (; len < 4; len++) value = value << 8 | ' ';

	while (*p == ' ') p++;
	*code = value;
	*s = p;
	return 1;
}

// takes a number from the list, or a type and a creator, off the front
static int take_codes(char** s, struct codes* codes)
{
	char* end;
	long number = strtol(*s, &end, 10);

	if (end != *s && (*end == ' ' || *end == '\0') && filetype_common(number, codes))
	{
		while (*end == ' ') end++;
		*s = end;
		return 1;
	}

	char* p = *s;
	if (!take_code(&p, &codes->type) || !take_code(&p, &codes->creator)) return 0;
	*s = p;
	return 1;
}

static void file_type(char* what)
{
	FSSpec item;
	struct codes codes;
	char* rest = what;

	check_selection();
	if (*what == '\0')
	{
		if (con.selection.held)
		{
			OSErr err = filetype_get(&con.selection.item, &codes);
			if (err != noErr) report_type("type", &con.selection.item, err);
			else show_codes(&con.selection.item, &codes);
		}
		filetype_list(terminal_write);
		return;
	}

	if (con.selection.held)
	{
		// a number from the list, else a file to copy from, else the two codes
		char* end;
		long number = strtol(what, &end, 10);

		if (*end == '\0' && filetype_common(number, &codes)) set_type("type", &con.selection.item, &codes);
		else if (place_item(&con.place, unquoted(what), &item) == PLACE_OK) offer_type(&item);
		else if (take_codes(&rest, &codes) && *rest == '\0') set_type("type", &con.selection.item, &codes);
		else
		{
			complain(what);
			print(": not found\r\n");
		}
		return;
	}

	// with nothing selected the name comes last; a whole name alone isn't codes
	if (place_item(&con.place, what, &item) != PLACE_OK && take_codes(&rest, &codes) && *rest != '\0')
	{
		rest = unquoted(rest);
		if (place_item(&con.place, rest, &item) == PLACE_OK) set_type("type", &item, &codes);
		else
		{
			complain(rest);
			print(": not found\r\n");
		}
		return;
	}

	complain("type: \"select\" a file first, or try \"type 1 Name\"\r\n");
}

// programs a person has open, not counting Termy, the Finder or background ones
static int others_open(void)
{
	ProcessSerialNumber psn = { 0, kNoProcess };
	ProcessSerialNumber me = { 0, kCurrentProcess };
	ProcessInfoRec info;

	while (GetNextProcess(&psn) == noErr)
	{
		Boolean is_me = false;
		memset(&info, 0, sizeof(info));
		info.processInfoLength = sizeof(info);
		if (GetProcessInformation(&psn, &info) != noErr) continue;
		if (SameProcess(&psn, &me, &is_me) == noErr && is_me) continue;
		if (info.processSignature == 'MACS' && info.processType == 'FNDR') continue;
		if (info.processMode & modeOnlyBackground) continue;
		return 1;
	}
	return 0;
}

static void power(const char* command, AEEventID event_id);
static void print_count(unsigned long items);

// binary units: 12K, 3MB, 3.2MB
static void print_size(unsigned long bytes)
{
	char text[32];
	unsigned long k = bytes / 1024 + (bytes % 1024 != 0);
	if (k < 1024) snprintf(text, sizeof(text), "%luK", k);
	else
	{
		unsigned long tenths = (k * 10 + 512) / 1024;
		if (tenths % 10 == 0) snprintf(text, sizeof(text), "%luMB", tenths / 10);
		else snprintf(text, sizeof(text), "%lu.%luMB", tenths / 10, tenths % 10);
	}
	print(text);
}

static void clean_trash(void)
{
	unsigned long items, bytes, kept;

	OSErr err = fileops_trash_count(&items, &bytes);
	if (err == noErr && items > 0) err = fileops_empty_trash(&kept);
	if (err != noErr)
	{
		report("clean", err);
		return;
	}
	if (items == 0)
	{
		print("Trash: already empty.\r\n");
		return;
	}

	unsigned long left = 0, left_bytes = 0;
	if (kept > 0) fileops_trash_count(&left, &left_bytes);

	print("Trash: ");
	print_count(items - left);
	print(", ");
	print_size(bytes - left_bytes);
	print(" total removed.\r\n");
	if (kept > 0)
	{
		print_count(kept);
		print(" stayed in the Trash, being locked or in use\r\n");
	}
}

static void clean_now(void)
{
	if (others_open())
	{
		complain("Halt: Clean cannot run until all open programs are closed\r\n");
		return;
	}

	SetCursor(*GetCursor(watchCursor));

	// before the Desktop files go in, so they stay there as a backup
	clean_trash();
	user_cancelled();

	Str63 disk;
	OSErr err = fileops_drop_desktops(disk);
	if (err == noErr) print("Desktop rebuilt\r\n");
	else
	{
		print("clean: couldn't rebuild the Desktop on ");
		terminal_write((const char*)&disk[1], disk[0]);
		print("\r\n");
		report("clean", err);
	}

	Size grow;
	MaxMemSys(&grow);
	MaxMem(&grow);
	print("Memory Tidied\r\n");

	err = FlushVol(NULL, 0);
	HParamBlockRec volume;
	for (short i = 1; ; i++)
	{
		memset(&volume, 0, sizeof(volume));
		volume.volumeParam.ioVolIndex = i;
		if (PBHGetVInfoSync(&volume) != noErr) break;
		FlushVol(NULL, volume.volumeParam.ioVRefNum);
	}
	if (err == noErr) print("Disk flushed\r\n");
	else report("clean", err);

	print("Restarting in 5 seconds...\r\n");
	unsigned long until = TickCount() + 5 * 60;
	while ((long)(TickCount() - until) < 0) user_cancelled();

	InitCursor();
	power("clean", 'rest');
}

static void clean(void)
{
	if (con.by_program)
	{
		refuse("clean");
		return;
	}
	print("Caution: Trash will be emptied, and file comments will be lost during desktop\r\n"
			"rebuild. MacOS will restart upon completion, proceed? (y/n) ");
	con.asking = ASK_CLEAN;
}

// may the selection be thrown out? Says why not.
static int may_remove(const char* command, struct tally* t)
{
	if (!have_selection(command)) return 0;

	OSErr err = fileops_examine(&con.selection, t);
	if (err != noErr)
	{
		report(command, err);
		return 0;
	}

	// only "destroy" is stopped by a lock: the Trash takes locked items, as in the Finder
	if (t->locked[0] != 0 && strcmp(command, "destroy") == 0)
	{
		complain(command);
		print(": ");
		terminal_write((const char*)&t->locked[1], t->locked[0]);
		print(" is locked, so nothing was done; unlock it first\r\n");
		return 0;
	}

	if (t->open)
	{
		report(command, fBsyErr);
		return 0;
	}
	return 1;
}

static void print_count(unsigned long items)
{
	char text[32];
	snprintf(text, sizeof(text), "%lu %s", items, items == 1 ? "item" : "items");
	print(text);
}

static void trash_now(void)
{
	// it may be renamed to fit in the Trash, so say the name it had
	Str63 name;
	memcpy(name, con.selection.item.name, con.selection.item.name[0] + 1u);
	const char* style = item_style(&con.selection.item);

	OSErr err = fileops_trash(&con.selection);
	if (err != noErr)
	{
		report("trash", err);
		return;
	}

	print("Moved ");
	print_styled(style, (const char*)&name[1], name[0]);
	print(" to the Trash\r\n");
	con.selection.held = 0;
}

static void destroy_now(void)
{
	// ask what color while it still exists
	const char* style = item_style(&con.selection.item);

	SetCursor(*GetCursor(watchCursor));
	OSErr err = fileops_destroy(&con.selection);
	InitCursor();

	if (err != noErr)
	{
		report("destroy", err);
		if (con.selection.is_folder) print("destroy: some of it may already be gone\r\n");
		return;
	}

	print("Destroyed ");
	print_styled(style, (const char*)&con.selection.item.name[1], con.selection.item.name[0]);
	print("\r\n");
	con.selection.held = 0;
}

static void offer_to_empty_trash(void)
{
	unsigned long items;

	OSErr err = fileops_trash_count(&items, NULL);
	if (err != noErr)
	{
		report("trash", err);
		return;
	}

	if (items == 0)
	{
		print("The Trash is empty\r\n");
		return;
	}

	print("The Trash has ");
	print_count(items);
	print(". Empty it? (y/n) ");
	con.asking = ASK_EMPTY;
}

static void empty_trash_now(void)
{
	unsigned long kept;

	SetCursor(*GetCursor(watchCursor));
	OSErr err = fileops_empty_trash(&kept);
	InitCursor();

	if (err != noErr) report("trash", err);
	else if (kept == 0) print("Emptied the Trash\r\n");
	else
	{
		print_count(kept);
		print(" stayed in the Trash, being locked or in use\r\n");
	}
}

static void trash(const char* argument)
{
	struct tally t;

	if (*argument != '\0')
	{
		complain("trash: \"select\" it first, then \"trash\" alone\r\n");
		return;
	}

	check_selection();
	if (!con.selection.held)
	{
		if (con.by_program)
		{
			complain("trash");
			print(con.by_caller ? ": only someone at this Mac can empty the Trash\r\n"
					: ": only a person can empty the Trash\r\n");
		}
		else offer_to_empty_trash();
		return;
	}
	if (!may_remove("trash", &t)) return;

	if (t.items == 0)
	{
		trash_now();
		return;
	}

	print_name(&con.selection.item);
	print(" has ");
	print_count(t.items);
	print(". Trash it? (y/n) ");
	con.asking = ASK_TRASH;
}

static void destroy(const char* argument)
{
	struct tally t;

	if (*argument != '\0')
	{
		complain("destroy: \"select\" it first, then \"destroy\" alone\r\n");
		return;
	}
	if (con.by_program)
	{
		complain("destroy");
		print(con.by_caller ? ": only someone at this Mac can do that; \"trash\" is allowed\r\n"
				: ": only a person can do that; \"trash\" is allowed\r\n");
		return;
	}
	if (!may_remove("destroy", &t)) return;

	print("Destroy ");
	print_name(&con.selection.item);
	if (t.items > 0)
	{
		print(" and ");
		print_count(t.items);
	}
	print(" forever?\r\nType yes to do it: ");
	con.asking = ASK_DESTROY;
}

// would calling it text stop it working? True of programs, control panels and extensions
static int runs_as_code(OSType type)
{
	static const OSType types[] = { 'APPL', 'FNDR', 'appe', 'cdev', 'INIT', 'RDEV', 'PRER', 'PRES' };

	for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++)
		if (type == types[i]) return 1;
	return 0;
}

// gives the selection the codes its name calls for; unsure means ask about a program first
static void bless_selection(int sure)
{
	struct codes old, codes;

	if (!have_selection("bless")) return;

	OSErr err = filetype_get(&con.selection.item, &old);
	if (err != noErr)
	{
		report_type("bless", &con.selection.item, err);
		return;
	}
	if (!filetype_by_name(con.selection.item.name, &codes))
	{
		complain("bless: ");
		print_name(&con.selection.item);
		print(" is beyond salvation. Try \"type\" instead.\r\n");
		return;
	}

	if (!sure && runs_as_code(old.type))
	{
		print_name(&con.selection.item);
		print(" is a program, control panel or extension, and may stop working.\r\n"
				"Bless it anyway? (y/n) ");
		con.asking = ASK_BLESS;
		return;
	}
	set_type("bless", &con.selection.item, &codes);
}

static void bless(const char* argument)
{
	if (*argument != '\0') complain("bless: \"select\" it first, then \"bless\" alone\r\n");
	else bless_selection(0);
}

static void saveme(const char* argument)
{
	struct rescue r;
	char number[64];

	if (*argument != '\0')
	{
		complain("saveme: \"select\" it first, then \"saveme\" alone\r\n");
		return;
	}
	if (!have_selection("saveme")) return;

	OSErr err = saveme_rescue(&con.selection.item, &r);
	if (r.text[0] != 0)
	{
		print("Saved the readable text to ");
		terminal_write((const char*)&r.text[1], r.text[0]);
		print("\r\n");
	}
	if (r.copy[0] != 0)
	{
		snprintf(number, sizeof(number), "Saved %ld resource%s to ", r.pieces, r.pieces == 1 ? "" : "s");
		print(number);
		terminal_write((const char*)&r.copy[1], r.copy[0]);
		print("\r\n");
	}
	if (r.lost > 0) print("Some resources were too damaged to save\r\n");
	if (r.unreadable) print("The disk could not read parts of the file\r\n");

	if (err == errFolder || err == errAlias)
	{
		report_type("saveme", &con.selection.item, err);
		return;
	}
	if (err != noErr) report("saveme", err);
	else if (r.text[0] == 0 && r.copy[0] == 0) complain("saveme: found nothing to rescue\r\n");
}

static void report_text(const char* command, OSErr err)
{
	if (err != errFolder && err != errAlias && err != errNotText)
	{
		report(command, err);
		return;
	}

	complain(command);
	print(": ");
	print_name(&con.selection.item);
	if (err == errNotText)
	{
		struct codes codes;
		print(" is not a text file");
		// relabelling one of these would break it, so that isn't suggested
		if (filetype_get(&con.selection.item, &codes) == noErr && !runs_as_code(codes.type))
			print("; \"type 1\" would mark it as one");
		print("\r\n");
	}
	else print(err == errFolder ? " is a folder or disk\r\n" : " is an alias; use the original\r\n");
}

static void ask(const char* argument)
{
	int stopped;

	if (*argument != '\0')
	{
		complain("ask: \"select\" it first, then \"ask\" alone\r\n");
		return;
	}
	if (!have_selection("ask")) return;

	OSErr err = textfile_show(&con.selection.item, terminal_write, user_cancelled, &stopped);
	if (err != noErr) report_text("ask", err);
	else if (stopped) print("Stopped\r\n");
}

static void tell(char* text)
{
	if (!have_selection("tell")) return;

	OSErr err = textfile_append(&con.selection.item, unquoted(text));
	if (err != noErr) report_text("tell", err);
	else done("Added a line to");
}

static void push_now(const char* text)
{
	OSErr err = textfile_replace(&con.selection.item, text);
	if (err != noErr) report_text("push", err);
	else done(*text != '\0' ? "Wrote to" : "Emptied");
}

static void push(char* text)
{
	long size;

	if (!have_selection("push")) return;

	OSErr err = textfile_check(&con.selection.item, 1, &size);
	if (err != noErr)
	{
		report_text("push", err);
		return;
	}

	text = unquoted(text);
	if (size == 0)
	{
		push_now(text);
		return;
	}

	// only another program can send more than a line holds
	if (strlen(text) >= sizeof(con.pushing))
	{
		complain("push: that is too long\r\n");
		return;
	}
	strcpy(con.pushing, text);

	print("Replace what's in ");
	print_name(&con.selection.item);
	print("? (y/n) ");
	con.asking = ASK_PUSH;
}

#define MEM_MOST 512

// a size in bytes as megabytes, to one decimal place where it is not whole
static void print_mb(long bytes)
{
	char text[24];
	long tenths = (bytes / 1024 * 10 + 512) / 1024;
	if (tenths % 10 == 0) snprintf(text, sizeof(text), "%ld MB", tenths / 10);
	else snprintf(text, sizeof(text), "%ld.%ld MB", tenths / 10, tenths % 10);
	print(text);
}

static void mem(char* what)
{
	FSSpec item;
	Boolean folder, aliased;
	struct memory_setting m;

	what = unquoted(what);
	if (*what == '\0')
	{
		if (!have_selection("mem")) return;
		item = con.selection.item;
	}
	else if (place_item(&con.place, what, &item) != PLACE_OK)
	{
		complain(what);
		print(": not found\r\n");
		return;
	}

	// an alias stands for its program
	OSErr err = item.vRefNum == 0 ? noErr : ResolveAliasFile(&item, true, &folder, &aliased);
	if (err == noErr) err = memory_read(&item, &m);
	if (err != noErr)
	{
		report("mem", err);
		return;
	}

	print_name(&item);
	print(" is set to ");
	print_mb(m.preferred);
	if (m.minimum != m.preferred)
	{
		print(", or at least ");
		print_mb(m.minimum);
	}
	print("\r\nIts maker suggests ");
	print_mb(m.maker_preferred);
	print("\r\n");

	err = memory_may_change(&item);
	if (err != noErr)
	{
		report("mem", err);
		return;
	}

	con.sizing = item;
	con.asking = ASK_MEM;
	print("New size in MB, 1 to 512 (Return leaves it): ");
}

static void pray(char* what)
{
	FSSpec item;
	Boolean folder, aliased;
	int icons;

	what = unquoted(what);
	if (*what == '\0')
	{
		if (!have_selection("pray")) return;
		item = con.selection.item;
	}
	else if (place_item(&con.place, what, &item) != PLACE_OK)
	{
		complain(what);
		print(": not found\r\n");
		return;
	}

	// an alias stands for its program
	OSErr err = item.vRefNum == 0 ? noErr : ResolveAliasFile(&item, true, &folder, &aliased);
	if (err == noErr) err = pray_for(&item, &icons);
	if (err != noErr)
	{
		report("pray", err);
		return;
	}
	finder_update(&item);

	print("Registered ");
	print_name(&item);
	print(icons > 0 ? " and its icons again\r\n" : " again; it has no icons of its own\r\n");
}

static void set_memory(void)
{
	OSErr err = memory_write(&con.sizing, con.sizing_mb * 1024 * 1024);
	if (err != noErr)
	{
		report("mem", err);
		return;
	}

	print_name(&con.sizing);
	print(" now gets ");
	print_mb(con.sizing_mb * 1024 * 1024);
	print(" when it opens\r\n");
}

// takes the size typed, asking again about one likely to stop the program opening
static void take_memory(const char* reply)
{
	char* end;
	long mb = strtol(reply, &end, 10);
	struct memory_setting m;

	if (*reply == '\0')
	{
		print("Left alone\r\n");
		return;
	}
	if (*end != '\0' || mb < 1 || mb > MEM_MOST)
	{
		complain("Left alone: a whole number from 1 to 512, in MB\r\n");
		return;
	}

	OSErr err = memory_read(&con.sizing, &m);
	if (err != noErr)
	{
		report("mem", err);
		return;
	}

	con.sizing_mb = mb;
	long bytes = mb * 1024 * 1024;
	long ram = 0;

	if (bytes < m.maker_minimum)
	{
		print("Its maker says it needs ");
		print_mb(m.maker_minimum);
		print(", so it may crash or not open.\r\n");
	}
	else if (Gestalt(gestaltLogicalRAMSize, &ram) == noErr && bytes > ram)
	{
		print("This Mac only has ");
		print_mb(ram);
		print(", so it may not open.\r\n");
	}
	else
	{
		set_memory();
		return;
	}

	con.asking = ASK_MEM_SURE;
	print("Set it anyway? (y/n) ");
}

#define ROLODEX_FILE "\pArLeeTermy Rolodex"

// the file in the Preferences folder; fnfErr if there is none yet
static OSErr rolodex_file(FSSpec* file)
{
	short vref;
	long dir;

	OSErr err = FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder, &vref, &dir);
	if (err != noErr) return err;
	return FSMakeFSSpec(vref, dir, (ConstStr255Param)ROLODEX_FILE, file);
}

static char rolodex_text[ROLODEX_TEXT];

static OSErr rolodex_load(struct rolodex* r)
{
	FSSpec file;
	short ref;
	long len = sizeof(rolodex_text);

	r->count = 0;
	OSErr err = rolodex_file(&file);
	if (err == fnfErr) return noErr;
	if (err == noErr) err = FSpOpenDF(&file, fsRdPerm, &ref);
	if (err != noErr) return err;

	err = FSRead(ref, &len, rolodex_text);
	FSClose(ref);
	if (err != noErr && err != eofErr) return err;
	rolodex_read(r, rolodex_text, (size_t)len);
	return noErr;
}

static OSErr rolodex_save(const struct rolodex* r)
{
	FSSpec file;
	short ref;
	long len = (long)rolodex_write(r, rolodex_text);

	OSErr err = rolodex_file(&file);
	if (err == fnfErr) err = FSpCreate(&file, 'ttxt', 'TEXT', smSystemScript);
	if (err == noErr) err = FSpOpenDF(&file, fsRdWrPerm, &ref);
	if (err != noErr) return err;

	err = FSWrite(ref, &len, rolodex_text);
	if (err == noErr) err = SetEOF(ref, len);
	OSErr closed = FSClose(ref);
	FlushVol(NULL, file.vRefNum);
	return err != noErr ? err : closed;
}

static void print_number(const char number[CALL_DIGITS])
{
	terminal_write(number, 3);
	print("-");
	terminal_write(number + 3, CALL_DIGITS - 3);
}

static void print_card(const struct card* card)
{
	char address[20];

	print_number(card->number);
	snprintf(address, sizeof(address), "%u.%u.%u.%u", card->address[0], card->address[1],
			card->address[2], card->address[3]);
	print(" at ");
	print(address);
}

static void take_card_number(const char* reply);

static void rolodex(const char* number)
{
	if (*number != '\0')
	{
		take_card_number(number);
		return;
	}
	print("Phone number: ");
	con.asking = ASK_CARD_NUMBER;
}

static void take_card_number(const char* reply)
{
	struct rolodex r;

	if (*reply == '\0')
	{
		print("Left alone\r\n");
		return;
	}
	if (!call_number(reply, con.card))
	{
		complain("rolodex: a number has 7 digits, like 555-0199\r\n");
		return;
	}

	OSErr err = rolodex_load(&r);
	if (err != noErr)
	{
		report("rolodex", err);
		return;
	}

	int at = rolodex_find(&r, con.card);
	if (at >= 0)
	{
		print_card(&r.cards[at]);
		print(" is in the rolodex. Delete it? (y/n) ");
		con.asking = ASK_CARD_DELETE;
		return;
	}
	print("IP address: ");
	con.asking = ASK_CARD_ADDRESS;
}

// adds the number with this address, or takes it out if there is none
static void change_card(const unsigned char* address)
{
	struct rolodex r;
	struct card card;

	OSErr err = rolodex_load(&r);
	if (err != noErr)
	{
		report("rolodex", err);
		return;
	}

	// another window may have been here meanwhile
	int at = rolodex_find(&r, con.card);
	if (at >= 0) rolodex_remove(&r, at);

	memcpy(card.number, con.card, CALL_DIGITS);
	if (address != NULL)
	{
		memcpy(card.address, address, sizeof(card.address));
		if (!rolodex_add(&r, &card))
		{
			complain("rolodex: it is full\r\n");
			return;
		}
	}

	err = rolodex_save(&r);
	if (err != noErr) report("rolodex", err);
	else if (address == NULL) print("Deleted\r\n");
	else
	{
		print("Saved ");
		print_card(&card);
		print("\r\n");
	}
}

static void take_card_address(const char* reply)
{
	unsigned char address[4];

	if (*reply == '\0') print("Left alone\r\n");
	else if (!rolodex_address(reply, address))
		complain("rolodex: an address looks like 192.168.1.20\r\n");
	else change_card(address);
}

static void answer_calls(void)
{
	char digits[CALL_DIGITS];

	if (con.by_program) refuse("answer");
	else if (ccs_in_use() != PHONE_NONE) complain("answer: \"hangup\" first\r\n");
	else if (!call_number(prefs.number, digits) || prefs.question[0] == '\0' || prefs.answer[0] == '\0')
		complain("answer: set a number and security question first, in Preferences > Calling...\r\n");
	else ccs_answer();
}

// calls a number in the rolodex, for an errand or just to talk
static void call_up(const char* command, const char* typed, enum errand errand, const FSSpec* item)
{
	char digits[CALL_DIGITS], own[CALL_DIGITS];
	struct rolodex r;
	const char* why = NULL;

	if (!call_number(typed, digits)) why = ": a number has 7 digits, like 555-0199\r\n";
	else if (!call_number(prefs.number, own))
		why = ": set this Mac's number first, in Preferences > Calling...\r\n";
	else
	{
		OSErr err = rolodex_load(&r);
		if (err != noErr)
		{
			report(command, err);
			return;
		}
		int at = rolodex_find(&r, digits);
		if (at < 0) why = ": that number isn't in the rolodex\r\n";
		else ccs_dial(digits, r.cards[at].address, errand, item);
	}

	if (why != NULL)
	{
		complain(command);
		print(why);
	}
}

static void dial(const char* typed)
{
	if (con.by_program) refuse("dial");
	else if (con.script.top != NULL) complain("dial: a script can't dial\r\n");
	else if (ccs_in_use() != PHONE_NONE) complain("dial: \"hangup\" first\r\n");
	else call_up("dial", typed, ERRAND_NONE, NULL);
}

static void telex(const char* typed)
{
	if (con.by_program && !con.by_caller) refuse("telex");
	else if (con.script.top != NULL) complain("telex: a script can't send files\r\n");
	else if (ccs_in_use() != PHONE_NONE && con.phone == PHONE_NONE)
		complain("telex: \"hangup\" first\r\n");
	else if (con.phone != PHONE_NONE && *typed != '\0')
		complain("telex: during a call, just \"telex\"\r\n");
	else if (con.phone == PHONE_NONE && *typed == '\0')
		complain("telex: to what number? Like telex 555-0199\r\n");
	else if (have_selection("telex"))
	{
		if (con.selection.is_folder) complain("telex: only a file can be sent, not a folder\r\n");
		else if (con.phone != PHONE_NONE) ccs_send(&con.selection.item);
		else call_up("telex", typed, ERRAND_TELEX, &con.selection.item);
	}
}

// a caller's plain "spike" is dealt with in shell_caller()
static void spike(const char* typed)
{
	if (con.by_caller) complain("spike: during a call, just \"spike\"\r\n");
	else if (con.by_program) refuse("spike");
	else if (con.script.top != NULL) complain("spike: a script can't spike\r\n");
	else if (con.phone == PHONE_ANSWERING) complain("spike: only the caller can do that\r\n");
	else if (ccs_in_use() != PHONE_NONE) complain("spike: \"hangup\" first\r\n");
	else if (*typed == '\0') complain("spike: which number? Like spike 555-0199\r\n");
	else call_up("spike", typed, ERRAND_SPIKE, NULL);
}

static int is_spike(const char* s)
{
	while (*s == ' ') s++;
	if (strncasecmp(s, "spike", 5) != 0) return 0;
	for (s += 5; *s == ' '; s++)
		;
	return *s == '\0';
}

static void ping(const char* typed)
{
	unsigned char address[4];
	char digits[CALL_DIGITS];
	struct rolodex r;

	if (con.by_program && !con.by_caller) refuse("ping");
	else if (rolodex_address(typed, address))
	{
		if (!ping_start(address)) complain("ping: the network is not available\r\n");
	}
	else if (!call_number(typed, digits))
		complain("ping: what? Like ping 555-0199 or ping 10.0.0.5\r\n");
	else
	{
		OSErr err = rolodex_load(&r);
		if (err != noErr)
		{
			report("ping", err);
			return;
		}
		int at = rolodex_find(&r, digits);
		if (at < 0) complain("ping: that number isn't in the rolodex\r\n");
		else if (!ping_start(r.cards[at].address))
			complain("ping: the network is not available\r\n");
	}
}

static void hangup(void)
{
	if (con.phone == PHONE_NONE) complain("hangup: there is no call in this window\r\n");
	else if (con.by_program && !con.by_caller) refuse("hangup");
	else ccs_hangup();
}

static void set_depth(const char* reply);
static void set_resolution(const char* reply);
static void end_trial(void);
static void cancel_question(void);
static int keep_or_go_back(const char* reply);

static void answer(char* reply)
{
	int question = con.asking;
	struct tally t;

	con.asking = ASK_NOTHING;

	while (*reply == ' ') reply++;
	char* end = reply + strlen(reply);
	while (end > reply && end[-1] == ' ') *--end = '\0';

	if (question == ASK_DEPTH)
	{
		set_depth(reply);
		return;
	}
	if (question == ASK_RESOLUTION)
	{
		set_resolution(reply);
		return;
	}
	if (question == ASK_KEEP && keep_or_go_back(reply)) return;
	if (question == ASK_CARD_NUMBER)
	{
		take_card_number(reply);
		return;
	}
	if (question == ASK_CARD_ADDRESS)
	{
		take_card_address(reply);
		return;
	}
	if (question == ASK_MEM)
	{
		take_memory(reply);
		return;
	}

	if (strcasecmp(reply, "yes") != 0 && !(question != ASK_DESTROY && strcasecmp(reply, "y") == 0))
	{
		print("Left alone\r\n");
		return;
	}

	// things may have changed while the question waited
	if (question == ASK_TYPE)
	{
		if (have_selection("type")) set_type("type", &con.selection.item, &con.offered);
	}
	else if (question == ASK_BLESS) bless_selection(1);
	else if (question == ASK_MEM_SURE) set_memory();
	else if (question == ASK_PUSH)
	{
		if (have_selection("push")) push_now(con.pushing);
	}
	else if (question == ASK_EMPTY) empty_trash_now();
	else if (question == ASK_CLEAN) clean_now();
	else if (question == ASK_CARD_DELETE) change_card(NULL);
	else if (question == ASK_REPLACE_MOVE || question == ASK_REPLACE_COPY) replace_now(question);
	else if (question == ASK_XEROX) xerox_now();
	else if (question == ASK_TRASH)
	{
		if (may_remove("trash", &t)) trash_now();
	}
	else if (may_remove("destroy", &t)) destroy_now();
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
		complain("path: too long, or the folder is gone\r\n");
		return;
	}

	print(full);
	print("\r\n");

	if (ZeroScrap() != noErr || PutScrap((long)strlen(full), 'TEXT', full) != noErr)
		complain("path: could not copy to the clipboard\r\n");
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

static void find(char* term)
{
	term = unquoted(term);
	if (*term == '\0')
	{
		complain("find what? Give part of a name.\r\n");
		return;
	}

	find_names(&con.place, term, show_hidden, terminal_write, user_cancelled);
}

static void hide(void)
{
	show_hidden = !show_hidden;
	print(show_hidden ? "Hidden files are now shown\r\n" : "Hidden files are now hidden\r\n");
}

// a new resolution being tried, which goes back unless someone says to keep it
static struct
{
	struct console* asked; // NULL when nothing is being tried
	GDHandle screen;
	struct screen_choice old;
	Point where; // of the asking window
	unsigned long until;
} trial;

#define TRIAL_TICKS (10 * 60)

static Point window_corner(WindowPtr w)
{
	Point corner = { w->portRect.top, w->portRect.left };
	GrafPtr previous;
	GetPort(&previous);
	SetPort(w);
	LocalToGlobal(&corner);
	SetPort(previous);
	return corner;
}

// windows left beyond the edge of a smaller screen are brought back
static void gather_windows(void)
{
	struct console* selected = current_console;

	for (WindowPtr w = FrontWindow(); w != NULL; w = (WindowPtr)((WindowPeek)w)->nextWindow)
	{
		struct console* c = console_for_window(w);
		if (c == NULL) continue;

		// its title bar is meant to be out of reach; it takes the new size
		if (c->filled)
		{
			console_select(c);
			console_fit_screen();
			continue;
		}

		Point corner = window_corner(w);
		Point grab = { corner.v - 8, corner.h + 20 };
		Point far = { corner.v + 40, corner.h + 200 };
		if (!PtInRgn(grab, GetGrayRgn()) || !PtInRgn(far, GetGrayRgn()))
		{
			Rect screen = (**screen_of(w)).gdRect;
			MoveWindow(w, (short)(screen.left + 4), (short)(screen.top + 42), false);
		}
	}
	console_select(selected);
}

static void print_choices(const struct screen_choice* choices, int count, const char* command)
{
	for (int i = 0; i < count; i++)
	{
		char line[48];
		snprintf(line, sizeof(line), "%3d  %s%s\r\n", i + 1, choices[i].name,
				choices[i].current ? "  (now)" : "");
		print(line);
	}
	print(command);
	print(" number, or Return to cancel: ");
}

// the number typed, or -1 for nothing on the list
static long chosen(const char* reply, int count)
{
	char* end;
	long number = strtol(reply, &end, 10);
	return *reply != '\0' && *end == '\0' && number >= 1 && number <= count ? number - 1 : -1;
}

static void depth(void)
{
	struct screen_choice choices[SCREEN_CHOICES];

	if (trial.asked != NULL)
	{
		print("depth: first answer the window that is trying a resolution\r\n");
		return;
	}

	con.asked_screen = screen_of(con.win);
	int count = screen_depths(con.asked_screen, choices);
	if (count < 2)
	{
		print("depth: this screen has only the one\r\n");
		return;
	}
	print_choices(choices, count, "Depth");
	con.asking = ASK_DEPTH;
}

static void resolution(void)
{
	struct screen_choice choices[SCREEN_CHOICES];

	if (!screen_has_display_manager())
	{
		print("resolution needs System 7.5 or Apple's Display Manager\r\n");
		return;
	}
	if (trial.asked != NULL)
	{
		print("resolution: first answer the window that is trying one\r\n");
		return;
	}

	con.asked_screen = screen_of(con.win);
	int count = screen_resolutions(con.asked_screen, choices);
	if (count < 2)
	{
		print("resolution: this screen has only the one\r\n");
		return;
	}
	print_choices(choices, count, "Resolution");
	con.asking = ASK_RESOLUTION;
}

static void set_depth(const char* reply)
{
	struct screen_choice choices[SCREEN_CHOICES];
	int count = screen_depths(con.asked_screen, choices);
	long i = chosen(reply, count);

	if (i < 0) print("Left alone\r\n");
	else
	{
		OSErr err = screen_set_depth(con.asked_screen, &choices[i]);
		if (err != noErr) report("depth", err);
	}
}

static void set_resolution(const char* reply)
{
	struct screen_choice choices[SCREEN_CHOICES];
	int count = screen_resolutions(con.asked_screen, choices);
	long i = chosen(reply, count);

	if (i < 0 || choices[i].current || trial.asked != NULL
			|| !screen_current_resolution(con.asked_screen, &trial.old))
	{
		print("Left alone\r\n");
		return;
	}

	trial.where = window_corner(con.win);
	OSErr err = screen_set_resolution(con.asked_screen, &choices[i]);
	if (err != noErr)
	{
		report("resolution", err);
		return;
	}
	gather_windows();

	trial.asked = current_console;
	trial.screen = con.asked_screen;
	trial.until = TickCount() + TRIAL_TICKS;
	print("Keep this? It goes back in 10 seconds. (y/n) ");
	con.asking = ASK_KEEP;
}

// puts the old resolution back, and the asking window where it was
static void end_trial(void)
{
	struct console* asked = trial.asked;
	if (asked == NULL) return;
	trial.asked = NULL;

	OSErr err = screen_set_resolution(trial.screen, &trial.old);
	// only if it had to move: moving a window to where it already is spoils the
	// colors of its frame
	Point now = window_corner(asked->win);
	if (now.h != trial.where.h || now.v != trial.where.v)
		MoveWindow(asked->win, trial.where.h, trial.where.v, false);
	gather_windows();
	asked->asking = ASK_NOTHING;

	if (err != noErr) SysBeep(30);
}

static int keep_or_go_back(const char* reply)
{
	if (strcasecmp(reply, "y") == 0 || strcasecmp(reply, "yes") == 0)
	{
		trial.asked = NULL;
		print("Kept\r\n");
	}
	else
	{
		end_trial();
		print("Switched back\r\n");
	}
	return 1;
}

// every window showing the list or the clock, not just the front one
static void update_lists(void)
{
	struct console* selected = current_console;

	for (WindowPtr w = FrontWindow(); w != NULL; w = (WindowPtr)((WindowPeek)w)->nextWindow)
	{
		struct console* c = console_for_window(w);
		if (c == NULL || (!c->procs.on && !c->clock.on && !c->ping.on)) continue;
		console_select(c);
		if (c->procs.on) procs_idle();
		else if (c->clock.on) clock_idle();
		else if (!ping_idle() && con.script.top == NULL) shell_prompt();
	}
	console_select(selected);
}

static void run_scripts(void)
{
	struct console* selected = current_console;

	for (WindowPtr w = FrontWindow(); w != NULL; w = (WindowPtr)((WindowPeek)w)->nextWindow)
	{
		struct console* c = console_for_window(w);
		if (c == NULL || c->script.top == NULL) continue;
		console_select(c);
		if (script_is_ready()) script_step();
	}
	console_select(selected);
}

void shell_idle(void)
{
	update_lists();
	run_scripts();
	ccs_idle();

	if (trial.asked == NULL || (long)(TickCount() - trial.until) < 0) return;

	struct console* selected = current_console;
	console_select(trial.asked);
	end_trial();
	con.line.len = 0;
	con.line.escape = 0;
	print("\r\nSwitched back\r\n");
	if (con.script.top == NULL) prompt();
	console_select(selected);
}

void shell_closing(struct console* c)
{
	if (c == NULL || c == trial.asked) end_trial();
	ccs_closing(c);
	if (c == NULL)
	{
		ping_quit();
		return;
	}

	struct console* selected = current_console;
	console_select(c);
	script_stop_all();
	ping_forget();
	console_select(selected);
}

static void calc(const char* sum)
{
	char result[64];
	switch (calc_solve(sum, result, sizeof(result)))
	{
		case CALC_OK:
			print(result);
			print("\r\n");
			break;
		case CALC_BY_ZERO: complain("calc: you can't divide by zero\r\n"); break;
		default: complain("calc: that doesn't add up\r\n");
	}
}

// in the Mac's own wording
static void date(void)
{
	unsigned long now;
	Str255 day, time;

	GetDateTime(&now);
	DateString((long)now, longDate, day, NULL);
	TimeString((long)now, false, time, NULL);

	terminal_write((const char*)&day[1], day[0]);
	print("  ");
	terminal_write((const char*)&time[1], time[0]);
	print("\r\n");
}

// the Finder's Shut Down and Restart, which let programs ask to save first
static void power(const char* command, AEEventID event_id)
{
	ProcessSerialNumber finder;
	AEAddressDesc address;
	AppleEvent event, reply;
	OSErr err;

	if (!find_finder(&finder))
	{
		print(command);
		print(": the Finder is not running\r\n");
		return;
	}

	err = AECreateDesc(typeProcessSerialNumber, &finder, sizeof(finder), &address);
	if (err == noErr)
	{
		err = AECreateAppleEvent('FNDR', event_id, &address, kAutoGenerateReturnID, kAnyTransactionID, &event);
		AEDisposeDesc(&address);
	}
	if (err == noErr)
	{
		err = AESend(&event, &reply, kAENoReply, kAENormalPriority, kAEDefaultTimeout, NULL, NULL);
		AEDisposeDesc(&event);
	}
	if (err != noErr) report(command, err);
}

// splits off the first word; commands ignore capitals
static void run(char* command)
{
	while (*command == ' ' || *command == '\t') command++;

	char* end = command + strlen(command);
	while (end > command && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
	if (*command == '\0') return;

	if (calc_is_sum(command))
	{
		calc(command);
		return;
	}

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
	else if (strcmp(command, "start") == 0 || strcmp(command, "finder") == 0)
	{
		// so a caller can't launch programs or run scripts
		if (con.by_caller) refuse(command);
		else start(argument);
	}
	else if (strcmp(command, "answer") == 0) answer_calls();
	else if (strcmp(command, "dial") == 0) dial(argument);
	else if (strcmp(command, "telex") == 0) telex(argument);
	else if (strcmp(command, "spike") == 0) spike(argument);
	else if (strcmp(command, "ping") == 0) ping(argument);
	else if (strcmp(command, "hangup") == 0) hangup();
	else if (strcmp(command, "control") == 0) control();
	else if (strcmp(command, "lock") == 0) lock(argument);
	else if (strcmp(command, "type") == 0) file_type(argument);
	else if (strcmp(command, "bless") == 0) bless(argument);
	else if (strcmp(command, "file") == 0) file(argument);
	else if (strcmp(command, "folder") == 0) folder(argument);
	else if (strcmp(command, "select") == 0) select_item(argument);
	else if (strcmp(command, "rename") == 0) rename_selection(argument);
	else if (strcmp(command, "move") == 0) move(argument);
	else if (strcmp(command, "copy") == 0) copy(argument);
	else if (strcmp(command, "xerox") == 0) xerox(argument);
	else if (strcmp(command, "alias") == 0) alias(argument);
	else if (strcmp(command, "trash") == 0) trash(argument);
	else if (strcmp(command, "destroy") == 0) destroy(argument);
	else if (strcmp(command, "help") == 0) help_show(argument);
	else if (strcmp(command, "date") == 0) date();
	else if (strcmp(command, "calc") == 0) calc(argument);
	else if (strcmp(command, "shutdown") == 0) power(command, 'shut');
	else if (strcmp(command, "restart") == 0) power(command, 'rest');
	else if (strcmp(command, "clear") == 0) clear();
	else if (strcmp(command, "clock") == 0)
	{
		if (con.by_program) refuse("clock");
		else clock_start();
	}
	else if (strcmp(command, "clean") == 0) clean();
	else if (strcmp(command, "rolodex") == 0) rolodex(argument);
	else if (strcmp(command, "dex") == 0) dex(argument);
	else if (strcmp(command, "find") == 0) find(argument);
	else if (strcmp(command, "depth") == 0) depth();
	else if (strcmp(command, "resolution") == 0) resolution();
	else if (strcmp(command, "hide") == 0) hide();
	else if (strcmp(command, "proc") == 0) procs_start();
	else if (strcmp(command, "info") == 0) info_start();
	else if (strcmp(command, "away") == 0)
	{
		if (con.by_program) refuse("away");
		else away_start();
	}
	else if (strcmp(command, "mem") == 0) mem(argument);
	else if (strcmp(command, "pray") == 0) pray(argument);
	else if (strcmp(command, "saveme") == 0) saveme(argument);
	else if (strcmp(command, "ask") == 0) ask(argument);
	else if (strcmp(command, "tell") == 0) tell(argument);
	else if (strcmp(command, "push") == 0) push(argument);
	else
	{
		complain(command);
		print(": no such command\r\n");
	}
}

void shell_run(char* command)
{
	run(command);
}

void shell_answer(char* reply)
{
	answer(reply);
}

void shell_prompt(void)
{
	prompt();
	// with whatever was half typed
	terminal_write(con.line.text, con.line.len);
}

int shell_at_prompt(void)
{
	return con.asking == ASK_NOTHING && !con.procs.on && !con.info && !con.clock.on && !con.ping.on
			&& con.script.top == NULL;
}

void shell_caller(char* text)
{
	con.tab.active = 0;

	// whatever is going on here, even a question or a script
	if (is_spike(text))
	{
		ccs_spike();
		return;
	}

	if (con.script.top != NULL)
	{
		ccs_tell_caller("A script is running there\r\n");
		return;
	}
	if (con.info)
	{
		int key = text[0] != '\0' && strchr("eqEQ\003", text[0]) != NULL && text[1] == '\0';
		if (!info_key(key ? (unsigned char)text[0] : 'q')) prompt();
		if (key) return;
	}
	if (con.clock.on && !clock_key('q')) prompt();
	if (con.ping.on)
	{
		ping_key('q');
		prompt();
		// "q" only stops it
		if (strcasecmp(text, "q") == 0 || strcmp(text, "\003") == 0) return;
	}
	if (con.procs.on)
	{
		if (is_proc_keys(text))
		{
			if (send_proc_keys(text)) procs_redraw();
			else prompt();
			return;
		}
		procs_key('q');
		prompt();
	}
	// only the person here answers these, so a caller can't cancel them either
	if (con.asking == ASK_EMPTY || con.asking == ASK_DESTROY || con.asking == ASK_CLEAN)
	{
		ccs_tell_caller("Waiting for them to answer\r\n");
		return;
	}

	// the caller has seen their own line; here it is shown all at once
	ccs_mute(1);
	if (con.line.len > 0)
	{
		print("\r\n");
		if (con.asking == ASK_NOTHING) prompt();
	}
	for (const char* s = text; *s != '\0'; s++)
		terminal_write((unsigned char)*s < ' ' ? " " : s, 1);
	print("\r\n");
	ccs_mute(0);

	con.by_program = 1;
	con.by_caller = 1;
	con.failed = 0;
	if (strcmp(text, "\003") == 0) cancel_question();
	else if (con.asking != ASK_NOTHING) answer(text);
	else run(text);
	con.by_program = 0;
	con.by_caller = 0;

	if (con.asking == ASK_NOTHING && !con.procs.on && !con.info && !con.ping.on && con.script.top == NULL)
		shell_prompt();
}

int shell_is_idle(void)
{
	return con.owner == OWNER_SHELL && con.asking == ASK_NOTHING && !con.procs.on && !con.info
			&& !con.clock.on && !con.ping.on && con.script.top == NULL && con.line.len == 0 && con.phone == PHONE_NONE;
}

int shell_busy(void)
{
	struct console* selected = current_console;
	int busy = 0;

	for (WindowPtr w = FrontWindow(); w != NULL; w = (WindowPtr)((WindowPeek)w)->nextWindow)
	{
		struct console* c = console_for_window(w);
		if (c == NULL || c->script.top == NULL) continue;
		console_select(c);
		if (script_is_ready() && !c->script.waiting) busy = 1;
	}
	console_select(selected);
	return busy || ccs_busy();
}

void shell_start(void)
{
	// a new window's place is all zeroes: the Desktop
	prompt();
}

void shell_input(const char* s, size_t len)
{
	// a window that is calling types to the other Mac
	if (con.phone == PHONE_CALLING)
	{
		ccs_input(s, len);
		return;
	}

	for (size_t i = 0; i < len; i++)
	{
		int result;

		con.tab.active = 0;

		if (con.procs.on)
		{
			if (!procs_key((unsigned char)s[i]) && con.script.top == NULL) prompt();
			continue;
		}

		if (con.clock.on)
		{
			if (!clock_key((unsigned char)s[i]) && con.script.top == NULL) prompt();
			continue;
		}

		if (con.ping.on)
		{
			if (!ping_key((unsigned char)s[i]) && con.script.top == NULL) prompt();
			continue;
		}

		if (con.info)
		{
			if (!info_key((unsigned char)s[i]) && con.script.top == NULL) prompt();
			continue;
		}

		if (s[i] == 0x03)
		{
			con.line.len = 0;
			con.line.escape = 0;
			print("^C\r\n");
			cancel_question();
			script_stop_all();
			prompt();
			continue;
		}

		// while a script runs, typing is only for its questions and pauses
		if (con.script.top != NULL && con.asking == ASK_NOTHING)
		{
			if (s[i] == '\r' || s[i] == '\n') con.script.paused = 0;
			continue;
		}

		result = termy_line_key(&con.line, (unsigned char)s[i], echo);
		if (result == TERMY_LINE_DONE)
		{
			con.line.text[con.line.len - 1] = '\0';
			con.failed = 0;
			if (con.asking != ASK_NOTHING)
			{
				answer(con.line.text);
				if (con.failed) script_failed();
			}
			else run(con.line.text);
			con.line.len = 0;
			// "dial" hands the rest of the typing to the call
			if (con.phone == PHONE_CALLING)
			{
				ccs_input(s + i + 1, len - i - 1);
				return;
			}
			// the list comes first; the prompt follows when it is left
			if (con.asking == ASK_NOTHING && !con.procs.on && !con.info && !con.clock.on && !con.ping.on
					&& con.script.top == NULL) prompt();
		}
	}
}

static void cancel_question(void)
{
	if (con.asking == ASK_KEEP)
	{
		end_trial();
		print("Switched back\r\n");
	}
	else if (con.asking != ASK_NOTHING) print("Left alone\r\n");
	con.asking = ASK_NOTHING;
}

// one of the letters "proc" takes, or arrow keys, and not a word
static int is_proc_keys(const char* s)
{
	if (strlen(s) == 1 && strchr("eqynEQYN\003", *s) != NULL) return 1;

	while (*s != '\0')
	{
		if (*s == kUpArrowCharCode || *s == kDownArrowCharCode) s++;
		else if (strncmp(s, "\033[A", 3) == 0 || strncmp(s, "\033[B", 3) == 0) s += 3;
		else return 0;
	}
	return 1;
}

// returns 0 once the keys have left the list
static int send_proc_keys(const char* s)
{
	for (; *s != '\0'; s++)
	{
		if (*s == kUpArrowCharCode || *s == kDownArrowCharCode)
		{
			procs_key('\033');
			procs_key('[');
			procs_key(*s == kUpArrowCharCode ? 'A' : 'B');
		}
		else if (!procs_key((unsigned char)*s)) return 0;
	}
	return 1;
}

void shell_remote(char* text, void (*tap)(const char* s, size_t len))
{
	con.tab.active = 0;

	// a script a person is running here is left to them
	if (con.script.top != NULL && !con.script.by_program)
	{
		static const char busy[] = "A script is running in that window\r\n";
		tap(busy, sizeof(busy) - 1);
		return;
	}

	// a person may have left "info", "clock" or "ping" open in the window
	if (con.ping.on)
	{
		ping_key('q');
		if (con.script.top == NULL) prompt();
	}
	if (con.info)
	{
		info_key('q');
		if (con.script.top == NULL) prompt();
	}
	if (con.clock.on)
	{
		clock_key('q');
		if (con.script.top == NULL) prompt();
	}

	if (con.procs.on)
	{
		if (is_proc_keys(text))
		{
			// only the list as it ends up is wanted
			int stayed = send_proc_keys(text);
			console_tap = tap;
			if (stayed) procs_redraw();
			else print("Left the list\r\n");
			if (!stayed && con.script.top != NULL) script_step();
			console_tap = NULL;
			if (!stayed && con.script.top == NULL) prompt();
			return;
		}
		procs_key('q');
		if (con.script.top == NULL) prompt();
	}

	// show what was sent, clear of anything a person is half way through typing
	if (con.line.len > 0)
	{
		print("\r\n");
		if (con.asking == ASK_NOTHING && con.script.top == NULL) prompt();
	}
	for (const char* s = text; *s != '\0'; s++)
		terminal_write((unsigned char)*s < ' ' ? " " : s, 1);
	print("\r\n");

	con.by_program = 1;
	con.failed = 0;
	console_tap = tap;
	if (strcmp(text, "\003") == 0)
	{
		cancel_question();
		script_stop_all();
	}
	else if (con.asking == ASK_EMPTY || con.asking == ASK_DESTROY || con.asking == ASK_CLEAN)
	{
		// a program may turn these down, but never agree to them
		con.asking = ASK_NOTHING;
		print("Left alone: only a person can say yes to that\r\n");
	}
	else if (con.asking != ASK_NOTHING)
	{
		answer(text);
		if (con.failed) script_failed();
	}
	else
	{
		// a script that was waiting on a list finishes before anything else
		if (con.script.top != NULL) script_step();
		if (con.script.top == NULL && con.asking == ASK_NOTHING && !con.procs.on && !con.info) run(text);
		else print("The script is still waiting, so that was not run\r\n");
	}
	if (con.script.top != NULL) script_step();
	console_tap = NULL;
	con.by_program = 0;

	if (con.asking == ASK_NOTHING && !con.procs.on && con.script.top == NULL)
	{
		prompt();
		terminal_write(con.line.text, con.line.len);
	}
}

#define COMPLETE_COMMAND (-1)

// the commands Tab offers, and the names each can take; -1 for none
static const struct
{
	const char* name;
	int want;
} commands[] = {
	{ "alias", DEX_FOLDERS }, { "answer", -1 }, { "ask", -1 }, { "away", -1 }, { "bless", -1 }, { "calc", -1 }, { "clean", -1 }, { "clear", -1 }, { "clock", -1 }, { "control", -1 },
	{ "copy", DEX_FOLDERS }, { "date", -1 }, { "depth", -1 }, { "destroy", -1 }, { "dex", DEX_FOLDERS }, { "dial", -1 },
	{ "file", -1 }, { "find", -1 }, { "folder", -1 }, { "go", DEX_FOLDERS }, { "hangup", -1 }, { "help", -1 },
	{ "hide", -1 }, { "info", -1 }, { "lock", DEX_FILES }, { "mem", DEX_FILES },
	{ "move", DEX_FOLDERS }, { "path", -1 }, { "ping", -1 }, { "pray", DEX_FILES },
	{ "proc", -1 }, { "push", -1 }, { "rename", -1 }, { "resolution", -1 }, { "restart", -1 }, { "rolodex", -1 }, { "saveme", -1 }, { "select", DEX_NO_DISKS }, { "shutdown", -1 }, { "spike", -1 },
	{ "start", DEX_ALL }, { "telex", -1 }, { "tell", -1 }, { "trash", -1 }, { "type", DEX_FILES }, { "xerox", DEX_FOLDERS },
};

#define COMMANDS (sizeof(commands) / sizeof(commands[0]))

// how many names fit, copying number "pick" of them to found
static long fitting(const struct completion* tab, long pick, Str31 found)
{
	if (tab->want != COMPLETE_COMMAND)
		return dex_match(&tab->folder, show_hidden, (enum dex_want)tab->want, tab->typed, pick, found);

	const char* fits[COMMANDS];
	long count = 0;
	for (size_t i = 0; i < COMMANDS; i++)
	{
		if (strncasecmp(commands[i].name, (const char*)&tab->typed[1], tab->typed[0]) == 0)
			fits[count++] = commands[i].name;
	}

	if (count > 0)
	{
		const char* name = fits[(pick % count + count) % count];
		found[0] = (unsigned char)strlen(name);
		memcpy(&found[1], name, found[0]);
	}
	return count;
}

// what was typed from "start" to the end of the line is what Tab is to finish
static int take_typed(struct completion* tab, size_t start)
{
	size_t len = con.line.len - start;
	if (len >= sizeof(tab->typed)) return 0;

	tab->start = start;
	tab->typed[0] = (unsigned char)len;
	memcpy(&tab->typed[1], &con.line.text[start], len);
	return 1;
}

// works out from the line what kind of name is wanted, and from which folder
static int first_tab(struct completion* tab)
{
	char* text = con.line.text;
	size_t len = con.line.len;
	size_t word = 0;

	while (word < len && text[word] == ' ') word++;
	size_t end = word;
	while (end < len && text[end] != ' ' && text[end] != '\t') end++;

	tab->want = COMPLETE_COMMAND;
	if (end == len) return take_typed(tab, word);

	size_t i;
	for (i = 0; i < COMMANDS; i++)
	{
		if (strlen(commands[i].name) == end - word
				&& strncasecmp(commands[i].name, &text[word], end - word) == 0) break;
	}
	if (i == COMMANDS || commands[i].want < 0) return 0;
	tab->want = commands[i].want;

	size_t argument = end;
	while (argument < len && (text[argument] == ' ' || text[argument] == '\t')) argument++;

	// only the part after the last colon is finished; the rest says where to look
	size_t start = len;
	while (start > argument && text[start - 1] != ':') start--;

	tab->folder = con.place;
	if (start > argument)
	{
		text[start - 1] = '\0';
		int found = place_go(&tab->folder, &text[argument]);
		text[start - 1] = ':';
		if (found != PLACE_OK) return 0;
	}

	Str31 found;
	if (take_typed(tab, start) && fitting(tab, 0, found) > 0) return 1;

	// "type" with nothing selected has the codes first, then the name
	if (strncasecmp(&text[word], "type", end - word) != 0 || con.selection.held || start != argument) return 0;

	struct codes codes;
	text[len] = '\0';
	char* rest = &text[argument];
	return take_codes(&rest, &codes) && rest[-1] == ' ' && take_typed(tab, (size_t)(rest - text));
}

// swaps the end of the line, from "from", for a name
static void retype(size_t from, const unsigned char* name)
{
	while (con.line.len > from)
	{
		int width = con.line.text[--con.line.len] == '\t' ? 4 : 1;
		while (width--) terminal_write(TERMY_RUBOUT, sizeof(TERMY_RUBOUT) - 1);
	}

	size_t len = name[0];
	if (len > TERMY_LINE_MAX - 1 - con.line.len) len = TERMY_LINE_MAX - 1 - con.line.len;
	memcpy(&con.line.text[con.line.len], &name[1], len);
	terminal_write(&con.line.text[con.line.len], len);
	con.line.len += len;
}

void shell_wipe_line(void)
{
	con.tab.active = 0;
	while (con.line.len > 0)
	{
		int width = con.line.text[--con.line.len] == '\t' ? 4 : 1;
		while (width--) terminal_write(TERMY_RUBOUT, sizeof(TERMY_RUBOUT) - 1);
	}
}

void shell_tab(int backwards)
{
	struct completion* tab = &con.tab;
	Str31 found;

	// there is nothing to finish in the answer to a question, or in "proc" or "info"
	if (con.asking != ASK_NOTHING || con.procs.on || con.info || con.clock.on || con.ping.on || con.script.top != NULL || con.phone == PHONE_CALLING || (!tab->active && !first_tab(tab)))
	{
		SysBeep(30);
		return;
	}

	if (!tab->active) tab->pick = backwards ? -1 : 0;
	else tab->pick += backwards ? -1 : 1;

	if (fitting(tab, tab->pick, found) == 0)
	{
		tab->active = 0;
		SysBeep(30);
		return;
	}

	retype(tab->start, found);
	tab->active = 1;
	con.line.escape = 0;
}
