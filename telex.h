#pragma once

#include <Files.h>

#include <stddef.h>

#include "telexhead.h"

/*
 * The file end of "telex": one file at a time, being sent or received, both
 * forks of it. ccs.c moves the bytes.
 */

/* Opens a file to send, and fills in what to say about it. */
OSErr telex_open(const FSSpec* file, unsigned char header[TELEX_HEADER_MAX], size_t* len);

/* The next bytes to send; 0 once all have been, or an error below 0. */
long telex_read(void* to, long room);

/*
 * Makes a file for what is coming, in the Telex folder on the Desktop, under a
 * name nothing there has yet.
 */
OSErr telex_create(const unsigned char* header, size_t len);

OSErr telex_write(const void* from, long len);

/* The sender says that was all. Fails if it wasn't. */
OSErr telex_finish(void);

/* Stops. A file not yet finished is removed. */
void telex_close(void);

/* The name of the last file opened or created, and its bytes. */
const char* telex_file_name(void);
unsigned long telex_size(void);
