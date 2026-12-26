#include "pray.h"
#include "bundle.h"
#include "mem.h"

#include <Errors.h>
#include <LowMem.h>
#include <MacMemory.h>
#include <Resources.h>

#include <string.h>

// the sizes of icon the database keeps, by resource type
static const struct
{
	ResType resource;
	UInt8 kind;
	long size;
} sizes[] = {
	{ 'ICN#', kLargeIcon, kLargeIconSize },
	{ 'icl4', kLarge4BitIcon, kLarge4BitIconSize },
	{ 'icl8', kLarge8BitIcon, kLarge8BitIconSize },
	{ 'ics#', kSmallIcon, kSmallIconSize },
	{ 'ics4', kSmall4BitIcon, kSmall4BitIconSize },
	{ 'ics8', kSmall8BitIcon, kSmall8BitIconSize },
};

// adds every size there is of one icon, from the current resource file
static OSErr add_icon(short desktop, OSType creator, OSType type, short id, int* added)
{
	for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
	{
		Handle icon = Get1Resource(sizes[i].resource, id);
		if (icon == NULL || GetHandleSize(icon) < sizes[i].size) continue;

		DTPBRec db;
		memset(&db, 0, sizeof(db));
		db.ioDTRefNum = desktop;
		db.ioFileCreator = creator;
		db.ioFileType = type;
		db.ioIconType = sizes[i].kind;
		db.ioDTReqCount = sizes[i].size;
		HLock(icon);
		db.ioDTBuffer = *icon;
		OSErr err = PBDTAddIconSync(&db);
		HUnlock(icon);
		if (err != noErr) return err;
		if (sizes[i].resource == 'ICN#') ++*added;
	}
	return noErr;
}

// the icons the program's bundle lists, from the current resource file
static OSErr add_icons(short desktop, OSType creator, int* added)
{
	Handle bundle = Get1IndResource('BNDL', 1);
	if (bundle == NULL) return noErr;

	OSErr err = noErr;
	short file_type_id, unused, icon_local, icon_id;
	// the handle is locked because loading resources can move memory
	HLock(bundle);
	const unsigned char* b = (const unsigned char*)*bundle;
	size_t len = (size_t)GetHandleSize(bundle);

	for (size_t n = 0; err == noErr && bundle_pair(b, len, 'FREF', n, &unused, &file_type_id); n++)
	{
		// a file type, then the bundle's own number for its icon
		Handle fref = Get1Resource('FREF', file_type_id);
		if (fref == NULL || GetHandleSize(fref) < 6) continue;
		OSType type;
		short wanted;
		memcpy(&type, *fref, sizeof(type));
		memcpy(&wanted, *fref + 4, sizeof(wanted));

		for (size_t i = 0; bundle_pair(b, len, 'ICN#', i, &icon_local, &icon_id); i++)
		{
			if (icon_local != wanted) continue;
			err = add_icon(desktop, creator, type, icon_id, added);
			break;
		}
	}

	HUnlock(bundle);
	return err;
}

OSErr pray_for(const FSSpec* program, int* icons)
{
	CInfoPBRec info;
	Str255 name;

	*icons = 0;
	// vref 0 is the Desktop, which holds only disks
	if (program->vRefNum == 0) return errNotProgram;
	memcpy(name, program->name, program->name[0] + 1u);
	memset(&info, 0, sizeof(info));
	info.hFileInfo.ioNamePtr = name;
	info.hFileInfo.ioVRefNum = program->vRefNum;
	info.hFileInfo.ioDirID = program->parID;

	OSErr err = PBGetCatInfoSync(&info);
	if (err != noErr) return err;
	OSType type = info.hFileInfo.ioFlFndrInfo.fdType;
	OSType creator = info.hFileInfo.ioFlFndrInfo.fdCreator;
	if ((info.hFileInfo.ioFlAttrib & ioDirMask) || (type != 'APPL' && type != 'appe'))
		return errNotProgram;

	DTPBRec db;
	memset(&db, 0, sizeof(db));
	db.ioVRefNum = program->vRefNum;
	err = PBDTGetPath(&db);
	if (err != noErr) return err;
	short desktop = db.ioDTRefNum;

	// where the program for this creator is
	db.ioNamePtr = name;
	db.ioDirID = program->parID;
	db.ioFileCreator = creator;
	err = PBDTAddAPPLSync(&db);
	if (err != noErr) return err;

	short old = CurResFile();
	short ref = FSpOpenResFile(program, fsRdPerm);
	if (ref == -1)
	{
		// no resources, so no icons to add
		err = ResError();
		if (err == eofErr) err = noErr;
	}
	else
	{
		// Termy's own file is already open, and stays open
		UseResFile(ref);
		err = add_icons(desktop, creator, icons);
		if (ref != LMGetCurApRefNum()) CloseResFile(ref);
		UseResFile(old);
	}

	memset(&db, 0, sizeof(db));
	db.ioDTRefNum = desktop;
	OSErr flushed = PBDTFlushSync(&db);
	return err != noErr ? err : flushed;
}
