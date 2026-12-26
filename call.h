#pragma once

#include <stddef.h>
#include <stdint.h>

/*
 * One end of a CCS call: the handshake that proves both ends know the 7-digit
 * number, then records sealed so nobody can read or alter them. It only turns
 * bytes into bytes; whoever owns the connection moves them.
 */

#define CALL_DIGITS 7
#define CALL_RANDOM 48 // fresh unpredictable bytes wanted for each call
#define CALL_RECORD_MAX 1024
#define CALL_FRAME_MAX (2 + CALL_RECORD_MAX + 16)
#define CALL_OUT_MAX (2 * CALL_FRAME_MAX)

enum call_event
{
	CALL_WAIT, // nothing more until more bytes arrive
	CALL_AGAIN, // send what is in "out", then call call_feed() again
	CALL_OPEN, // the handshake is done: send what is in "out"
	CALL_RECORD, // "record" holds what the other end sent
	CALL_WRONG_NUMBER,
	CALL_BROKEN // nonsense or tampering: hang up
};

struct call
{
	int state;
	int dialling;
	char number[CALL_DIGITS];

	uint8_t random[CALL_RANDOM];
	uint8_t nonces[32]; // the dialler's, then the answerer's
	uint8_t shares[64]; // likewise
	uint8_t proof[16]; // what the other end must show
	uint8_t send_key[32], receive_key[32];
	uint32_t sent, received;

	uint8_t in[CALL_FRAME_MAX];
	size_t in_len;

	uint8_t out[CALL_OUT_MAX];
	size_t out_len; // set back to 0 once sent

	uint8_t record[CALL_RECORD_MAX];
	size_t record_len;
};

/* Picks the 7 digits out of "555-0199" and the like. Returns 0 if it isn't a number. */
int call_number(const char* typed, char digits[CALL_DIGITS]);

/* The dialling end has its first bytes in "out" straight away. */
void call_begin(struct call* c, int dialling, const char digits[CALL_DIGITS],
		const uint8_t random[CALL_RANDOM]);

/*
 * Takes bytes from *data, moving it and *len past them, until something happens.
 * Steps that take seconds on an old Mac return CALL_AGAIN first, so that the
 * other end can be working at the same time.
 */
enum call_event call_feed(struct call* c, const uint8_t** data, size_t* len);

/* Adds a sealed record to "out". Returns 0 if the call isn't open or there is no room. */
int call_send(struct call* c, const void* record, size_t len);

/* Forgets the number and keys. */
void call_end(struct call* c);
