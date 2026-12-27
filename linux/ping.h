#pragma once

#include <signal.h>

/* Echoes to a machine once a second, until "q" or "*stop" is set, then tallies. */
void ping_run(const unsigned char address[4], volatile sig_atomic_t* stop);
