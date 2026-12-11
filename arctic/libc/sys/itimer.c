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
 * libc/sys/itimer.c
 *      Get or set the value of an internal timer
 */

#include <errno.h>
#include <sys/time.h>

static const char *which_description(int which)
{
	if (which == ITIMER_REAL)
		return "ITIMER_REAL";
	if (which == ITIMER_VIRTUAL)
		return "ITIMER_VIRTUAL";
	if (which == ITIMER_PROF)
		return "ITIMER_PROF";
	return "ITIMER_UNKNOWN";
}

int getitimer(int which, struct itimerval *value)
{
	__dancy_debug("Error: "
		"getitimer(%s, %s) is not supported on this OS\n",
		which_description(which),
		(value == NULL) ? "NULL" : "&value");

	return (errno = ENOSYS), -1;
}

int setitimer(int which, const struct itimerval *new_value,
	struct itimerval *old_value)
{
	__dancy_debug("Error: "
		"setitimer(%s, %s, %s) is not supported on this OS\n",
		which_description(which),
		(new_value == NULL) ? "NULL" : "&new_value",
		(old_value == NULL) ? "NULL" : "&old_value");

	return (errno = ENOSYS), -1;
}
