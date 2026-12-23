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
	uint16_t namb_port;
	uint16_t namm_port;
};

static int ac97_init_0(struct ac97 *ac97)
{
	printk("[AC97] Sound Card Found (%04X %04X)\n",
		ac97->pci->vendor_id, ac97->pci->device_id);

	printk("[AC97] NAMB Port %04X, NAMM Port %04X\n",
		(unsigned int)ac97->namb_port, (unsigned int)ac97->namm_port);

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
		ac97->namb_port = (uint16_t)(bar[0] & 0xFFFC);
		ac97->namm_port = (uint16_t)(bar[1] & 0xFFFC);

		pci_write(pci, 0x04, cmd | 5);

		r = ac97_init_0(ac97);
	}

	return (r != DE_UNSUPPORTED) ? r : 0;
}

PCI_DRIVER(ac97_init, -1, -1, 0x04, 0x01, -1);
