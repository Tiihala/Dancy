/*
 * Copyright (c) 2022, 2023, 2026 Antti Tiihala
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
 * vfs/devfs.c
 *      File system for devices
 */

#include <dancy.h>

static mtx_t devfs_mtx;

struct devfs_data {
	char name[24];
	struct vfs_node *node;
};

#define DEVFS_COUNT 64

static struct devfs_data devfs_root_table[DEVFS_COUNT];

static struct vfs_node *alloc_node(int type, void *internal_data);

static int n_open(struct vfs_node *node, const char *name,
	struct vfs_node **new_node, int type, int mode)
{
	struct devfs_data *devfs_table = node->internal_data;
	int i;

	*new_node = NULL;

	if (devfs_table == NULL)
		return DE_NAME;

	if (strlen(name) >= sizeof(devfs_table[0].name))
		return DE_PATH;

	if (mtx_lock(&devfs_mtx) != thrd_success)
		return DE_UNEXPECTED;

	for (i = 1; i < DEVFS_COUNT && devfs_table[i].node; i++) {
		if (!strcmp(devfs_table[i].name, name)) {
			if ((mode & vfs_mode_exclusive) != 0)
				return mtx_unlock(&devfs_mtx), DE_BUSY;
			vfs_increment_count(devfs_table[i].node);
			*new_node = devfs_table[i].node;
			return mtx_unlock(&devfs_mtx), 0;
		}
	}

	if ((mode & vfs_mode_create) == 0)
		return mtx_unlock(&devfs_mtx), DE_NAME;

	if (task_current()->pg_cr3 != 0)
		return mtx_unlock(&devfs_mtx), DE_FULL;

	for (i = 1; i < DEVFS_COUNT; i++) {
		if (devfs_table[i].node == NULL) {
			devfs_table[i].node = alloc_node(type, NULL);

			if (devfs_table[i].node == NULL)
				return mtx_unlock(&devfs_mtx), DE_MEMORY;

			strcpy(devfs_table[i].name, name);
			*new_node = devfs_table[i].node;

			return mtx_unlock(&devfs_mtx), 0;
		}
	}

	return mtx_unlock(&devfs_mtx), DE_FULL;
}

static int n_readdir(struct vfs_node *node,
	uint32_t offset, struct vfs_dent *dent)
{
	struct devfs_data *devfs_table = node->internal_data;

	memset(dent, 0, sizeof(*dent));

	if (offset == 0) {
		strcpy(&dent->name[0], ".");
		return 0;
	}

	if (offset == 1) {
		strcpy(&dent->name[0], "..");
		return 0;
	}

	if (offset - 1 >= DEVFS_COUNT)
		return 0;

	if (devfs_table == NULL)
		return 0;

	if (mtx_lock(&devfs_mtx) != thrd_success)
		return DE_UNEXPECTED;

	if (devfs_table[offset - 1].node != NULL)
		strcpy(&dent->name[0], &devfs_table[offset - 1].name[0]);

	return mtx_unlock(&devfs_mtx), 0;
}

static struct vfs_node *alloc_node(int type, void *internal_data)
{
	struct vfs_node *node;

	if ((node = malloc(sizeof(*node))) == NULL)
		return NULL;

	vfs_init_node(node, 0);
	node->count = 1;
	node->type = type;

	node->n_open = n_open;
	node->n_readdir = n_readdir;
	node->internal_data = internal_data;

	return node;
}

int devfs_init(void)
{
	static int run_once;
	struct vfs_node *node;
	int r;

	if (!spin_trylock(&run_once))
		return DE_UNEXPECTED;

	if (mtx_init(&devfs_mtx, mtx_plain) != thrd_success)
		return DE_UNEXPECTED;

	if ((r = vfs_open("/dev/", &node, 0, vfs_mode_create)) != 0)
		return r;

	node->n_release(&node);

	node = alloc_node(vfs_type_directory, &devfs_root_table[0]);
	devfs_root_table[0].node = node;

	if (node == NULL)
		return DE_MEMORY;

	r = vfs_mount("/dev/", node);

	if (r == 0) {
		const int i = 1;
		const char *name = "dancy-console";

		static struct devfs_data t[DEVFS_COUNT]; /* STATIC */
		struct vfs_node *n = alloc_node(vfs_type_directory, &t[0]);

		strcpy(&devfs_root_table[i].name[0], &name[0]);

		if ((devfs_root_table[i].node = n) == NULL)
			r = DE_MEMORY;
	}

	if (r == 0) {
		const int i = 2;
		const char *name = "dancy-keyboard";

		static struct devfs_data t[DEVFS_COUNT]; /* STATIC */
		struct vfs_node *n = alloc_node(vfs_type_directory, &t[0]);

		strcpy(&devfs_root_table[i].name[0], &name[0]);

		if ((devfs_root_table[i].node = n) == NULL)
			r = DE_MEMORY;
	}


	if (r == 0) {
		const int i = 3;
		const char *name = "dancy-mouse";

		static struct devfs_data t[DEVFS_COUNT]; /* STATIC */
		struct vfs_node *n = alloc_node(vfs_type_directory, &t[0]);

		strcpy(&devfs_root_table[i].name[0], &name[0]);

		if ((devfs_root_table[i].node = n) == NULL)
			r = DE_MEMORY;
	}

	if (r == 0) {
		const int i = 4;
		const char *name = "dancy-audio";

		static struct devfs_data t[DEVFS_COUNT]; /* STATIC */
		struct vfs_node *n = alloc_node(vfs_type_directory, &t[0]);

		strcpy(&devfs_root_table[i].name[0], &name[0]);

		if ((devfs_root_table[i].node = n) == NULL)
			r = DE_MEMORY;
	}

	node->n_release(&node);

	return r;
}
