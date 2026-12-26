#include "rolodex.h"

#include <stdio.h>
#include <string.h>

int rolodex_address(const char* typed, unsigned char address[4])
{
	for (int part = 0; part < 4; part++)
	{
		unsigned value = 0;
		int digits = 0;

		while (*typed >= '0' && *typed <= '9' && digits < 3)
		{
			value = value * 10 + (unsigned)(*typed++ - '0');
			digits++;
		}
		if (digits == 0 || value > 255 || *typed != (part < 3 ? '.' : '\0')) return 0;
		address[part] = (unsigned char)value;
		if (part < 3) typed++;
	}
	return 1;
}

int rolodex_find(const struct rolodex* r, const char number[CALL_DIGITS])
{
	for (int i = 0; i < r->count; i++)
		if (memcmp(r->cards[i].number, number, CALL_DIGITS) == 0) return i;
	return -1;
}

int rolodex_add(struct rolodex* r, const struct card* card)
{
	if (r->count >= ROLODEX_MAX) return 0;
	r->cards[r->count++] = *card;
	return 1;
}

void rolodex_remove(struct rolodex* r, int position)
{
	if (position < 0 || position >= r->count) return;
	r->count--;
	memmove(&r->cards[position], &r->cards[position + 1],
			(size_t)(r->count - position) * sizeof(r->cards[0]));
}

// a line is a number, a space and an address
static void read_line(struct rolodex* r, char* line)
{
	struct card card;
	char* space = strchr(line, ' ');

	if (space == NULL) return;
	*space = '\0';
	if (!call_number(line, card.number) || !rolodex_address(space + 1, card.address)) return;
	if (rolodex_find(r, card.number) < 0) rolodex_add(r, &card);
}

void rolodex_read(struct rolodex* r, const char* text, size_t len)
{
	char line[32];
	size_t n = 0;

	r->count = 0;
	for (size_t i = 0; i <= len; i++)
	{
		if (i < len && text[i] != '\r' && text[i] != '\n')
		{
			// a line too long to be a card stays too long
			if (n < sizeof(line)) line[n++] = text[i];
			continue;
		}
		if (n < sizeof(line))
		{
			line[n] = '\0';
			read_line(r, line);
		}
		n = 0;
	}
}

size_t rolodex_write(const struct rolodex* r, char* text)
{
	size_t len = 0;

	for (int i = 0; i < r->count; i++)
	{
		const struct card* c = &r->cards[i];
		len += (size_t)snprintf(text + len, ROLODEX_TEXT - len, "%.7s %u.%u.%u.%u\r", c->number,
				c->address[0], c->address[1], c->address[2], c->address[3]);
	}
	return len;
}
