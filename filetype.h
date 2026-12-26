/* "type": a file's type code (what it is) and creator code (what opens it). */

#pragma once

#include <Files.h>

#include <stddef.h>

#define COMMON_TYPES 20

struct codes
{
	OSType type, creator;
};

/* The common codes, numbered from 1, written to write() in Mac Roman. */
void filetype_list(void (*write)(const char* s, size_t len));

/* The codes at that number in the list. Returns 0 if there is no such number. */
int filetype_common(long number, struct codes* codes);

/* The codes for the ending of a name, as "bless" reads it. Returns 0 if unknown. */
int filetype_by_name(ConstStr255Param name, struct codes* codes);

/*
 * The codes of a file. Folders and disks have none (errFolder), and aliases are
 * left alone (errAlias).
 */
enum { errFolder = 10, errAlias = 11 };

OSErr filetype_get(const FSSpec* file, struct codes* codes);

/* Changes only the labels; what is in the file is not touched. */
OSErr filetype_set(const FSSpec* file, const struct codes* codes);

/* "TEXT ttxt", for printing. */
void filetype_text(const struct codes* codes, char text[10]);

/* Do both names end in an extension, and do those look like different kinds? */
int filetype_extensions_differ(ConstStr255Param a, ConstStr255Param b);
