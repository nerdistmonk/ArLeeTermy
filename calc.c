#include "calc.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_DEPTH 32 // of brackets and signs, the stack being small

struct sum
{
	const char* at;
	int depth;
	int error;
};

static double add_up(struct sum* s);

static char next(struct sum* s)
{
	while (*s->at == ' ' || *s->at == '\t') s->at++;
	return *s->at;
}

// a number, a bracketed sum, or either with a sign
static double value(struct sum* s)
{
	double v = 0;
	char c = next(s);

	if (++s->depth > MAX_DEPTH) s->error = CALC_WRONG;
	else if (c == '-' || c == '+')
	{
		s->at++;
		v = value(s);
		if (c == '-') v = -v;
	}
	else if (c == '(')
	{
		s->at++;
		v = add_up(s);
		if (next(s) == ')') s->at++;
		else s->error = CALC_WRONG;
	}
	else
	{
		// digits and at most one point. Read by hand: Retro68's strtod gives NaN
		double scale = 1;
		int digits = 0, points = 0;

		for (; isdigit((unsigned char)*s->at) || *s->at == '.'; s->at++)
		{
			if (*s->at == '.') points++;
			else
			{
				digits++;
				v = v * 10 + (*s->at - '0');
				if (points > 0) scale *= 10;
			}
		}

		if (digits == 0 || points > 1) s->error = CALC_WRONG;
		else v /= scale;
	}

	s->depth--;
	return v;
}

static double multiply(struct sum* s)
{
	double v = value(s);

	while (!s->error && (next(s) == '*' || next(s) == '/'))
	{
		char sign = *s->at++;
		double by = value(s);
		if (sign == '*') v *= by;
		else if (by != 0) v /= by;
		else if (!s->error) s->error = CALC_BY_ZERO;
	}
	return v;
}

static double add_up(struct sum* s)
{
	double v = multiply(s);

	while (!s->error && (next(s) == '+' || next(s) == '-'))
	{
		char sign = *s->at++;
		double more = multiply(s);
		v += sign == '+' ? more : -more;
	}
	return v;
}

int calc_is_sum(const char* line)
{
	return line[strspn(line, "0123456789.+-*/() \t")] == '\0' && strpbrk(line, "0123456789") != NULL;
}

int calc_solve(const char* line, char* result, size_t size)
{
	struct sum s = { .at = line };
	double v = add_up(&s);

	if (!s.error && next(&s) != '\0') s.error = CALC_WRONG;
	if (!s.error && !isfinite(v)) s.error = CALC_WRONG;
	if (s.error) return s.error;

	// twelve figures hide the rounding in 0.1+0.2; -0 reads oddly
	snprintf(result, size, "%.12g", v == 0 ? 0.0 : v);
	return CALC_OK;
}
