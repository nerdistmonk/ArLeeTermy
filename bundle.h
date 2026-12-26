/* A program's 'BNDL' resource: which 'FREF' and icon resources belong to it. */

#pragma once

#include <stddef.h>
#include <stdint.h>

/*
 * Pair number n listed under a type: the program's own number for it, and the
 * resource's ID. Returns 0 if there is no such pair. Never reads past len.
 */
int bundle_pair(const unsigned char* bundle, size_t len, uint32_t type, size_t n,
		int16_t* local, int16_t* id);
