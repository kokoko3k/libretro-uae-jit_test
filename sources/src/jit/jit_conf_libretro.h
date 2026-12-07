/* Pulled in with -include only by JIT builds (see Makefile, HAVE_JIT=1).
 * The x86-32 JIT passes the arguments of calls into the emulator in
 * registers (eax, edx, ecx), exactly as the WinUAE 32 bit builds do.
 * Make the compiler use that convention for all REGPARAM functions. */
#ifndef JIT_CONF_LIBRETRO_H
#define JIT_CONF_LIBRETRO_H
#if defined(__i386__) && !defined(REGPARAM)
#define REGPARAM __attribute__((regparm(3)))
#endif
/* The code emitter (codegen_x86.c) selects its 64 bit variant with these */
#if defined(__x86_64__)
#ifndef CPU_x86_64
#define CPU_x86_64 1
#endif
#ifndef CPU_64_BIT
#define CPU_64_BIT 1
#endif
#endif
/* AArch64: codegen_arm64.c and compemu_midfunc_arm64.c */
#if defined(__aarch64__)
#ifndef CPU_arm64
#define CPU_arm64 1
#endif
#ifndef CPU_64_BIT
#define CPU_64_BIT 1
#endif
#endif
#endif
