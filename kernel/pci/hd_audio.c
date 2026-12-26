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
 * pci/hd_audio.c
 *      Sound card driver (High Definition Audio)
 */

#include <dancy.h>

struct hda {
	struct pci_id *pci;
	uint8_t *base;
	size_t size;

	struct {
		int oss;
		int iss;
		int bss;
		int nsdo;
		int b64;
	} gcap;
};

static int hda_init_0(struct hda *hda)
{
	uint32_t val;

	printk("[HDA] Sound Card Found (%04X %04X)\n",
		hda->pci->vendor_id, hda->pci->device_id);

	printk("[HDA] Base Address %08llX, Size %08X\n",
		(unsigned long long)((addr_t)hda->base),
		(unsigned int)((addr_t)hda->size));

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
