/*
 * Sends a Retro68 console program's standard input and output to ArLeeTermy.
 * Without a running ArLeeTermy the program uses its usual console window.
 *
 * Link with -Wl,--wrap=_consolewrite -Wl,--wrap=_consoleread.
 */

#include "termy_client.h"

#include <sys/types.h>

#include <stdio.h>
#include <stdlib.h>

ssize_t __real__consolewrite(int fd, const void* buffer, size_t count);
ssize_t __real__consoleread(int fd, void* buffer, size_t count);
ssize_t __wrap__consolewrite(int fd, const void* buffer, size_t count);
ssize_t __wrap__consoleread(int fd, void* buffer, size_t count);

static void finish(void)
{
	// stdio empties its buffers only after this runs
	fflush(stdout);
	fflush(stderr);
	termy_disconnect();
}

// decided at the first read or write, and kept
static int use_termy(void)
{
	static int decided, result;

	if (!decided)
	{
		decided = 1;
		result = termy_connect(NULL);
		if (result) atexit(finish);
	}
	return result;
}

ssize_t __wrap__consolewrite(int fd, const void* buffer, size_t count)
{
	if (!use_termy()) return __real__consolewrite(fd, buffer, count);

	termy_write(buffer, count);
	return (ssize_t)count;
}

ssize_t __wrap__consoleread(int fd, void* buffer, size_t count)
{
	if (!use_termy()) return __real__consoleread(fd, buffer, count);

	return termy_read(buffer, (long)count);
}
