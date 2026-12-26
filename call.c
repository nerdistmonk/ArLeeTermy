/*
 * The handshake is CPace over Curve25519: the number picks the point both ends
 * do their key exchange from, so a recording of a call is no help in guessing
 * it, and whoever calls or answers gets one guess per call.
 *
 *   dialler                            answerer
 *   "CCS1", nonce          ------>
 *                          <------     nonce
 *   share                  <----->     share
 *   proof                  ------>
 *                          <------     proof, or "no"
 */

#include "call.h"
#include "monocypher/monocypher.h"

#include <string.h>

#define NONCE 16
#define SHARE 32
#define PROOF 16
#define MAC 16

static const uint8_t magic[4] = { 'C', 'C', 'S', '1' };

enum
{
	// answering
	WANT_HELLO, MAKE_SHARE, WANT_SHARE, AGREE, WANT_PROOF,
	// dialling
	WANT_NONCE, MAKE_OWN_SHARE, WANT_THEIR_SHARE,
	OPEN, DEAD
};

int call_number(const char* typed, char digits[CALL_DIGITS])
{
	int count = 0;

	for (; *typed != '\0'; typed++)
	{
		if (*typed == '-' || *typed == ' ') continue;
		if (*typed < '0' || *typed > '9' || count == CALL_DIGITS) return 0;
		digits[count++] = *typed;
	}
	return count == CALL_DIGITS;
}

// every frame is its length, high byte first, then that many bytes and any MAC
static void put_frame(struct call* c, const uint8_t* data, size_t len)
{
	uint8_t* out = c->out + c->out_len;

	out[0] = (uint8_t)(len >> 8);
	out[1] = (uint8_t)len;
	memcpy(out + 2, data, len);
	c->out_len += 2 + len;
}

void call_begin(struct call* c, int dialling, const char digits[CALL_DIGITS],
		const uint8_t random[CALL_RANDOM])
{
	memset(c, 0, sizeof(*c));
	c->dialling = dialling;
	memcpy(c->number, digits, CALL_DIGITS);
	memcpy(c->random, random, CALL_RANDOM);
	c->state = WANT_HELLO;

	if (dialling)
	{
		uint8_t hello[sizeof(magic) + NONCE];
		memcpy(c->nonces, c->random, NONCE);
		memcpy(hello, magic, sizeof(magic));
		memcpy(hello + sizeof(magic), c->nonces, NONCE);
		put_frame(c, hello, sizeof(hello));
		c->state = WANT_NONCE;
	}
}

// the secret half of the key exchange
static const uint8_t* secret(const struct call* c)
{
	return c->random + NONCE;
}

static void make_share(struct call* c)
{
	uint8_t seed[32], point[32];
	uint8_t said[sizeof(magic) + CALL_DIGITS + sizeof(c->nonces)];

	memcpy(said, magic, sizeof(magic));
	memcpy(said + sizeof(magic), c->number, CALL_DIGITS);
	memcpy(said + sizeof(magic) + CALL_DIGITS, c->nonces, sizeof(c->nonces));
	crypto_blake2b(seed, sizeof(seed), said, sizeof(said));

	crypto_elligator_map(point, seed);
	uint8_t* mine = c->shares + (c->dialling ? 0 : SHARE);
	crypto_x25519(mine, secret(c), point);
	put_frame(c, mine, SHARE);

	crypto_wipe(seed, sizeof(seed));
	crypto_wipe(point, sizeof(point));
	crypto_wipe(said, sizeof(said));
}

// turns the shared secret into two keys and two proofs; 0 if the share was bogus
static int agree(struct call* c)
{
	static const uint8_t none[32];
	uint8_t shared[32], keys[64], proofs[PROOF * 2];
	const uint8_t* theirs = c->shares + (c->dialling ? SHARE : 0);
	crypto_blake2b_ctx hash;

	crypto_x25519(shared, secret(c), theirs);
	if (crypto_verify32(shared, none) == 0) return 0;

	crypto_blake2b_keyed_init(&hash, sizeof(keys), shared, sizeof(shared));
	crypto_blake2b_update(&hash, c->nonces, sizeof(c->nonces));
	crypto_blake2b_update(&hash, c->shares, sizeof(c->shares));
	crypto_blake2b_final(&hash, keys);

	// the first key is for what the dialler sends
	memcpy(c->send_key, keys + (c->dialling ? 0 : 32), 32);
	memcpy(c->receive_key, keys + (c->dialling ? 32 : 0), 32);

	crypto_blake2b_keyed(proofs, PROOF, keys, 32, (const uint8_t*)"dialler", 7);
	crypto_blake2b_keyed(proofs + PROOF, PROOF, keys + 32, 32, (const uint8_t*)"answerer", 8);
	if (c->dialling)
	{
		put_frame(c, proofs, PROOF);
		memcpy(c->proof, proofs + PROOF, PROOF);
	}
	// held in "record" until the dialler has proved itself
	else
	{
		memcpy(c->proof, proofs, PROOF);
		memcpy(c->record, proofs + PROOF, PROOF);
	}

	crypto_wipe(shared, sizeof(shared));
	crypto_wipe(keys, sizeof(keys));
	crypto_wipe(proofs, sizeof(proofs));
	crypto_wipe(c->number, sizeof(c->number));
	crypto_wipe(c->random, sizeof(c->random));
	return 1;
}

static void make_nonce(uint8_t nonce[24], uint32_t count)
{
	memset(nonce, 0, 24);
	for (int i = 0; i < 4; i++) nonce[i] = (uint8_t)(count >> (8 * i));
}

static enum call_event die(struct call* c, enum call_event why)
{
	uint8_t out[CALL_OUT_MAX];
	size_t out_len = c->out_len;

	// a last word may still be waiting to go
	memcpy(out, c->out, out_len);
	call_end(c);
	memcpy(c->out, out, out_len);
	c->out_len = out_len;
	return why;
}

// one whole frame has arrived
static enum call_event take_frame(struct call* c, size_t len)
{
	const uint8_t* body = c->in + 2;

	switch (c->state)
	{
		case WANT_HELLO:
			if (len != sizeof(magic) + NONCE || memcmp(body, magic, sizeof(magic)) != 0) break;
			memcpy(c->nonces, body + sizeof(magic), NONCE);
			memcpy(c->nonces + NONCE, c->random, NONCE);
			put_frame(c, c->nonces + NONCE, NONCE);
			c->state = MAKE_SHARE;
			return CALL_AGAIN;

		case WANT_NONCE:
			if (len != NONCE) break;
			memcpy(c->nonces + NONCE, body, NONCE);
			c->state = MAKE_OWN_SHARE;
			return CALL_AGAIN;

		case WANT_SHARE:
		case WANT_THEIR_SHARE:
			if (len != SHARE) break;
			memcpy(c->shares + (c->dialling ? SHARE : 0), body, SHARE);
			c->state = AGREE;
			return CALL_AGAIN;

		case WANT_PROOF:
			if (len == 2 && c->dialling && memcmp(body, "no", 2) == 0) return die(c, CALL_WRONG_NUMBER);
			if (len != PROOF) break;
			if (crypto_verify16(body, c->proof) != 0)
			{
				if (!c->dialling) put_frame(c, (const uint8_t*)"no", 2);
				return die(c, CALL_WRONG_NUMBER);
			}
			if (!c->dialling) put_frame(c, c->record, PROOF);
			c->state = OPEN;
			return CALL_OPEN;

		case OPEN:
		{
			uint8_t nonce[24];
			make_nonce(nonce, c->received);
			if (crypto_aead_unlock(c->record, body + len, c->receive_key, nonce,
					c->in, 2, body, len) != 0) break;
			c->received++;
			c->record_len = len;
			return CALL_RECORD;
		}

		default: break;
	}
	return die(c, CALL_BROKEN);
}

// how long the frame coming in will be, going by its first two bytes
static size_t wanted(const struct call* c)
{
	if (c->in_len < 2) return 2;
	size_t len = (size_t)c->in[0] << 8 | c->in[1];
	return 2 + len + (c->state == OPEN ? MAC : 0);
}

enum call_event call_feed(struct call* c, const uint8_t** data, size_t* len)
{
	switch (c->state)
	{
		case MAKE_SHARE:
			make_share(c);
			c->state = WANT_SHARE;
			return CALL_AGAIN;

		case MAKE_OWN_SHARE:
			make_share(c);
			c->state = WANT_THEIR_SHARE;
			return CALL_AGAIN;

		case AGREE:
			if (!agree(c)) return die(c, CALL_BROKEN);
			c->state = WANT_PROOF;
			return CALL_AGAIN;

		case DEAD:
			return CALL_BROKEN;

		default: break;
	}

	for (;;)
	{
		size_t need = wanted(c);
		if (need > sizeof(c->in)) return die(c, CALL_BROKEN);

		// the length is in and so is all it promised
		if (c->in_len >= 2 && c->in_len == need)
		{
			size_t body = (size_t)c->in[0] << 8 | c->in[1];
			c->in_len = 0;
			return take_frame(c, body);
		}

		if (*len == 0) return CALL_WAIT;
		size_t n = need - c->in_len;
		if (n > *len) n = *len;
		memcpy(c->in + c->in_len, *data, n);
		c->in_len += n;
		*data += n;
		*len -= n;
	}
}

int call_send(struct call* c, const void* record, size_t len)
{
	uint8_t nonce[24];

	if (c->state != OPEN || len > CALL_RECORD_MAX || c->sent == UINT32_MAX) return 0;
	if (c->out_len + 2 + len + MAC > sizeof(c->out)) return 0;

	uint8_t* out = c->out + c->out_len;
	out[0] = (uint8_t)(len >> 8);
	out[1] = (uint8_t)len;
	make_nonce(nonce, c->sent++);
	crypto_aead_lock(out + 2, out + 2 + len, c->send_key, nonce, out, 2, record, len);
	c->out_len += 2 + len + MAC;
	return 1;
}

void call_end(struct call* c)
{
	crypto_wipe(c, sizeof(*c));
	c->state = DEAD;
}
