/* "dex": lists what is in the shell's folder. */

#pragma once

#include "places.h"

#include <stddef.h>

// the listing is handed to write() in Mac Roman, with color and style codes
void dex_list(const struct place* here, int show_hidden, void (*write)(const char* s, size_t len));

enum dex_want
{
	DEX_ALL,
	DEX_NO_DISKS,
	DEX_FOLDERS, // disks and aliases of folders included
	DEX_FILES
};

/*
 * Looks among the names "dex" would list for those starting with "start",
 * ignoring capitals. Returns how many there are and copies one to found: number
 * "pick" in dex's order, counting round from either end.
 */
long dex_match(const struct place* here, int show_hidden, enum dex_want want,
		ConstStr255Param start, long pick, Str31 found);
