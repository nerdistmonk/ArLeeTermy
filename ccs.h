/*
 * CCS calls: "answer", "dial" and "hangup". One call at a time. The Mac that
 * answers shares its window with the caller, who types into it from afar.
 */

#pragma once

#include <Files.h>

#include <stddef.h>

struct console;

enum phone { PHONE_NONE, PHONE_ANSWERING, PHONE_CALLING };

/* Is there a call, or a window waiting for one? */
enum phone ccs_in_use(void);

/* The selected window starts waiting for calls. */
void ccs_answer(void);

/*
 * The selected window calls a number at an address. The errand says what for:
 * to talk, or only to "telex" a file across or "spike" the other Mac.
 */
enum errand { ERRAND_NONE, ERRAND_TELEX, ERRAND_SPIKE };
void ccs_dial(const char* number, const unsigned char address[4], enum errand errand,
		const FSSpec* file);

/* A caller has asked for ArLeeTermy here to quit. */
void ccs_spike(void);

/* Is it time to? */
int ccs_spiked(void);

/* Sends a file to whoever is on the selected window's call. */
void ccs_send(const FSSpec* file);

/* Ends the selected window's call; with none, it stops waiting for one. */
void ccs_hangup(void);

/* What is typed in a window that is calling. */
void ccs_input(const char* s, size_t len);

/* What the answering window shows, for the caller to see too. */
void ccs_mirror(const char* s, size_t len);

/* While set, nothing is mirrored. */
void ccs_mute(int muted);

/* Shown to the caller only. */
void ccs_tell_caller(const char* s);

/* The text for the bar across the top of the answering window. */
const char* ccs_bar_text(void);

/* Call often. */
void ccs_idle(void);

/* Is there something to get on with at once? */
int ccs_busy(void);

/* A window is closing, or with NULL, ArLeeTermy is quitting. */
void ccs_closing(const struct console* c);
