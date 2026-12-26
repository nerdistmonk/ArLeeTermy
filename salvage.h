/*
 * Picking what is still good out of a damaged file. Nothing here trusts what it
 * reads; the Mac's own Resource Manager can crash on a broken file.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

struct salvaged
{
	uint32_t type;
	int16_t id;
	uint8_t attributes;
	unsigned char name[256]; // length first; empty if none, or unreadable
	uint32_t at, length; // where its contents are in the fork
};

/* Reads len bytes at an offset of a resource fork. Returns 0 if it can't. */
typedef int (*salvage_read)(void* from, uint32_t at, void* buffer, uint32_t len);

/* Returns 0 to stop. */
typedef int (*salvage_found)(void* to, const struct salvaged* resource);

/*
 * Calls found for each resource the map still points to properly, at most
 * SALVAGE_MOST times; *lost counts listed ones that could not be followed.
 * Returns 0 if there is no usable map.
 */
#define SALVAGE_MOST 2700

int salvage_resources(salvage_read read, void* from, uint32_t fork_length,
		salvage_found found, void* to, long* lost);

/* Is this a byte of Mac Roman text? */
int salvage_is_text(unsigned char c);

/*
 * Picks the readable stretches out of damaged data, one piece after another.
 * Zero the struct first. A stretch counts if it opens with eight bytes of text,
 * nearly all of them plain ASCII; each is put on its own line. A piece that is
 * over a quarter high bytes is taken not to be writing at all.
 */
#define SALVAGE_RUN 8

struct salvage_text
{
	unsigned char held[SALVAGE_RUN];
	int length; // of the stretch so far, up to SALVAGE_RUN
	int any; // something has been written
};

/* out needs room for 2 * len + SALVAGE_RUN bytes; returns how many were put there. */
size_t salvage_text(struct salvage_text* s, const unsigned char* data, size_t len,
		unsigned char* out);
