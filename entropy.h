/*
 * Unpredictable bytes for calls. An old Mac has no good source, so this gathers
 * the fine timing of what people do, and keeps a seed from one run to the next.
 */

#pragma once

#include <stddef.h>

/* Mixes in anything that is hard to guess, and the time to the microsecond. */
void entropy_stir(const void* data, size_t len);

void entropy_take(unsigned char* out, size_t len); // up to 64 bytes

/* Reads and renews the seed kept in the Preferences folder. */
void entropy_load(void);
void entropy_save(void);
