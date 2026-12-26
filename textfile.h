/*
 * "ask", "tell" and "push": showing and writing text files. Only files of type
 * 'TEXT' are touched. Besides the Mac's errors, all of these can return
 * errFolder, errAlias (see filetype.h) or errNotText.
 */

#pragma once

#include "filetype.h"

enum { errNotText = 20 };

/* The file's size, if it is a text file and, when writing, not locked. */
OSErr textfile_check(const FSSpec* file, int writing, long* size);

/*
 * Gives the file to write() with "\r\n" line ends and no control codes but tabs.
 * *stopped says if cancelled() cut it short.
 */
OSErr textfile_show(const FSSpec* file, void (*write)(const char* s, size_t len),
		int (*cancelled)(void), int* stopped);

/* Adds the text as a new line at the end. */
OSErr textfile_append(const FSSpec* file, const char* text);

/* Replaces what is in the file with one line of text, or with "" empties it. */
OSErr textfile_replace(const FSSpec* file, const char* text);
