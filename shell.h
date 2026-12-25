#pragma once

#include <stddef.h>

/* Receives everything typed or pasted into the window. */
void shell_input(const char* s, size_t len);
