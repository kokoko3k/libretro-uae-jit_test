# JIT test report (puae2021-jit): Linux 64/32, Windows 64/32 (wine), AArch64 (qemu)

Harness: `host3.c` is a minimal libretro frontend (declares the joypad on both ports with
`retro_set_controller_port_device`, otherwise the core ignores input), `runone.sh`/`runalc.sh`
run one build/game, `sheet*.py` make contact sheets, `guard.py` checks the `__LIBRETRO__` guards.
Options: A1200, kickstart auto, JIT on/off, `puae_cpu_compatibility = "normal"`,
`puae_immediate_blits = "false"` (`opts_*.opt`; the original PUAE.opt of the earlier session was lost).

## Method
10000 frames per build and game, with and without JIT. Fire pressed for 10 frames every 10 emulated
seconds (starting at frame 600). Screenshot contact sheets were looked at by eye (JIT vs no-JIT),
not only compared by md5. Games: Alcatraz, AB3D, AB3D2, Lionheart, Breathless.

## Speed (fps, no JIT -> JIT) -- see results_10000frames.txt
| Game | Linux64 | Linux32 | Win64 (wine) | Win32 (wine) | AArch64 (qemu) |
|---|---|---|---|---|---|
| AB3D | 393->622 | 321->494 | 398->618 | 399->591 | 54->59 |
| AB3D2 | 470->788 | 369->635 | 454->739 | 462->715 | 55->68 |
| Lionheart | 1661->2489 | 1336->2286 | 1655->2433 | 1839->2556 | 187->216 |
| Alcatraz | 806->981 | 657->773 | 852->971 | 834->985 | 90->89 |
| Breathless | 1215->1291 | 1026->1046 | 1208->1302 | 1170->1191 | 158->121 |

Alcatraz with no input at all (results_alcatraz_noinput.txt, shot every 500 frames):
Linux64 1025->1784, Linux32 780->1195, Win64 1001->1729, Win32 1035->1489, AArch64 119->126.

## Findings
* x86 (32 and 64 bit, Linux and wine/Windows): JIT is 1.3x-1.7x faster on AB3D/AB3D2/Lionheart/Alcatraz.
  Sampling AB3D shows most time is in chipset/video code, not in JIT code; with the CPU load raised
  (`puae_cpu_throttle` +1000%, Linux64) the JIT gains 2.0x (AB3D) and 2.6x (AB3D2). The pre-port
  commit a1b46dc gives the same numbers (320/507 fps): no x86 regression.
* AArch64 under qemu-user: JIT is slightly faster (1.04x-1.25x), except Breathless (0.77x). qemu
  translates the generated code a second time, so these timings are NOT representative of a phone;
  the real gain must be measured on a device.
* AArch64 images: JIT and no-JIT show the same scenes for the whole run (AB3D, AB3D2, Lionheart,
  Alcatraz). Autotest (`PUAE_A64_SELFTEST=1`): 0 differences.
* Non-JIT builds are unchanged (`.text` of 176 objects identical to 5dbac2bf). No line inside an
  `#ifdef __LIBRETRO__` block was modified (`guard.py`).

## Open problems (criticalities) - updated 2026-12-10
1. Alcatraz x86-64 "Illegal Instruction" at about frame 6000: FIXED in 49e2517c (the self-modifying-code
   check covered only the first word of an instruction, not its extension words / immediates).
   Screenshots at frames 1000..7000 are identical before/after on x86-64.
2. Breathless gains nothing from the JIT on x86 (1.0x-1.07x) and is slower on AArch64 (0.77x) under qemu;
   the cause is not yet understood (the qemu AArch64 numbers turned out to be unreliable, see below).
3. Lionheart only reaches its options menu with the fire presses used here; Alcatraz goes black after
   the credits when fire is pressed (identical with and without JIT).
4. Not done: real Windows (only wine), FPU constants.  `jni/Android.mk` now has the JIT
   (`ndk-build HAVE_JIT=1`, arm64-v8a and x86_64) and `.github/workflows/android.yml` builds it.
   The JIT option description in libretro-core.c does not mention any host restriction; the old
   "x86-64 hosts only" note referred to an earlier wording and needs no change.

## Real hardware results (2026-12-10, default PUAE options, same core with puae_jit on/off)
Frames per second in the harness (nojit / jit / ratio):

| host | game | nojit | jit | ratio |
|------|------|-------|-----|-------|
| x86-64 (GUI) | Jim Power | 486 | 570 | 1.17 |
| x86-64 (terminal) | Alcatraz | 1182 | 1391 | 1.17 |
| x86-64 (terminal) | Jim Power | 665 | 746 | 1.12 |
| x86-64 (terminal) | Alien Breed 3D II | 584 | 976 | 1.67 |
| Retroid Pocket 5 (Snapdragon 865, Termux) | Jim Power | 285 | 298 | 1.04 |
| Retroid Pocket 5 (Termux) | Alcatraz | 550 | 660 | 1.20 |
| Retroid Pocket 5 (Termux) | Alien Breed 3D II | 276 | 481 | 1.74 |

The gains are much larger with a high `puae_cpu_throttle` (master was benchmarked that way):
the throttle makes the emulated 68k run faster, so CPU emulation, the only part the JIT speeds up,
dominates the run time.

Note on qemu-user: AArch64 measurements under qemu are not representative.  qemu drops and
re-translates its own blocks every time the JIT writes to code it has already translated
(block linking/unlinking on every soft flush), which made the JIT look slower than the interpreter
there (up to ~10 s of extra start-up cost), while on the real device it is faster.

## AArch64: more instructions translated (2026-12-11)
The AArch64 back end translated only an allow-list of instructions (`a64_native_enabled()`); everything
else ran in the interpreter, one call per instruction.  Counting those calls in Jim Power (2500 frames)
showed that about 75% of them were shifts and rotates (ROL.L Dx,Dy, ASL.L #n, LSR/LSL.W #8, ...),
then JMP, BCLR/BSET, LINK/UNLK/PEA/NOP and MOVEM with displacement.
Now translated: ASL/ASR/LSL/LSR/ROL/ROR on a data register (immediate or register count, all sizes),
BCHG/BCLR/BSET, JMP, NEG/NOT, LINK.W/UNLK, PEA, NOP, MULU/MULS, MOVEM.  Interpreter calls in the same
run fell from ~680000 to ~80000 (top 40 opcodes).  The selftest passes: 36035 opcodes, 573680 cases, 0 failures.
Known and left as in the x86 JIT: a register shift count of 0 does not leave X/C like the 68k does
(the selftest keeps count 0 out of the comparison); LSL Dx,Dx is not translated (same register for
count and data).  Not translated yet: ROXL/ROXR, CMPM, EXG, MOVE to CCR, MULL/DIVU/DIVS, SBCD family,
privileged instructions (these stay interpreted on purpose).

## AArch64: nearly everything translated (2026-12-13)
New mechanism: `gencomp.c` has `#ifdef GEN_A64_EXTRA` cases (default output unchanged).
`sources/src/jit/gen_a64_extra.sh <repo root> <work dir>` builds gencomp twice and writes
`compemu_a64_extra.c` (generated, do not edit): the handlers that are new or differ from the committed
`compemu.c`, renamed `a64x_*`, plus a table `a64_extra_tbl[]` that `build_comp()` installs after the
normal tables (CPU_arm64 only; the x86 tables are untouched).  To change one of these instructions,
edit the `GEN_A64_EXTRA` case in gencomp.c and rerun the script.
Newly translated (all tested against the interpreter by the selftest, bug for bug):
DIVU/DIVS.W, DIVL, MULL, ROXL/ROXR, ASL with V, MOVE to CCR, word shifts in memory, TAS, CHK (out of
bounds leaves the block through the interpreter, exception 6), DIV by zero (same, exception 5),
ABCD/SBCD/NBCD, MOVEP, PACK/UNPK, CAS (not atomic; the memory is rewritten with its old value when the
compare fails), TRAPcc/TRAPV (exception 7 through the interpreter), Bcc/DBcc/Scc with VC/VS,
LINK/UNLK on A7, LINK.L, BSR.L, MULL/DIVL with an immediate, SUBX and shifts whose count register is
the data register (the count is copied first).
Fixed on the way: a register shift count of 0 now clears C and leaves X alone (ASL/ASR/LSL/LSR/ROL/ROR,
as the interpreter); the selftest no longer avoids that case.
Exception paths are tested by `a64_selftest_div0()` (runs from the first compile_block, because the
interpreter cannot take exceptions during build_comp).
Still interpreted on purpose: system instructions (MOVE to/from SR, ANDI/ORI/EORI SR, RTE, RTR, TRAP,
STOP, RESET, MOVEC, MOVE USP, BKPT, MOVES), FPU and MMU/040 opcodes.
Also translated afterwards: CHK2/CMP2 (exception 6 through the interpreter), CAS2 (not atomic; the interpreter
puts the old memory values into Du2/Du1 when the compare fails, so the translation does too) and the bit
fields BFTST/BFEXTU/BFEXTS/BFFFO/BFCHG/BFCLR/BFSET/BFINS: in a data register with any offset/width, in memory
only with an immediate offset and width (same reads/masks/writes as get_bitfield()/put_bitfield(), the
constants worked out at compile time).  Bit fields in memory with the offset or width in a register run in the
interpreter (that handler fails on purpose, FAIL(1)).
Still interpreted: CALLM/RTM (68020 module instructions, not used on the Amiga) and MOVES (supervisor).
`PUAE_A64_MISSING=1` lists the opcodes that are not translated.
Selftest: 42768 opcodes, 683059 cases, 0 failures; mem/slow/fault/cc 0 failures; exception test 136 cases.
Test aids: PUAE_A64_SELFTEST_CASES=n (cases per opcode), PUAE_A64_SKIP=lo-hi (do not translate opcodes lo..hi, hex).
Profiling note (earlier): the interpreter fallbacks were <1% of the host instructions per frame, so the
speed gain of these translations is within noise; they matter for completeness.

Speed note (2026-12-14): under qemu-user Lionheart runs ~13% slower with all these translations than at
e78b03ed (121 -> 106 fps, 3 runs each, repeatable).  Skipping almost any single opcode group (PUAE_A64_SKIP)
brings it back, even skipping Bcc makes it faster than before: under qemu the speed follows the amount/layout of
generated code (qemu retranslates it), not the translated instructions.  Not confirmed on real hardware:
compare puae2021 cores before/after on the RP5 before drawing conclusions.

## x86: ROXL/ROXR (immediate count), DIVU.W and DIVS.W translated (2026-12-15)

The generic gencomp refuses these, so on x86 they ran in the interpreter.  They now have their own
handlers, generated like the AArch64 ones: `sources/src/jit/gen_x86_extra.sh <repo root> <work dir>`
builds gencomp with `-DGEN_X86_EXTRA` and writes `compemu_x86_extra.c` (GENERATED, do not edit).
Support code (rcl/rcr, div/idiv, the exit through the interpreter for a zero divisor, selftest) is in
`compemu_midfunc_x86_extra.c`; both are `#include`d by compemu_support.c only without CPU_arm64.

Test aids (environment variables, read once at start, no cost while running):
- `PUAE_X86_NO_EXTRA=1` do not use these translations; `PUAE_X86_SKIP=lo-hi` (hex) leave opcodes to the interpreter
- `PUAE_X86_MISSING=<file>` list the opcodes that are not translated
- `PUAE_X86_SELFTEST=1` (+ `_RANGE=lo-hi`, `_CASES=n`, `_ALL=1`, `PUAE_X86_SELFSHOW=1`) compare with the interpreter;
  `PUAE_X86_LOG=<file>` where the messages go (stderr and fopen "a" do not work in the libretro build)

Measured on x86-64, native (not qemu), 3000 frames, 6 games:
- Interpreter fallbacks per frame before: Jim Power 27, Lionheart 20, Breathless 27, Alcatraz 353 (ROXL 322),
  AB3D 200 (DIVS 128, ASL 42), AB3D2 207 (DIVU 94, DIVS 38, ASL 22, DIVL 19); about 20-25 per frame are system
  instructions that stay interpreted on purpose.
- Selftest: 1232 opcodes, 1232000 cases, 0 failures; zero divisor exception test 32 cases, 0 failures.
- Screenshots jit vs nojit (frames 2000/4000) as with AArch64: identical except AB3D2 (flame animation frame)
  and Breathless (332 bytes), both identical without the new translations too.
- Speed (fps, best of 3): the difference with/without the translations is inside the noise (about +/-5%
  between runs): Jim Power 541/546, Alcatraz 921/912, AB3D 590/565, AB3D2 1120/1084, Lionheart 1771/1694,
  Breathless 1125/1071 (with / without).  Expected: a fallback costs ~1% of a frame at most.

Not done on x86 (still interpreted): ASL with V live, DIVL/MULL, CHK, BCD, bit fields, CAS/CAS2, V conditions of
Bcc/Scc/DBcc, ROX by a register count and ROXW in memory, system instructions.  Not tested: Win32/Win64 (Wine).

### x86 speed table (native x86-64, 3000 frames, fps median of 3 interleaved runs, range in brackets)

| Configuration | Jim Power | Alcatraz | AB3D | AB3D2 | Lionheart | Breathless |
|---|---|---|---|---|---|---|
| before the new opcodes, with Bcc | 568 (562-571) | 952 (898-972) | 586 (550-600) | 1128 (1096-1129) | 1762 (1434-1790) | 1103 (1048-1159) |
| before, without Bcc (`PUAE_X86_SKIP=6000-6fff`) | 563 (530-569) | 906 (903-924) | 566 (561-567) | 1083 (1082-1088) | 1448 (1407-1472) | 1089 (1071-1095) |
| after (ROXL/ROXR imm, DIVU/DIVS), with Bcc | 551 (537-555) | 907 (880-1002) | 592 (560-594) | 1116 (1068-1152) | 1754 (1747-1793) | 1068 (1051-1135) |
| after, without Bcc | 553 (517-565) | 880 (878-917) | 565 (551-606) | 1048 (1040-1084) | 1435 (1382-1488) | 1058 (1034-1091) |

Translating Bcc helps (Lionheart +20%); the new opcodes make no measurable difference (inside the run to run noise).
`PUAE_X86_SKIP` takes any translation away (also of the generic JIT); `PUAE_X86_NO_EXTRA=1` gives the "before" core.
Alcatraz: with fire pressed continuously the intro is skipped and the screen stays black (same with the interpreter);
without input the intro plays for 20000+ frames, jit and interpreter show the same scenes.

## x86 group 1: V conditions (VC/VS) of Bcc, DBcc and Scc (2026-12-15)
gencomp.c (`GEN_X86_EXTRA` only) now maps conditions 8/9 to the native OF (jno/jo), like AArch64.
Opcodes translated on x86 go from 1232 to 1332 (+100 Scc) in the selftest, and the 512 Bcc / DBcc
V-condition opcodes are no longer left to the interpreter. Selftest (Scc VC/VS): 0 failures on
Linux64, Linux32, Win64 and Win32 (wine). Bcc/DBcc end the block, so the selftest skips them;
they are covered by the games: JIT and no-JIT screenshots identical on all 4 platforms
(Linux64 all 6 games; Linux32/Win64/Win32 Lionheart, AB3D, Jim Power). Same known differences
as before (AB3D2 f2000 animation phase, Breathless 332 bytes), unchanged with PUAE_X86_NO_EXTRA=1.
Platform builds: Linux32 (gcc -m32), Win64/Win32 (mingw, wine): all OK.

## x86 group 2: shifts of a word in memory, ROXL/ROXR by a register count (2026-12-15)
ASLW/ASRW/LSLW/LSRW/ROLW/RORW/ROXLW/ROXRW (by 1, any memory mode) and ROXL/ROXR Dn,Dn (all sizes).
The host masks counts to 5 bits, so a register count is first reduced modulo size+1 (small host loop,
before X goes into the host carry) and a long count of 32 is done as 31+1. Selftest: 2052 opcodes,
0 failures, on Linux64, Linux32, Win64, Win32 (wine). Games JIT vs no-JIT identical on all 4 platforms
(Linux64 six games; the others Lionheart/AB3D/Alcatraz/Jim Power), only the known AB3D2/Breathless diffs.

## x86 group 3: MULU.L/MULS.L and DIVU.L/DIVS.L (32 bit dividend) (2026-12-15)
MULL: product in EDX:EAX, flags like the interpreter (N, Z of the whole 64 bit product, C = 0, V = overflow
of the 32 bit form). DIVL: 32 bit dividend in Dq translated; zero divisor and 0x80000000 / -1 leave the
block through the interpreter; the 64 bit dividend form stays in the interpreter (rare).
Selftest (53 MULL + 53 DIVL opcodes, extension word and operand generated by the test, plus zero/overflow
cases in the late test): full run 2158 opcodes, 0 failures on Linux64, Linux32, Win64, Win32 (wine).
Bugs found by the selftest on the way: a load emitted after a conditional jump (skipped by the jump);
setcc on ESI/EDI/EBP (no byte form on 32 bit hosts) needs byte-capable registers allocated first.
Games: identical to no-JIT except the known AB3D2/Breathless differences. AB3D2 (which uses DIVL) shows
transient differences of small brightness (max 55/765 in the 3D view) that appear and disappear between
frames 800-1100, 1700-2100, 3400-4000, also between the JIT with and without the new instructions;
the scene is the same: animation phase, not corruption.

## x86 group 4: CHK and TAS (2026-12-16)
CHK.W/CHK.L: out of bounds (Dn < 0 or Dn > src) leaves the block through the interpreter (exception 6);
the flags are not touched. TAS: same generic code as AArch64 (not atomic). Full selftest 3056 opcodes,
916800 cases, 0 failures on Linux64, Linux32, Win64, Win32 (wine); late test (zero divisor, DIVL zero and
overflow, CHK out of bounds) 72 cases, 0 failures. Selftest operand fixes: PC-relative operands of
CHK/DIVU/DIVS no longer read the instruction's own bytes. Games as before (known AB3D2/Breathless only).

## x86 group 5: ABCD, SBCD, NBCD (2026-12-16)
The decimal arithmetic is done by a small C function called from the block (x86_bcd_calc, same formulas as
gencpu.c for the 68020: N and V computed, Z only cleared); the block packs dst/src/old Z/X, calls it, and
rebuilds N,Z (test), V (rotate into OF) and C (bt) from the packed result. These instructions are rare, so
the call cost does not matter. The 32 bit hosts needed the function declared REGPARAM (arguments in
registers) and fewer scratch registers: only 12 exist (S1..S12), ABCD -(An),-(An) with 8 extra temporaries
overflowed them. Full selftest 3362 opcodes, 1008600 cases, 0 failures on Linux64, Linux32, Win64, Win32
(wine). Games: identical to no-JIT except the known AB3D2/Breathless differences; Lionheart and Jim Power
identical on all four platforms.

## x86 group 6: PACK, UNPK, CHK2 (2026-12-16)
PACK/UNPK use only generic midfuncs (enabled for x86 with the same generator code as AArch64). CHK2/CMP2:
the bounds are compared in the block; N and V of the host flags are captured first, Z/C computed with
setcc after each compare, then all four flags are rebuilt as an EFLAGS image loaded with popf
(x86_bcd_flags, now also used by ABCD/SBCD/NBCD: N, Z, C, V are independent, which test/bt cannot give;
the first version, which used test for N/Z, was wrong whenever N and Z were set together). With the
CHK2 bit, out of bounds leaves the block through the interpreter (exception 6): tested in the late test
(2 new cases, 88 total). Full selftest 3702 opcodes, 1110600 cases, 0 failures on Linux64, Linux32, Win64,
Win32 (wine). Games identical to no-JIT except known AB3D2/Breathless; Lionheart identical on all four.

## x86 group 7: bit fields (2026-12-17)
BFTST BFEXTU BFEXTS BFFFO BFCHG BFCLR BFSET BFINS, all forms (data register or memory, immediate or register
offset/width): a C function (x86_bf_calc) does what the interpreter does (same get_bitfield/put_bitfield),
called from the block with the instruction word and the address; the wrapper writes the data registers to
memory before the call and drops them after it; N and Z are rebuilt from the returned value (C = V = 0).
Wider than AArch64, which only translates the register-offset forms for data registers. Selftest 616 bit field
opcodes x 1000 cases (register offsets in memory kept small); full selftest 3982 opcodes, 1194600 cases,
0 failures on Linux64, Linux32, Win64, Win32 (wine). Games: identical to no-JIT except known AB3D2/Breathless
(AB3D2 f4000 happened to be identical this time: the animation-phase difference is transient).

## x86 group 8: MOVEP, CAS, CAS2, TRAPcc, TRAPV (2026-12-17)
MOVEP (both directions), CAS and CAS2 use the generic midfuncs, as on AArch64 (not atomic, like the rest of
the emulation). TRAPcc/TRAPV: when the condition holds the block is left through the interpreter, which takes
exception 7 (x86_trap_exit; the selftest only runs the non-trapping cases, a late test covers the trap).
Selftest: CAS extension word (half of the cases make the compare succeed), CAS2 with two address registers,
TRAPcc/TRAPV skipping the trapping flag combinations; note that on the x86 host regflags.cznv has V in bit 0
and C in bit 8. Full selftest 4415 opcodes, 1317096 cases, 0 failures on Linux64, Linux32, Win64, Win32
(wine); late test 96 cases. Games identical to no-JIT except known AB3D2/Breathless; Lionheart identical on
all four platforms.
With this group the x86 JIT translates everything the AArch64 JIT translates (system instructions MOVE SR,
MOVEC, MOVES, MMU and cache stay interpreted on both).

## x86 group 9: exact V in ASL, shift/rotate count 0, 64 bit DIVL (2026-12-17)
ASL: the V flag is now computed exactly (before the shift, from the bits that are shifted out of the sign
position), immediate and register counts; before, ASL needing V was left to the interpreter. Same-register
counts (e.g. ASL.L D0,D0) are translated (count copied first). Register shifts/rotates with count 0:
C is cleared (ROL/ROR/ASR/LSR/LSL/ASL keep their behaviour) and X is kept; this was a latent bug of the generic
JIT code on x86 that the selftest never saw because those opcodes were not in the x86 "extra" set.
DIVU.L / DIVS.L with a 64 bit dividend Dr:Dq: C function x86_div64_calc (copy of the interpreter's
m68k_divl, same overflow rules; on overflow V,N set, Z unchanged, registers untouched); zero divisor leaves
the block through the interpreter (exception 5). New aid PUAE_X86_SKIPKEYS=<file>: handler keys (hex, one per
line) whose extra translation is not installed, to compare blocks of translations (like PUAE_A64_SKIP).
Full selftest 5759 opcodes, 1720296 cases, 0 failures on Linux64, Linux32, Win64, Win32 (wine); late test 96 cases.
Games identical to no-JIT except known AB3D2/Breathless.
Nothing inside __LIBRETRO__ guards touched; AArch64 generated code unchanged.
