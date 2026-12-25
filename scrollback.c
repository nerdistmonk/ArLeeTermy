#include "scrollback.h"

#include <MacMemory.h>
#include <stdlib.h>
#include <string.h>

// for all windows together, leaving the rest of the partition for everything else
#define BUDGET (2L * 1024 * 1024)
#define ALWAYS_KEEP 100

static long total_bytes;

static long line_bytes(int len)
{
	return (long)(sizeof(struct history_line) + (size_t)len * sizeof(struct history_cell));
}

static void drop_oldest(struct history* h)
{
	struct history_line* line = h->lines[h->first];
	total_bytes -= line_bytes(line->len);
	free(line);
	h->first = (h->first + 1) % HISTORY_MAX_LINES;
	h->count--;
}

void history_trim(struct history* h, int limit)
{
	while (h->count > limit) drop_oldest(h);
}

void history_push(struct history* h, const struct history_cell* cells, int len, int continued, int limit)
{
	if (limit > HISTORY_MAX_LINES) limit = HISTORY_MAX_LINES;
	if (limit <= 0) return;
	history_trim(h, limit - 1);

	long bytes = line_bytes(len);
	while (total_bytes + bytes > BUDGET && h->count > ALWAYS_KEEP) drop_oldest(h);

	while (FreeMem() < SPARE_MEMORY && h->count > 0) drop_oldest(h);
	if (FreeMem() < SPARE_MEMORY) return;

	struct history_line* line = malloc((size_t)bytes);
	if (line == NULL) return;

	line->len = (uint16_t)len;
	line->continued = (uint8_t)continued;
	memcpy(line->cells, cells, (size_t)len * sizeof(*cells));

	h->lines[(h->first + h->count) % HISTORY_MAX_LINES] = line;
	h->count++;
	total_bytes += bytes;
}

const struct history_line* history_at(const struct history* h, int i)
{
	return h->lines[(h->first + i) % HISTORY_MAX_LINES];
}
