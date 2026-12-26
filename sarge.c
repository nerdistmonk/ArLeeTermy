#include "sarge.h"

#include <ctype.h>
#include <string.h>
#include <strings.h>

static int is_space(char c)
{
	return c == ' ' || c == '\t' || c == '\0';
}

// the line at *pos, trimmed; *pos moves past it and its end
static void next(const char* text, size_t len, size_t* pos, size_t* start, size_t* length)
{
	size_t from = *pos;
	size_t to = from;
	while (to < len && text[to] != '\r' && text[to] != '\n') to++;

	*pos = to;
	if (*pos < len && text[(*pos)++] == '\r' && *pos < len && text[*pos] == '\n') (*pos)++;

	while (from < to && is_space(text[from])) from++;
	while (to > from && is_space(text[to - 1])) to--;
	*start = from;
	*length = to - from;
}

int sarge_begins(const char* text, size_t len)
{
	size_t pos = 0, start, length;

	if (len == 0) return 0;
	next(text, len, &pos, &start, &length);
	return length == 6 && strncasecmp(text + start, "$sarge", 6) == 0;
}

int sarge_line(const char* text, size_t len, size_t* pos, char* line, size_t room)
{
	while (*pos < len)
	{
		size_t start, length;
		next(text, len, pos, &start, &length);
		if (length == 0 || text[start] == '#') continue;
		if (length >= room) return -1;

		memcpy(line, text + start, length);
		line[length] = '\0';
		return 1;
	}
	return 0;
}

enum sarge_bang sarge_bang(const char* line, const char** rest)
{
	static const struct
	{
		const char* word;
		enum sarge_bang bang;
	} words[] = {
		{ "y", BANG_ANSWER }, { "yes", BANG_ANSWER }, { "n", BANG_ANSWER }, { "no", BANG_ANSWER },
		{ "e", BANG_KEY }, { "q", BANG_KEY }, { "say", BANG_SAY }, { "pause", BANG_PAUSE },
		{ "wait", BANG_WAIT }, { "beep", BANG_BEEP }, { "stop", BANG_STOP }, { "end", BANG_END },
		{ "sarge", BANG_SARGE },
	};

	*rest = line;
	if (line[0] != '$') return BANG_NONE;

	const char* word = line + 1;
	size_t length = 0;
	while (!is_space(word[length])) length++;

	const char* after = word + length;
	while (*after == ' ' || *after == '\t') after++;

	// a number picks from a list
	size_t digits = 0;
	while (isdigit((unsigned char)word[digits])) digits++;
	if (length > 0 && digits == length)
	{
		*rest = word;
		return *after == '\0' ? BANG_ANSWER : BANG_UNKNOWN;
	}

	for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++)
	{
		if (strlen(words[i].word) != length || strncasecmp(word, words[i].word, length) != 0)
			continue;
		if (words[i].bang == BANG_ANSWER || words[i].bang == BANG_KEY)
		{
			*rest = word;
			return *after == '\0' ? words[i].bang : BANG_UNKNOWN;
		}
		*rest = after;
		return words[i].bang;
	}
	return BANG_UNKNOWN;
}
