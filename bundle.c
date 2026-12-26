#include "bundle.h"

static uint16_t word(const unsigned char* p)
{
	return (uint16_t)(p[0] << 8 | p[1]);
}

int bundle_pair(const unsigned char* bundle, size_t len, uint32_t type, size_t n,
		int16_t* local, int16_t* id)
{
	// a signature, a version ID and the number of types less one
	if (len < 8) return 0;
	size_t types = (uint16_t)(word(bundle + 6) + 1);
	size_t at = 8;

	for (size_t i = 0; i < types && len - at >= 6; i++)
	{
		uint32_t found = (uint32_t)word(bundle + at) << 16 | word(bundle + at + 2);
		size_t pairs = (uint16_t)(word(bundle + at + 4) + 1);
		at += 6;

		if (found == type)
		{
			if (n >= pairs || (len - at) / 4 <= n) return 0;
			*local = (int16_t)word(bundle + at + 4 * n);
			*id = (int16_t)word(bundle + at + 4 * n + 2);
			return 1;
		}

		if ((len - at) / 4 < pairs) return 0;
		at += 4 * pairs;
	}
	return 0;
}
