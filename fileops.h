/* Renaming, moving and copying files and folders. None of these replace anything. */

#pragma once

#include "places.h"

// an item picked with "select"
struct selection
{
	int held;
	int is_folder;
	long number; // the disk's number for it, to tell it from a namesake
	FSSpec item;
};

/* Picks an item. Returns 0 for what must stay put: disks and the Mac's own folders. */
int selection_take(struct selection* s, const FSSpec* item);

/* Is the item still where it was picked? */
int selection_is_there(const struct selection* s);

OSErr fileops_rename(struct selection* s, const char* name);

/*
 * The folder that "move" and "copy" put things in. Every disk has its own Desktop
 * and Trash, so those mean the ones on the item's disk, as in the Finder.
 */
OSErr fileops_destination(const struct selection* s, const struct place* where, short* vref, long* dir);

/* Moves within one disk. */
OSErr fileops_move(struct selection* s, long dir);

/* Makes an alias of the item in a folder, named as the Finder would. *made is the alias. */
OSErr fileops_alias(const struct selection* s, short vref, long dir, FSSpec* made);

enum
{
	errCopyDiffers = 1, // the copy did not match, so the original was left alone
	errOriginalLeft = 2, // copied and checked, but the original would not all go
	errAlreadyTrashed = 3
};

// what is inside a selection
struct tally
{
	unsigned long items; // in a folder, at any depth
	unsigned long block, blocks; // the size of a disk's block, and how many are filled
	int open; // a file is in use
	Str63 locked; // the first locked file, if any
};

OSErr fileops_examine(const struct selection* s, struct tally* t);

/* Puts the item in its disk's Trash. */
OSErr fileops_trash(struct selection* s);

/* Removes the item for good, but no locked file. */
OSErr fileops_destroy(const struct selection* s);

/* How many items are in the Trash of every disk, and their bytes if wanted. */
OSErr fileops_trash_count(unsigned long* items, unsigned long* bytes);

/* Empties them. Locked and open files stay; *kept counts them. */
OSErr fileops_empty_trash(unsigned long* kept);

/*
 * Moves the Desktop files of every local, unlocked disk to its Trash, so that the
 * next startup makes new ones. Carries on past a disk that fails, naming the
 * last such one in failed.
 */
OSErr fileops_drop_desktops(Str63 failed);

/*
 * Copies a file, or a folder with everything in it, to any disk, if there is
 * room. *partial says whether an unfinished folder was left behind.
 */
OSErr fileops_copy(const struct selection* s, short vref, long dir, int* partial);

/* The same under another name. */
OSErr fileops_copy_as(const struct selection* s, short vref, long dir, ConstStr255Param name, int* partial);

/* The Finder's name for a copy made beside its original: "Name copy", "Name copy 1"... */
OSErr fileops_duplicate_name(short vref, long dir, ConstStr255Param original, Str63 name);

/* Is this folder of the disk the folder picked, or somewhere inside it? */
int fileops_inside(const struct selection* folder, short vref, long dir);

/* Is this folder a disk's Trash, or somewhere inside it? */
int fileops_in_trash(short vref, long dir);

/* A disk's block size and how many are free. */
OSErr fileops_room(short vref, unsigned long* block, unsigned long* free_blocks);

/* Adds what the item would fill, in blocks of t->block bytes, to the tally. */
OSErr fileops_add_size(const struct selection* s, struct tally* t);

/*
 * The names of everything in a folder, hidden items too, but not a disk's desktop
 * files; as many as there is room for. Returns how many there are.
 */
long fileops_contents(short vref, long dir, Str63* names, long room);

/* To another disk: copies, checks the copy byte for byte, then removes the original. */
OSErr fileops_move_across(struct selection* s, short vref, long dir, int* partial);
