#include <sys/mman.h>
/*
 * Self-test of the natively translated instructions (PUAE_A64_SELFTEST=1).
 * For every opcode the back end translates, a one-instruction block is
 * generated and run on random register/flag values; the result is compared
 * with what the interpreter produces for the same instruction.
 */
static uae_u32 a64_rnd_state = 0x12345678;
static uae_u32 a64_rnd(void)
{
	a64_rnd_state ^= a64_rnd_state << 13;
	a64_rnd_state ^= a64_rnd_state >> 17;
	a64_rnd_state ^= a64_rnd_state << 5;
	return a64_rnd_state;
}

static uae_u32 a64_rnd_value(void)
{
	static const uae_u32 special[] = { 0, 1, 0x7fffffff, 0x80000000, 0xffffffff, 0x80, 0xff, 0xffffff80, 0x8000, 0xffff, 0xffff8000 };
	uae_u32 r = a64_rnd();
	if ((r & 7) == 0)
		return special[(r >> 3) % (sizeof(special) / sizeof(special[0]))];
	return a64_rnd();
}


/* Memory access self-test: reads and writes of 1/2/4 bytes through the
 * direct-access path, with plain, lazy-offset and constant addresses. */
static int a64_selftest_mem(uae_u8 *code, int slow)
{
	int cases = 0, fails = 0, shown = 0;
	uae_u8 *base = (uae_u8 *)NATMEM_OFFSET;
	fprintf(stderr, "A64 SELFTEST mem%s: canbang=%d base=%p\n", slow ? " (slow path)" : "", (int)canbang, (void *)base);
	fprintf(stderr, "A64 SELFTEST mem: bank at 10000 = %s baseaddr=%p base+10000=%p\n", get_mem_bank(0x10000).name, (void *)get_mem_bank(0x10000).baseaddr, (void *)(base + 0x10000));
	for (int size = 1; size <= 4; size <<= 1) {
		for (int write = 0; write < 2; write++) {
			for (int variant = 0; variant < 3; variant++) { /* 0 plain, 1 lazy offset, 2 constant address */
				for (int c = 0; c < 200; c++) {
					uae_u32 addr = 0x10000 + (a64_rnd() & 0xfff0) + (a64_rnd() & 3);
					static const uae_u32 ks[] = { 0, 1, 2, 4, 100, 5000 };
					uae_u32 k = variant == 1 ? ks[a64_rnd() % 6] : 0;
					uae_u8 pat[8], before[8];
					for (int i = 0; i < 8; i++) pat[i] = a64_rnd();
					memcpy(base + addr, pat, 8);
					memcpy(before, pat, 8);
					uae_u32 d1 = a64_rnd_value(), d2 = a64_rnd_value();
					for (int i = 0; i < 16; i++) regs.regs[i] = a64_rnd_value();
					regs.regs[8] = addr - k;
					regs.regs[1] = d1;
					regs.regs[2] = d2;
					uae_u32 a0_in = regs.regs[8];

					set_target(code);
					raw_push_regs_to_preserve();  /* like the real entry stub: loads x28 */
					special_mem = slow ? (S_READ | S_WRITE) : 0;
					needed_flags = FLAG_ALL;
					init_comp();
					if (variant == 2)
						mov_l_ri(8, addr);
					else if (k)
						add_l_ri(8, k);
					uae_u8 scratchie = S1;
					if (!write) {
						int src = scratchie++;
						if (size == 4) { readlong(8, src, scratchie); mov_l_rr(1, src); }
						else if (size == 2) { readword(8, src, scratchie); mov_w_rr(1, src); }
						else { readbyte(8, src, scratchie); mov_b_rr(1, src); }
					} else {
						if (size == 4) writelong(8, 2, scratchie);
						else if (size == 2) writeword(8, 2, scratchie);
						else writebyte(8, 2, scratchie);
					}
					freescratch();
					flush(1);
					raw_pop_preserved_regs();
					a64_ret();
					flush_cpu_icache(code, get_target_noopt());
					((void (*)(void))code)();

					cases++;
					bool bad = false;
					uae_u32 exp_d1 = d1;
					uae_u8 exp_mem[8]; memcpy(exp_mem, before, 8);
					if (!write) {
						uae_u32 v = size == 4 ? (before[0] << 24 | before[1] << 16 | before[2] << 8 | before[3])
							: size == 2 ? (before[0] << 8 | before[1]) : before[0];
						exp_d1 = size == 4 ? v : size == 2 ? ((d1 & 0xffff0000) | v) : ((d1 & 0xffffff00) | v);
					} else {
						for (int i = 0; i < size; i++)
							exp_mem[i] = (d2 >> (8 * (size - 1 - i))) & 255;
					}
					uae_u32 exp_a0 = variant == 2 ? addr : addr; /* pending offset must be resolved at flush */
					if (regs.regs[1] != exp_d1 || memcmp(base + addr, exp_mem, 8) != 0 || regs.regs[2] != d2)
						bad = true;
					if (variant != 2 && regs.regs[8] != exp_a0)
						bad = true;
					if (bad) {
						fails++;
						if (shown < 12) {
							shown++;
							fprintf(stderr, "A64 SELFTEST MEM FAIL size=%d %s variant=%d addr=%08x k=%u: D1 %08x (exp %08x) A0 %08x (exp %08x) mem %02x%02x%02x%02x (exp %02x%02x%02x%02x)\n",
								size, write ? "write" : "read", variant, addr, k, regs.regs[1], exp_d1, regs.regs[8], exp_a0,
								base[addr], base[addr+1], base[addr+2], base[addr+3], exp_mem[0], exp_mem[1], exp_mem[2], exp_mem[3]);
						}
					}
					(void)a0_in;
				}
			}
		}
	}
	fprintf(stderr, "A64 SELFTEST mem%s: %d cases, %d failures\n", slow ? " (slow path)" : "", cases, fails);
	return fails;
}

/* Fault handler self-test: access a page that is made inaccessible, in an
 * area served by a bank that does not use the emulated memory. The signal
 * handler must complete the access through the bank functions and resume
 * after the faulting instruction. */
static int a64_selftest_fault(void)
{
	int cases = 0, fails = 0;
	uae_u8 *base = (uae_u8 *)NATMEM_OFFSET;
	uae_u32 page = 0;
	for (uae_u32 a = 0x00C80000; a < 0x01000000; a += 4096) {
		addrbank *ab = &get_mem_bank(a);
		if (ab->baseaddr == NULL && (a < 0xD00000 || a >= 0xDF0000 + 0x10000 ) && a != 0xBFE000 && !(a >= 0xBF0000 && a < 0xC00000) && !(a >= 0xDC0000 && a < 0xE00000)) { page = a; break; }
	}
	if (!page) {
		fprintf(stderr, "A64 SELFTEST fault: no suitable bank found, skipped\n");
		return 0;
	}
	fprintf(stderr, "A64 SELFTEST fault: page %08x bank %s jr=%d jw=%d\n", page, get_mem_bank(page).name, get_mem_bank(page).jit_read_flag, get_mem_bank(page).jit_write_flag);
	uae_u8 *code = compiled_code;
	uae_u8 *saved_ccp = current_compile_p;
	for (int size = 1; size <= 4; size <<= 1) {
		for (int write = 0; write < 2; write++) {
			uae_u32 addr = page + 0x100 + (size == 4 ? 0 : 0) ;
			uae_u32 d1 = 0xA5A5A5A5, d2 = 0x11223344, d3 = 0;
			for (int i = 0; i < 16; i++) regs.regs[i] = 0x5a5a0000 + i;
			regs.regs[8] = addr; regs.regs[1] = d1; regs.regs[2] = d2; regs.regs[3] = 0;
			set_target(code);
			raw_push_regs_to_preserve();
			special_mem = 0;
			needed_flags = FLAG_ALL;
			init_comp();
			uae_u8 scratchie = S1;
			if (!write) {
				int src = scratchie++;
				if (size == 4) { readlong(8, src, scratchie); mov_l_rr(1, src); }
				else if (size == 2) { readword(8, src, scratchie); mov_w_rr(1, src); }
				else { readbyte(8, src, scratchie); mov_b_rr(1, src); }
			} else {
				if (size == 4) writelong(8, 2, scratchie);
				else if (size == 2) writeword(8, 2, scratchie);
				else writebyte(8, 2, scratchie);
			}
			mov_l_ri(3, 0x600DF00D);   /* must be executed after the faulting access */
			freescratch();
			flush(1);
			raw_pop_preserved_regs();
			a64_ret();
			flush_cpu_icache(code, get_target_noopt());
			current_compile_p = get_target_noopt();

			uae_u32 exp = 0;
			if (!write) {
				uae_u32 v = size == 4 ? get_long(addr) : size == 2 ? get_word(addr) : get_byte(addr);
				exp = size == 4 ? v : size == 2 ? ((d1 & 0xffff0000) | (v & 0xffff)) : ((d1 & 0xffffff00) | (v & 0xff));
			} else exp = d1;
			mprotect(base + page, 4096, PROT_NONE);
			((void (*)(void))code)();
			mprotect(base + page, 4096, PROT_READ | PROT_WRITE);
			cases++;
			if (regs.regs[1] != exp || regs.regs[3] != 0x600DF00D || regs.regs[8] != addr) {
				fails++;
				fprintf(stderr, "A64 SELFTEST FAULT FAIL size=%d %s: D1 %08x (exp %08x) D3 %08x A0 %08x\n",
					size, write ? "write" : "read", regs.regs[1], exp, regs.regs[3], regs.regs[8]);
			}
			(void)d3;
		}
	}
	current_compile_p = saved_ccp;
	fprintf(stderr, "A64 SELFTEST fault: %d cases, %d failures\n", cases, fails);
	return fails;
}

#define A64_TM_BASE 0x4000
#define A64_TM_SIZE 0x14000
static uae_u8 a64_tm_ref[A64_TM_SIZE], a64_tm_out[2][A64_TM_SIZE];

/* Condition mapping self-test: for every x86 condition number used by the
 * generated code and every N/Z/C/V combination (x86 meaning of C), check
 * setcc, cmov and the patchable conditional jump against the truth table. */
static int a64_selftest_cc(uae_u8 *code)
{
	int cases = 0, fails = 0;
	static const int ccs[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 13, 14, 15 };
	for (int f = 0; f < 16; f++) {
		bool V = f & 1, C = f & 2, Z = f & 4, N = f & 8;
		uae_u32 cznv = (V ? 1 : 0) | (C ? 0x100 : 0) | (Z ? 0x4000 : 0) | (N ? 0x8000 : 0);
		for (unsigned ci = 0; ci < sizeof ccs / sizeof ccs[0]; ci++) {
			int cc = ccs[ci];
			bool e = false;
			switch (cc) {
			case 0: e = V; break;           case 1: e = !V; break;
			case 2: e = C; break;           case 3: e = !C; break;
			case 4: e = Z; break;           case 5: e = !Z; break;
			case 6: e = C || Z; break;      case 7: e = !C && !Z; break;
			case 8: e = N; break;           case 9: e = !N; break;
			case 12: e = N != V; break;     case 13: e = N == V; break;
			case 14: e = Z || (N != V); break;
			case 15: e = !Z && (N == V); break;
			}
			set_target(code);
			raw_push_regs_to_preserve();
			raw_mov_l_ri(0, cznv);
			raw_mov_l_ri(1, 0x11223344);
			raw_mov_l_ri(2, 0xAAAA0001);
			raw_mov_l_ri(3, 0xBBBB0002);
			raw_reg_to_flags(0);
			raw_setcc(1, cc);                 /* x1 low byte = cc ? 1 : 0 */
			raw_cmov_l_rr(2, 3, cc);          /* x2 = cc ? x3 : x2 */
			raw_jcc_l_oponly(a64_cc_x86(cc));
			uae_u8 *slot = get_target();
			skip_long();
			a64_emit(0x52800004);             /* mov w4,#0 */
			uae_u8 *b_end = get_target();
			skip_long();
			uae_u8 *l_true = get_target();
			a64_emit(0x52800024);             /* mov w4,#1 */
			uae_u8 *end = get_target();
			*(uae_u32 *)slot = a64_b_insn((uintptr)slot, (uintptr)l_true);
			*(uae_u32 *)b_end = a64_b_insn((uintptr)b_end, (uintptr)end);
			/* store results where we can see them */
			raw_mov_l_mr((uintptr)&regs.regs[1], 1);
			raw_mov_l_mr((uintptr)&regs.regs[2], 2);
			raw_mov_l_mr((uintptr)&regs.regs[4], 4);
			raw_pop_preserved_regs();
			a64_ret();
			flush_cpu_icache(code, get_target_noopt());
			((void (*)(void))code)();
			cases++;
			bool ok = (regs.regs[1] == 0x11223300u + (e ? 1 : 0)) &&
			          (regs.regs[2] == (e ? 0xBBBB0002u : 0xAAAA0001u)) &&
			          (regs.regs[4] == (e ? 1u : 0u));
			if (!ok) {
				fails++;
				fprintf(stderr, "A64 SELFTEST CC FAIL cc=%d NZCV=%d%d%d%d exp=%d set=%08x cmov=%08x jcc=%u\n",
					cc, N, Z, C, V, e, regs.regs[1], regs.regs[2], regs.regs[4]);
			}
		}
	}
	fprintf(stderr, "A64 SELFTEST cc: %d cases, %d failures\n", cases, fails);
	return fails;
}

static void a64_selftest(void)
{
	if (!getenv("PUAE_A64_SELFTEST"))
		return;
	uae_u8 *code = (uae_u8 *)mmap(NULL, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (code == (uae_u8 *)MAP_FAILED) {
		fprintf(stderr, "A64 SELFTEST: cannot allocate code buffer\n");
		return;
	}
	static uae_u8 buf[16] __attribute__((aligned(16)));
	struct regstruct saved_regs = regs;
	uae_u32 saved_cznv = regflags.cznv, saved_x = regflags.x;
	uae_u8 *saved_target = get_target_noopt();
	int ops = 0, cases = 0, fails = 0, shown = 0;
	const int CASES_PER_OP = 8;

	int branch_compiled = 0;
	for (uae_u32 real = 0; real < 65536; real++) {
		buf[0] = real >> 8; buf[1] = real & 255;
		uae_u32 op = cft_map(real);
		if (table68k[op].mnemo == i_Bcc || table68k[op].mnemo == i_DBcc || table68k[op].mnemo == i_RTS ||
				table68k[op].mnemo == i_BSR || table68k[op].mnemo == i_JSR) {
			/* these end the block, so they cannot be compared one by one; at least
			 * compile each once, to find translation functions that are missing */
			if (compfunctbl[op]) {
				static uae_u8 bbuf[16] __attribute__((aligned(16)));
				bbuf[0] = real >> 8; bbuf[1] = real & 255;
				bbuf[2] = 0; bbuf[3] = 8; bbuf[4] = 0; bbuf[5] = 0;
				set_target(code);
				comp_pc_p = bbuf;
				needed_flags = FLAG_ALL;
				init_comp();
				compfunctbl[op](real);
				next_pc_p = 0;
				m68k_pc_offset = 0;
				branch_compiled++;
			}
			continue;
		}   /* branches end the block: covered by the condition test and the real runs */
		for (int variant = 0; variant < 2; variant++) {
			bool ff = (variant == 0);
			compop_func *cf = ff ? compfunctbl[op] : nfcompfunctbl[op];
			if (!cf)
				continue;
			if (variant == 0)
				ops++;
			for (int c = 0; c < CASES_PER_OP; c++) {
				uae_u32 in_regs[16], in_cznv, in_x;
				for (int k = 0; k < 16; k++) in_regs[k] = a64_rnd_value();
				const struct instr *tid = &table68k[op];
				bool memop = (tid->smode >= Aind && tid->smode <= Apdi) || (tid->dmode >= Aind && tid->dmode <= Apdi) ||
					             tid->smode == Ad16 || tid->smode == absw || tid->smode == absl ||
					             tid->dmode == Ad16 || tid->dmode == absw || tid->dmode == absl ||
					             tid->smode == Ad8r || tid->dmode == Ad8r || tid->smode == PC16 || tid->smode == PC8r;
				if (memop) {
					/* address registers point into chip RAM (aligned, with room around) */
					for (int k = 8; k < 16; k++)
						in_regs[k] = 0x10100 + (a64_rnd() & 0x3ff0);
					for (int k = 0; k < A64_TM_SIZE; k++) a64_tm_ref[k] = a64_rnd();
				}
				in_cznv = a64_rnd() & 0xC101;
				in_x = a64_rnd() & 1;
				uae_u32 imm = a64_rnd_value();
				buf[2] = imm >> 24; buf[3] = imm >> 16; buf[4] = imm >> 8; buf[5] = imm;
				/* extension words that hold an address / displacement must point into the test memory */
				int didx = -1;
				if (tid->dmode == Ad16 || tid->dmode == absw || tid->dmode == absl || tid->dmode == Ad8r) {
					int off = 2;
					if (tid->smode == ::imm) off += (tid->size == sz_long) ? 4 : 2;
					else if (tid->smode == imm0 || tid->smode == imm1 || tid->smode == Ad16 || tid->smode == absw || tid->smode == Ad8r || tid->smode == PC16 || tid->smode == PC8r) off += 2;
					else if (tid->smode == imm2 || tid->smode == absl) off += 4;
					if (tid->dmode == Ad8r) {
						/* brief extension word: index register other than the base registers, small value */
						int baseA = (tid->mnemo == i_MOVE) ? ((real >> 9) & 7) : (real & 7);
						int srcA = real & 7;
						int idx;
						do { idx = a64_rnd() & 15; } while (idx == 8 + baseA || (tid->smode >= Aind && tid->smode <= Ad8r && idx == 8 + srcA));
						didx = idx;
						bool lng = a64_rnd() & 1;
						in_regs[idx] = lng ? (uae_u32)((int)(a64_rnd() % 64) - 32) : ((a64_rnd() & 0xffff0000) | (((int)(a64_rnd() % 64) - 32) & 0xffff));
						uae_u32 ext = (idx << 12) | (lng ? 0x800 : 0) | ((a64_rnd() & 3) << 9) | (a64_rnd() & 0xff);
						buf[off] = ext >> 8; buf[off + 1] = ext;
					} else
					if (tid->dmode == Ad16) {
						uae_u32 d = ((a64_rnd() % 0x200) - 0x100) & ~1u;
						buf[off] = d >> 8; buf[off + 1] = d;
					} else if (tid->dmode == absw) {
						uae_u32 a = 0x4100 + (a64_rnd() & 0x3ef0);
						buf[off] = a >> 8; buf[off + 1] = a;
					} else {
						uae_u32 a = 0x10100 + (a64_rnd() & 0x3ff0);
						buf[off] = a >> 24; buf[off + 1] = a >> 16; buf[off + 2] = a >> 8; buf[off + 3] = a;
					}
				}
				if (tid->smode == Ad8r || tid->smode == PC8r) {
					int srcA = real & 7;
					int idx;
					do { idx = a64_rnd() & 15; } while (idx == didx || idx == 8 + srcA || (tid->dmode >= Aind && tid->dmode <= Ad8r && idx == 8 + ((tid->mnemo == i_MOVE) ? ((real >> 9) & 7) : (real & 7))));
					bool lng = a64_rnd() & 1;
					in_regs[idx] = lng ? (uae_u32)((int)(a64_rnd() % 64) - 32) : ((a64_rnd() & 0xffff0000) | (((int)(a64_rnd() % 64) - 32) & 0xffff));
					uae_u32 ext = (idx << 12) | (lng ? 0x800 : 0) | ((a64_rnd() & 3) << 9) | (a64_rnd() & 0xff);
					buf[2] = ext >> 8; buf[3] = ext;
				} else if (tid->smode == Ad16 || tid->smode == PC16) {
					uae_u32 d = ((a64_rnd() % 0x200) - 0x100) & ~1u;
					buf[2] = d >> 8; buf[3] = d;
				} else if (tid->smode == absw) {
					uae_u32 a = 0x4100 + (a64_rnd() & 0x3ef0);
					buf[2] = a >> 8; buf[3] = a;
				} else if (tid->smode == absl) {
					uae_u32 a = 0x10100 + (a64_rnd() & 0x3ff0);
					buf[2] = a >> 24; buf[3] = a >> 16; buf[4] = a >> 8; buf[5] = a;
				}
				uae_u32 out_regs[2][16], out_cznv[2], out_x[2];

				for (int pass = 0; pass < 2; pass++) {
					if (memop) memcpy((uae_u8 *)NATMEM_OFFSET + A64_TM_BASE, a64_tm_ref, A64_TM_SIZE);
					for (int k = 0; k < 16; k++) regs.regs[k] = in_regs[k];
					regflags.cznv = in_cznv;
					regflags.x = in_x << FLAGBIT_X;
					if (pass == 0) {
						/* reference: the interpreter */
						regs.pc_p = regs.pc_oldp = buf;
						regs.pc = 0x10000;
						cpuop_func *f = ff ? cpufunctbl[op] : nfcpufunctbl[op];
						f(op);
					} else {
						/* natively translated one-instruction block */
						set_target(code);
						raw_push_regs_to_preserve();  /* like the real entry stub: loads x28 */
						comp_pc_p = buf;
						start_pc = 0x10000;
						start_pc_p = buf;
						m68k_pc_offset = 0;
						needed_flags = ff ? FLAG_ALL : 0;
						special_mem = (memop && (c & 1)) ? (S_READ | S_WRITE) : 0;  /* odd cases: slow path */
						init_comp();
						cf(op);
						freescratch();
						if (!ff)
							dont_care_flags();
						flush(1);
						raw_pop_preserved_regs();
						a64_ret();
						flush_cpu_icache(code, get_target_noopt());
						((void (*)(void))code)();
					}
					if (memop) memcpy(a64_tm_out[pass], (uae_u8 *)NATMEM_OFFSET + A64_TM_BASE, A64_TM_SIZE);
					for (int k = 0; k < 16; k++) out_regs[pass][k] = regs.regs[k];
					out_cznv[pass] = regflags.cznv & 0xC101;
					out_x[pass] = (regflags.x >> FLAGBIT_X) & 1;
				}

				cases++;
				bool bad = false;
				for (int k = 0; k < 16; k++)
					if (out_regs[0][k] != out_regs[1][k]) bad = true;
				if (memop && memcmp(a64_tm_out[0], a64_tm_out[1], A64_TM_SIZE) != 0) { bad = true; fprintf(stderr, "   memory differs\n"); }
				if (ff && (out_cznv[0] != out_cznv[1] || out_x[0] != out_x[1])) bad = true;
				if (bad) {
					fails++;
					if (shown < 20) {
						shown++;
						fprintf(stderr, "A64 SELFTEST FAIL op=%04x (%s) imm=%08x in_cznv=%04x\n", real, ff ? "flags" : "noflags", imm, in_cznv);
						for (int k = 0; k < 16; k++)
							if (out_regs[0][k] != out_regs[1][k])
								fprintf(stderr, "   %c%d in=%08x interp=%08x native=%08x\n", k < 8 ? 'D' : 'A', k & 7, in_regs[k], out_regs[0][k], out_regs[1][k]);
						if (ff)
							fprintf(stderr, "   cznv interp=%04x native=%04x  x interp=%d native=%d\n", out_cznv[0], out_cznv[1], out_x[0], out_x[1]);
					}
				}
			}
		}
	}
	fprintf(stderr, "A64 SELFTEST: %d opcodes, %d cases, %d failures (+%d branch opcodes compiled)\n", ops, cases, fails, branch_compiled);
	fails += a64_selftest_mem(code, 0);
	fails += a64_selftest_mem(code, 1);
	fails += a64_selftest_fault();
	fails += a64_selftest_cc(code);
	jit_log("<JIT compiler> : A64 selftest: %d opcodes, %d cases, %d failures", ops, cases, fails);
	regs = saved_regs;
	regflags.cznv = saved_cznv;
	regflags.x = saved_x;
	set_target(saved_target);
	munmap(code, 65536);
}
