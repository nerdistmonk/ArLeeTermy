#include "find.h"
#include "console.h"

#include <Events.h>
#include <Files.h>
#include <Finder.h>
#include <Folders.h>
#include <TextUtils.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 64 // of folders inside folders
#define PATH_ROOM 2048
#define CHECK_TICKS 15 // a quarter of a second

struct search
{
	const char* term;
	size_t term_len;
	int show_hidden;
	void (*write)(const char* s, size_t len);
	int (*stopped)(void);

	char path[PATH_ROOM]; // of the folder being searched, ending in ':'
	unsigned long found;
	unsigned long last_check;
	int stop;
	int skipped; // something was too deep, or memory ran out
};

static int matches(const struct search* s, ConstStr255Param name)
{
	if (s->term_len > 31) return 0; // longer than any name

	Str255 term, part;
	term[0] = part[0] = (unsigned char)s->term_len;
	memcpy(&term[1], s->term, s->term_len);

	for (size_t i = 0; i + s->term_len <= name[0]; i++)
	{
		memcpy(&part[1], &name[1 + i], s->term_len);
		if (EqualString(term, part, false, true)) return 1;
	}
	return 0;
}

// the folder's path, then the name in the style "dex" gives it
static void report(struct search* s, ConstStr255Param name, const char* style)
{
	char text[256];
	size_t len = name[0];

	// a few names hold control characters, the Finder's "Icon\r" for one
	for (size_t i = 0; i < len; i++)
		text[i] = name[i + 1] < ' ' ? '?' : (char)name[i + 1];
	text[len] = '\0';

	char line[PATH_ROOM + 300];
	int used = snprintf(line, sizeof(line), "%s%s%s\033[0m\r\n", s->path, style, text);
	if (used > 0) s->write(line, (size_t)used);
	s->found++;
}

static void check(struct search* s)
{
	if (TickCount() - s->last_check < CHECK_TICKS) return;

	s->last_check = TickCount();
	if (s->stopped()) s->stop = 1;
}

// the Desktop and Trash are hidden folders, but what is in them isn't hidden
static int is_desktop_or_trash(short vref, long dir)
{
	static const OSType types[] = { kDesktopFolderType, kTrashFolderType };

	for (size_t i = 0; i < sizeof(types) / sizeof(*types); i++)
	{
		short found_vref;
		long found_dir;
		if (FindFolder(vref, types[i], kDontCreateFolder, &found_vref, &found_dir) == noErr
				&& found_vref == vref && found_dir == dir)
			return 1;
	}
	return 0;
}

// kept off the stack, which is small and this goes deep
struct level
{
	CInfoPBRec info;
	Str255 name;
};

static void walk(struct search* s, short vref, long dir, int depth)
{
	struct level* here = depth < MAX_DEPTH ? malloc(sizeof(*here)) : NULL;
	if (here == NULL)
	{
		s->skipped = 1;
		return;
	}

	for (short i = 1; !s->stop; i++)
	{
		memset(&here->info, 0, sizeof(here->info));
		here->info.hFileInfo.ioNamePtr = here->name;
		here->info.hFileInfo.ioVRefNum = vref;
		here->info.hFileInfo.ioDirID = dir;
		here->info.hFileInfo.ioFDirIndex = i;
		if (PBGetCatInfoSync(&here->info) != noErr) break;

		check(s);

		int is_folder = (here->info.hFileInfo.ioFlAttrib & ioDirMask) != 0;
		unsigned short flags = is_folder ? here->info.dirInfo.ioDrUsrWds.frFlags
				: here->info.hFileInfo.ioFlFndrInfo.fdFlags;
		int hidden = !s->show_hidden && (flags & kIsInvisible) != 0;

		if (!hidden && matches(s, here->name))
		{
			const char* style = "";
			OSType type = here->info.hFileInfo.ioFlFndrInfo.fdType;

			if (!is_folder && (flags & kIsAlias)) style = name_style(NAME_ALIAS);
			else if (is_folder) style = name_style(NAME_FOLDER);
			else if (type == 'APPL' || type == 'FNDR') style = name_style(NAME_PROGRAM);
			report(s, here->name, style);
		}

		if (!is_folder) continue;

		long inside = here->info.dirInfo.ioDrDirID;
		if (hidden && !(dir == fsRtDirID && is_desktop_or_trash(vref, inside))) continue;

		size_t end = strlen(s->path);
		if (end + here->name[0] + 2 > sizeof(s->path))
		{
			s->skipped = 1;
			continue;
		}
		memcpy(s->path + end, &here->name[1], here->name[0]);
		strcpy(s->path + end + here->name[0], ":");
		walk(s, vref, inside, depth + 1);
		s->path[end] = '\0';
	}

	free(here);
}

static void write_text(struct search* s, const char* text)
{
	s->write(text, strlen(text));
}

void find_names(const struct place* here, const char* term, int show_hidden,
		void (*write)(const char* s, size_t len), int (*stopped)(void))
{
	struct search* s = calloc(1, sizeof(*s));
	if (s == NULL)
	{
		static const char message[] = "find: not enough memory\r\n";
		write(message, sizeof(message) - 1);
		return;
	}

	s->term = term;
	s->term_len = strlen(term);
	s->show_hidden = show_hidden;
	s->write = write;
	s->stopped = stopped;
	s->last_check = TickCount();

	if (here->vref != 0)
	{
		// a disk's path already ends in a colon
		if (place_path(here, s->path, sizeof(s->path) - 1))
		{
			if (s->path[strlen(s->path) - 1] != ':') strcat(s->path, ":");
			walk(s, here->vref, here->dir, 0);
		}
		else s->skipped = 1;
	}
	else
	{
		// from the Desktop: every disk, which takes in each one's desktop and Trash
		for (short i = 1; !s->stop; i++)
		{
			Str255 name;
			HParamBlockRec block;
			memset(&block, 0, sizeof(block));
			block.volumeParam.ioNamePtr = name;
			block.volumeParam.ioVolIndex = i;
			if (PBHGetVInfoSync(&block) != noErr) break;

			s->path[0] = '\0';
			if (matches(s, name)) report(s, name, name_style(NAME_FOLDER));

			memcpy(s->path, &name[1], name[0]);
			strcpy(s->path + name[0], ":");
			walk(s, block.volumeParam.ioVRefNum, fsRtDirID, 0);
		}
	}

	if (s->skipped) write_text(s, "find: some folders could not be searched\r\n");

	char total[48];
	if (s->stop) snprintf(total, sizeof(total), "Stopped, %lu found so far\r\n", s->found);
	else if (s->found == 0) snprintf(total, sizeof(total), "Nothing found\r\n");
	else snprintf(total, sizeof(total), "%lu found\r\n", s->found);
	write_text(s, total);

	free(s);
}
