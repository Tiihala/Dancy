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
 * pci/ac97.c
 *      Sound card driver (Audio Codec '97)
 */

#include <dancy.h>

struct ac97 {
	struct pci_id *pci;

	uint16_t na_mix_port;
	uint16_t na_bus_port;

	uint32_t *bd_list;
	size_t bd_size;

	event_t event;

	uint32_t irq_count;
	uint32_t wait_count;

	int lock;

	void *buffer_array[32];
};

static void *ac97_alloc(size_t size)
{
	if (size <= 0x1000) {
		phys_addr_t addr = mm_alloc_pages(mm_kernel, 0);
		return pg_map_kernel(addr, 0x1000, pg_uncached);
	}

	if (size <= 0x2000) {
		phys_addr_t addr = mm_alloc_pages(mm_kernel, 1);
		return pg_map_kernel(addr, 0x2000, pg_uncached);
	}

	return NULL;
}

static void ac97_irq_func(int irq, void *arg)
{
	struct ac97 *ac97 = arg;
	uint16_t port = ac97->na_bus_port;

	void *lock_local = &ac97->lock;
	unsigned int sr;

	spin_enter(&lock_local);

	if (((sr = cpu_in16(port + 0x16)) & 0x1C) != 0) {
		cpu_out16(port + 0x16, (uint16_t)(sr | 0x1C));

		event_signal(ac97->event);
		cpu_add32(&ac97->irq_count, 1);

		if ((sr & 0x04) != 0) {
			uint8_t val = (uint8_t)(cpu_in8(port + 0x1B) & 0xFE);
			cpu_out8(port + 0x1B, val);
		}
	}

	spin_leave(&lock_local);

	(void)irq;
}

static int ac97_write_locked(struct ac97 *ac97,
	size_t size, const void *buffer)
{
	uint16_t port = ac97->na_bus_port;
	unsigned int val;

	val = cpu_in8(port + 0x15);
	val = ((val + 1) & 0x1F);

	if (val == (int)cpu_in8(port + 0x14))
		return DE_RETRY;

	memcpy(ac97->buffer_array[val], buffer, size);
	ac97->bd_list[(2 * val) + 1] = (uint32_t)((size / 2) | 0x80000000);

	cpu_out8(port + 0x15, (uint8_t)val);

	val = cpu_in8(port + 0x1B);

	if ((val & 0x1D) != 0x1D)
		val |= 0x1D, cpu_out8(port + 0x1B, (uint8_t)val);

	return 0;
}

static int n_write(struct vfs_node *node,
	uint64_t offset, size_t *size, const void *buffer)
{
	struct ac97 *ac97 = node->internal_data;
	size_t write_size = *size;
	int r = 0;

	(void)offset;
	*size = 0;

	if ((write_size % sizeof(uint32_t)) != 0)
		return DE_ALIGNMENT;

	if (((addr_t)buffer % (addr_t)sizeof(uint32_t)) != 0)
		return DE_ALIGNMENT;

	if (write_size > ac97->bd_size)
		write_size = ac97->bd_size;

	if (write_size > 0) {
		void *lock_local = &ac97->lock;

		spin_enter(&lock_local);

		if ((r = ac97_write_locked(ac97, write_size, buffer)) == 0)
			*size = write_size;

		spin_leave(&lock_local);
	}

	if (r == DE_RETRY) {
		cpu_add32(&ac97->wait_count, 1);

		if (event_wait(ac97->event, 2000) != 0)
			return DE_BUSY;
	}

	return r;
}

static void ac97_test(struct vfs_node *node)
{
	struct ac97 *ac97 = node->internal_data;

	static const uint32_t data[16]; /* STATIC */
	int i, r;

	for (i = 0; i < 64; i++) {
		size_t size = sizeof(data);

		r = node->n_write(node, 0, &size, &data[0]);

		if (r != 0 && r != DE_RETRY)
			return;
	}

	printk("[AC97] Test Successful, IRQ Count %u, Wait Count %u\n",
		(unsigned int)ac97->irq_count,
		(unsigned int)ac97->wait_count);
}

static int ac97_init_0(struct ac97 *ac97)
{
	unsigned int val;
	int i;

	printk("[AC97] Sound Card Found (%04X %04X)\n",
		ac97->pci->vendor_id, ac97->pci->device_id);

	if (ac97->na_mix_port == 0 || ac97->na_bus_port == 0)
		return DE_UNSUPPORTED;

	if (ac97->na_mix_port == ac97->na_bus_port)
		return DE_UNSUPPORTED;

	printk("[AC97] Native Audio Mixer Base Address %04X\n",
		(unsigned int)ac97->na_mix_port);

	printk("[AC97] Native Audio Bus Mastering Base Address %04X\n",
		(unsigned int)ac97->na_bus_port);

	if (!(ac97->event = event_create(0)))
		return DE_MEMORY;

	if (!pci_install_handler(ac97->pci, ac97, ac97_irq_func)) {
		printk("[AC97] IRQ Install Error\n");
		return DE_UNSUPPORTED;
	}

	/*
	 * Write to the global control register.
	 */
	cpu_out16(ac97->na_bus_port + 0x2C, 0x0000), delay(10000000);
	cpu_out16(ac97->na_bus_port + 0x2C, 0x0002), delay(10000000);

	/*
	 * Write to the mixer reset register.
	 */
	cpu_out16(ac97->na_mix_port + 0x00, 0x0000);

	/*
	 * Read the powerdown control/status register.
	 */
	val = cpu_in16(ac97->na_mix_port + 0x26);
	printk("[AC97] Powerdown Control/Status %04X\n", val);

	/*
	 * Write to the control register (PCM Out).
	 */
	cpu_out8(ac97->na_bus_port + 0x1B, 0x00);

	/*
	 * Write to the status register (PCM Out).
	 */
	cpu_out16(ac97->na_bus_port + 0x16, 0x1C);

	/*
	 * Set the buffer descriptor list (PCM Out).
	 */
	{
		uint32_t *p = ac97_alloc(0x1000);

		if ((val = (uint32_t)((phys_addr_t)p)) == 0)
			return DE_MEMORY;

		memset(p, 0, 0x1000);

		ac97->bd_list = p;
		ac97->bd_size = 0x2000;

		for (i = 31; i >= 0; i--) {
			if ((p = ac97_alloc(ac97->bd_size)) == NULL)
				return DE_MEMORY;

			memset(p, 0, ac97->bd_size);

			ac97->bd_list[2 * i] = (uint32_t)((phys_addr_t)p);
			ac97->buffer_array[i] = p;
		}

		cpu_out32(ac97->na_bus_port + 0x10, val);
	}

	/*
	 * Write to the global control register.
	 */
	cpu_out16(ac97->na_bus_port + 0x2C, 0x0003);

	/*
	 * Mount the device node.
	 */
	for (i = 0; i < 10; i++) {
		struct vfs_node *node;
		char name[24];

		int r = snprintf(&name[0], sizeof(name),
			"/dev/dancy-audio/%d", i);

		if (r != 18)
			return DE_UNEXPECTED;

		r = vfs_open(&name[0], &node, 0,
			vfs_mode_create | vfs_mode_exclusive);

		if (node != NULL)
			node->n_release(&node);

		if (r == DE_BUSY)
			continue;

		if (r != 0)
			return r;

		if ((node = malloc(sizeof(*node))) == NULL)
			return DE_MEMORY;

		vfs_init_node(node, 0);

		node->count = 1;
		node->type = vfs_type_character;

		node->internal_data = ac97;
		node->n_write = n_write;

		ac97_test(node);

		r = vfs_mount(name, node);
		node->n_release(&node);

		if (r != 0)
			return r;

		break;
	}

	return 0;
}

static int ac97_init(struct pci_id *pci)
{
	uint32_t cmd, bar[2];
	int r = DE_UNSUPPORTED;

	cmd = pci_read(pci, 0x04) & 0xFFFF;

	bar[0] = pci_read(pci, 0x10);
	bar[1] = pci_read(pci, 0x14);

	if ((bar[0] & 0xFFFF0001) == 1 && (bar[1] & 0xFFFF0001) == 1) {
		struct ac97 *ac97;

		if ((ac97 = malloc(sizeof(*ac97))) == NULL)
			return DE_MEMORY;

		memset(ac97, 0, sizeof(*ac97));

		ac97->pci = pci;
		ac97->na_mix_port = (uint16_t)(bar[0] & 0xFFFC);
		ac97->na_bus_port = (uint16_t)(bar[1] & 0xFFFC);

		pci_write(pci, 0x04, ((cmd & 0xFFFFFFF8) | 0x05));

		r = ac97_init_0(ac97);
	}

	return (r != DE_UNSUPPORTED) ? r : 0;
}

PCI_DRIVER(ac97_init, -1, -1, 0x04, 0x01, -1);
