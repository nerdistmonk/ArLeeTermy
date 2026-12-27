/*
 * Linux files as "telex" sends them, and Mac files as they are kept on Linux:
 * names and text in Mac Roman, endings turned into type and creator codes, and
 * MacBinary for anything with a resource fork.
 */

#pragma once

#include "telexhead.h"

#include <stddef.h>
#include <stdint.h>

#define FILE_BIGGEST (256UL * 1024 * 1024)

/* Sets up the character tables. Returns 0 if this system can't convert Mac Roman. */
int files_start(void);

/* The UTF-8 for one Mac Roman byte of 128 or more. */
const char* mac_utf8(unsigned char c);

/* UTF-8 to Mac Roman, with '?' for what it lacks. Returns the length. */
size_t to_mac(char* to, const char* from, size_t len, int* lost);

struct transfer
{
	struct telex_header header;
	uint8_t* bytes; // the data fork, then the resource fork
};

/* Reads a file to send. Returns NULL, or why it can't be sent. */
const char* file_load(const char* path, struct transfer* t, int* lost);

/*
 * Saves a received file in the current folder under a name nothing there has,
 * and puts that name in "name". Returns NULL, or why it couldn't.
 */
const char* file_save(const struct transfer* t, char* name, size_t room);

void file_drop(struct transfer* t);
