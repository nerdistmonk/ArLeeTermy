#include "saveme.h"
#include "filetype.h"
#include "salvage.h"

#include <Errors.h>
#include <Finder.h>
#include <MacMemory.h>
#include <Resources.h>
#include <Script.h>

#include <string.h>

// the disk is asked for this much at a time, so one bad block costs no more
#define BLOCK 512

// "name" with an ending, cut to fit
static OSErr beside(const FSSpec* file, const char* ending, FSSpec* made)
{
	Str63 name;
	size_t len = file->name[0], more = strlen(ending);

	if (len > 31 - more) len = 31 - more;
	memcpy(&name[1], &file->name[1], len);
	memcpy(&name[1 + len], ending, more);
	name[0] = (unsigned char)(len + more);

	OSErr err = FSMakeFSSpec(file->vRefNum, file->parID, name, made);
	if (err == noErr) return dupFNErr;
	return err == fnfErr ? noErr : err;
}

// reads a block of the data fork, as zeroes if the disk can't
static long read_block(short in, long at, long size, unsigned char* block, int* unreadable)
{
	long count = size - at < BLOCK ? size - at : BLOCK;
	long got = count;

	if (SetFPos(in, fsFromStart, at) != noErr || FSRead(in, &got, block) != noErr || got != count)
	{
		memset(block, 0, BLOCK);
		*unreadable = 1;
	}
	return count;
}

static OSErr put(short out, const void* data, long len)
{
	return len > 0 ? FSWrite(out, &len, data) : noErr;
}

// the readable text of the data fork, in a new file
static OSErr save_text(const FSSpec* file, short in, long size, struct rescue* r)
{
	unsigned char block[BLOCK], out[2 * BLOCK + SALVAGE_RUN];
	struct salvage_text picked;
	int whole = 1;
	FSSpec made;
	short ref;

	// data that is all text is kept just as it is
	for (long at = 0; at < size && whole; at += BLOCK)
	{
		long count = read_block(in, at, size, block, &r->unreadable);
		for (long i = 0; i < count; i++)
			if (!salvage_is_text(block[i])) whole = 0;
	}

	memset(&picked, 0, sizeof(picked));
	int opened = 0;
	OSErr err = noErr;

	for (long at = 0; at < size && err == noErr; at += BLOCK)
	{
		long count = read_block(in, at, size, block, &r->unreadable);
		const unsigned char* from = block;
		long n = count;
		if (!whole)
		{
			n = (long)salvage_text(&picked, block, (size_t)count, out);
			from = out;
		}
		if (n == 0) continue;

		// the file is made only once there is something for it
		if (!opened)
		{
			err = beside(file, ".txt", &made);
			if (err == noErr) err = FSpCreate(&made, 'ttxt', 'TEXT', smSystemScript);
			if (err != noErr) return err;
			err = FSpOpenDF(&made, fsWrPerm, &ref);
			if (err != noErr)
			{
				FSpDelete(&made);
				return err;
			}
			opened = 1;
		}
		err = put(ref, from, n);
	}
	if (!opened) return err;

	OSErr closed = FSClose(ref);
	if (err == noErr) err = closed;
	if (err != noErr) FSpDelete(&made);
	else memcpy(r->text, made.name, made.name[0] + 1u);
	return err;
}

static int read_fork(void* from, uint32_t at, void* buffer, uint32_t len)
{
	short ref = *(short*)from;
	long count = (long)len;

	return len == 0 || (SetFPos(ref, fsFromStart, (long)at) == noErr
			&& FSRead(ref, &count, buffer) == noErr && count == (long)len);
}

struct copying
{
	short in, out; // the damaged fork, and the new resource file
	struct rescue* r;
	OSErr err;
};

static int is_taken(const struct salvaged* s)
{
	SetResLoad(false);
	Handle h = Get1Resource(s->type, s->id);
	SetResLoad(true);
	if (h == NULL) return 0;
	ReleaseResource(h);
	return 1;
}

static int keep(void* to, const struct salvaged* s)
{
	struct copying* c = to;
	Handle h = is_taken(s) ? NULL : NewHandle((Size)s->length);

	if (h != NULL)
	{
		HLock(h);
		int got = read_fork(&c->in, s->at, *h, s->length);
		HUnlock(h);
		if (!got)
		{
			c->r->unreadable = 1;
			DisposeHandle(h);
			h = NULL;
		}
	}
	if (h == NULL)
	{
		c->r->lost++;
		return 1;
	}

	AddResource(h, s->type, s->id, s->name);
	c->err = ResError();
	if (c->err != noErr)
	{
		DisposeHandle(h);
		return 0;
	}
	WriteResource(h);
	c->err = ResError();
	if (c->err == noErr)
	{
		// set after writing, or a protected one could not be written
		SetResAttrs(h, (short)(s->attributes & 0x7D));
		SetResFileAttrs(c->out, (short)(GetResFileAttrs(c->out) | mapChanged));
		UpdateResFile(c->out);
		c->err = ResError();
	}
	ReleaseResource(h);
	if (c->err != noErr) return 0;
	c->r->pieces++;
	return 1;
}

static OSErr copy_data(const FSSpec* to, short in, long size, struct rescue* r)
{
	unsigned char block[BLOCK];
	short out;

	OSErr err = FSpOpenDF(to, fsWrPerm, &out);
	if (err != noErr) return err;
	for (long at = 0; at < size && err == noErr; at += BLOCK)
		err = put(out, block, read_block(in, at, size, block, &r->unreadable));
	OSErr closed = FSClose(out);
	return err != noErr ? err : closed;
}

// a new file of the same kind, holding the data and every whole resource
static OSErr save_copy(const FSSpec* file, const FInfo* info, short data, long data_size,
		struct rescue* r)
{
	struct copying c = { 0, 0, r, noErr };
	long fork_size, lost = 0;
	FSSpec made;

	// a file with no resource fork has nothing here to save
	if (FSpOpenRF(file, fsRdPerm, &c.in) != noErr) return noErr;
	OSErr err = GetEOF(c.in, &fork_size);
	if (err != noErr || fork_size <= 0)
	{
		FSClose(c.in);
		return err;
	}

	err = beside(file, " saved", &made);
	if (err == noErr)
	{
		FSpCreateResFile(&made, info->fdCreator, info->fdType, smSystemScript);
		err = ResError();
	}
	if (err != noErr)
	{
		FSClose(c.in);
		return err;
	}

	short old = CurResFile();
	c.out = FSpOpenResFile(&made, fsRdWrPerm);
	if (c.out == -1) err = ResError();
	else
	{
		if (!salvage_resources(read_fork, &c.in, (uint32_t)fork_size, keep, &c, &lost))
			lost++;
		r->lost += lost;
		err = c.err;
		CloseResFile(c.out);
		if (err == noErr) err = ResError();
	}
	UseResFile(old);
	FSClose(c.in);

	if (err == noErr && r->pieces > 0)
	{
		if (data_size > 0) err = copy_data(&made, data, data_size, r);
		FInfo finder;
		if (err == noErr && FSpGetFInfo(&made, &finder) == noErr)
		{
			// so that the Finder reads its icons
			finder.fdFlags |= info->fdFlags & kHasBundle;
			err = FSpSetFInfo(&made, &finder);
		}
	}

	if (err != noErr || r->pieces == 0) FSpDelete(&made);
	else memcpy(r->copy, made.name, made.name[0] + 1u);
	return err;
}

// would its data be code rather than writing?
static int is_program(OSType type)
{
	return type == 'APPL' || type == 'FNDR' || type == 'appe' || type == 'cdev'
			|| type == 'INIT' || type == 'RDEV';
}

OSErr saveme_rescue(const FSSpec* file, struct rescue* r)
{
	struct codes codes;
	FInfo info;
	short data;
	long size;

	memset(r, 0, sizeof(*r));
	OSErr err = filetype_get(file, &codes);
	if (err == noErr) err = FSpGetFInfo(file, &info);
	if (err == noErr) err = FSpOpenDF(file, fsRdPerm, &data);
	if (err != noErr) return err;

	err = GetEOF(data, &size);
	if (err == noErr && !is_program(info.fdType)) err = save_text(file, data, size, r);
	if (err == noErr) err = save_copy(file, &info, data, size, r);

	FSClose(data);
	FlushVol(NULL, file->vRefNum);
	return err;
}
