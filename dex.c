#include "dex.h"
#include "console.h"

#include <Files.h>
#include <Finder.h>
#include <Folders.h>
#include <TextUtils.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KIND_WIDTH 19
#define MAC_ROMAN_ELLIPSIS '\xC9'

enum { IS_FOLDER, IS_DISK, IS_FILE };

struct entry
{
	Str31 name;
	char what; // IS_FOLDER, IS_DISK or IS_FILE
	char alias;
	char locked;
	char hidden;
	OSType type;
	OSType creator;
	long bytes;
	unsigned long modified;
};

struct listing
{
	struct entry* items;
	size_t count;
	size_t room;
	int show_hidden;
	int full; // ran out of memory
};

static void add(struct listing* list, const struct entry* e)
{
	if (e->hidden && !list->show_hidden) return;

	if (list->count == list->room)
	{
		size_t room = list->room ? list->room * 2 : 64;
		struct entry* items = realloc(list->items, room * sizeof(*items));
		if (items == NULL)
		{
			list->full = 1;
			return;
		}
		list->items = items;
		list->room = room;
	}

	list->items[list->count++] = *e;
}

static void copy_name(Str31 to, ConstStr255Param from)
{
	size_t len = from[0] < sizeof(Str31) - 1 ? from[0] : sizeof(Str31) - 1;
	to[0] = (unsigned char)len;
	memcpy(&to[1], &from[1], len);
}

// an entry from what PBGetCatInfo says about a file or folder
static struct entry describe(const CInfoPBRec* info, ConstStr255Param name)
{
	struct entry e = { 0 };
	copy_name(e.name, name);
	e.locked = (info->hFileInfo.ioFlAttrib & 0x01) != 0;

	if (info->hFileInfo.ioFlAttrib & ioDirMask)
	{
		e.what = IS_FOLDER;
		e.hidden = (info->dirInfo.ioDrUsrWds.frFlags & kIsInvisible) != 0;
		e.modified = info->dirInfo.ioDrMdDat;
	}
	else
	{
		e.what = IS_FILE;
		e.hidden = (info->hFileInfo.ioFlFndrInfo.fdFlags & kIsInvisible) != 0;
		e.alias = (info->hFileInfo.ioFlFndrInfo.fdFlags & kIsAlias) != 0;
		e.type = info->hFileInfo.ioFlFndrInfo.fdType;
		e.creator = info->hFileInfo.ioFlFndrInfo.fdCreator;
		e.bytes = info->hFileInfo.ioFlPyLen + info->hFileInfo.ioFlRPyLen;
		e.modified = info->hFileInfo.ioFlMdDat;
	}
	return e;
}

static void add_folder_contents(struct listing* list, short vref, long dir)
{
	for (short i = 1; !list->full; i++)
	{
		Str255 name;
		CInfoPBRec info;
		memset(&info, 0, sizeof(info));
		info.hFileInfo.ioNamePtr = name;
		info.hFileInfo.ioVRefNum = vref;
		info.hFileInfo.ioDirID = dir;
		info.hFileInfo.ioFDirIndex = i;
		if (PBGetCatInfoSync(&info) != noErr) break;

		struct entry e = describe(&info, name);
		add(list, &e);
	}
}

// the Desktop holds the disks, the Trash and what is on every disk's desktop
static void add_desktop(struct listing* list)
{
	for (short i = 1; ; i++)
	{
		Str255 name;
		HParamBlockRec block;
		memset(&block, 0, sizeof(block));
		block.volumeParam.ioNamePtr = name;
		block.volumeParam.ioVolIndex = i;
		if (PBHGetVInfoSync(&block) != noErr) break;

		struct entry disk = { 0 };
		copy_name(disk.name, name);
		disk.what = IS_DISK;
		disk.modified = block.volumeParam.ioVLsMod;
		add(list, &disk);

		short vref;
		long dir;
		if (FindFolder(block.volumeParam.ioVRefNum, kDesktopFolderType, kDontCreateFolder, &vref, &dir) == noErr)
			add_folder_contents(list, vref, dir);
	}

	short vref;
	long dir;
	if (FindFolder(kOnSystemDisk, kTrashFolderType, kDontCreateFolder, &vref, &dir) == noErr)
	{
		Str255 name = "\p";
		CInfoPBRec info;
		memset(&info, 0, sizeof(info));
		info.dirInfo.ioNamePtr = name;
		info.dirInfo.ioVRefNum = vref;
		info.dirInfo.ioDrDirID = dir;
		info.dirInfo.ioFDirIndex = -1;

		if (PBGetCatInfoSync(&info) == noErr)
		{
			struct entry trash = describe(&info, (ConstStr255Param)"\pTrash");
			trash.hidden = 0;
			add(list, &trash);
		}
	}
}

// an alias of a folder or disk says so in its type, so it needn't be followed
static int lists_as_folder(const struct entry* e)
{
	if (e->what != IS_FILE) return 1;
	if (!e->alias) return 0;

	return e->type == kContainerFolderAliasType || e->type == kContainerHardDiskAliasType
			|| e->type == kContainerFloppyAliasType || e->type == kContainerCDROMAliasType
			|| e->type == kContainerServerAliasType || e->type == kContainerTrashAliasType
			|| e->type >> 16 == 0x6661; // 'fa..': the System Folder's folders
}

static int compare(const void* a, const void* b)
{
	const struct entry* x = a;
	const struct entry* y = b;

	int folders = lists_as_folder(y) - lists_as_folder(x);
	if (folders != 0) return folders;

	return RelString(x->name, y->name, false, true);
}

// the Desktop database knows which program made a document
static int program_name(short vref, OSType creator, Str255 name)
{
	// a folder's documents tend to share a few programs
	static struct { OSType creator; Str31 name; } known[8];
	static int next;

	for (size_t i = 0; i < sizeof(known) / sizeof(*known); i++)
	{
		if (known[i].creator == creator && known[i].name[0] != 0)
		{
			copy_name(name, known[i].name);
			return 1;
		}
	}

	// this disk first, then the others
	for (short i = 0; ; i++)
	{
		short disk = vref;
		if (i > 0)
		{
			HParamBlockRec block;
			memset(&block, 0, sizeof(block));
			block.volumeParam.ioVolIndex = i;
			if (PBHGetVInfoSync(&block) != noErr) return 0;
			disk = block.volumeParam.ioVRefNum;
		}
		else if (disk == 0) continue;

		DTPBRec db;
		memset(&db, 0, sizeof(db));
		db.ioVRefNum = disk;
		if (PBDTGetPath(&db) != noErr) continue;

		db.ioNamePtr = name;
		db.ioIndex = 0;
		db.ioFileCreator = creator;
		if (PBDTGetAPPLSync(&db) != noErr) continue;

		known[next].creator = creator;
		copy_name(known[next].name, name);
		next = (next + 1) % (int)(sizeof(known) / sizeof(*known));
		return 1;
	}
}

static int is_program(const struct entry* e)
{
	return e->what == IS_FILE && !e->alias && (e->type == 'APPL' || e->type == 'FNDR');
}

static void kind_of(const struct entry* e, short vref, char* kind, size_t size)
{
	Str255 program;

	if (e->what == IS_DISK) snprintf(kind, size, "disk");
	else if (e->what == IS_FOLDER) snprintf(kind, size, "folder");
	else if (e->alias) snprintf(kind, size, "alias");
	else if (is_program(e)) snprintf(kind, size, "program");
	else if (program_name(vref, e->creator, program))
		snprintf(kind, size, "%.*s document", (int)program[0], (char*)&program[1]);
	else snprintf(kind, size, "document");

	if (strlen(kind) > KIND_WIDTH)
	{
		kind[KIND_WIDTH - 1] = MAC_ROMAN_ELLIPSIS;
		kind[KIND_WIDTH] = '\0';
	}
}

// as the Finder writes sizes; folders have none, adding them up is too slow
static void size_of(const struct entry* e, char* text, size_t size)
{
	if (e->what != IS_FILE)
	{
		text[0] = '\0';
		return;
	}

	long k = (e->bytes + 1023) / 1024;
	if (k < 1024) snprintf(text, size, "%ldK", k);
	else if (k < 100 * 1024) snprintf(text, size, "%ld.%ld MB", k / 1024, k % 1024 * 10 / 1024);
	else snprintf(text, size, "%ld MB", k / 1024);
}

// one line: name, kind, size, date and time
static size_t format(const struct entry* e, short vref, char* line, size_t size)
{
	// folders are bold, aliases italic, and each has its color, as programs do
	const char* style = "";
	if (e->alias) style = name_style(NAME_ALIAS);
	else if (e->what != IS_FILE) style = name_style(NAME_FOLDER);
	else if (is_program(e)) style = name_style(NAME_PROGRAM);

	// a few names hold control characters, the Finder's "Icon\r" for one
	char name[sizeof(Str31) + 2];
	size_t len = e->name[0];
	for (size_t i = 0; i < len; i++)
		name[i] = e->name[i + 1] < ' ' ? '?' : (char)e->name[i + 1];
	if (e->hidden) name[len++] = '*';
	if (e->locked) name[len++] = '#';
	name[len] = '\0';

	char kind[sizeof(Str255) + 16];
	char bytes[24];
	kind_of(e, vref, kind, sizeof(kind));
	size_of(e, bytes, sizeof(bytes));

	Str255 date, time;
	DateString((long)e->modified, shortDate, date, NULL);
	TimeString((long)e->modified, false, time, NULL);

	int used = snprintf(line, size, "%s%s\033[0m%*s %-*s %7s %8.*s %8.*s\r\n",
			style, name, (int)(33 - len), "", KIND_WIDTH, kind, bytes,
			(int)date[0], (char*)&date[1], (int)time[0], (char*)&time[1]);

	return used < 0 ? 0 : (size_t)used < size ? (size_t)used : size - 1;
}

// everything in a place, in the order it is shown; free list->items afterwards
static void gather(struct listing* list, const struct place* here)
{
	if (here->vref == 0) add_desktop(list);
	else add_folder_contents(list, here->vref, here->dir);

	if (list->count > 1) qsort(list->items, list->count, sizeof(*list->items), compare);
}

static int wanted(const struct entry* e, enum dex_want want, ConstStr255Param start)
{
	if (want == DEX_NO_DISKS && e->what == IS_DISK) return 0;
	if (want == DEX_FOLDERS && !lists_as_folder(e)) return 0;
	if (want == DEX_FILES && (e->what != IS_FILE || lists_as_folder(e))) return 0;
	if (e->name[0] < start[0]) return 0;

	// a name holding control characters can't be typed
	for (int i = 1; i <= e->name[0]; i++)
		if (e->name[i] < ' ') return 0;

	Str31 head;
	head[0] = start[0];
	memcpy(&head[1], &e->name[1], start[0]);
	return EqualString(head, start, false, true);
}

long dex_match(const struct place* here, int show_hidden, enum dex_want want,
		ConstStr255Param start, long pick, Str31 found)
{
	struct listing list = { .show_hidden = show_hidden };
	gather(&list, here);

	long count = 0;
	for (size_t i = 0; i < list.count; i++)
		count += wanted(&list.items[i], want, start);

	if (count > 0)
	{
		long left = (pick % count + count) % count;
		for (size_t i = 0; i < list.count; i++)
		{
			if (wanted(&list.items[i], want, start) && left-- == 0)
			{
				copy_name(found, list.items[i].name);
				break;
			}
		}
	}

	free(list.items);
	return count;
}

void dex_list(const struct place* here, int show_hidden, void (*write)(const char* s, size_t len))
{
	struct listing list = { .show_hidden = show_hidden };

	gather(&list, here);

	// written a screenful or so at a time: the window scrolls once per write
	char out[2048];
	size_t used = 0;

	for (size_t i = 0; i < list.count; i++)
	{
		if (sizeof(out) - used < 256)
		{
			write(out, used);
			used = 0;
		}
		used += format(&list.items[i], here->vref, out + used, sizeof(out) - used);
	}
	if (used > 0) write(out, used);

	if (list.full)
	{
		static const char message[] = "dex: not enough memory to list everything\r\n";
		write(message, sizeof(message) - 1);
	}

	free(list.items);
}
