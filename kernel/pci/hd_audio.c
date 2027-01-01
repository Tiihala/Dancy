/*
 * Copyright (c) 2026, 2027 Antti Tiihala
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
 * pci/hd_audio.c
 *      Sound card driver (High Definition Audio)
 */

#include <dancy.h>

struct hda {
	struct pci_id *pci;
	uint8_t *base;
	size_t size;

	int lock;
	int state;

	struct {
		int oss;
		int iss;
		int bss;
		int nsdo;
		int b64;
	} gcap;

	event_t event;
	uint32_t irq_count;

	uint32_t *rirb_base;
	uint32_t *corb_base;

	int rirb_size;
	int corb_size;
};

static int hda_task(void *arg)
{
	struct hda *hda = arg;

	task_set_cmdline(task_current(), NULL, "[hda]");

	while (hda->state == 0) {
		const uint32_t gis_bit = (1u << 31);
		const uint32_t cis_bit = (1u << 30);

		uint32_t interrupt_status;
		int corb_status, rirb_status;

		event_wait(hda->event, 500);
		interrupt_status = cpu_read32(hda->base + 0x24);

		if ((interrupt_status & gis_bit) == 0)
			continue;

		spin_lock_yield(&hda->lock);

		if ((interrupt_status & cis_bit) != 0) {
			corb_status = (int)cpu_read8(hda->base + 0x4D) & 0x01;
			cpu_write8(hda->base + 0x4D, (uint8_t)corb_status);

			if ((corb_status & 0x01) != 0)
				printk("[HDA] CORB Memory Error\n");

			rirb_status = (int)cpu_read8(hda->base + 0x5D) & 0x05;
			cpu_write8(hda->base + 0x5D, (uint8_t)rirb_status);

			if ((rirb_status & 0x04) != 0)
				printk("[HDA] Response Overrun Interrupt\n");
		}

		spin_unlock(&hda->lock);
	}

	return 0;
}

static void *hda_alloc(size_t size)
{
	if (size <= 0x1000) {
		phys_addr_t addr = mm_alloc_pages(mm_kernel, 0);
		return pg_map_kernel(addr, 0x1000, pg_uncached);
	}

	return NULL;
}

static void hda_irq_func(int irq, void *arg)
{
	struct hda *hda = arg;

	event_signal(hda->event);
	cpu_add32(&hda->irq_count, 1);

	(void)irq;
}

static int n_write(struct vfs_node *node,
	uint64_t offset, size_t *size, const void *buffer)
{
	struct hda *hda = node->internal_data;
	size_t write_size = *size;
	int r = 0;

	(void)offset;
	*size = 0;

	if ((write_size % sizeof(uint32_t)) != 0)
		return DE_ALIGNMENT;

	if (((addr_t)buffer % (addr_t)sizeof(uint32_t)) != 0)
		return DE_ALIGNMENT;

	if (hda->state != 0)
		return DE_WRITE;

	return r;
}

static int hda_init_0(struct hda *hda)
{
	uint32_t val;
	int i;

	printk("[HDA] Sound Card Found (%04X %04X)\n",
		hda->pci->vendor_id, hda->pci->device_id);

	printk("[HDA] Base Address %08llX, Size %08X\n",
		(unsigned long long)((addr_t)hda->base),
		(unsigned int)((addr_t)hda->size));

	if (!(hda->event = event_create(0)))
		return DE_MEMORY;

	if (!pci_install_handler(hda->pci, hda, hda_irq_func)) {
		printk("[HDA] IRQ Install Error\n");
		return DE_UNSUPPORTED;
	}

	/*
	 * Read the version and global capabilities.
	 */
	{
		val = cpu_read32(hda->base + 0x00);

		hda->gcap.oss  = (int)((val >> 12) & 0x0F);
		hda->gcap.iss  = (int)((val >>  8) & 0x0F);
		hda->gcap.bss  = (int)((val >>  3) & 0x1F);
		hda->gcap.nsdo = (int)((val >>  1) & 0x03);
		hda->gcap.b64  = (int)((val >>  0) & 0x01);

		printk("[HDA] Specification Version %d.%d\n",
			(int)((val >> 24) & 0xFF), (int)((val >> 16) & 0xFF));

		printk("[HDA] Output Streams %d, Input Streams %d, "
			"Bidirectional Streams %d, %d Bits\n",
			hda->gcap.oss, hda->gcap.iss, hda->gcap.bss,
			(hda->gcap.b64 != 0) ? 64 : 32);

		if (hda->gcap.oss == 0)
			return DE_UNSUPPORTED;
	}

	/*
	 * Try to reset the controller.
	 */
	{
		const uint32_t gctl_mask = 0xFFFFFEFC;
		int t1, t2;

		val = cpu_read32(hda->base + 0x08);
		cpu_write32(hda->base + 0x08, (val & gctl_mask));

		for (t1 = 0; /* void */; t1++) {
			if ((cpu_read32(hda->base + 0x08) & 1) == 0)
				break;

			if (t1 == 2000)
				return DE_UNSUPPORTED;

			cpu_halt(1);
		}

		cpu_halt(4);

		val = cpu_read32(hda->base + 0x08);
		cpu_write32(hda->base + 0x08, ((val & gctl_mask) | 1));

		for (t2 = 0; /* void */; t2++) {
			if ((cpu_read32(hda->base + 0x08) & 1) != 0)
				break;

			if (t2 == 2000)
				return DE_UNSUPPORTED;

			cpu_halt(1);
		}

		cpu_halt(4);

		printk("[HDA] Reset Completed (%d/%d)\n", t1, t2);
	}

	/*
	 * Allocate the RIRB and CORB buffers.
	 */
	{
		const size_t s = 0x1000;
		uint32_t *m = hda_alloc(s);

		if (m == NULL)
			return DE_MEMORY;

		memset(m, 0, s);

		hda->rirb_base = &m[0];
		hda->corb_base = &m[(s / 2) / sizeof(*m)];
	}

	/*
	 * Write to the CORB and RIRB control registers.
	 */
	{
		val = cpu_read8(hda->base + 0x4C) & 0xFC;
		cpu_write8(hda->base + 0x4C, (uint8_t)val);

		val = cpu_read8(hda->base + 0x5C) & 0xF8;
		cpu_write8(hda->base + 0x5C, (uint8_t)val);
	}

	/*
	 * Set the RIRB and CORB sizes.
	 */
	{
		int rirb_bit = 0, corb_bit = 0;
		int rirb_val, corb_val;

		rirb_val = (int)cpu_read8(hda->base + 0x5E);

		if ((rirb_val & 0x10) != 0)
			rirb_bit = 1, hda->rirb_size = 2;

		if ((rirb_val & 0x20) != 0)
			rirb_bit = 2, hda->rirb_size = 16;

		if ((rirb_val & 0x40) != 0)
			rirb_bit = 4, hda->rirb_size = 256;

		corb_val = (int)cpu_read8(hda->base + 0x4E);

		if ((corb_val & 0x10) != 0)
			corb_bit = 1, hda->corb_size = 2;

		if ((corb_val & 0x20) != 0)
			corb_bit = 2, hda->corb_size = 16;

		if ((corb_val & 0x40) != 0)
			corb_bit = 4, hda->corb_size = 256;

		printk("[HDA] RIRB Size %d Entries, CORB Size %d Entries\n",
			hda->rirb_size, hda->corb_size);

		if (rirb_bit == 0 || corb_bit == 0)
			return DE_UNSUPPORTED;

		rirb_val = ((rirb_val & 0xFC) | rirb_bit);
		corb_val = ((corb_val & 0xFC) | corb_bit);

		cpu_write8(hda->base + 0x5E, (uint8_t)rirb_val);
		cpu_write8(hda->base + 0x4E, (uint8_t)corb_val);
	}

	/*
	 * Write to the other RIRB registers.
	 */
	{
		val = (uint32_t)((phys_addr_t)((void *)hda->rirb_base));

		if (val == 0)
			return DE_UNEXPECTED;

		cpu_write32(hda->base + 0x50, val);

		if (hda->gcap.b64)
			cpu_write32(hda->base + 0x54, 0);

		val = cpu_read16(hda->base + 0x58) & 0x7FFF;
		cpu_write16(hda->base + 0x58, (uint16_t)(val | 0x8000));

		val = cpu_read16(hda->base + 0x5A) & 0xFF00;
		cpu_write16(hda->base + 0x5A, (uint16_t)(val | 0x0001));
	}

	/*
	 * Write to the other CORB registers.
	 */
	{
		int t1, t2;

		val = (uint32_t)((phys_addr_t)((void *)hda->corb_base));

		if (val == 0)
			return DE_UNEXPECTED;

		cpu_write32(hda->base + 0x40, val);

		if (hda->gcap.b64)
			cpu_write32(hda->base + 0x44, 0);

		val = cpu_read16(hda->base + 0x48) & 0xFF00;
		cpu_write16(hda->base + 0x48, (uint16_t)(val | 0x0000));

		/*
		 * Set the 'CORB Read Pointer Reset' bit.
		 */
		val = cpu_read16(hda->base + 0x4A) & 0x7FFF;
		cpu_write16(hda->base + 0x4A, (uint16_t)(val | 0x8000));

		for (t1 = 0; /* void */; t1++) {
			if ((cpu_read16(hda->base + 0x4A) & 0x8000) != 0)
				break;

			if (t1 == 2000)
				return DE_UNSUPPORTED;

			cpu_halt(1);
		}

		/*
		 * Clear the 'CORB Read Pointer Reset' bit.
		 */
		val = cpu_read16(hda->base + 0x4A) & 0x7FFF;
		cpu_write16(hda->base + 0x4A, (uint16_t)(val | 0x0000));

		for (t2 = 0; /* void */; t2++) {
			if ((cpu_read16(hda->base + 0x4A) & 0x8000) == 0)
				break;

			if (t2 == 2000)
				return DE_UNSUPPORTED;

			cpu_halt(1);
		}

		printk("[HDA] CORBRP Reset Completed (%d/%d)\n", t1, t2);
	}

	/*
	 * Write to the CORB and RIRB control registers.
	 */
	{
		val = cpu_read8(hda->base + 0x4C) & 0xFC;
		cpu_write8(hda->base + 0x4C, (uint8_t)(val | 0x03));

		val = cpu_read8(hda->base + 0x5C) & 0xF8;
		cpu_write8(hda->base + 0x5C, (uint8_t)(val | 0x07));

		printk("[HDA] CORB DMA Enabled, RIRB DMA Enabled\n");
	}

	/*
	 * Create a kernel task for this driver.
	 */
	if (!task_create(hda_task, hda, task_detached))
		return DE_MEMORY;

	/*
	 * Write to the interrupt control register.
	 */
	{
		val = 0;

		for (i = 0; i < hda->gcap.bss; i++)
			val = (val << 1) | 1;

		for (i = 0; i < hda->gcap.oss; i++)
			val = (val << 1) | 1;

		for (i = 0; i < hda->gcap.iss; i++)
			val = (val << 1) | 1;

		val = (val | (1u << 31) | (1u << 30));

		cpu_write32(hda->base + 0x20, val);
	}

	/*
	 * Read the state change status register.
	 */
	{
		val = cpu_read16(hda->base + 0x0E);

		for (i = 0; i < 15; i++) {
			uint32_t b = (uint32_t)(1u << i);

			if ((val & b) == 0)
				continue;

			printk("[HDA] SDIWAKE[%d] Flag Set\n", i);
		}
	}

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

		node->internal_data = hda;
		node->n_write = n_write;

		r = vfs_mount(name, node);
		node->n_release(&node);

		if (r != 0)
			return r;

		break;
	}

	return 0;
}

static phys_addr_t get_base(struct pci_id *pci, int offset)
{
	phys_addr_t base = (phys_addr_t)pci_read(pci, offset), base_high = 0;
	int io_space = (int)(base & 1);
	int type = (int)((base >> 1) & 3);

	if (io_space)
		return (phys_addr_t)(1);

	base &= 0xFFFFFFF0u;

	if (type == 2) {
		base_high = (phys_addr_t)pci_read(pci, offset + 4);
		base |= ((base_high << 16) << 16);
#ifdef DANCY_32
		if (base_high)
			base = 0;
#endif
	}

	return base;
}

static size_t get_size(struct pci_id *pci, int offset)
{
	uint32_t val, saved;

	saved = pci_read(pci, offset);

	pci_write(pci, offset, 0xFFFFFFFFu);
	val = pci_read(pci, offset);

	pci_write(pci, offset, saved);

	return (size_t)((~(val & 0xFFFFFFF0u)) + 1u);
}

static int hda_init(struct pci_id *pci)
{
	uint32_t cmd = pci_read(pci, 0x04) & 0xFFFF;
	phys_addr_t addr = get_base(pci, 0x10);

	int r = DE_UNSUPPORTED;

	if ((cmd & 2) != 0 && addr > 1 && addr < SIZE_MAX) {
		size_t size = get_size(pci, 0x10);
		void *base = pg_map_kernel(addr, size, pg_uncached);

		if (base != NULL) {
			struct hda *hda;

			if ((hda = malloc(sizeof(*hda))) == NULL)
				return DE_MEMORY;

			memset(hda, 0, sizeof(*hda));

			hda->pci = pci;
			hda->base = base;
			hda->size = size;

			pci_write(pci, 0x04, cmd | 4);

			r = hda_init_0(hda);
		}
	}

	return (r != DE_UNSUPPORTED) ? r : 0;
}

PCI_DRIVER(hda_init, -1, -1, 0x04, 0x03, -1);
