#include "entropy.h"
#include "monocypher/monocypher.h"

#include <Events.h>
#include <Files.h>
#include <Folders.h>
#include <OSUtils.h>
#include <Script.h>
#include <Timer.h>

#include <string.h>

#define SEED_FILE "\pArLeeTermy Seed"

static unsigned char pool[64];

void entropy_stir(const void* data, size_t len)
{
	crypto_blake2b_ctx hash;
	UnsignedWide now;
	unsigned long ticks = TickCount();

	Microseconds(&now);
	crypto_blake2b_init(&hash, sizeof(pool));
	crypto_blake2b_update(&hash, pool, sizeof(pool));
	crypto_blake2b_update(&hash, (const uint8_t*)&now, sizeof(now));
	crypto_blake2b_update(&hash, (const uint8_t*)&ticks, sizeof(ticks));
	if (len > 0) crypto_blake2b_update(&hash, data, len);
	crypto_blake2b_final(&hash, pool);
}

void entropy_take(unsigned char* out, size_t len)
{
	static const unsigned char take[4] = { 't', 'a', 'k', 'e' };

	entropy_stir(NULL, 0);
	crypto_blake2b_keyed(out, len, pool, sizeof(pool), take, sizeof(take));
	// what comes next can't be worked back to what was given out
	entropy_stir(take, sizeof(take));
}

static OSErr seed_file(FSSpec* file)
{
	short vref;
	long dir;

	OSErr err = FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder, &vref, &dir);
	if (err != noErr) return err;
	return FSMakeFSSpec(vref, dir, (ConstStr255Param)SEED_FILE, file);
}

void entropy_load(void)
{
	FSSpec file;
	short ref;
	unsigned char seed[64];
	long len = sizeof(seed);

	unsigned long clock;
	GetDateTime(&clock);
	entropy_stir(&clock, sizeof(clock));

	if (seed_file(&file) != noErr || FSpOpenDF(&file, fsRdPerm, &ref) != noErr) return;
	if (FSRead(ref, &len, seed) == noErr) entropy_stir(seed, (size_t)len);
	FSClose(ref);
}

void entropy_save(void)
{
	FSSpec file;
	short ref;
	unsigned char seed[64];
	long len = sizeof(seed);

	OSErr err = seed_file(&file);
	if (err == fnfErr) err = FSpCreate(&file, 'ArLT', 'seed', smSystemScript);
	if (err != noErr || FSpOpenDF(&file, fsRdWrPerm, &ref) != noErr) return;
	entropy_take(seed, sizeof(seed));
	FSWrite(ref, &len, seed);
	FSClose(ref);
	FlushVol(NULL, file.vRefNum);
}
