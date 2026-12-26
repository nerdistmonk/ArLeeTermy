#pragma once

#include "call.h"

#include <stddef.h>

/* The numbers "dial" knows, and the address each one is at. */

#define ROLODEX_MAX 100
#define ROLODEX_TEXT (ROLODEX_MAX * 32) // room for all of it as a file

struct card
{
	char number[CALL_DIGITS];
	unsigned char address[4];
};

struct rolodex
{
	int count;
	struct card cards[ROLODEX_MAX];
};

/* From the text of the file; lines that make no sense are passed over. */
void rolodex_read(struct rolodex* r, const char* text, size_t len);

/* Returns the length written to text, which has ROLODEX_TEXT bytes. */
size_t rolodex_write(const struct rolodex* r, char* text);

/* Returns the card's position, or -1. */
int rolodex_find(const struct rolodex* r, const char number[CALL_DIGITS]);

/* Adds a number that isn't there yet. Returns 0 if the rolodex is full. */
int rolodex_add(struct rolodex* r, const struct card* card);

void rolodex_remove(struct rolodex* r, int position);

/* Reads "192.168.1.20". Returns 0 if it isn't an address. */
int rolodex_address(const char* typed, unsigned char address[4]);
