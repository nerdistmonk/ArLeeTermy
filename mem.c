#include "mem.h"

#include <Errors.h>
#include <LowMem.h>
#include <MacMemory.h>
#include <Processes.h>
#include <Resources.h>
#include <TextUtils.h>

#include <string.h>

// a 'SIZE' resource: flags, then the preferred and minimum sizes
#define SIZE_LENGTH 10
#define PREFERRED_AT 2
#define MINIMUM_AT 6

#define MAKER_ID (-1) // as the program came
#define PREFERRED_ID 0 // chosen by the user
#define MINIMUM_ID 1 // likewise, since System 7.1

static OSErr file_info(const FSSpec* item, CInfoPBRec* info)
{
	Str255 name;
	memcpy(name, item->name, item->name[0] + 1u);
	memset(info, 0, sizeof(*info));
	info->hFileInfo.ioNamePtr = name;
	info->hFileInfo.ioVRefNum = item->vRefNum;
	info->hFileInfo.ioDirID = item->parID;

	// vref 0 is the Desktop, which holds only disks
	if (item->vRefNum == 0) return errNotProgram;
	OSErr err = PBGetCatInfoSync(info);
	info->hFileInfo.ioNamePtr = NULL;
	if (err != noErr) return err;
	if (info->hFileInfo.ioFlAttrib & ioDirMask) return errNotProgram;

	OSType type = info->hFileInfo.ioFlFndrInfo.fdType;
	return type == 'APPL' || type == 'appe' ? noErr : errNotProgram;
}

// reads one of the file's 'SIZE' resources, the current resource file; 0 if it has none
static int get_size(short id, unsigned char* size)
{
	Handle h = Get1Resource('SIZE', id);
	if (h == NULL || GetHandleSize(h) < SIZE_LENGTH) return 0;
	memcpy(size, *h, SIZE_LENGTH);
	return 1;
}

static long field(const unsigned char* size, int at)
{
	long value;
	memcpy(&value, size + at, sizeof(value));
	return value;
}

OSErr memory_read(const FSSpec* item, struct memory_setting* m)
{
	CInfoPBRec info;
	OSErr err = file_info(item, &info);
	if (err != noErr) return err;

	short old = CurResFile();
	short ref = FSpOpenResFile(item, fsRdPerm);
	if (ref == -1)
	{
		err = ResError();
		return err == eofErr ? errNoSetting : err;
	}

	unsigned char maker[SIZE_LENGTH], chosen[SIZE_LENGTH];
	if (!get_size(MAKER_ID, maker)) err = errNoSetting;
	else
	{
		m->maker_preferred = field(maker, PREFERRED_AT);
		m->maker_minimum = field(maker, MINIMUM_AT);
		m->preferred = m->maker_preferred;
		m->minimum = m->maker_minimum;
		if (get_size(PREFERRED_ID, chosen)) m->preferred = field(chosen, PREFERRED_AT);
		if (get_size(MINIMUM_ID, chosen)) m->minimum = field(chosen, MINIMUM_AT);
	}

	// Termy's own file stays open
	if (ref != LMGetCurApRefNum()) CloseResFile(ref);
	UseResFile(old);
	return err;
}

static int is_running(const FSSpec* item)
{
	ProcessSerialNumber psn = { 0, kNoProcess };
	ProcessInfoRec info;
	FSSpec app;

	while (GetNextProcess(&psn) == noErr)
	{
		memset(&info, 0, sizeof(info));
		info.processInfoLength = sizeof(info);
		info.processAppSpec = &app;
		if (GetProcessInformation(&psn, &info) == noErr
				&& app.vRefNum == item->vRefNum && app.parID == item->parID
				&& EqualString(app.name, item->name, false, true)) return 1;
	}
	return 0;
}

OSErr memory_may_change(const FSSpec* item)
{
	CInfoPBRec info;
	OSErr err = file_info(item, &info);
	if (err != noErr) return err;
	if (is_running(item)) return errRunning;
	if (info.hFileInfo.ioFlAttrib & 0x01) return fLckdErr;

	HParamBlockRec volume;
	memset(&volume, 0, sizeof(volume));
	volume.volumeParam.ioVRefNum = item->vRefNum;
	err = PBHGetVInfoSync(&volume);
	if (err != noErr) return err;
	// bit 7 locked by hardware, bit 15 by software
	return volume.volumeParam.ioVAtrb & 0x8080 ? vLckdErr : noErr;
}

// adds or replaces a 'SIZE' resource in the current resource file
static OSErr put_size(short id, const unsigned char* size)
{
	Handle h = Get1Resource('SIZE', id);
	if (h != NULL)
	{
		SetHandleSize(h, SIZE_LENGTH);
		if (MemError() != noErr) return MemError();
		memcpy(*h, size, SIZE_LENGTH);
		ChangedResource(h);
	}
	else
	{
		h = NewHandle(SIZE_LENGTH);
		if (h == NULL) return memFullErr;
		memcpy(*h, size, SIZE_LENGTH);
		AddResource(h, 'SIZE', id, (ConstStr255Param)"\p");
		if (ResError() != noErr)
		{
			OSErr err = ResError();
			DisposeHandle(h);
			return err;
		}
	}
	return ResError();
}

OSErr memory_write(const FSSpec* item, long bytes)
{
	OSErr err = memory_may_change(item);
	if (err != noErr) return err;

	short old = CurResFile();
	short ref = FSpOpenResFile(item, fsRdWrPerm);
	if (ref == -1) return ResError();

	// the flags stay as they are now
	unsigned char size[SIZE_LENGTH];
	if (!get_size(PREFERRED_ID, size) && !get_size(MAKER_ID, size)) err = errNoSetting;
	else
	{
		memcpy(size + PREFERRED_AT, &bytes, sizeof(bytes));
		memcpy(size + MINIMUM_AT, &bytes, sizeof(bytes));
		err = put_size(PREFERRED_ID, size);
		if (err == noErr) err = put_size(MINIMUM_ID, size);
	}

	CloseResFile(ref);
	if (err == noErr) err = ResError();
	UseResFile(old);
	FlushVol(NULL, item->vRefNum);
	return err;
}
