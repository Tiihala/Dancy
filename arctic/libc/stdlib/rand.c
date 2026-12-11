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
 * libc/stdlib/rand.c
 *      The C Standard Library
 */

#include <__dancy/spin.h>
#include <stdlib.h>

static struct { int lock; unsigned int next; } state = { 0, 1 };

int rand(void)
{
	int r;

	__dancy_spin_lock(&state.lock);

	/*
	 * A portable reference implementation.
	 * The <stdlib.h> header defines RAND_MAX 32767.
	 */
	{
		state.next = (state.next * 1103515245) + 12345;
		r = (int)((state.next / 65536) % 32768);
	}

	__dancy_spin_unlock(&state.lock);

	return r;
}

void srand(unsigned int seed)
{
	__dancy_spin_lock(&state.lock);

	state.next = seed;

	__dancy_spin_unlock(&state.lock);
}
