#pragma once

#include <stddef.h>
#include <stdint.h>

/* What "telex" says about a file before sending it. */

#define TELEX_NAME_MAX 31
#define TELEX_HEADER_MAX (26 + 1 + TELEX_NAME_MAX)

struct telex_header
{
	uint32_t type, creator;
	uint16_t flags; // the Finder's
	uint32_t created, modified;
	uint32_t data, resource; // the length of each fork
	char name[TELEX_NAME_MAX + 1]; // Mac Roman
};

/* Returns the bytes used of "to". */
size_t telex_pack(const struct telex_header* h, unsigned char to[TELEX_HEADER_MAX]);

/* For what arrived: returns 0 if it isn't a header with a usable name. */
int telex_unpack(struct telex_header* h, const unsigned char* from, size_t len);

/* The name, with a number after it if "copy" is above 1, still short enough. */
void telex_name(char to[TELEX_NAME_MAX + 1], const char* name, int copy);
