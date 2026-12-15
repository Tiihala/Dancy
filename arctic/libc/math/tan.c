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
 * libc/math/tan.c
 *      The tangent functions
 */

#include <math.h>

static int not_implemented;

long double __dancy_math_tan(long double x)
{
	extern long double __dancy_math_cos(long double x);
	extern long double __dancy_math_sin(long double x);

	const long double e = (long double)(1e-12);

	long double c = __dancy_math_cos(x);
	long double s = __dancy_math_sin(x);

	if (c > -e && c < e) {
		if (s >= 0.0)
			return (long double)(1e308);
		else
			return (long double)(-1e308);
	}

	return (s / c);
}

double tan(double x)
{
	return (double)__dancy_math_tan((long double)x);
}

float tanf(float x)
{
	return (float)__dancy_math_tan((long double)x);
}

double tanh(double x)
{
	__dancy_debug("Error: tanh() is not implemented\n");

	return (void)x, (double)not_implemented;
}

float tanhf(float x)
{
	__dancy_debug("Error: tanhf() is not implemented\n");

	return (void)x, (float)not_implemented;
}

long double tanhl(long double x)
{
	__dancy_debug("Error: tanhl() is not implemented\n");

	return (void)x, (long double)not_implemented;
}

long double tanl(long double x)
{
	return __dancy_math_tan(x);
}
