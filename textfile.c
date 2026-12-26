#include "textfile.h"

#include <string.h>

#define CHUNK 1024

OSErr textfile_check(const FSSpec* file, int writing, long* size)
{
	struct codes codes;

	OSErr err = filetype_get(file, &codes);
	if (err != noErr) return err;
	if (codes.type != 'TEXT') return errNotText;

	CInfoPBRec info;
	Str63 name;

	memset(&info, 0, sizeof(info));
	memcpy(name, file->name, file->name[0] + 1u);
	info.hFileInfo.ioNamePtr = name;
	info.hFileInfo.ioVRefNum = file->vRefNum;
	info.hFileInfo.ioDirID = file->parID;
	err = PBGetCatInfoSync(&info);
	if (err != noErr) return err;

	if (writing && (info.hFileInfo.ioFlAttrib & 0x01)) return fLckdErr;
	if (writing)
	{
		// better to hear that another program holds it before asking anything
		short ref;
		err = FSpOpenDF(file, fsRdWrPerm, &ref);
		if (err != noErr) return err;
		FSClose(ref);
	}
	*size = info.hFileInfo.ioFlLgLen;
	return noErr;
}

OSErr textfile_show(const FSSpec* file, void (*write)(const char* s, size_t len),
		int (*cancelled)(void), int* stopped)
{
	static char in[CHUNK], out[2 * CHUNK];
	long size;
	short ref;

	*stopped = 0;
	OSErr err = textfile_check(file, 0, &size);
	if (err == noErr) err = FSpOpenDF(file, fsRdPerm, &ref);
	if (err != noErr) return err;

	int after_cr = 0;
	int line_open = 0;
	while (size > 0)
	{
		if (cancelled())
		{
			*stopped = 1;
			break;
		}

		long count = size < CHUNK ? size : CHUNK;
		err = FSRead(ref, &count, in);
		if (err != noErr && err != eofErr) break;
		err = noErr;
		if (count <= 0) break;
		size -= count;

		size_t used = 0;
		for (long i = 0; i < count; i++)
		{
			unsigned char c = (unsigned char)in[i];
			// the second half of a PC's line end
			int skip = c == '\n' && after_cr;
			after_cr = c == '\r';
			if (skip) continue;

			line_open = c != '\r' && c != '\n';
			if (!line_open)
			{
				out[used++] = '\r';
				out[used++] = '\n';
			}
			else out[used++] = (c < ' ' && c != '\t') || c == 127 ? '?' : (char)c;
		}
		write(out, used);
	}

	if (line_open) write("\r\n", 2);
	FSClose(ref);
	return err;
}

static OSErr write_at(short ref, long where, const char* s, long count)
{
	if (count == 0) return noErr;

	OSErr err = SetFPos(ref, fsFromStart, where);
	if (err == noErr) err = FSWrite(ref, &count, s);
	return err;
}

OSErr textfile_append(const FSSpec* file, const char* text)
{
	long size;
	short ref;

	OSErr err = textfile_check(file, 1, &size);
	if (err == noErr) err = FSpOpenDF(file, fsRdWrPerm, &ref);
	if (err != noErr) return err;

	// end the line as the file's last one ends, the Mac's way if it has none
	char tail[2] = { 0, 0 };
	long count = size < 2 ? size : 2;
	if (count > 0)
	{
		err = SetFPos(ref, fsFromStart, size - count);
		if (err == noErr) err = FSRead(ref, &count, tail + 2 - count);
	}
	const char* end = tail[1] != '\n' ? "\r" : tail[0] == '\r' ? "\r\n" : "\n";
	int unfinished = size > 0 && tail[1] != '\r' && tail[1] != '\n';

	long at = size;
	long len = (long)strlen(text);
	long end_len = (long)strlen(end);

	if (err == noErr && unfinished)
	{
		err = write_at(ref, at, end, end_len);
		at += end_len;
	}
	if (err == noErr) err = write_at(ref, at, text, len);
	if (err == noErr) err = write_at(ref, at + len, end, end_len);

	// no half lines
	if (err != noErr) SetEOF(ref, size);

	OSErr closed = FSClose(ref);
	if (err == noErr) err = closed;
	if (err == noErr) err = FlushVol(NULL, file->vRefNum);
	return err;
}

OSErr textfile_replace(const FSSpec* file, const char* text)
{
	long size;
	short ref;

	OSErr err = textfile_check(file, 1, &size);
	if (err == noErr) err = FSpOpenDF(file, fsRdWrPerm, &ref);
	if (err != noErr) return err;

	long len = (long)strlen(text);
	long total = len > 0 ? len + 1 : 0;

	// make room first, so that a full disk leaves the old text alone
	if (total > size)
	{
		err = SetEOF(ref, total);
		if (err != noErr) SetEOF(ref, size);
	}
	if (err == noErr && len > 0) err = write_at(ref, 0, text, len);
	if (err == noErr && len > 0) err = write_at(ref, len, "\r", 1);
	if (err == noErr) err = SetEOF(ref, total);

	OSErr closed = FSClose(ref);
	if (err == noErr) err = closed;
	if (err == noErr) err = FlushVol(NULL, file->vRefNum);
	return err;
}
