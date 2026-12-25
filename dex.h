/* "dex": lists what is in the shell's folder. */

#pragma once

#include "places.h"

#include <stddef.h>

// the listing is handed to write() in Mac Roman, with color and style codes
void dex_list(const struct place* here, int show_hidden, void (*write)(const char* s, size_t len));
