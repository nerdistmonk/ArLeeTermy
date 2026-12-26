/* "ping": asks a machine for an echo once a second until "q". */

#pragma once

struct pinger
{
	int on;
	unsigned char address[4];
	unsigned long sent, answered;
	unsigned long next; // the tick to ask again at
	int waiting; // the echo not yet heard of, counting from 1; 0 for none
};

/* Returns 0 if the network is not available. */
int ping_start(const unsigned char address[4]);

/* A typed character. Returns 0 once "ping" has been left. */
int ping_key(unsigned char c);

/* Call often. Returns 0 if it has had to give up. */
int ping_idle(void);

/* The selected window is closing. */
void ping_forget(void);

/* Call before quitting: MacTCP must have finished with every echo. */
void ping_quit(void);
