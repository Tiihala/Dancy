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
 * libc/math/atan2.c
 *      The arc tangent functions
 */

#include <math.h>

static int not_implemented;

double atan2(double y, double x)
{
	__dancy_debug("Error: atan2() is not implemented\n");

	return (void)y, (void)x, (double)not_implemented;
}

float atan2f(float y, float x)
{
	__dancy_debug("Error: atan2f() is not implemented\n");

	return (void)y, (void)x, (float)not_implemented;
}

long double atan2l(long double y, long double x)
{
	__dancy_debug("Error: atan2l() is not implemented\n");

	return (void)y, (void)x, (long double)not_implemented;
}
