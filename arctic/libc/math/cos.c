/*
 * Copyright (c) 2026 Antti Tiihala
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 * libc/math/cos.c
 *      The cosine functions
 */

#include <math.h>

static int not_implemented;

long double __dancy_math_cos(long double x)
{
	const long double pi_2 = (3.14159265358979 * 2.0);

	long double r;
	int i;

	while (x < (-pi_2))
		x += pi_2;

	while (x > (+pi_2))
		x -= pi_2;

	{
		long double t = 1.0, s = 1.0;
		long double xt = (x * x);

		for (i = 1; i < 11; i++)
			s += (t = -t * xt / ((i * 2) * ((i * 2) - 1)));

		r = s;
	}

	return r;
}

double cos(double x)
{
	return (double)__dancy_math_cos((long double)x);
}

float cosf(float x)
{
	return (float)__dancy_math_cos((long double)x);
}

double cosh(double x)
{
	__dancy_debug("Error: cosh() is not implemented\n");

	return (void)x, (double)not_implemented;
}

float coshf(float x)
{
	__dancy_debug("Error: coshf() is not implemented\n");

	return (void)x, (float)not_implemented;
}

long double coshl(long double x)
{
	__dancy_debug("Error: coshl() is not implemented\n");

	return (void)x, (long double)not_implemented;
}

long double cosl(long double x)
{
	return __dancy_math_cos(x);
}
