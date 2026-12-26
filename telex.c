#include "telex.h"

#include <Errors.h>
#include <Finder.h>
#include <Folders.h>
#include <Script.h>

#include <string.h>

// the Finder's marks worth keeping: label, stationery, own icon, bundle
#define KEPT_FLAGS (kColor | kIsStationery | kHasCustomIcon | kHasBundle)

static struct
{
	int open, receiving;
	FSSpec file;
	short ref[2]; // the data fork, then the resource fork
	unsigned long left[2];
	struct telex_header header;
	char name[TELEX_NAME_MAX + 1];
} telex;

static void to_pascal(Str63 to, const char* from)
{
	size_t len = strlen(from);
	if (len > 63) len = 63;
	to[0] = (unsigned char)len;
	memcpy(to + 1, from, len);
}

static OSErr file_info(const FSSpec* file, CInfoPBRec* info, Str63 name)
{
	memset(info, 0, sizeof(*info));
	memcpy(name, file->name, (size_t)file->name[0] + 1);
	info->hFileInfo.ioNamePtr = name;
	info->hFileInfo.ioVRefNum = file->vRefNum;
	info->hFileInfo.ioDirID = file->parID;
	return PBGetCatInfoSync(info);
}

void telex_close(void)
{
	for (int fork = 0; fork < 2; fork++)
		if (telex.ref[fork] != 0)
		{
			FSClose(telex.ref[fork]);
			telex.ref[fork] = 0;
		}
	if (telex.open && telex.receiving)
	{
		FSpDelete(&telex.file);
		FlushVol(NULL, telex.file.vRefNum);
	}
	telex.open = 0;
}

static OSErr open_forks(char permission)
{
	OSErr err = FSpOpenDF(&telex.file, permission, &telex.ref[0]);
	if (err != noErr)
	{
		telex.ref[0] = 0;
		return err;
	}
	err = FSpOpenRF(&telex.file, permission, &telex.ref[1]);
	if (err != noErr) telex.ref[1] = 0;
	return err;
}

OSErr telex_open(const FSSpec* file, unsigned char header[TELEX_HEADER_MAX], size_t* len)
{
	CInfoPBRec info;
	Str63 name;
	struct telex_header* h = &telex.header;

	telex_close();
	OSErr err = file_info(file, &info, name);
	if (err != noErr) return err;

	memset(h, 0, sizeof(*h));
	h->type = info.hFileInfo.ioFlFndrInfo.fdType;
	h->creator = info.hFileInfo.ioFlFndrInfo.fdCreator;
	h->flags = info.hFileInfo.ioFlFndrInfo.fdFlags & KEPT_FLAGS;
	h->created = info.hFileInfo.ioFlCrDat;
	h->modified = info.hFileInfo.ioFlMdDat;
	memcpy(h->name, &file->name[1], file->name[0]);

	telex.file = *file;
	telex.receiving = 0;
	err = open_forks(fsRdPerm);
	for (int fork = 0; fork < 2 && err == noErr; fork++)
	{
		long size;
		err = GetEOF(telex.ref[fork], &size);
		telex.left[fork] = (unsigned long)size;
	}
	if (err != noErr)
	{
		telex_close();
		return err;
	}

	h->data = telex.left[0];
	h->resource = telex.left[1];
	strcpy(telex.name, h->name);
	*len = telex_pack(h, header);
	telex.open = 1;
	return noErr;
}

long telex_read(void* to, long room)
{
	if (!telex.open || telex.receiving) return fnOpnErr;

	int fork = telex.left[0] > 0 ? 0 : 1;
	long count = (unsigned long)room < telex.left[fork] ? room : (long)telex.left[fork];
	if (count == 0) return 0;

	OSErr err = FSRead(telex.ref[fork], &count, to);
	// the file has got shorter since it was opened
	if (err != noErr) return err;
	telex.left[fork] -= (unsigned long)count;
	return count;
}

// the Telex folder on the Desktop, made if it isn't there
static OSErr telex_folder(short* vref, long* dir)
{
	FSSpec folder;
	CInfoPBRec info;
	Str63 name;
	long desktop;

	OSErr err = FindFolder(kOnSystemDisk, kDesktopFolderType, kCreateFolder, vref, &desktop);
	if (err != noErr) return err;

	err = FSMakeFSSpec(*vref, desktop, (ConstStr255Param)"\pTelex", &folder);
	if (err == fnfErr) return FSpDirCreate(&folder, smSystemScript, dir);
	if (err != noErr) return err;

	err = file_info(&folder, &info, name);
	if (err != noErr) return err;
	// a file in the way
	if ((info.hFileInfo.ioFlAttrib & ioDirMask) == 0) return dupFNErr;
	*dir = info.dirInfo.ioDrDirID;
	return noErr;
}

OSErr telex_create(const unsigned char* header, size_t len)
{
	struct telex_header* h = &telex.header;
	short vref;
	long dir;
	Str63 name;

	telex_close();
	if (!telex_unpack(h, header, len)) return paramErr;

	OSErr err = telex_folder(&vref, &dir);
	if (err != noErr) return err;

	for (int copy = 1; ; copy++)
	{
		telex_name(telex.name, h->name, copy);
		to_pascal(name, telex.name);
		err = FSMakeFSSpec(vref, dir, name, &telex.file);
		if (err == fnfErr) break;
		if (err != noErr) return err;
		if (copy == 999) return dupFNErr;
	}

	err = FSpCreate(&telex.file, h->creator, h->type, smSystemScript);
	if (err != noErr) return err;
	telex.open = 1;
	telex.receiving = 1;
	telex.left[0] = h->data;
	telex.left[1] = h->resource;

	err = open_forks(fsRdWrPerm);
	// claim the room now, so that a full disk is found out at once
	for (int fork = 0; fork < 2 && err == noErr; fork++)
		err = SetEOF(telex.ref[fork], (long)telex.left[fork]);
	if (err != noErr) telex_close();
	return err;
}

OSErr telex_write(const void* from, long len)
{
	const char* at = from;

	if (!telex.open || !telex.receiving) return fnOpnErr;
	while (len > 0)
	{
		int fork = telex.left[0] > 0 ? 0 : 1;
		long count = (unsigned long)len < telex.left[fork] ? len : (long)telex.left[fork];
		if (count == 0) return eofErr; // more than was promised

		OSErr err = FSWrite(telex.ref[fork], &count, at);
		if (err != noErr) return err;
		telex.left[fork] -= (unsigned long)count;
		at += count;
		len -= count;
	}
	return noErr;
}

OSErr telex_finish(void)
{
	CInfoPBRec info;
	Str63 name;

	if (!telex.open || !telex.receiving || telex.left[0] > 0 || telex.left[1] > 0) return eofErr;

	OSErr err = noErr;
	for (int fork = 0; fork < 2; fork++)
	{
		OSErr closed = FSClose(telex.ref[fork]);
		telex.ref[fork] = 0;
		if (err == noErr) err = closed;
	}
	if (err == noErr) err = file_info(&telex.file, &info, name);
	if (err == noErr)
	{
		info.hFileInfo.ioDirID = telex.file.parID;
		info.hFileInfo.ioFlFndrInfo.fdFlags = telex.header.flags & KEPT_FLAGS;
		info.hFileInfo.ioFlCrDat = telex.header.created;
		info.hFileInfo.ioFlMdDat = telex.header.modified;
		err = PBSetCatInfoSync(&info);
	}
	if (err == noErr) err = FlushVol(NULL, telex.file.vRefNum);
	if (err != noErr)
	{
		telex_close();
		return err;
	}
	telex.open = 0;
	return noErr;
}

const char* telex_file_name(void)
{
	return telex.name;
}

unsigned long telex_size(void)
{
	return (unsigned long)telex.header.data + telex.header.resource;
}
