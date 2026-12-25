/* The calculator: + - * /, brackets and decimals. */

#pragma once

#include <stddef.h>

enum { CALC_OK, CALC_WRONG, CALC_BY_ZERO };

/* Is this line a sum rather than a command? */
int calc_is_sum(const char* line);

/* Works the sum out, writing the answer into result. */
int calc_solve(const char* line, char* result, size_t size);
