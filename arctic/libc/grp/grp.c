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
 * libc/grp/grp.c
 *      Group structure functions
 */

#include <errno.h>
#include <grp.h>
#include <string.h>

static struct group s_group;
static char s_buffer[64];

static int dancy_database_state = 0;

static struct group *dancy_get_group(struct group *grp,
	char *buffer, size_t buffer_size)
{
	char gr_name[] = "root";

	size_t s = 0;
	void *p1, *p2 = buffer;

	memset(grp, 0, sizeof(*grp));

	s += (2 * sizeof(char *));
	s += (2 * sizeof(gr_name));

	if (s > buffer_size)
		return NULL;

	memset(buffer, 0, (2 * sizeof(char *)));
	buffer += (2 * sizeof(char *));

	grp->gr_name = strcpy(buffer, &gr_name[0]);
	buffer += sizeof(gr_name);

	p1 = strcpy(buffer, &gr_name[0]);
	buffer += sizeof(gr_name);

	memcpy(p2, &p1, sizeof(char *));
	grp->gr_mem = p2;

	return grp;
}

void endgrent(void)
{
	dancy_database_state = -1;
}

void setgrent(void)
{
	dancy_database_state = 0;
}

struct group *getgrent(void)
{
	if (dancy_database_state != 0)
		return NULL;

	dancy_database_state = 1;

	return dancy_get_group(&s_group, &s_buffer[0], sizeof(s_buffer));
}

struct group *getgrnam(const char *name)
{
	if (!name || strcmp(name, "root"))
		return NULL;

	return dancy_get_group(&s_group, &s_buffer[0], sizeof(s_buffer));
}

struct group *getgrgid(gid_t gid)
{
	if (gid != 0)
		return NULL;

	return dancy_get_group(&s_group, &s_buffer[0], sizeof(s_buffer));
}

int getgrnam_r(const char *name, struct group *grp, char *buffer,
	size_t buffer_size, struct group **result)
{
	if (!name || strcmp(name, "root"))
		return (*result = NULL), 0;

	if ((*result = dancy_get_group(grp, buffer, buffer_size)) == NULL)
		return ERANGE;

	return 0;
}

int getgruid_r(gid_t gid, struct group *grp, char *buffer,
	size_t buffer_size, struct group **result)
{
	if (gid != 0)
		return (*result = NULL), 0;

	if ((*result = dancy_get_group(grp, buffer, buffer_size)) == NULL)
		return ERANGE;

	return 0;
}
