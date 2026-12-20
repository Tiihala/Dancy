/*
 * Copyright (c) 2021, 2022, 2023, 2026 Antti Tiihala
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
 * base/pg.c
 *      Page translation and protection
 */

#include <dancy.h>

cpu_native_t pg_kernel;
static void *pg_kernel_pde;

static mtx_t pg_mtx;
static int pg_ready;

static addr_t pg_apic_base_vaddr;

static int pg_rw_lock;
static addr_t pg_rw_entry;
static addr_t pg_rw_vaddr;

enum pg_size_type {
	pg_mega_type = 1,
	pg_giga_type = 2
};

#ifdef DANCY_32

static const cpu_native_t pg_cr3_mask = (cpu_native_t)(0xFFFFF000);

static uint32_t pg_alloc_static_page(void)
{
	return (uint32_t)((phys_addr_t)heap_alloc_static_page());
}

static void *pg_create_cr3(void)
{
	uint32_t *pde = (uint32_t *)mm_alloc_pages(mm_addr32, 0);

	if (pde) {
		memset(pde, 0, 0x1000);
		memcpy(pde, pg_kernel_pde, 256);
	}

	return pde;
}

static int pg_free_pte(uint32_t *pte, int sync_arctic)
{
	struct task *current = task_current();
	phys_addr_t p;
	int i, r = 0;

	for (i = 0; i < 1024; i++) {
		if (pte[i] == 0)
			continue;
		if (sync_arctic && (pte[i] & 0x800) != 0) {
			pte[i] ^= 0x800;
			r += 1;
			continue;
		}
		p = (phys_addr_t)pte[i], pte[i] = 0;
		mm_free_page(p);
		current->pg_user_memory -= 0x1000;
	}

	return r;
}

static void pg_delete_cr3(cpu_native_t cr3, int sync_arctic)
{
	const uint32_t entry_mask = 0xFFFFF000;
	uint32_t *pde, *pte;
	int i;

	/*
	 * Page-directory table.
	 */
	pde = (uint32_t *)(cr3 & pg_cr3_mask);

	for (i = 64; i < 1024; i++) {
		if ((pde[i] & 0x01) == 0)
			continue;
		if ((pde[i] & 0x80) != 0)
			continue;
		/*
		 * Page table.
		 */
		pte = (uint32_t *)(pde[i] & entry_mask);

		if (pg_free_pte(pte, sync_arctic))
			continue;

		pde[i] = 0;
		mm_free_page((phys_addr_t)pte);
	}

	if (sync_arctic)
		return;

	memset(pde, 0, 0x1000);
	mm_free_page((phys_addr_t)pde);
}

static int pg_map_identity(phys_addr_t addr, int type, int page_type)
{
	uint32_t page_bits = 0x23;
	int offset = (int)(addr >> 22);
	uint32_t page, *ptr;

	if (addr < 0x10000000 && page_type != 0)
		return 1;

	/*
	 * Page-directory table.
	 */
	ptr = (uint32_t *)pg_kernel;

	if (!pg_kernel_pde)
		pg_kernel_pde = ptr;

	if (page_type == pg_mega_type) {
		if ((ptr[offset] & 1) != 0) {
			if ((ptr[offset] & 0x80) == 0)
				return 1;
			return 0;
		}

		page = (uint32_t)(addr & 0xFFC00000);

		if ((type & pg_uncached) != 0)
			page_bits |= 0x18;

		if (page < 0x10000000)
			page_bits |= 0x100;

		page_bits |= 0x80;
		ptr[offset] = page | page_bits;

		return 0;
	}

	if ((ptr[offset] & 1) == 0) {
		if ((page = pg_alloc_static_page()) == 0)
			return 1;
		ptr[offset] = page | page_bits;

	} else if ((ptr[offset] & 0x80) != 0) {
		return 1;
	}

	/*
	 * Page table.
	 */
	page = (uint32_t)(addr & 0xFFFFF000);
	ptr = (uint32_t *)(ptr[offset] & 0xFFFFF000);

	if ((type & pg_uncached) != 0)
		page_bits |= 0x18;

	if (page < 0x10000000 && page != pg_rw_vaddr)
		page_bits |= 0x100;

	offset = (int)((addr >> 12) & 0x3FF);

	if (page == pg_apic_base_vaddr) {
		page_bits |= 0x18;
		ptr[offset] = (uint32_t)kernel->apic_base_addr | page_bits;
		return 0;
	}

	if ((ptr[offset] & 1) == 0)
		ptr[offset] = page | page_bits;
	else if ((type & pg_uncached) != 0)
		ptr[offset] |= 0x18;

	return 0;
}

static int pg_map_virtual(cpu_native_t cr3,
	addr_t vaddr, phys_addr_t addr, int type)
{
	uint32_t page_bits = 0x27;
	int offset = (int)(vaddr >> 22);
	uint32_t page, *ptr;

	/*
	 * Page-directory table.
	 */
	ptr = (uint32_t *)(cr3 & pg_cr3_mask);

	if ((ptr[offset] & 1) == 0) {
		if ((page = (uint32_t)mm_alloc_page()) == 0)
			return 1;
		memset((void *)page, 0, 0x1000);
		ptr[offset] = page | page_bits;

	} else if ((ptr[offset] & 0x80) != 0) {
		return 1;
	}

	/*
	 * Page table.
	 */
	page = (uint32_t)(addr & 0xFFFFF000);
	ptr = (uint32_t *)(ptr[offset] & 0xFFFFF000);

	offset = (int)((vaddr >> 12) & 0x3FF);

	if ((type & pg_blocked) != 0)
		page_bits &= 0xFFE;

	if ((type & pg_readonly) != 0)
		page_bits &= 0xFFD;

	if ((type & pg_arctic) != 0)
		page_bits |= 0x800;

	if (ptr[offset] == 0) {
		ptr[offset] = page | page_bits;
	} else {
		uint32_t old_page = ptr[offset] & 0xFFFFF000;
		ptr[offset] = page | page_bits;
		mm_free_page((phys_addr_t)old_page);
		task_current()->pg_user_memory -= 0x1000;
	}

	return 0;
}

void *pg_get_entry(cpu_native_t cr3, const void *pte)
{
	addr_t addr = (addr_t)pte;
	int offset = (int)(addr >> 22);
	uint32_t *ptr;

	/*
	 * Page-directory table.
	 */
	ptr = (uint32_t *)(cr3 & pg_cr3_mask);

	if ((ptr[offset] & 1) == 0 || (ptr[offset] & 0x80) != 0)
		return NULL;

	/*
	 * Page table.
	 */
	ptr = (uint32_t *)(ptr[offset] & 0xFFFFF000);
	offset = (int)((addr >> 12) & 0x3FF);

	return &ptr[offset];
}

static const phys_addr_t pg_mega_size = 0x400000;

#endif

#ifdef DANCY_64

static const cpu_native_t pg_cr3_mask = (cpu_native_t)(0xFFFFFFFFFFFFF000ull);

static uint64_t pg_alloc_static_page(void)
{
	uint64_t page = 0;
	void *p;

	if (pg_ready) {
		if ((p = (void *)mm_alloc_pages(mm_addr32, 0)) != NULL)
			memset(p, 0, 4096);
		page = (uint64_t)((phys_addr_t)p);
	}

	if (!page)
		page = (uint64_t)((phys_addr_t)heap_alloc_static_page());

	return page;
}

static void *pg_create_cr3(void)
{
	uint64_t page_bits = 0x27;
	uint64_t *pml4e, *pdpe, *pde;

	if ((pml4e = (uint64_t *)mm_alloc_pages(mm_addr32, 0)) == NULL)
		return NULL;

	if ((pdpe = (uint64_t *)mm_alloc_page()) == NULL) {
		mm_free_page((phys_addr_t)pml4e);
		return NULL;
	}

	if ((pde = (uint64_t *)mm_alloc_page()) == NULL) {
		mm_free_page((phys_addr_t)pdpe);
		mm_free_page((phys_addr_t)pml4e);
		return NULL;
	}

	memset(pml4e, 0, 0x1000);
	memset(pdpe, 0, 0x1000);
	memset(pde, 0, 0x1000);

	memcpy(pde, pg_kernel_pde, 1024);

	pdpe[0] = (uint64_t)pde | page_bits;
	pml4e[0] = (uint64_t)pdpe | page_bits;
	pml4e[511] = *(((uint64_t *)pg_kernel) + 511);

	return pml4e;
}

static int pg_free_pte(uint64_t *pte, int sync_arctic)
{
	struct task *current = task_current();
	phys_addr_t p;
	int i, r = 0;

	for (i = 0; i < 512; i++) {
		if (pte[i] == 0)
			continue;
		if (sync_arctic && (pte[i] & 0x800) != 0) {
			pte[i] ^= 0x800;
			r += 1;
			continue;
		}
		p = (phys_addr_t)pte[i], pte[i] = 0;
		p &= 0x000FFFFFFFFFF000ull;
		mm_free_page(p);
		current->pg_user_memory -= 0x1000;
	}

	return r;
}

static void pg_delete_cr3(cpu_native_t cr3, int sync_arctic)
{
	const uint64_t entry_mask = 0x000FFFFFFFFFF000ull;
	uint64_t *pml4e, *pdpe, *pde, *pte;
	int i, j, k;

	/*
	 * Page-map-level-4 table.
	 */
	pml4e = (uint64_t *)(cr3 & pg_cr3_mask);

	for (i = 0; i < 256; i++) {
		if ((pml4e[i] & 1) == 0)
			continue;

		/*
		 * Page-directory-pointer table.
		 */
		pdpe = (uint64_t *)(pml4e[i] & entry_mask);

		for (j = 0; j < 512; j++) {
			if ((pdpe[j] & 0x01) == 0)
				continue;
			if ((pdpe[j] & 0x80) != 0)
				continue;

			/*
			 * Page-directory table.
			 */
			pde = (uint64_t *)(pdpe[j] & entry_mask);

			for (k = (j > 0 ? 0 : 128); k < 512; k++) {
				if ((pde[k] & 0x01) == 0)
					continue;
				if ((pde[k] & 0x80) != 0)
					continue;
				/*
				 * Page table.
				 */
				pte = (uint64_t *)(pde[k] & entry_mask);

				if (pg_free_pte(pte, sync_arctic))
					continue;

				pde[k] = 0;
				mm_free_page((phys_addr_t)pte);
			}

			if (sync_arctic)
				continue;

			pdpe[j] = 0;
			mm_free_page((phys_addr_t)pde);
		}

		if (sync_arctic)
			continue;

		pml4e[i] = 0;
		mm_free_page((phys_addr_t)pdpe);
	}

	if (sync_arctic)
		return;

	memset(pml4e, 0, 0x1000);
	mm_free_page((phys_addr_t)pml4e);
}

static int pg_map_identity(phys_addr_t addr, int type, int page_type)
{
	uint64_t page_bits = 0x23;
	int pml4e_offset = (int)(addr >> 39);
	int pdpe_offset = (int)((addr >> 30) & 0x1FF);
	int offset = (int)((addr >> 21) & 0x1FF);
	uint64_t page, *ptr;

	if (addr < 0x10000000 && page_type != 0)
		return 1;

	if (pml4e_offset > 0xFF)
		return 1;

	/*
	 * The extended type is not identity mapped. The last entry of the
	 * Page-map-level-4 is used. It is able to map the address range:
	 *
	 *   Physical                Virtual
	 *   0000 0000 0000 0000     FFFF FF80 0000 0000
	 *        .... ....               .... ....
	 *   0000 007F FFFF FFFF     FFFF FFFF FFFF FFFF
	 */
	if ((type & pg_extended) != 0) {
		if (pml4e_offset)
			return 1;

		pml4e_offset = 511;
	}

	/*
	 * Page-map-level-4 table.
	 */
	ptr = (uint64_t *)pg_kernel;

	if ((ptr[pml4e_offset] & 1) == 0) {
		if ((page = pg_alloc_static_page()) == 0)
			return 1;
		ptr[pml4e_offset] = page | page_bits;
	}

	/*
	 * Page-directory-pointer table.
	 */
	ptr = (uint64_t *)(ptr[pml4e_offset] & 0xFFFFFFFFFFFFF000ull);

	if (page_type == pg_giga_type) {
		/*
		 * "EDX bit 26 as returned by CPUID function 8000_0001h
		 *  indicates 1-Gbyte page support." - AMD64 Manual
		 *
		 * From Intel (CPUID Instruction):
		 *
		 * Initial EAX   Information Provided about the Processor
		 *  80000001H    EDX  Bit 26: 1-Gbyte pages are available if 1
		 */
		if (kernel->cpu_feature.gpage == 0)
			return 1;

		if ((ptr[pdpe_offset] & 1) != 0) {
			if ((ptr[pdpe_offset] & 0x80) == 0)
				return 1;
			return 0;
		}

		page = (uint64_t)(addr & 0xFFFFFFFFC0000000ull);

		if ((type & pg_uncached) != 0)
			page_bits |= 0x18;

		if ((type & pg_extended) != 0)
			page_bits |= 0x100;

		page_bits |= 0x80;
		ptr[pdpe_offset] = page | page_bits;

		return 0;
	}

	if ((ptr[pdpe_offset] & 1) == 0) {
		if ((page = pg_alloc_static_page()) == 0)
			return 1;
		ptr[pdpe_offset] = page | page_bits;

	} else if ((ptr[pdpe_offset] & 0x80) != 0) {
		return 1;
	}

	/*
	 * Page-directory table.
	 */
	ptr = (uint64_t *)(ptr[pdpe_offset] & 0xFFFFFFFFFFFFF000ull);

	if (!pg_kernel_pde)
		pg_kernel_pde = ptr;

	if (page_type == pg_mega_type) {
		if ((ptr[offset] & 1) != 0) {
			if ((ptr[offset] & 0x80) == 0)
				return 1;
			return 0;
		}

		page = (uint64_t)(addr & 0xFFFFFFFFFFE00000ull);

		if ((type & pg_uncached) != 0)
			page_bits |= 0x18;

		if (page < 0x10000000 || (type & pg_extended) != 0)
			page_bits |= 0x100;

		page_bits |= 0x80;
		ptr[offset] = page | page_bits;

		return 0;
	}

	if ((ptr[offset] & 1) == 0) {
		if ((page = pg_alloc_static_page()) == 0)
			return 1;
		ptr[offset] = page | page_bits;

	} else if ((ptr[offset] & 0x80) != 0) {
		return 1;
	}

	/*
	 * Page table.
	 */
	page = (uint64_t)(addr & 0xFFFFFFFFFFFFF000ull);
	ptr = (uint64_t *)(ptr[offset] & 0xFFFFFFFFFFFFF000ull);

	if ((type & pg_uncached) != 0)
		page_bits |= 0x18;

	if (page != pg_rw_vaddr) {
		if (page < 0x10000000 || (type & pg_extended) != 0)
			page_bits |= 0x100;
	}

	offset = (int)((addr >> 12) & 0x1FF);

	if (page == pg_apic_base_vaddr) {
		page_bits |= 0x18;
		ptr[offset] = (uint64_t)kernel->apic_base_addr | page_bits;
		return 0;
	}

	if ((ptr[offset] & 1) == 0)
		ptr[offset] = page | page_bits;
	else if ((type & pg_uncached) != 0)
		ptr[offset] |= 0x18;

	return 0;
}

static int pg_map_virtual(cpu_native_t cr3,
	addr_t vaddr, phys_addr_t addr, int type)
{
	uint64_t page_bits = 0x27;
	int pml4e_offset = (int)(vaddr >> 39);
	int pdpe_offset = (int)((vaddr >> 30) & 0x1FF);
	int offset = (int)((vaddr >> 21) & 0x1FF);
	uint64_t page, *ptr;

	if (pml4e_offset > 0xFF)
		return 1;

	/*
	 * Page-map-level-4 table.
	 */
	ptr = (uint64_t *)(cr3 & pg_cr3_mask);

	if ((ptr[pml4e_offset] & 1) == 0) {
		if ((page = (uint64_t)mm_alloc_page()) == 0)
			return 1;
		memset((void *)page, 0, 0x1000);
		ptr[pml4e_offset] = page | page_bits;
	}

	/*
	 * Page-directory-pointer table.
	 */
	ptr = (uint64_t *)(ptr[pml4e_offset] & 0xFFFFFFFFFFFFF000ull);

	if ((ptr[pdpe_offset] & 1) == 0) {
		if ((page = (uint64_t)mm_alloc_page()) == 0)
			return 1;
		memset((void *)page, 0, 0x1000);
		ptr[pdpe_offset] = page | page_bits;

	} else if ((ptr[pdpe_offset] & 0x80) != 0) {
		return 1;
	}

	/*
	 * Page-directory table.
	 */
	ptr = (uint64_t *)(ptr[pdpe_offset] & 0xFFFFFFFFFFFFF000ull);

	if ((ptr[offset] & 1) == 0) {
		if ((page = (uint64_t)mm_alloc_page()) == 0)
			return 1;
		memset((void *)page, 0, 0x1000);
		ptr[offset] = page | page_bits;

	} else if ((ptr[offset] & 0x80) != 0) {
		return 1;
	}

	/*
	 * Page table.
	 */
	page = (uint64_t)(addr & 0xFFFFFFFFFFFFF000ull);
	ptr = (uint64_t *)(ptr[offset] & 0xFFFFFFFFFFFFF000ull);

	offset = (int)((vaddr >> 12) & 0x1FF);

	if ((type & pg_blocked) != 0)
		page_bits &= 0xFFE;

	if ((type & pg_readonly) != 0)
		page_bits &= 0xFFD;

	if ((type & pg_arctic) != 0)
		page_bits |= 0x800;

	if ((type & pg_noexec) != 0 && kernel->cpu_feature.nxbit != 0)
		page_bits |= 0x8000000000000000ull;

	if (ptr[offset] == 0) {
		ptr[offset] = page | page_bits;
	} else {
		uint64_t old_page = ptr[offset] & 0x000FFFFFFFFFF000ull;
		ptr[offset] = page | page_bits;
		mm_free_page((phys_addr_t)old_page);
		task_current()->pg_user_memory -= 0x1000;
	}

	return 0;
}

void *pg_get_entry(cpu_native_t cr3, const void *pte)
{
	addr_t addr = (addr_t)pte;
	int pml4e_offset = (int)(addr >> 39);
	int pdpe_offset = (int)((addr >> 30) & 0x1FF);
	int offset = (int)((addr >> 21) & 0x1FF);
	uint64_t *ptr;

	if (pml4e_offset > 0xFF)
		return NULL;

	/*
	 * Page-map-level-4 table.
	 */
	ptr = (uint64_t *)(cr3 & pg_cr3_mask);

	if ((ptr[pml4e_offset] & 1) == 0)
		return NULL;

	/*
	 * Page-directory-pointer table.
	 */
	ptr = (uint64_t *)(ptr[pml4e_offset] & 0xFFFFFFFFFFFFF000ull);

	if ((ptr[pdpe_offset] & 1) == 0 || (ptr[pdpe_offset] & 0x80) != 0)
		return NULL;

	/*
	 * Page-directory table.
	 */
	ptr = (uint64_t *)(ptr[pdpe_offset] & 0xFFFFFFFFFFFFF000ull);

	if ((ptr[offset] & 1) == 0 || (ptr[offset] & 0x80) != 0)
		return NULL;

	/*
	 * Page table.
	 */
	ptr = (uint64_t *)(ptr[offset] & 0xFFFFFFFFFFFFF000ull);
	offset = (int)((addr >> 12) & 0x1FF);

	return &ptr[offset];
}

static const phys_addr_t pg_mega_size = 0x200000;
static const phys_addr_t pg_giga_size = 0x40000000;

#endif

int pg_init(void)
{
	static int run_once;

	size_t map_size = kernel->memory_map_size;
	int map_entries = (int)(map_size / sizeof(kernel->memory_map[0]));
	int i, j, r;

	if (!spin_trylock(&run_once))
		return DE_UNEXPECTED;

	if (mtx_init(&pg_mtx, mtx_plain) != thrd_success)
		return DE_UNEXPECTED;

	if ((pg_kernel = (cpu_native_t)heap_alloc_static_page()) == 0)
		return DE_MEMORY;

	if ((pg_rw_vaddr = (addr_t)heap_alloc_static_page()) == 0)
		return DE_MEMORY;

	pg_apic_base_vaddr = kernel->apic_base_vaddr;
	if (pg_apic_base_vaddr == 0 || (pg_apic_base_vaddr & 0x0FFF) != 0)
		return DE_UNEXPECTED;

	/*
	 * Map the modules (4 KiB pages).
	 */
	for (i = 0; i < kernel->module_count; i++) {
		size_t size;
		int map_count;
		phys_addr_t addr;

		/*
		 * The .text section.
		 */
		size = kernel->module[i].text_size;
		map_count = (int)((size + 0x0FFF) / 0x1000);
		addr = (phys_addr_t)kernel->module[i].text_addr;

		for (j = 0; j < map_count; j++) {
			pg_map_kernel(addr, 0x1000, pg_normal);
			addr += 0x1000;
		}

		/*
		 * The .rdata section.
		 */
		size = kernel->module[i].rdata_size;
		map_count = (int)((size + 0x0FFF) / 0x1000);
		addr = (phys_addr_t)kernel->module[i].rdata_addr;

		for (j = 0; j < map_count; j++) {
			pg_map_kernel(addr, 0x1000, pg_normal);
			addr += 0x1000;
		}

		/*
		 * The .data section.
		 */
		size = kernel->module[i].data_size;
		map_count = (int)((size + 0x0FFF) / 0x1000);
		addr = (phys_addr_t)kernel->module[i].data_addr;

		for (j = 0; j < map_count; j++) {
			pg_map_kernel(addr, 0x1000, pg_normal);
			addr += 0x1000;
		}

		/*
		 * The .bss section.
		 */
		size = kernel->module[i].bss_size;
		map_count = (int)((size + 0x0FFF) / 0x1000);
		addr = (phys_addr_t)kernel->module[i].bss_addr;

		for (j = 0; j < map_count; j++) {
			pg_map_kernel(addr, 0x1000, pg_normal);
			addr += 0x1000;
		}
	}

	/*
	 * Map the memory slot for read and write functions.
	 */
	pg_map_kernel((phys_addr_t)pg_rw_vaddr, 0x1000, pg_uncached);
	pg_rw_entry = (addr_t)pg_get_entry(pg_kernel, (void *)pg_rw_vaddr);

	if (pg_rw_entry == 0)
		return DE_UNEXPECTED;

	/*
	 * Create a special mapping for Local APIC registers.
	 */
	pg_map_kernel((phys_addr_t)pg_apic_base_vaddr, 0x1000, pg_uncached);

	/*
	 * Map the I/O APIC memory registers (IOREGSEL and IOWIN).
	 */
	if (kernel->io_apic_enabled) {
		for (i = 0; i < kernel->io_apic_count; i++) {
			phys_addr_t addr = kernel->io_apic[i].addr;

			pg_map_kernel(addr, 0x20, pg_uncached);
		}
	}

	/*
	 * Map the framebuffer (4 KiB pages).
	 */
	{
		size_t size = (size_t)(kernel->fb_height * kernel->fb_stride);
		int map_count = (int)((size + 0x0FFF) / 0x1000);
		phys_addr_t addr = kernel->fb_addr;

		for (i = 0; i < map_count; i++) {
			uint32_t *p = pg_map_kernel(addr, 0x1000, pg_normal);

			if ((p = pg_get_entry(pg_kernel, p)) == NULL)
				return DE_MEMORY;

			if (kernel->cpu_feature.patbit)
				*p = *p | 0x80;

			addr += 0x1000;
		}
	}

	/*
	 * Map the standard framebuffer (4 KiB pages, no global flag).
	 */
	{
		size_t size = kernel->fb_standard_size;
		int map_count = (int)((size + 0x0FFF) / 0x1000);
		phys_addr_t addr = kernel->fb_standard_addr;

		for (i = 0; i < map_count; i++) {
			uint32_t *p = pg_map_kernel(addr, 0x1000, pg_normal);

			if ((p = pg_get_entry(pg_kernel, p)) == NULL)
				return DE_MEMORY;

			*p = *p & 0xFFFFFEFF;
			addr += 0x1000;
		}
	}

	/*
	 * Map the PCI memory mapped configuration areas (4 KiB pages).
	 */
	for (i = 0; i < kernel->pci_device_count; i++) {
		phys_addr_t addr = kernel->pci_device[i].ecam;

		if (addr)
			pg_map_kernel(addr, 0x1000, pg_uncached);
	}

	/*
	 * Map other kernel memory areas from address 0 to 0xFFFFFFFF.
	 * It is safe to run the pg_map_kernel function for areas that
	 * have been mapped already.
	 */
	for (i = 0; i < map_entries - 1; i++) {
		const uint32_t type_kernel = 0xE0000000;
		const uint32_t type_kernel_reserved = 0xE000FFFF;

		uint32_t type = kernel->memory_map[i].type;
		uint64_t base, next, size;
		phys_addr_t addr;

		if (type != type_kernel && type != type_kernel_reserved)
			continue;

		base = kernel->memory_map[i + 0].base;
		next = kernel->memory_map[i + 1].base;

		if (next != 0 && base >= next)
			return DE_UNEXPECTED;

		/*
		 * The memory map must contain this entry.
		 */
		if (base == 0x100000000ull)
			break;

		if (next > 0x100000000ull)
			return DE_UNEXPECTED;

		if (base < 0x1000)
			base = 0x1000;

		if (base >= next)
			continue;

		addr = (phys_addr_t)base;
		size = next - base;

		if (!pg_map_kernel(addr, (size_t)size, pg_normal))
			return DE_MEMORY;
	}

	r = cpu_ints(0);
	cpu_write_cr4(cpu_read_cr4() | (1u << 7) | (1u << 4));
	cpu_write_cr3(pg_kernel);

	/*
	 * Update the timer interrupt handler (I/O APIC)
	 * and restore the interrupt flag.
	 */
	{
		uint32_t a, *p;

		a = (uint32_t)kernel->apic_base_vaddr;
		p = (uint32_t *)((addr_t)&timer_apic_base[0]);
		cpu_write32(p, a);
#ifdef DANCY_64
		a = (uint32_t)(kernel->apic_base_vaddr >> 32);
		p = (uint32_t *)((addr_t)&timer_apic_base[4]);
		cpu_write32(p, a);
#endif
		cpu_ints(r);
	}

	cpu_write32((uint32_t *)&pg_ready, 1);

	return 0;
}

int pg_init_ap(void)
{
	int r = cpu_ints(0);

	while (cpu_read32((const uint32_t *)&pg_ready) == 0)
		delay(1000000);

	if (pg_kernel == 0 || (pg_kernel & 0x0FFF) != 0)
		return DE_UNEXPECTED; /* Interrupts are disabled. */

	cpu_write_cr4(cpu_read_cr4() | (1u << 7) | (1u << 4));
	cpu_write_cr3(pg_kernel);

	cpu_ints(r);

	return 0;
}

int pg_create(void)
{
	struct task *current = task_current();
	cpu_native_t cr3;

	if (current->pg_cr3)
		return DE_UNEXPECTED;

	if ((cr3 = (cpu_native_t)pg_create_cr3()) == 0)
		return DE_MEMORY;

	current->pg_cr3 = (uint32_t)cr3;
	current->cr3 = (uint32_t)cr3;
	cpu_write_cr3(cr3);

	return 0;
}

void pg_delete(void)
{
	struct task *current = task_current();
	cpu_native_t cr3;

	if ((cr3 = (cpu_native_t)current->pg_cr3) == 0)
		return;

	current->pg_cr3 = 0;
	current->cr3 = (uint32_t)pg_kernel;
	cpu_write_cr3(pg_kernel);

	pg_delete_cr3(cr3, 0);

	if ((cr3 = (cpu_native_t)current->pg_alt_cr3) != 0) {
		current->pg_alt_cr3 = 0;
		pg_delete_cr3(cr3, 0);
	}
}

void pg_sync_arctic(void)
{
	cpu_native_t cr3;

	if ((cr3 = (cpu_native_t)task_current()->pg_cr3) == 0)
		return;

	pg_enter_kernel();
	pg_delete_cr3(cr3, 1);
	pg_leave_kernel();
}

void pg_enter_kernel(void)
{
	struct task *current = task_current();

	current->cr3 = (uint32_t)pg_kernel;
	cpu_add32(&current->pg_state, 1);

	if ((cpu_read_cr3() & pg_cr3_mask) == pg_kernel)
		return;

	cpu_write_cr3(pg_kernel);
}

void pg_leave_kernel(void)
{
	struct task *current = task_current();
	cpu_native_t cr3;

	if (cpu_sub32(&current->pg_state, 1) != 0)
		return;

	if ((cr3 = (cpu_native_t)current->pg_cr3) == 0)
		return;

	current->cr3 = (uint32_t)cr3;
	cpu_write_cr3(cr3);
}

int pg_alt_create(void)
{
	struct task *current = task_current();
	cpu_native_t cr3;

	if (!current->pg_cr3 || current->pg_alt_cr3)
		return DE_UNEXPECTED;

	pg_enter_kernel();
	cr3 = (cpu_native_t)pg_create_cr3();
	pg_leave_kernel();

	if (!cr3)
		return DE_MEMORY;

	current->pg_alt_cr3 = current->pg_cr3;
	current->pg_cr3 = (uint32_t)cr3;
	current->cr3 = (uint32_t)cr3;
	cpu_write_cr3(cr3);

	return 0;
}

void pg_alt_accept(void)
{
	struct task *current = task_current();
	cpu_native_t cr3[2];

	cr3[0] = (cpu_native_t)current->pg_alt_cr3;
	cr3[1] = cpu_read_cr3();

	if (!cr3[0] || current->pg_cr3 != cr3[1])
		return;

	current->pg_alt_cr3 = 0;

	pg_enter_kernel();
	pg_delete_cr3(cr3[0], 0);
	pg_leave_kernel();
}

void pg_alt_delete(void)
{
	struct task *current = task_current();
	cpu_native_t cr3[2];

	cr3[0] = (cpu_native_t)current->pg_alt_cr3;
	cr3[1] = cpu_read_cr3();

	if (!cr3[0] || current->pg_cr3 != cr3[1])
		return;

	current->pg_cr3 = current->pg_alt_cr3;
	current->pg_alt_cr3 = 0;

	pg_enter_kernel();
	pg_delete_cr3(cr3[1], 0);
	pg_leave_kernel();
}

void *pg_map_kernel(phys_addr_t addr, size_t size, int type)
{
	const phys_addr_t page_mask = 0x0FFF;
	phys_addr_t addr_beg, addr_end, addr_sub;

	if (size == 0 || addr > (SIZE_MAX - size) + 1)
		return NULL;

	addr_beg = addr & (~page_mask);
	addr_end = ((phys_addr_t)(addr + size) + page_mask) & (~page_mask);

	if (addr_beg == 0)
		return NULL;

	if (pg_ready) {
		if ((cpu_read_cr3() & pg_cr3_mask) != pg_kernel)
			return NULL;
		if (mtx_lock(&pg_mtx) != thrd_success)
			return NULL;
	}

	while ((addr_sub = addr_end - addr_beg) != 0) {
		const phys_addr_t mega_mask = pg_mega_size - 1;
#ifdef DANCY_64
		const phys_addr_t giga_mask = pg_giga_size - 1;

		if ((addr_beg & giga_mask) == 0 && addr_sub >= pg_giga_size) {
			if (!pg_map_identity(addr_beg, type, pg_giga_type)) {
				addr_beg += pg_giga_size;
				continue;
			}
		}
#endif
		if ((addr_beg & mega_mask) == 0 && addr_sub >= pg_mega_size) {
			if (!pg_map_identity(addr_beg, type, pg_mega_type)) {
				addr_beg += pg_mega_size;
				continue;
			}
		}

		if (pg_map_identity(addr_beg, type, 0)) {
			addr = 0;
			break;
		}

		addr_beg += 0x1000;
	}

	if (pg_ready) {
		mtx_unlock(&pg_mtx);
		cpu_write_cr3(pg_kernel);
	}

#ifdef DANCY_64
	if (addr != 0 && (type & pg_extended) != 0) {
		const uint64_t extended_base = 0xFFFFFF8000000000ull;
		addr_t vaddr = (addr_t)((uint64_t)addr | extended_base);

		return (void *)vaddr;
	}
#endif
	return (void *)addr;
}

void *pg_map_user(addr_t vaddr, size_t size, int type)
{
	const addr_t page_mask = 0x0FFF;
	addr_t vaddr_beg, vaddr_end;
	phys_addr_t addr;

	struct task *current = task_current();
	cpu_native_t cr3 = cpu_read_cr3();

	if ((cr3 & pg_cr3_mask) == pg_kernel)
		return NULL;

	if (cr3 != (cpu_native_t)current->cr3)
		return NULL;

	if (size == 0 || vaddr < 0x10000000)
		return NULL;

	if ((vaddr > (SIZE_MAX - size) + 1))
		return NULL;

	vaddr_beg = vaddr & (~page_mask);
	vaddr_end = ((addr_t)(vaddr + size) + page_mask) & (~page_mask);

	pg_enter_kernel();

	while ((vaddr_end - vaddr_beg) != 0) {
		if ((addr = mm_alloc_page()) == 0) {
			vaddr = 0;
			break;
		}

		memset((void *)addr, 0, 0x1000);
		current->pg_user_memory += 0x1000;
		vaddr_end -= 0x1000;

		if (pg_map_virtual(cr3, vaddr_end, addr, type)) {
			mm_free_page(addr);
			current->pg_user_memory -= 0x1000;
			vaddr = 0;
			break;
		}
	}

	pg_leave_kernel();

	return (void *)vaddr;
}

int pg_unmap_user(addr_t vaddr, size_t size)
{
	const addr_t page_mask = 0x0FFF;
	addr_t vaddr_beg, vaddr_end;
	phys_addr_t addr;

	struct task *current = task_current();
	cpu_native_t cr3 = cpu_read_cr3();

	if ((cr3 & pg_cr3_mask) == pg_kernel)
		return DE_ARGUMENT;

	if (cr3 != (cpu_native_t)current->cr3)
		return DE_ARGUMENT;

	if (size == 0 || vaddr < 0x10000000)
		return DE_ARGUMENT;

	if ((vaddr > (SIZE_MAX - size) + 1))
		return DE_ARGUMENT;

	vaddr_beg = vaddr & (~page_mask);
	vaddr_end = ((addr_t)(vaddr + size) + page_mask) & (~page_mask);

	pg_enter_kernel();

	while ((vaddr_end - vaddr_beg) != 0) {
		cpu_native_t *e = pg_get_entry(cr3, (const void *)vaddr_beg);

		vaddr_beg += 0x1000;

		if (e == NULL || (*e & 0x04) != 0x04)
			continue;

		addr = (phys_addr_t)(*e & (~page_mask));
		*e = (cpu_native_t)(0);

		mm_free_page(addr);
		current->pg_user_memory -= 0x1000;
	}

	pg_leave_kernel();

	return 0;
}

uint64_t pg_read_memory(phys_addr_t addr, size_t size)
{
	void *lock_local = &pg_rw_lock;
	uint64_t r = 0;

	const cpu_native_t page_mask = 0x0FFF;
	cpu_native_t page_addr = (cpu_native_t)addr & (~page_mask);
	cpu_native_t *entry = (cpu_native_t *)pg_rw_entry;

	int offset = (int)((cpu_native_t)addr & page_mask);
	addr_t access_vaddr = pg_rw_vaddr + (addr_t)offset;

#ifdef DANCY_64
	if ((page_addr & 0xFFF0000000000000ull) != 0)
		return r;
#endif
	spin_enter(&lock_local);

	*entry = (*entry & page_mask) | page_addr;
	cpu_invlpg((const void *)access_vaddr);

	if (size == 1)
		r = (uint64_t)cpu_read8((const void *)access_vaddr);

	else if (size == 2 && offset <= 0x0FFE)
		r = (uint64_t)cpu_read16((const void *)access_vaddr);

	else if (size == 4 && offset <= 0x0FFC)
		r = (uint64_t)cpu_read32((const void *)access_vaddr);

	else if (size == 8 && offset <= 0x0FF8)
		r = (uint64_t)cpu_read64((const void *)access_vaddr);

	spin_leave(&lock_local);

	return r;
}

void pg_write_memory(phys_addr_t addr, uint64_t val, size_t size)
{
	void *lock_local = &pg_rw_lock;

	const cpu_native_t page_mask = 0x0FFF;
	cpu_native_t page_addr = (cpu_native_t)addr & (~page_mask);
	cpu_native_t *entry = (cpu_native_t *)pg_rw_entry;

	int offset = (int)((cpu_native_t)addr & page_mask);
	addr_t access_vaddr = pg_rw_vaddr + (addr_t)offset;

#ifdef DANCY_64
	if ((page_addr & 0xFFF0000000000000ull) != 0)
		return;
#endif
	spin_enter(&lock_local);

	*entry = (*entry & page_mask) | page_addr;
	cpu_invlpg((const void *)access_vaddr);

	if (size == 1)
		cpu_write8((void *)access_vaddr, (uint8_t)val);

	else if (size == 2 && offset <= 0x0FFE)
		cpu_write16((void *)access_vaddr, (uint16_t)val);

	else if (size == 4 && offset <= 0x0FFC)
		cpu_write32((void *)access_vaddr, (uint32_t)val);

	else if (size == 8 && offset <= 0x0FF8)
		cpu_write64((void *)access_vaddr, (uint64_t)val);

	spin_leave(&lock_local);
}

void pg_protect_user(addr_t vaddr, size_t size, int type)
{
	const addr_t mask = (addr_t)0x0FFF;
	const addr_t add  = (addr_t)0x1000;

	addr_t a = vaddr;
	addr_t e = vaddr + (addr_t)((size > 0) ? size - 1 : 0);

	cpu_native_t cr3 = cpu_read_cr3();

	if (size == 0 || a < 0x10000000 || a > e)
		return;

	a &= (~mask);
	e &= (~mask);
	e += add;

	pg_enter_kernel();

	do {
		cpu_native_t *p = pg_get_entry(cr3, (const void *)a);

		if (p != NULL && (*p & 0x004) != 0) {
			cpu_native_t v = (*p | 0x003);

			if ((type & pg_blocked) != 0)
				v ^= 0x001;

			if ((type & pg_readonly) != 0)
				v ^= 0x002;
#ifdef DANCY_64
			v &= 0x7FFFFFFFFFFFFFFFull;

			if ((type & pg_noexec) != 0) {
				if (kernel->cpu_feature.nxbit != 0)
					v |= 0x8000000000000000ull;
			}
#endif
			*p = v;
		}

		a += add;

	} while (a != e);

	pg_leave_kernel();
}

static int pg_check_user(cpu_native_t cr3, addr_t vaddr, size_t size, int rw)
{
	const addr_t mask = (addr_t)0x0FFF;
	const addr_t add  = (addr_t)0x1000;

	addr_t a = vaddr;
	addr_t e = vaddr + (addr_t)((size > 0) ? size - 1 : 0);

	if (size == 0 || a < 0x10000000 || a > e)
		return DE_ACCESS;

	a &= (~mask);
	e &= (~mask);
	e += add;

	do {
		unsigned int *p = pg_get_entry(cr3, (const void *)a);

		if (p == NULL || (*p & 1u) == 0) {
			const addr_t stack_min = 0x78000000;
			const addr_t stack_max = 0x7FFFFFFF;
			phys_addr_t addr;

			if (p != NULL && *p != 0)
				return DE_ACCESS;

			if (a < stack_min || a > stack_max)
				return DE_ADDRESS;

			if ((addr = mm_alloc_page()) == 0)
				return DE_ADDRESS;

			memset((void *)addr, 0, 0x1000);
			task_current()->pg_user_memory += 0x1000;

			if (pg_map_virtual(cr3, a, addr, pg_noexec)) {
				mm_free_page(addr);
				task_current()->pg_user_memory -= 0x1000;
				return DE_ADDRESS;
			}

			p = pg_get_entry(cr3, (const void *)a);

			if (p == NULL || (*p & 1u) == 0)
				return DE_ADDRESS;
		}

		if ((*p & 4u) == 0)
			return DE_ACCESS;

		if (rw != 0 && (*p & 2u) == 0)
			return DE_READ_ONLY;

		a += add;

	} while (a != e);

	return 0;
}

int pg_check_user_read(const void *vaddr, size_t size)
{
	cpu_native_t cr3 = cpu_read_cr3();
	int r;

	pg_enter_kernel();
	r = pg_check_user(cr3, (addr_t)vaddr, size, 0);
	pg_leave_kernel();

	return r;
}

int pg_check_user_write(void *vaddr, size_t size)
{
	cpu_native_t cr3 = cpu_read_cr3();
	int r;

	pg_enter_kernel();
	r = pg_check_user(cr3, (addr_t)vaddr, size, 1);
	pg_leave_kernel();

	return r;
}

int pg_check_user_string(const void *vaddr, int *count)
{
	const addr_t mask = (addr_t)0x0FFF;
	addr_t s = (addr_t)vaddr;
	unsigned char c = 0xFF;
	int check_page = 1;
	int r;

	*count = -1;

	while (c != 0) {
		if ((*count += 1) == INT_MAX)
			return DE_OVERFLOW;

		if (check_page) {
			if ((r = pg_check_user_read((const void *)s, 1)) != 0)
				return r;
			check_page = 0;
		}

		if ((s & mask) == 0x0FFF)
			check_page = 1;

		c = *((volatile unsigned char *)(s++));
	}

	return 0;
}

int pg_check_user_vector(const void *vaddr, int *count)
{
	const addr_t mask = (addr_t)0x0FFF;
	addr_t s = (addr_t)vaddr;
	addr_t a = (addr_t)(sizeof(void *));
	int check_page = 1;
	int r;

	if ((s % a) != 0)
		return *count = 0, DE_ALIGNMENT;

	*count = -1;

	while (a != 0) {
		if ((*count += 1) == INT_MAX)
			return DE_OVERFLOW;

		if (check_page) {
			if ((r = pg_check_user_read((const void *)s, 1)) != 0)
				return r;
			check_page = 0;
		}

		if ((s & mask) == (addr_t)(0x1000 - sizeof(void *)))
			check_page = 1;

		a = *((volatile addr_t *)s);
		s += sizeof(void *);
	}

	return 0;
}
