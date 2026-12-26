#include "telexhead.h"

#include <stdio.h>
#include <string.h>

// numbers go high byte first
static unsigned char* put(unsigned char* to, uint32_t value, int bytes)
{
	while (bytes-- > 0) *to++ = (unsigned char)(value >> (8 * bytes));
	return to;
}

static uint32_t get(const unsigned char** from, int bytes)
{
	uint32_t value = 0;
	while (bytes-- > 0) value = value << 8 | *(*from)++;
	return value;
}

size_t telex_pack(const struct telex_header* h, unsigned char to[TELEX_HEADER_MAX])
{
	size_t len = strlen(h->name);
	unsigned char* p = to;

	if (len > TELEX_NAME_MAX) len = TELEX_NAME_MAX;
	p = put(p, h->type, 4);
	p = put(p, h->creator, 4);
	p = put(p, h->flags, 2);
	p = put(p, h->created, 4);
	p = put(p, h->modified, 4);
	p = put(p, h->data, 4);
	p = put(p, h->resource, 4);
	*p++ = (unsigned char)len;
	memcpy(p, h->name, len);
	return (size_t)(p - to) + len;
}

int telex_unpack(struct telex_header* h, const unsigned char* from, size_t len)
{
	const unsigned char* p = from;

	if (len < 28) return 0;
	h->type = get(&p, 4);
	h->creator = get(&p, 4);
	h->flags = (uint16_t)get(&p, 2);
	h->created = get(&p, 4);
	h->modified = get(&p, 4);
	h->data = get(&p, 4);
	h->resource = get(&p, 4);

	size_t name = *p++;
	if (name == 0 || name > TELEX_NAME_MAX || len != 27 + name) return 0;
	// a Mac fork can't reach 2GB
	if (h->data > INT32_MAX || h->resource > INT32_MAX) return 0;
	// a colon would name another folder, and a dot first is for drivers
	if (p[0] == '.' || memchr(p, ':', name) != NULL || memchr(p, '\0', name) != NULL) return 0;

	memcpy(h->name, p, name);
	h->name[name] = '\0';
	return 1;
}

void telex_name(char to[TELEX_NAME_MAX + 1], const char* name, int copy)
{
	char number[16] = "";

	if (copy > 1) snprintf(number, sizeof(number), " %d", copy);
	int room = TELEX_NAME_MAX - (int)strlen(number);
	snprintf(to, TELEX_NAME_MAX + 1, "%.*s%s", room, name, number);
}
