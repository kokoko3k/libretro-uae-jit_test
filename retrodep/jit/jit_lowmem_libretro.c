/* The generated code of the x86-64 JIT reaches a few tables with a 32-bit absolute
 * displacement ([index + disp32], which cannot be made rip-relative), so they must
 * live below 2GB. The data of a shared library does not, so they are allocated here. */
#include "sysconfig.h"
#include "sysdeps.h"
#include "options.h"
#include "memory_uae.h"

#if defined(JIT) && defined(__x86_64__)
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

addrbank **mem_banks;
uae_u8 **baseaddr;

void *jit_low_alloc(size_t size)
{
	uintptr_t hint;
	/* just below the area where retrodep/memory.c reserves the Amiga memory (from 0x10000000) */
	for (hint = 0x0ff00000; hint > 0x02000000; hint -= 0x00100000) {
		void *p;
#ifdef _WIN32
		p = VirtualAlloc((void *) hint, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
		if (p)
			return p;
#else
		p = mmap((void *) hint, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (p == (void *) hint)
			return p;
		if (p != MAP_FAILED)
			munmap(p, size);
#endif
	}
	return NULL;
}

static void __attribute__((constructor)) jit_alloc_bank_tables(void)
{
	mem_banks = (addrbank **) jit_low_alloc(MEMORY_BANKS * sizeof(addrbank *));
	baseaddr = (uae_u8 **) jit_low_alloc(MEMORY_BANKS * sizeof(uae_u8 *));
	if (!mem_banks || !baseaddr)
		abort();
}
#endif
