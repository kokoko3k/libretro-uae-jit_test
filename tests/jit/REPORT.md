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
