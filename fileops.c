#include "fileops.h"

#include <Aliases.h>
#include <Files.h>
#include <Finder.h>
#include <Folders.h>
#include <MacMemory.h>
#include <Resources.h>
#include <Script.h>
#include <TextUtils.h>

#include <stdio.h>

#include <stdlib.h>
#include <string.h>

#define COPY_BUFFER 32768L
#define MAX_DEPTH 64 // of folders inside folders

static void copy_name(StringPtr to, ConstStr255Param from)
{
	memcpy(to, from, from[0] + 1u);
}

static OSErr item_info(const FSSpec* item, CInfoPBRec* info, Str63 name)
{
	copy_name(name, item->name);
	memset(info, 0, sizeof(*info));
	info->hFileInfo.ioNamePtr = name;
	info->hFileInfo.ioVRefNum = item->vRefNum;
	info->hFileInfo.ioDirID = item->parID;
	return PBGetCatInfoSync(info);
}

static int is_folder_of_type(short vref, long dir, OSType type)
{
	short found_vref;
	long found_dir;
	return FindFolder(vref, type, kDontCreateFolder, &found_vref, &found_dir) == noErr
			&& found_vref == vref && found_dir == dir;
}

int selection_take(struct selection* s, const FSSpec* item)
{
	CInfoPBRec info;
	Str63 name;

	if (item->vRefNum == 0 || item->parID == fsRtParID || item_info(item, &info, name) != noErr) return 0;

	int is_folder = (info.hFileInfo.ioFlAttrib & ioDirMask) != 0;
	// the same field is a folder's number or a file's
	long number = info.hFileInfo.ioDirID;

	if (is_folder && (is_folder_of_type(item->vRefNum, number, kSystemFolderType)
			|| is_folder_of_type(item->vRefNum, number, kDesktopFolderType)
			|| is_folder_of_type(item->vRefNum, number, kTrashFolderType)))
		return 0;

	s->held = 1;
	s->is_folder = is_folder;
	s->number = number;
	s->item = *item;
	return 1;
}

int selection_is_there(const struct selection* s)
{
	CInfoPBRec info;
	Str63 name;

	return item_info(&s->item, &info, name) == noErr && info.hFileInfo.ioDirID == s->number;
}

OSErr fileops_rename(struct selection* s, const char* name)
{
	Str255 text;
	size_t len = strlen(name);

	if (len == 0 || len > 31 || strchr(name, ':') != NULL) return bdNamErr;
	text[0] = (unsigned char)len;
	memcpy(&text[1], name, len);

	OSErr err = FSpRename(&s->item, text);
	if (err == noErr) copy_name(s->item.name, text);
	return err;
}

OSErr fileops_destination(const struct selection* s, const struct place* where, short* vref, long* dir)
{
	if (where->vref == 0)
		return FindFolder(s->item.vRefNum, kDesktopFolderType, kCreateFolder, vref, dir);

	if (is_folder_of_type(where->vref, where->dir, kTrashFolderType))
		return FindFolder(s->item.vRefNum, kTrashFolderType, kCreateFolder, vref, dir);

	*vref = where->vref;
	*dir = where->dir;
	return noErr;
}

OSErr fileops_move(struct selection* s, long dir)
{
	CMovePBRec move;
	memset(&move, 0, sizeof(move));
	move.ioNamePtr = s->item.name;
	move.ioVRefNum = s->item.vRefNum;
	move.ioDirID = s->item.parID;
	move.ioNewDirID = dir;

	OSErr err = PBCatMoveSync(&move);
	if (err == noErr)
	{
		s->item.parID = dir;
		FlushVol(NULL, s->item.vRefNum);
	}
	return err;
}

// the note typed into Get Info lives in the Desktop database, not with the file
static void copy_comment(const FSSpec* from, const FSSpec* to)
{
	char comment[256];
	Str63 name;
	DTPBRec db;

	memset(&db, 0, sizeof(db));
	db.ioVRefNum = from->vRefNum;
	if (PBDTGetPath(&db) != noErr) return;

	copy_name(name, from->name);
	db.ioNamePtr = name;
	db.ioDirID = from->parID;
	db.ioDTBuffer = comment;
	db.ioDTReqCount = sizeof(comment);
	if (PBDTGetCommentSync(&db) != noErr || db.ioDTActCount <= 0) return;
	long length = db.ioDTActCount;

	memset(&db, 0, sizeof(db));
	db.ioVRefNum = to->vRefNum;
	if (PBDTGetPath(&db) != noErr) return;

	copy_name(name, to->name);
	db.ioNamePtr = name;
	db.ioDirID = to->parID;
	db.ioDTBuffer = comment;
	db.ioDTReqCount = length;
	PBDTSetCommentSync(&db); // some disks keep none; the copy is still good
}

// one of a file's two halves, already made at the destination
static OSErr copy_fork(const FSSpec* from, const FSSpec* to, int resource, Ptr buffer)
{
	short in, out;

	OSErr err = resource ? FSpOpenRF(from, fsRdPerm, &in) : FSpOpenDF(from, fsRdPerm, &in);
	if (err != noErr) return err;

	err = resource ? FSpOpenRF(to, fsWrPerm, &out) : FSpOpenDF(to, fsWrPerm, &out);
	if (err != noErr)
	{
		FSClose(in);
		return err;
	}

	while (err == noErr)
	{
		long count = COPY_BUFFER;
		OSErr read = FSRead(in, &count, buffer);
		if (count > 0) err = FSWrite(out, &count, buffer);
		if (err == noErr && read != noErr)
		{
			if (read != eofErr) err = read;
			break;
		}
	}

	FSClose(in);
	OSErr closed = FSClose(out);
	return err != noErr ? err : closed;
}

static OSErr copy_file(const FSSpec* from, const FSSpec* to, Ptr buffer)
{
	CInfoPBRec info;
	Str63 name;

	OSErr err = item_info(from, &info, name);
	if (err != noErr) return err;

	err = FSpCreate(to, info.hFileInfo.ioFlFndrInfo.fdCreator, info.hFileInfo.ioFlFndrInfo.fdType, smSystemScript);
	if (err != noErr) return err;

	err = copy_fork(from, to, 0, buffer);
	if (err == noErr) err = copy_fork(from, to, 1, buffer);

	if (err == noErr)
	{
		CInfoPBRec copy;
		Str63 copy_of;
		err = item_info(to, &copy, copy_of);
		if (err == noErr)
		{
			copy.hFileInfo.ioDirID = to->parID; // was the new file's number
			copy.hFileInfo.ioFlFndrInfo = info.hFileInfo.ioFlFndrInfo;
			copy.hFileInfo.ioFlXFndrInfo = info.hFileInfo.ioFlXFndrInfo;
			// the Finder finds the copy a place of its own
			copy.hFileInfo.ioFlFndrInfo.fdFlags &= ~kHasBeenInited;
			copy.hFileInfo.ioFlCrDat = info.hFileInfo.ioFlCrDat;
			copy.hFileInfo.ioFlMdDat = info.hFileInfo.ioFlMdDat;
			copy.hFileInfo.ioFlBkDat = info.hFileInfo.ioFlBkDat;
			err = PBSetCatInfoSync(&copy);
		}
	}

	if (err != noErr)
	{
		FSpDelete(to); // half a file is no use
		return err;
	}

	if (info.hFileInfo.ioFlAttrib & 0x01) FSpSetFLock(to);
	copy_comment(from, to);
	return noErr;
}

// an item of the same name in another folder
static OSErr spec_in(short vref, long dir, ConstStr255Param name, FSSpec* spec)
{
	OSErr err = FSMakeFSSpec(vref, dir, name, spec);
	return err == noErr ? dupFNErr : err == fnfErr ? noErr : err;
}

// what walking a folder needs, kept off the stack, which is small and this goes deep
struct level
{
	CInfoPBRec info;
	Str63 name;
	FSSpec from, to;
};

static OSErr new_level(struct level** l, int depth)
{
	if (depth > MAX_DEPTH) return tmfoErr;
	*l = malloc(sizeof(**l));
	return *l == NULL ? memFullErr : noErr;
}

// puts the item at this index of a folder in l->from; fnfErr when there are no more
static OSErr child(short vref, long dir, short index, struct level* l)
{
	memset(&l->info, 0, sizeof(l->info));
	l->info.hFileInfo.ioNamePtr = l->name;
	l->info.hFileInfo.ioVRefNum = vref;
	l->info.hFileInfo.ioDirID = dir;
	l->info.hFileInfo.ioFDirIndex = index;

	OSErr err = PBGetCatInfoSync(&l->info);
	return err != noErr ? err : FSMakeFSSpec(vref, dir, l->name, &l->from);
}

static OSErr copy_folder(const FSSpec* from, const FSSpec* to, Ptr buffer, int depth)
{
	struct level* here;
	OSErr err = new_level(&here, depth);
	if (err != noErr) return err;

	long from_dir = 0, to_dir = 0;
	DInfo look;
	DXInfo more;
	unsigned long created = 0, modified = 0, backed_up = 0;

	err = item_info(from, &here->info, here->name);
	if (err == noErr)
	{
		from_dir = here->info.dirInfo.ioDrDirID;
		look = here->info.dirInfo.ioDrUsrWds;
		more = here->info.dirInfo.ioDrFndrInfo;
		created = here->info.dirInfo.ioDrCrDat;
		modified = here->info.dirInfo.ioDrMdDat;
		backed_up = here->info.dirInfo.ioDrBkDat;
		err = FSpDirCreate(to, smSystemScript, &to_dir);
	}

	for (short i = 1; err == noErr; i++)
	{
		err = child(from->vRefNum, from_dir, i, here);
		if (err == fnfErr)
		{
			err = noErr;
			break;
		}
		if (err == noErr) err = spec_in(to->vRefNum, to_dir, here->name, &here->to);
		if (err != noErr) break;

		if (here->info.hFileInfo.ioFlAttrib & ioDirMask)
			err = copy_folder(&here->from, &here->to, buffer, depth + 1);
		else
			err = copy_file(&here->from, &here->to, buffer);
	}

	// last, since filling the folder changes its date
	if (err == noErr)
	{
		err = item_info(to, &here->info, here->name);
		if (err == noErr)
		{
			here->info.dirInfo.ioDrDirID = to->parID;
			here->info.dirInfo.ioDrUsrWds = look;
			here->info.dirInfo.ioDrUsrWds.frFlags &= ~kHasBeenInited;
			here->info.dirInfo.ioDrFndrInfo = more;
			here->info.dirInfo.ioDrCrDat = created;
			here->info.dirInfo.ioDrMdDat = modified;
			here->info.dirInfo.ioDrBkDat = backed_up;
			err = PBSetCatInfoSync(&here->info);
		}
		if (err == noErr) copy_comment(from, to);
	}

	free(here);
	return err;
}

// a folder copied into itself would never end
static int is_inside(short vref, long dir, long folder)
{
	while (dir != fsRtDirID && dir != fsRtParID)
	{
		CInfoPBRec info;
		Str63 name;

		if (dir == folder) return 1;

		memset(&info, 0, sizeof(info));
		info.dirInfo.ioNamePtr = name;
		info.dirInfo.ioVRefNum = vref;
		info.dirInfo.ioDrDirID = dir;
		info.dirInfo.ioFDirIndex = -1;
		if (PBGetCatInfoSync(&info) != noErr) return 0;
		dir = info.dirInfo.ioDrParID;
	}
	return 0;
}

// what is in an item, counted before anything is done to it
static OSErr measure(const FSSpec* item, struct tally* t, int depth)
{
	struct level* here;
	OSErr err = new_level(&here, depth);
	if (err != noErr) return err;

	err = item_info(item, &here->info, here->name);
	if (err == noErr && (here->info.hFileInfo.ioFlAttrib & ioDirMask))
	{
		long dir = here->info.dirInfo.ioDrDirID;

		for (short i = 1; err == noErr; i++)
		{
			err = child(item->vRefNum, dir, i, here);
			if (err == fnfErr)
			{
				err = noErr;
				break;
			}
			if (err != noErr) break;
			t->items++;
			err = measure(&here->from, t, depth + 1);
		}
	}
	else if (err == noErr)
	{
		t->blocks += ((unsigned long)here->info.hFileInfo.ioFlLgLen + t->block - 1) / t->block;
		t->blocks += ((unsigned long)here->info.hFileInfo.ioFlRLgLen + t->block - 1) / t->block;
		if (here->info.hFileInfo.ioFlAttrib & 0x80) t->open = 1;
		if ((here->info.hFileInfo.ioFlAttrib & 0x01) && t->locked[0] == 0) copy_name(t->locked, item->name);
	}

	free(here);
	return err;
}

static OSErr volume_info(short vref, HParamBlockRec* volume)
{
	Str63 name;

	memset(volume, 0, sizeof(*volume));
	volume->volumeParam.ioNamePtr = name;
	volume->volumeParam.ioVRefNum = vref;
	OSErr err = PBHGetVInfoSync(volume);
	volume->volumeParam.ioNamePtr = NULL;
	return err;
}

OSErr fileops_copy(const struct selection* s, short vref, long dir, int* partial)
{
	return fileops_copy_as(s, vref, dir, s->item.name, partial);
}

OSErr fileops_copy_as(const struct selection* s, short vref, long dir, ConstStr255Param name, int* partial)
{
	FSSpec to;
	HParamBlockRec volume;
	struct tally t = { 0 };

	*partial = 0;
	if (s->is_folder && vref == s->item.vRefNum && is_inside(vref, dir, s->number)) return badMovErr;

	OSErr err = spec_in(vref, dir, name, &to);
	if (err != noErr) return err;

	// is there room for all of it?
	err = volume_info(vref, &volume);
	if (err == noErr)
	{
		t.block = (unsigned long)volume.volumeParam.ioVAlBlkSiz;
		err = measure(&s->item, &t, 0);
	}
	if (err != noErr) return err;
	if (t.blocks > (unsigned short)volume.volumeParam.ioVFrBlk) return dskFulErr;

	Ptr buffer = NewPtr(COPY_BUFFER);
	if (buffer == NULL) return memFullErr;

	err = s->is_folder ? copy_folder(&s->item, &to, buffer, 0) : copy_file(&s->item, &to, buffer);

	DisposePtr(buffer);
	FlushVol(NULL, vref);

	// only a folder can be left half done; half a file is removed
	*partial = err != noErr && s->is_folder;
	return err;
}

static OSErr compare_fork(const FSSpec* a, const FSSpec* b, int resource, Ptr buffer)
{
	short one, two;

	OSErr err = resource ? FSpOpenRF(a, fsRdPerm, &one) : FSpOpenDF(a, fsRdPerm, &one);
	if (err != noErr) return err;

	err = resource ? FSpOpenRF(b, fsRdPerm, &two) : FSpOpenDF(b, fsRdPerm, &two);
	if (err != noErr)
	{
		FSClose(one);
		return err;
	}

	long length = 0, other = 0, done = 0;
	err = GetEOF(one, &length);
	if (err == noErr) err = GetEOF(two, &other);
	if (err == noErr && length != other) err = errCopyDiffers;

	while (err == noErr && done < length)
	{
		long count = length - done < COPY_BUFFER / 2 ? length - done : COPY_BUFFER / 2;
		long again = count;

		err = FSRead(one, &count, buffer);
		if (err == noErr) err = FSRead(two, &again, buffer + COPY_BUFFER / 2);

		// the Mac notes the file's own name in this reserved part of a resource fork
		if (err == noErr && resource && done == 0 && count >= 128)
		{
			memset(buffer + 16, 0, 112);
			memset(buffer + COPY_BUFFER / 2 + 16, 0, 112);
		}

		if (err == noErr && memcmp(buffer, buffer + COPY_BUFFER / 2, (size_t)count) != 0) err = errCopyDiffers;
		done += count;
	}

	FSClose(one);
	FSClose(two);
	return err;
}

// is everything in "from" also in "to", byte for byte?
static OSErr compare(const FSSpec* from, const FSSpec* to, Ptr buffer, int depth)
{
	struct level* here;
	OSErr err = new_level(&here, depth);
	if (err != noErr) return err;

	long from_dir = 0, to_dir = 0;
	int is_folder = 0;

	err = item_info(to, &here->info, here->name);
	if (err == noErr)
	{
		is_folder = (here->info.hFileInfo.ioFlAttrib & ioDirMask) != 0;
		to_dir = here->info.dirInfo.ioDrDirID;
		err = item_info(from, &here->info, here->name);
	}
	if (err == noErr)
	{
		from_dir = here->info.dirInfo.ioDrDirID;
		if (is_folder != ((here->info.hFileInfo.ioFlAttrib & ioDirMask) != 0)) err = errCopyDiffers;
	}

	if (err == noErr && !is_folder)
	{
		err = compare_fork(from, to, 0, buffer);
		if (err == noErr) err = compare_fork(from, to, 1, buffer);
	}

	for (short i = 1; err == noErr && is_folder; i++)
	{
		err = child(from->vRefNum, from_dir, i, here);
		if (err == fnfErr)
		{
			err = noErr;
			break;
		}
		if (err == noErr) err = FSMakeFSSpec(to->vRefNum, to_dir, here->name, &here->to);
		if (err == noErr) err = compare(&here->from, &here->to, buffer, depth + 1);
	}

	free(here);
	return err;
}

// removes an item and, for a folder, what is in it; an alias goes, not its original
static OSErr remove_item(const FSSpec* item, int unlock, int depth)
{
	struct level* here;
	OSErr err = new_level(&here, depth);
	if (err != noErr) return err;

	err = item_info(item, &here->info, here->name);
	if (err == noErr && (here->info.hFileInfo.ioFlAttrib & ioDirMask))
	{
		long dir = here->info.dirInfo.ioDrDirID;

		// always the first: the rest move up as each one goes
		while (err == noErr)
		{
			err = child(item->vRefNum, dir, 1, here);
			if (err == fnfErr)
			{
				err = noErr;
				break;
			}
			if (err == noErr) err = remove_item(&here->from, unlock, depth + 1);
		}
	}
	else if (err == noErr && unlock)
	{
		FSpRstFLock(item);
	}

	if (err == noErr) err = FSpDelete(item);

	free(here);
	return err;
}

OSErr fileops_move_across(struct selection* s, short vref, long dir, int* partial)
{
	HParamBlockRec source;
	struct tally t;
	FSSpec to;

	*partial = 0;

	// find out now whether the original can be removed afterwards
	OSErr err = volume_info(s->item.vRefNum, &source);
	if (err != noErr) return err;
	if (source.volumeParam.ioVAtrb & 0x8080) return vLckdErr;

	err = fileops_examine(s, &t);
	if (err != noErr) return err;
	if (t.open) return fBsyErr;

	err = fileops_copy(s, vref, dir, partial);
	if (err != noErr) return err;

	Ptr buffer = NewPtr(COPY_BUFFER);
	if (buffer == NULL) return memFullErr;

	err = FSMakeFSSpec(vref, dir, s->item.name, &to);
	if (err == noErr) err = compare(&s->item, &to, buffer, 0);
	DisposePtr(buffer);
	if (err != noErr) return errCopyDiffers;

	err = remove_item(&s->item, 1, 0);
	FlushVol(NULL, s->item.vRefNum);
	if (err != noErr) return errOriginalLeft;

	// the selection follows the item to its new disk
	struct selection moved = *s;
	if (selection_take(&moved, &to)) *s = moved;
	return noErr;
}

OSErr fileops_examine(const struct selection* s, struct tally* t)
{
	memset(t, 0, sizeof(*t));
	t->block = 1;
	return measure(&s->item, t, 0);
}

static int is_taken(short vref, long dir, ConstStr255Param name)
{
	FSSpec spec;
	return FSMakeFSSpec(vref, dir, name, &spec) == noErr;
}

// "Name alias", then "Name alias 1" and so on, shortening Name to fit
static OSErr numbered_name(short vref, long dir, ConstStr255Param original, const char* word, Str63 name)
{
	for (int n = 0; n < 1000; n++)
	{
		char suffix[16];
		int extra = n == 0 ? snprintf(suffix, sizeof(suffix), " %s", word)
				: snprintf(suffix, sizeof(suffix), " %s %d", word, n);
		int keep = original[0] < 31 - extra ? original[0] : 31 - extra;

		memcpy(&name[1], &original[1], (size_t)keep);
		memcpy(&name[1 + keep], suffix, (size_t)extra);
		name[0] = (unsigned char)(keep + extra);
		if (!is_taken(vref, dir, name)) return noErr;
	}
	return dupFNErr;
}

// an empty file becomes an alias: the record of where its original is, and a flag
static OSErr write_alias(const FSSpec* target, const FSSpec* file)
{
	AliasHandle alias;
	OSErr err = NewAlias(file, target, &alias);
	if (err != noErr) return err;

	short previous = CurResFile();
	short res = FSpOpenResFile(file, fsRdWrPerm);
	if (res == -1)
	{
		err = ResError();
		DisposeHandle((Handle)alias);
		return err;
	}

	AddResource((Handle)alias, 'alis', 0, file->name);
	err = ResError();
	if (err != noErr) DisposeHandle((Handle)alias); // otherwise the file owns it
	CloseResFile(res);
	if (err == noErr) err = ResError();
	UseResFile(previous);
	return err;
}

OSErr fileops_alias(const struct selection* s, short vref, long dir, FSSpec* made)
{
	CInfoPBRec info;
	Str63 current, name;

	OSErr err = item_info(&s->item, &info, current);
	if (err == noErr) err = numbered_name(vref, dir, s->item.name, "alias", name);
	if (err != noErr) return err;

	err = FSMakeFSSpec(vref, dir, name, made);
	if (err != fnfErr) return err == noErr ? dupFNErr : err;

	OSType type = 'fdrp', creator = 'MACS';
	if (!s->is_folder)
	{
		type = info.hFileInfo.ioFlFndrInfo.fdType;
		creator = info.hFileInfo.ioFlFndrInfo.fdCreator;
		if (type == 'APPL') type = 'adrp';

		// copying an alias gives another one to the same original
		if (info.hFileInfo.ioFlFndrInfo.fdFlags & kIsAlias)
		{
			Ptr buffer = NewPtr(COPY_BUFFER);
			if (buffer == NULL) return memFullErr;
			err = copy_file(&s->item, made, buffer);
			DisposePtr(buffer);
			FlushVol(NULL, vref);
			return err;
		}
	}

	FSpCreateResFile(made, creator, type, smSystemScript);
	err = ResError();
	if (err != noErr) return err;

	err = write_alias(&s->item, made);

	if (err == noErr)
	{
		FInfo finder;
		err = FSpGetFInfo(made, &finder);
		if (err == noErr)
		{
			finder.fdFlags |= kIsAlias;
			err = FSpSetFInfo(made, &finder);
		}
	}

	if (err != noErr) FSpDelete(made);
	FlushVol(NULL, vref);
	return err;
}

// a locked file is unlocked for just long enough to be renamed
static OSErr rename_item(FSSpec* item, ConstStr255Param name)
{
	CInfoPBRec info;
	Str63 current;

	OSErr err = item_info(item, &info, current);
	if (err != noErr) return err;
	int locked = !(info.hFileInfo.ioFlAttrib & ioDirMask) && (info.hFileInfo.ioFlAttrib & 0x01);

	if (locked) FSpRstFLock(item);
	err = FSpRename(item, name);
	if (err == noErr) copy_name(item->name, name);
	if (locked) FSpSetFLock(item);
	return err;
}

OSErr fileops_trash(struct selection* s)
{
	short vref;
	long trash;

	OSErr err = FindFolder(s->item.vRefNum, kTrashFolderType, kCreateFolder, &vref, &trash);
	if (err != noErr) return err;
	if (s->item.parID == trash) return errAlreadyTrashed;

	Str63 original;
	copy_name(original, s->item.name);

	// like the Finder, number it if the Trash already has one of that name
	if (is_taken(vref, trash, original))
	{
		Str63 name;
		int n = 1;

		for (; n < 1000; n++)
		{
			char number[8];
			int extra = snprintf(number, sizeof(number), " %d", n);
			int keep = original[0] < 31 - extra ? original[0] : 31 - extra;

			memcpy(&name[1], &original[1], (size_t)keep);
			memcpy(&name[1 + keep], number, (size_t)extra);
			name[0] = (unsigned char)(keep + extra);
			if (!is_taken(vref, trash, name) && !is_taken(vref, s->item.parID, name)) break;
		}
		if (n == 1000) return dupFNErr;

		err = rename_item(&s->item, name);
		if (err != noErr) return err;
	}

	err = fileops_move(s, trash);

	// if it stayed, it keeps its own name
	if (err != noErr && !EqualString(s->item.name, original, true, true))
		rename_item(&s->item, original);
	return err;
}

OSErr fileops_destroy(const struct selection* s)
{
	OSErr err = remove_item(&s->item, 0, 0);
	FlushVol(NULL, s->item.vRefNum);
	return err;
}

// the Trash of the disk at this position, counting from 1; 0 when there are no more disks
static int trash_folder(short index, short* vref, long* dir, int* found)
{
	HParamBlockRec block;
	memset(&block, 0, sizeof(block));
	block.volumeParam.ioVolIndex = index;
	if (PBHGetVInfoSync(&block) != noErr) return 0;

	*found = FindFolder(block.volumeParam.ioVRefNum, kTrashFolderType, kDontCreateFolder, vref, dir) == noErr;
	return 1;
}

OSErr fileops_trash_count(unsigned long* items, unsigned long* bytes)
{
	struct tally t = { .block = 1 };
	short vref;
	long dir;
	int found;

	for (short i = 1; trash_folder(i, &vref, &dir, &found); i++)
	{
		FSSpec trash;
		if (!found) continue;

		OSErr err = FSMakeFSSpec(vref, dir, (ConstStr255Param)"\p", &trash);
		if (err == noErr) err = measure(&trash, &t, 0);
		if (err != noErr) return err;
	}

	*items = t.items;
	// with a block of one byte, blocks are bytes
	if (bytes != NULL) *bytes = t.blocks;
	return noErr;
}

// only the system's own file, not one of the user's by the same name
static OSErr drop_desktop_file(short vref, ConstStr255Param name, OSType creator)
{
	FSSpec file, trash;
	FInfo info;
	short trash_vref;
	long trash_dir;

	OSErr err = FSMakeFSSpec(vref, fsRtDirID, name, &file);
	if (err == fnfErr) return noErr;
	if (err != noErr) return err;
	// fnfErr here means it is a folder
	err = FSpGetFInfo(&file, &info);
	if (err == fnfErr) return noErr;
	if (err != noErr) return err;
	if (info.fdCreator != creator) return noErr;

	err = FindFolder(vref, kTrashFolderType, kCreateFolder, &trash_vref, &trash_dir);
	if (err == noErr) err = FSMakeFSSpec(trash_vref, trash_dir, (ConstStr255Param)"\p", &trash);
	if (err != noErr) return err;

	// or it would lie unseen in the Trash
	unsigned short flags = info.fdFlags;
	info.fdFlags = (unsigned short)(flags & ~kIsInvisible);
	err = FSpSetFInfo(&file, &info);
	if (err != noErr) return err;

	err = FSpCatMove(&file, &trash);
	if (err != noErr)
	{
		info.fdFlags = flags;
		FSpSetFInfo(&file, &info);
	}
	return err;
}

// a server looks after its own Desktop
static int is_shared(short vref)
{
	GetVolParmsInfoBuffer parms;
	HParamBlockRec block;

	memset(&parms, 0, sizeof(parms));
	memset(&block, 0, sizeof(block));
	block.ioParam.ioVRefNum = vref;
	block.ioParam.ioBuffer = (Ptr)&parms;
	block.ioParam.ioReqCount = sizeof(parms);
	return PBHGetVolParmsSync(&block) == noErr && parms.vMServerAdr != 0;
}

OSErr fileops_drop_desktops(Str63 failed)
{
	static const struct
	{
		ConstStr255Param name;
		OSType creator;
	} files[] = {
		{ (ConstStr255Param)"\pDesktop DB", 'DMGR' },
		{ (ConstStr255Param)"\pDesktop DF", 'DMGR' },
		{ (ConstStr255Param)"\pDesktop", 'ERIK' },
	};
	OSErr result = noErr;

	for (short i = 1; ; i++)
	{
		Str63 name;
		HParamBlockRec volume;
		memset(&volume, 0, sizeof(volume));
		volume.volumeParam.ioNamePtr = name;
		volume.volumeParam.ioVolIndex = i;
		if (PBHGetVInfoSync(&volume) != noErr) break;

		short vref = volume.volumeParam.ioVRefNum;
		// locked by hardware or software
		if ((volume.volumeParam.ioVAtrb & 0x8080) || is_shared(vref)) continue;

		for (size_t f = 0; f < sizeof(files) / sizeof(files[0]); f++)
		{
			OSErr err = drop_desktop_file(vref, files[f].name, files[f].creator);
			if (err == noErr) continue;
			result = err;
			copy_name(failed, name);
		}
		FlushVol(NULL, vref);
	}
	return result;
}

static OSErr empty_folder(short vref, long dir, unsigned long* kept, int depth)
{
	struct level* here;
	OSErr err = new_level(&here, depth);
	if (err != noErr) return err;

	// the index only moves past what stays
	for (short i = 1; err == noErr; )
	{
		err = child(vref, dir, i, here);
		if (err == fnfErr)
		{
			err = noErr;
			break;
		}
		if (err != noErr) break;

		int is_folder = (here->info.hFileInfo.ioFlAttrib & ioDirMask) != 0;
		if (is_folder) err = empty_folder(vref, here->info.dirInfo.ioDrDirID, kept, depth + 1);
		if (err != noErr) break;

		err = FSpDelete(&here->from);
		if (err == fLckdErr || err == fBsyErr)
		{
			// a folder that stays only does so for what is still in it
			if (!is_folder) ++*kept;
			i++;
			err = noErr;
		}
	}

	free(here);
	return err;
}

OSErr fileops_empty_trash(unsigned long* kept)
{
	short vref;
	long dir;
	int found;

	*kept = 0;
	for (short i = 1; trash_folder(i, &vref, &dir, &found); i++)
	{
		if (!found) continue;

		OSErr err = empty_folder(vref, dir, kept, 0);
		FlushVol(NULL, vref);
		if (err != noErr) return err;
	}
	return noErr;
}

OSErr fileops_duplicate_name(short vref, long dir, ConstStr255Param original, Str63 name)
{
	return numbered_name(vref, dir, original, "copy", name);
}

int fileops_inside(const struct selection* folder, short vref, long dir)
{
	return folder->is_folder && vref == folder->item.vRefNum && is_inside(vref, dir, folder->number);
}

int fileops_in_trash(short vref, long dir)
{
	short trash_vref;
	long trash;
	return FindFolder(vref, kTrashFolderType, kDontCreateFolder, &trash_vref, &trash) == noErr
			&& trash_vref == vref && is_inside(vref, dir, trash);
}

OSErr fileops_room(short vref, unsigned long* block, unsigned long* free_blocks)
{
	HParamBlockRec volume;

	OSErr err = volume_info(vref, &volume);
	if (err != noErr) return err;
	*block = (unsigned long)volume.volumeParam.ioVAlBlkSiz;
	*free_blocks = (unsigned short)volume.volumeParam.ioVFrBlk;
	return noErr;
}

OSErr fileops_add_size(const struct selection* s, struct tally* t)
{
	return measure(&s->item, t, 0);
}

long fileops_contents(short vref, long dir, Str63* names, long room)
{
	// each disk keeps its own record of its desktop in these, as the Finder leaves them
	static const char* const desktop[] = { "\pDesktop", "\pDesktop DB", "\pDesktop DF" };
	long count = 0;

	for (short i = 1; i < 32767; i++)
	{
		CInfoPBRec info;
		Str63 name;

		memset(&info, 0, sizeof(info));
		info.hFileInfo.ioNamePtr = name;
		info.hFileInfo.ioVRefNum = vref;
		info.hFileInfo.ioDirID = dir;
		info.hFileInfo.ioFDirIndex = i;
		if (PBGetCatInfoSync(&info) != noErr) break;

		int skip = 0;
		for (size_t d = 0; dir == fsRtDirID && d < sizeof(desktop) / sizeof(desktop[0]); d++)
			skip |= EqualString(name, (ConstStr255Param)desktop[d], false, true);
		if (skip) continue;

		if (count < room) copy_name(names[count], name);
		count++;
	}
	return count;
}
