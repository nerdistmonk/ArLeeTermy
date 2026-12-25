/* Where the shell is, among the Mac's disks and folders. */

#pragma once

#include <Files.h>

#include <stddef.h>

// vref 0 is the Desktop, which holds the disks
struct place
{
	short vref;
	long dir;
};

enum { PLACE_OK, PLACE_NOT_FOUND, PLACE_NOT_FOLDER };

/*
 * Follows what was typed after "go", a Mac Roman string. Nothing means the
 * Desktop. *here only changes if the result is PLACE_OK.
 */
int place_go(struct place* here, const char* where);

/*
 * The file or folder that "start" names, found the way "go" finds folders, a
 * file here coming before a disk. item->vRefNum is 0 for the Desktop.
 */
int place_item(const struct place* here, const char* where, FSSpec* item);

/* The folder's name, for the prompt. Goes back to the Desktop if it is gone. */
void place_name(struct place* here, char* name, size_t size);

/* The full Mac path. Returns 0 if it does not fit or the folder is gone. */
int place_path(const struct place* here, char* path, size_t size);
