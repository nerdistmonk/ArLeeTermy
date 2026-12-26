#include "salvage.h"

#include <string.h>

static uint32_t big(const unsigned char* p, int bytes)
{
	uint32_t value = 0;
	for (int i = 0; i < bytes; i++) value = value << 8 | p[i];
	return value;
}

int salvage_resources(salvage_read read, void* from, uint32_t fork_length,
		salvage_found found, void* to, long* lost)
{
	unsigned char header[16], map[30], entry[12];

	*lost = 0;
	// where the data and the map are, and how long each is
	if (fork_length < 16 || !read(from, 0, header, 16)) return 0;
	uint32_t data = big(header, 4), at = big(header + 4, 4);
	uint32_t data_length = big(header + 8, 4);
	if (data < 16 || data > fork_length || at < 16 || at > fork_length || fork_length - at < 30)
		return 0;
	// a wrong length need not cost anything
	if (data_length > fork_length - data) data_length = fork_length - data;

	// after a spare header and some workings: where the type and name lists are
	if (!read(from, at, map, 30)) return 0;
	uint32_t types_at = at + big(map + 24, 2), names_at = at + big(map + 26, 2);
	if (types_at > fork_length - 2 || !read(from, types_at, entry, 2)) return 0;
	uint32_t types = (big(entry, 2) + 1) & 0xFFFF;

	long calls = 0, looked = 0;
	for (uint32_t t = 0; t < types; t++)
	{
		uint32_t type_at = types_at + 2 + 8 * t;
		if (type_at > fork_length || fork_length - type_at < 8
				|| !read(from, type_at, entry, 8))
		{
			++*lost;
			break;
		}
		struct salvaged r;
		r.type = big(entry, 4);
		uint32_t count = (big(entry + 4, 2) + 1) & 0xFFFF;
		uint32_t list = types_at + big(entry + 6, 2);

		for (uint32_t n = 0; n < count; n++)
		{
			// a damaged map can list the same thing over and over
			if (calls >= SALVAGE_MOST || ++looked > 4 * SALVAGE_MOST) return 1;

			unsigned char ref[12], size[4];
			uint32_t ref_at = list + 12 * n;
			if (ref_at > fork_length || fork_length - ref_at < 12 || !read(from, ref_at, ref, 12))
			{
				++*lost;
				break;
			}
			uint32_t offset = big(ref + 5, 3);
			if (data_length < 4 || offset > data_length - 4
					|| !read(from, data + offset, size, 4)
					|| big(size, 4) > data_length - 4 - offset)
			{
				++*lost;
				continue;
			}
			r.id = (int16_t)big(ref, 2);
			r.attributes = ref[4];
			r.at = data + offset + 4;
			r.length = big(size, 4);

			// a lost name is no reason to lose the resource
			uint32_t name = big(ref + 2, 2);
			r.name[0] = 0;
			if (name != 0xFFFF && names_at + name < fork_length
					&& read(from, names_at + name, r.name, 1)
					&& (r.name[0] > fork_length - (names_at + name) - 1
						|| !read(from, names_at + name + 1, r.name + 1, r.name[0])))
				r.name[0] = 0;

			calls++;
			if (!found(to, &r)) return 1;
		}
	}
	return 1;
}

static int is_plain(unsigned char c)
{
	return (c >= ' ' && c < 127) || c == '\t' || c == '\r' || c == '\n';
}

int salvage_is_text(unsigned char c)
{
	return is_plain(c) || c > 127;
}

size_t salvage_text(struct salvage_text* s, const unsigned char* data, size_t len,
		unsigned char* out)
{
	size_t n = 0, high = 0;

	// pictures, sound and packed files are full of high bytes; writing isn't
	for (size_t i = 0; i < len; i++) high += data[i] > 127;
	if (high > len / 4)
	{
		s->length = 0;
		return 0;
	}

	for (size_t i = 0; i < len; i++)
	{
		unsigned char c = data[i];
		if (!salvage_is_text(c))
		{
			s->length = 0;
			continue;
		}
		if (s->length == SALVAGE_RUN)
		{
			out[n++] = c;
			continue;
		}

		s->held[s->length++] = c;
		if (s->length < SALVAGE_RUN) continue;

		int plain = 0;
		for (int j = 0; j < SALVAGE_RUN; j++) plain += is_plain(s->held[j]);
		if (plain < SALVAGE_RUN - 1)
		{
			// slide along by one and look again
			memmove(s->held, s->held + 1, SALVAGE_RUN - 1);
			s->length--;
			continue;
		}
		if (s->any) out[n++] = '\r';
		s->any = 1;
		memcpy(out + n, s->held, SALVAGE_RUN);
		n += SALVAGE_RUN;
	}
	return n;
}
