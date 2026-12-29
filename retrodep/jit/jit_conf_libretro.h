/* Pulled in with -include only by JIT builds (see Makefile, HAVE_JIT=1).
 * The x86-32 JIT passes the arguments of calls into the emulator in
 * registers (eax, edx, ecx), as the original UAE configure script arranged
 * (-DREGPARAM=...). Make the compiler use that convention for all REGPARAM
 * functions. */
#ifndef JIT_CONF_LIBRETRO_H
#define JIT_CONF_LIBRETRO_H
#if defined(__i386__) && !defined(REGPARAM)
#define REGPARAM __attribute__((regparm(3)))
#endif
#endif
