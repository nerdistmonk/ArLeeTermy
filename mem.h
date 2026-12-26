/* How much memory the Mac gives a program when it opens, as set by Get Info. */

#pragma once

#include <Files.h>

// in bytes
struct memory_setting
{
	long preferred, minimum;
	long maker_preferred, maker_minimum; // as the program came
};

enum
{
	errNotProgram = 10,
	errNoSetting = 11,
	errRunning = 12
};

OSErr memory_read(const FSSpec* item, struct memory_setting* m);

/* Can it be changed now? Not while it runs, or if it or its disk is locked. */
OSErr memory_may_change(const FSSpec* item);

/* Sets both the preferred and minimum sizes, keeping the maker's to go back to. */
OSErr memory_write(const FSSpec* item, long bytes);
