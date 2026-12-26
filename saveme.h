/* "saveme": rescues what it can from a damaged file into new files beside it. */

#pragma once

#include <Files.h>

struct rescue
{
	Str31 text, copy; // the files made; empty if not made
	long pieces, lost; // resources saved and not
	int unreadable; // the disk could not give up some of the file
};

/*
 * The original is only read, and nothing is replaced. Gives errFolder or
 * errAlias (see filetype.h) for what isn't a file.
 */
OSErr saveme_rescue(const FSSpec* file, struct rescue* r);
