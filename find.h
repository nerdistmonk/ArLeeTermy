/* "find": searches names, in the shell's folder and everything inside it. */

#pragma once

#include "places.h"

#include <stddef.h>

/*
 * Lists every file, folder and disk with the term anywhere in its name, capitals
 * ignored, as it is found. Aliases are listed but never followed. Matches go to
 * write() in Mac Roman, with color and style codes. stopped() is asked now and
 * then; once it says yes, the search ends.
 */
void find_names(const struct place* here, const char* term, int show_hidden,
		void (*write)(const char* s, size_t len), int (*stopped)(void));
