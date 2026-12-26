#include "filetype.h"

#include <Files.h>
#include <Finder.h>
#include <OSUtils.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>

// our own short list of public codes; the creators are ones a 68k Mac can have
static const struct
{
	const char* name;
	struct codes codes;
} common[COMMON_TYPES] = {
	{ "Text",        { 'TEXT', 'ttxt' } },
	{ "Web page",    { 'TEXT', 'MOSS' } },
	{ "PDF",         { 'PDF ', 'CARO' } },
	{ "Word",        { 'W6BN', 'MSWD' } },
	{ "Excel",       { 'XLS5', 'XCEL' } },
	{ "ClarisWorks", { 'CWWP', 'BOBO' } },
	{ "PICT",        { 'PICT', 'ttxt' } },
	{ "JPEG",        { 'JPEG', 'ogle' } },
	{ "GIF",         { 'GIFf', 'ogle' } },
	{ "PNG",         { 'PNGf', 'ogle' } },
	{ "BMP",         { 'BMPf', 'ogle' } },
	{ "QuickTime",   { 'MooV', 'TVOD' } },
	{ "MPEG",        { 'MPEG', 'TVOD' } },
	{ "AIFF",        { 'AIFF', 'TVOD' } },
	{ "WAV",         { 'WAVE', 'TVOD' } },
	{ "MP3",         { 'MPG3', 'TVOD' } },
	{ "MIDI",        { 'Midi', 'TVOD' } },
	{ "StuffIt",     { 'SIT!', 'SIT!' } },
	{ "Zip",         { 'ZIP ', 'ZIP ' } },
	{ "Disk Copy",   { 'dImg', 'dCpy' } },
};

static void code_text(OSType code, char text[5])
{
	for (int i = 0; i < 4; i++)
	{
		unsigned char c = (unsigned char)(code >> (24 - 8 * i));
		text[i] = c < ' ' || c == 127 ? '?' : (char)c;
	}
	text[4] = '\0';
}

void filetype_text(const struct codes* codes, char text[10])
{
	code_text(codes->type, text);
	text[4] = ' ';
	code_text(codes->creator, text + 5);
}

void filetype_list(void (*write)(const char* s, size_t len))
{
	// two columns, numbered downwards
	for (int row = 0; row < COMMON_TYPES / 2; row++)
	{
		for (int column = 0; column < 2; column++)
		{
			int i = row + column * COMMON_TYPES / 2;
			char codes[10], cell[48];

			filetype_text(&common[i].codes, codes);
			snprintf(cell, sizeof(cell), "  %2d %-12s %s%s", i + 1, common[i].name, codes,
					column == 0 ? "    " : "\r\n");
			write(cell, strlen(cell));
		}
	}
}

int filetype_common(long number, struct codes* codes)
{
	if (number < 1 || number > COMMON_TYPES) return 0;
	*codes = common[number - 1].codes;
	return 1;
}

int filetype_by_name(ConstStr255Param name, struct codes* codes)
{
	// the number in the list above, or 0 for a script of Termy's own
	static const struct
	{
		const char* ending;
		int number;
	} endings[] = {
		{ "txt", 1 }, { "text", 1 }, { "sarge", 0 }, { "htm", 2 }, { "html", 2 }, { "pdf", 3 },
		{ "doc", 4 }, { "xls", 5 }, { "cwk", 6 }, { "pict", 7 }, { "pct", 7 }, { "jpg", 8 },
		{ "jpeg", 8 }, { "gif", 9 }, { "png", 10 }, { "bmp", 11 }, { "mov", 12 }, { "mpg", 13 },
		{ "mpeg", 13 }, { "aif", 14 }, { "aiff", 14 }, { "wav", 15 }, { "mp3", 16 },
		{ "mid", 17 }, { "midi", 17 }, { "sit", 18 }, { "zip", 19 }, { "img", 20 },
	};

	int dot = name[0];
	while (dot > 0 && name[dot] != '.') dot--;
	if (dot <= 1) return 0;

	size_t len = (size_t)(name[0] - dot);
	for (size_t i = 0; i < sizeof(endings) / sizeof(endings[0]); i++)
	{
		if (strlen(endings[i].ending) != len
				|| strncasecmp(endings[i].ending, (const char*)&name[dot + 1], len) != 0)
			continue;

		if (endings[i].number != 0) return filetype_common(endings[i].number, codes);
		codes->type = 'TEXT';
		codes->creator = 'ArLT';
		return 1;
	}
	return 0;
}

static OSErr file_info(const FSSpec* file, CInfoPBRec* info, Str63 name)
{
	// the Desktop and the disks
	if (file->vRefNum == 0 || file->parID == fsRtParID) return errFolder;

	memcpy(name, file->name, file->name[0] + 1u);
	memset(info, 0, sizeof(*info));
	info->hFileInfo.ioNamePtr = name;
	info->hFileInfo.ioVRefNum = file->vRefNum;
	info->hFileInfo.ioDirID = file->parID;

	OSErr err = PBGetCatInfoSync(info);
	if (err != noErr) return err;
	if (info->hFileInfo.ioFlAttrib & ioDirMask) return errFolder;
	if (info->hFileInfo.ioFlFndrInfo.fdFlags & kIsAlias) return errAlias;
	return noErr;
}

OSErr filetype_get(const FSSpec* file, struct codes* codes)
{
	CInfoPBRec info;
	Str63 name;

	OSErr err = file_info(file, &info, name);
	if (err != noErr) return err;

	codes->type = info.hFileInfo.ioFlFndrInfo.fdType;
	codes->creator = info.hFileInfo.ioFlFndrInfo.fdCreator;
	return noErr;
}

// the Finder redraws a folder's icons when the folder has changed
static void touch_folder(short vref, long dir)
{
	CInfoPBRec info;
	Str63 name;

	memset(&info, 0, sizeof(info));
	info.dirInfo.ioNamePtr = name;
	info.dirInfo.ioVRefNum = vref;
	info.dirInfo.ioDrDirID = dir;
	info.dirInfo.ioFDirIndex = -1; // the folder itself
	if (PBGetCatInfoSync(&info) != noErr) return;

	unsigned long now;
	GetDateTime(&now);
	info.dirInfo.ioDrDirID = dir;
	info.dirInfo.ioDrMdDat = now;
	PBSetCatInfoSync(&info);
}

OSErr filetype_set(const FSSpec* file, const struct codes* codes)
{
	CInfoPBRec info;
	Str63 name;
	FInfo finder;

	OSErr err = file_info(file, &info, name);
	if (err == noErr) err = FSpGetFInfo(file, &finder);
	if (err != noErr) return err;

	finder.fdType = codes->type;
	finder.fdCreator = codes->creator;
	err = FSpSetFInfo(file, &finder);
	if (err != noErr) return err;

	touch_folder(file->vRefNum, file->parID);
	FlushVol(NULL, file->vRefNum);
	return noErr;
}

// ".jpg" and the like, without the dot; NULL if the name has none
static const char* extension(ConstStr255Param name, char ext[5])
{
	for (int dot = name[0]; dot > 1; dot--)
	{
		int len = name[0] - dot;
		if (name[dot] == ' ') break;
		if (name[dot] != '.') continue;
		if (len < 1 || len > 4) break;

		memcpy(ext, &name[dot + 1], (size_t)len);
		ext[len] = '\0';

		// two spellings of one kind
		static const char* same[][2] = {
			{ "jpeg", "jpg" }, { "tiff", "tif" }, { "html", "htm" },
			{ "midi", "mid" }, { "mpeg", "mpg" }, { "aif", "aiff" },
		};
		for (size_t i = 0; i < sizeof(same) / sizeof(same[0]); i++)
			if (strcasecmp(ext, same[i][0]) == 0) return same[i][1];
		return ext;
	}
	return NULL;
}

int filetype_extensions_differ(ConstStr255Param a, ConstStr255Param b)
{
	char a_text[5], b_text[5];
	const char* x = extension(a, a_text);
	const char* y = extension(b, b_text);

	return x != NULL && y != NULL && strcasecmp(x, y) != 0;
}
