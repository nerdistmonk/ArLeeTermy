/*
 * The calling end of a CCS call, speaking to "answer" in ../ccs.c, where the
 * letters that start each record are listed.
 */

#pragma once

#include "call.h"

#include <stddef.h>

enum errand { ERRAND_NONE, ERRAND_TELEX, ERRAND_SPIKE };

int phone_busy(void); // is there a call?

/*
 * Starts a call. "file" is the one to send, for ERRAND_TELEX, and is read now so
 * that trouble with it shows before anything is sent.
 */
void phone_dial(const char number[CALL_DIGITS], const char own[CALL_DIGITS],
		const unsigned char address[4], enum errand errand, const char* file);

/* A line typed during the call, without its '\n'. */
void phone_line(const char* text);

/* Sends a file to the other Mac during the call. */
void phone_send(const char* file);

void phone_interrupt(void); // Control-C
void phone_hangup(void);

/* What to poll for: a file descriptor and events, with -1 for none. */
int phone_fd(short* events);

/* Call after polling, and at least once a second. */
void phone_work(short revents);
