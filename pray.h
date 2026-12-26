/* "pray": tells the disk's Desktop database about a program again. */

#pragma once

#include <Files.h>

/*
 * Registers where a program is, and its icons; *icons counts the kinds of file
 * it has an icon for. errNotProgram (see mem.h) if it isn't a program.
 */
OSErr pray_for(const FSSpec* program, int* icons);
