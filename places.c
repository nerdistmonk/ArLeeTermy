#include "places.h"

#include <Aliases.h>
#include <Files.h>
#include <Folders.h>
#include <TextUtils.h>

#include <stdio.h>
#include <string.h>

#define NAME_MAX_LENGTH 31

static const struct place desktop = { 0, 0 };

static void to_pascal(const char* s, size_t len, Str255 p)
{
	p[0] = (unsigned char)len;
	memcpy(&p[1], s, len);
}

// Mac names ignore capitals
static int same_name(const char* s, size_t len, const char* name)
{
	Str255 a, b;
	if (len > NAME_MAX_LENGTH) return 0;
	to_pascal(s, len, a);
	to_pascal(name, strlen(name), b);
	return EqualString(a, b, false, true);
}

// info about an item in a folder, or with an empty name about the folder itself
static OSErr catalog(short vref, long dir, Str255 name, CInfoPBRec* info)
{
	memset(info, 0, sizeof(*info));
	info->dirInfo.ioNamePtr = name;
	info->dirInfo.ioVRefNum = vref;
	info->dirInfo.ioDrDirID = dir;
	info->dirInfo.ioFDirIndex = name[0] == 0 ? -1 : 0;
	return PBGetCatInfoSync(info);
}

// the disk at this position, counting from 1
static int volume(short index, Str255 name, short* vref)
{
	HParamBlockRec block;
	memset(&block, 0, sizeof(block));
	block.volumeParam.ioNamePtr = name;
	block.volumeParam.ioVolIndex = index;
	if (PBHGetVInfoSync(&block) != noErr) return 0;
	*vref = block.volumeParam.ioVRefNum;
	return 1;
}

static int find_disk(const char* s, size_t len, struct place* found)
{
	Str255 name;
	short vref;

	for (short i = 1; volume(i, name, &vref); i++)
	{
		char text[256];
		memcpy(text, &name[1], name[0]);
		text[name[0]] = '\0';

		if (same_name(s, len, text))
		{
			found->vref = vref;
			found->dir = fsRtDirID;
			return 1;
		}
	}
	return 0;
}

static int is_special(short vref, long dir, OSType type)
{
	short found_vref;
	long found_dir;
	return FindFolder(vref, type, kDontCreateFolder, &found_vref, &found_dir) == noErr
			&& found_vref == vref && found_dir == dir;
}

// a disk's own "Desktop Folder" is shown as the Desktop
static struct place shown(short vref, long dir)
{
	struct place p = { vref, dir };
	return is_special(vref, dir, kDesktopFolderType) ? desktop : p;
}

// a folder, or an alias of one, inside a real folder
static int find_in(short vref, long dir, const char* s, size_t len, struct place* found)
{
	Str255 name;
	CInfoPBRec info;

	if (len > NAME_MAX_LENGTH) return PLACE_NOT_FOUND;
	to_pascal(s, len, name);
	if (catalog(vref, dir, name, &info) != noErr) return PLACE_NOT_FOUND;

	if (!(info.dirInfo.ioFlAttrib & ioDirMask))
	{
		FSSpec spec;
		Boolean is_folder = false, was_alias = false;

		to_pascal(s, len, name);
		if (FSMakeFSSpec(vref, dir, name, &spec) != noErr
				|| ResolveAliasFile(&spec, true, &is_folder, &was_alias) != noErr)
			return PLACE_NOT_FOUND;
		if (!was_alias || !is_folder) return PLACE_NOT_FOLDER;

		to_pascal((char*)&spec.name[1], spec.name[0], name);
		if (catalog(spec.vRefNum, spec.parID, name, &info) != noErr) return PLACE_NOT_FOUND;
		vref = spec.vRefNum;
	}

	*found = shown(vref, info.dirInfo.ioDrDirID);
	return PLACE_OK;
}

static struct place parent(struct place here)
{
	Str255 name = "\p";
	CInfoPBRec info;

	// disks and the Trash sit on the Desktop
	if (here.vref == 0 || here.dir == fsRtDirID || is_special(here.vref, here.dir, kTrashFolderType)
			|| catalog(here.vref, here.dir, name, &info) != noErr)
		return desktop;

	return shown(here.vref, info.dirInfo.ioDrParID);
}

// one step of a route
static int step(struct place* here, const char* s, size_t len)
{
	if (len == 2 && memcmp(s, "..", 2) == 0)
	{
		*here = parent(*here);
		return PLACE_OK;
	}

	if (here->vref != 0) return find_in(here->vref, here->dir, s, len, here);

	// the Desktop holds what is on every disk's desktop, the Trash and the disks
	Str255 name;
	short vref;
	int result = PLACE_NOT_FOUND;

	for (short i = 1; volume(i, name, &vref); i++)
	{
		short found_vref;
		long found_dir;
		if (FindFolder(vref, kDesktopFolderType, kDontCreateFolder, &found_vref, &found_dir) != noErr) continue;

		int one = find_in(found_vref, found_dir, s, len, here);
		if (one == PLACE_OK) return PLACE_OK;
		if (one == PLACE_NOT_FOLDER) result = one;
	}

	if (same_name(s, len, "Trash"))
	{
		short found_vref;
		long found_dir;
		if (FindFolder(kOnSystemDisk, kTrashFolderType, kDontCreateFolder, &found_vref, &found_dir) == noErr)
		{
			here->vref = found_vref;
			here->dir = found_dir;
			return PLACE_OK;
		}
	}

	return find_disk(s, len, here) ? PLACE_OK : result;
}

// steps through "a:b:c"; empty names are skipped
static int walk(struct place* here, const char* route)
{
	while (*route)
	{
		size_t len = strcspn(route, ":");
		if (len > 0)
		{
			int result = step(here, route, len);
			if (result != PLACE_OK) return result;
		}
		route += len;
		if (*route == ':') route++;
	}
	return PLACE_OK;
}

int place_go(struct place* here, const char* where)
{
	if (*where == '\0')
	{
		*here = desktop;
		return PLACE_OK;
	}

	size_t first = strcspn(where, ":");
	int disk_only = where[first] == ':' && where[first + 1] == '\0' && first > 0;
	struct place there = *here;
	int result = PLACE_NOT_FOUND;

	// from here
	if (!disk_only) result = walk(&there, where);

	// otherwise the first name is a disk, or the Desktop
	if (result != PLACE_OK && first > 0)
	{
		const char* rest = where + first;
		if (find_disk(where, first, &there)) result = walk(&there, rest);
		else if (!disk_only && same_name(where, first, "Desktop"))
		{
			there = desktop;
			result = walk(&there, rest);
		}
	}

	if (result == PLACE_OK) *here = there;
	return result;
}

// a file (an alias included) in a folder, or on any disk's desktop
static int file_in(const struct place* folder, const char* s, FSSpec* item)
{
	size_t len = strlen(s);
	if (len == 0 || len > NAME_MAX_LENGTH) return 0;

	Str255 disk;
	short vref = folder->vref;
	long dir = folder->dir;

	for (short i = 1; ; i++)
	{
		if (folder->vref == 0)
		{
			if (!volume(i, disk, &vref)) return 0;
			if (FindFolder(vref, kDesktopFolderType, kDontCreateFolder, &vref, &dir) != noErr) continue;
		}

		Str255 name;
		CInfoPBRec info;
		to_pascal(s, len, name);
		if (catalog(vref, dir, name, &info) == noErr && !(info.dirInfo.ioFlAttrib & ioDirMask))
		{
			to_pascal(s, len, name);
			return FSMakeFSSpec(vref, dir, name, item) == noErr;
		}

		if (folder->vref != 0) return 0;
	}
}

int place_item(const struct place* here, const char* where, FSSpec* item)
{
	// split into the route and the last name
	const char* colon = strrchr(where, ':');
	const char* last = colon != NULL ? colon + 1 : where;
	char route[1024];
	size_t route_len = (size_t)(last - where);

	if (route_len < sizeof(route))
	{
		struct place folder = *here;
		memcpy(route, where, route_len);
		route[route_len] = '\0';

		// "Name:" alone would mean the disk
		if (route_len > 0) route[route_len - 1] = '\0';

		if ((route_len == 0 || place_go(&folder, route) == PLACE_OK) && file_in(&folder, last, item))
			return PLACE_OK;
	}

	struct place folder = *here;
	if (place_go(&folder, where) != PLACE_OK) return PLACE_NOT_FOUND;

	memset(item, 0, sizeof(*item));
	if (folder.vref == 0) return PLACE_OK;

	Str255 name = "\p";
	CInfoPBRec info;
	if (catalog(folder.vref, folder.dir, name, &info) != noErr || name[0] >= sizeof(item->name))
		return PLACE_NOT_FOUND;

	item->vRefNum = folder.vref;
	item->parID = info.dirInfo.ioDrParID;
	memcpy(item->name, name, name[0] + 1u);
	return PLACE_OK;
}

void place_name(struct place* here, char* name, size_t size)
{
	Str255 found = "\p";
	CInfoPBRec info;

	if (here->vref != 0 && catalog(here->vref, here->dir, found, &info) != noErr) *here = desktop;

	if (here->vref == 0) snprintf(name, size, "Desktop");
	else snprintf(name, size, "%.*s", (int)found[0], (char*)&found[1]);
}

int place_path(const struct place* here, char* path, size_t size)
{
	if (here->vref == 0) return (size_t)snprintf(path, size, "Desktop") < size;

	// built from the end backwards
	size_t start = size - 1;
	path[start] = '\0';

	long dir = here->dir;
	while (dir != fsRtParID)
	{
		Str255 name = "\p";
		CInfoPBRec info;
		if (catalog(here->vref, dir, name, &info) != noErr) return 0;

		// a colon follows each name but the last; a disk on its own keeps one
		int colon = dir != here->dir || dir == fsRtDirID;
		if (start < (size_t)name[0] + (size_t)colon) return 0;

		if (colon) path[--start] = ':';
		start -= name[0];
		memcpy(path + start, &name[1], name[0]);

		dir = info.dirInfo.ioDrParID;
	}

	memmove(path, path + start, size - start);
	return 1;
}
