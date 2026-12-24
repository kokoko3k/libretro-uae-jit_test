/*
 * Instructions translated natively by the AArch64 back end.
 * Groups are added here as their mid-level functions are implemented.
 * Group 1: long-size register/immediate forms of MOVE, OR, AND, EOR, NOT, TST.
 */
static bool a64_native_enabled(int opcode)
{
	if (getenv("PUAE_A64_NO_NATIVE"))
		return false;
	const struct instr *id = &table68k[cft_map(opcode)];
	if (id->mnemo == i_MOVE && id->size == sz_long) {
		/* group 2: long moves between a data register and (An), (An)+, -(An) */
		bool smem = id->smode == Aind || id->smode == Aipi || id->smode == Apdi;
		bool dmem = id->dmode == Aind || id->dmode == Aipi || id->dmode == Apdi;
		if ((smem && id->dmode == Dreg) || (dmem && id->smode == Dreg))
			return true;
	}
	if (id->mnemo == i_MOVE && (id->size == sz_word || id->size == sz_byte)) {
		/* group 3: byte/word moves between Dn and (An), (An)+, -(An) */
		bool smem = id->smode == Aind || id->smode == Aipi || id->smode == Apdi;
		bool dmem = id->dmode == Aind || id->dmode == Aipi || id->dmode == Apdi;
		if ((smem && id->dmode == Dreg) || (dmem && id->smode == Dreg) || (id->smode == Dreg && id->dmode == Dreg))
			return true;
	}
	/* group 7: memory sources with all the simple addressing modes */
	{
		bool msrc = id->smode == Aind || id->smode == Aipi || id->smode == Apdi ||
		            id->smode == Ad16 || id->smode == absw || id->smode == absl;
		if (msrc && id->size != sz_byte + 99) {
			if (id->mnemo == i_CMP && id->dmode == Dreg)
				return true;
			if (id->mnemo == i_TST && id->dmode == am_unknown)
				return true;
			if (id->mnemo == i_LEA && id->dmode == Areg && (id->smode == Aind || id->smode == Ad16 || id->smode == absw || id->smode == absl))
				return true;
			if (id->mnemo == i_MOVE && id->dmode == Dreg)
				return true;
		}
		if (id->mnemo == i_TST && id->dmode == am_unknown && id->smode == Dreg)
			return true;
	}
	if (id->mnemo == i_BTST && (id->smode == Dreg || id->smode == imm || id->smode == imm0 || id->smode == imm1 || id->smode == imm2) &&
			(id->dmode == Dreg || id->dmode == Aind || id->dmode == Aipi || id->dmode == Apdi ||
			 id->dmode == Ad16 || id->dmode == absw || id->dmode == absl))
		return true;                      /* group 8: BTST */
	if (id->mnemo == i_DBcc)
		return true;                      /* group 9: DBcc (ends the block like Bcc) */
	if (id->mnemo == i_Bcc)
		return true;                      /* group 6: Bcc / BRA (condition mapping tested separately) */
	if (id->mnemo == i_CLR && id->smode == Dreg)
		return true;                      /* group 4: CLR Dn (all sizes) */
	if (id->mnemo == i_ADD && id->size == sz_long && id->dmode == Dreg &&
			(id->smode == Dreg || id->smode == Areg || id->smode == imm || id->smode == immi))
		return true;                      /* group 4: ADD.L / ADDQ.L to Dn */
	if ((id->mnemo == i_SUB || id->mnemo == i_CMP) && id->dmode == Dreg &&
			(id->smode == Dreg || id->smode == imm || id->smode == immi ||
			 (id->smode == Areg && id->size != sz_byte)))
		return true;                      /* group 5: SUB/SUBQ/CMP to Dn, all sizes */
	/* group 10: AND/OR/EOR/ADD with register or immediate source, all sizes */
	if (id->dmode == Dreg && (id->smode == Dreg || id->smode == imm || id->smode == immi)) {
		if (id->mnemo == i_AND || id->mnemo == i_OR || id->mnemo == i_EOR)
			return id->smode == Dreg || id->smode == imm;
		if (id->mnemo == i_ADD)
			return true;
	}
	if (id->mnemo == i_ADD && id->dmode == Dreg && id->smode == Areg && id->size == sz_word)
		return true;
	/* group 12: LSL/LSR/ASR with an immediate count on a data register */
	if ((id->mnemo == i_LSL || id->mnemo == i_LSR || id->mnemo == i_ASR) && id->smode == immi && id->dmode == Dreg)
		return true;
	if (id->mnemo == i_RTS || id->mnemo == i_BSR)
		return true;                      /* control flow: end the block like Bcc */
	if (id->mnemo == i_JSR && (id->smode == Aind || id->smode == absw || id->smode == absl || id->smode == Ad16 ||
			id->smode == Ad8r || id->smode == PC16 || id->smode == PC8r))
		return true;
	if (id->mnemo == i_MOVE && id->dmode == Dreg && id->smode == imm)
		return true;                      /* MOVE #imm,Dn, all sizes */
	if (id->mnemo == i_SWAP && id->smode == Dreg)
		return true;                      /* group 13: SWAP */
	{
		/* group 14: any simple memory addressing mode (including (d8,An,Xn)) */
		bool msrcx = id->smode == Aind || id->smode == Aipi || id->smode == Apdi ||
		             id->smode == Ad16 || id->smode == absw || id->smode == absl || id->smode == Ad8r ||
		             id->smode == PC16 || id->smode == PC8r;
		bool mdstx = id->dmode == Aind || id->dmode == Aipi || id->dmode == Apdi ||
		             id->dmode == Ad16 || id->dmode == absw || id->dmode == absl || id->dmode == Ad8r;
		if (msrcx && id->dmode == Dreg &&
				(id->mnemo == i_MOVE || id->mnemo == i_CMP || id->mnemo == i_ADD || id->mnemo == i_SUB ||
				 id->mnemo == i_AND || id->mnemo == i_OR))
			return true;
		if (msrcx && id->dmode == Areg && (id->mnemo == i_ADDA || id->mnemo == i_SUBA || id->mnemo == i_MOVEA || id->mnemo == i_CMPA))
			return true;
		if (msrcx && id->mnemo == i_TST && id->dmode == am_unknown)
			return true;
		if ((id->smode == Ad8r || id->smode == PC16 || id->smode == PC8r) && id->mnemo == i_LEA && id->dmode == Areg)
			return true;
		if (id->mnemo == i_MOVE && mdstx && (id->smode == Dreg || id->smode == imm || msrcx ||
				(id->smode == Areg && id->size != sz_byte)))
			return true;
	}
	{
		/* group 15: EXT, Scc, CLR on memory, ALU with immediate/register source on memory, MOVEM */
		bool mdsty = id->dmode == Aind || id->dmode == Aipi || id->dmode == Apdi ||
		             id->dmode == Ad16 || id->dmode == absw || id->dmode == absl || id->dmode == Ad8r;
		if (id->mnemo == i_EXT && id->smode == Dreg)
			return true;
		if (id->mnemo == i_Scc && id->smode == Dreg)
			return true;
		if (id->mnemo == i_CLR && (id->smode == Aind || id->smode == Aipi || id->smode == Apdi ||
				id->smode == Ad16 || id->smode == absw || id->smode == absl || id->smode == Ad8r))
			return true;
		if ((id->mnemo == i_ADD || id->mnemo == i_SUB || id->mnemo == i_AND || id->mnemo == i_OR ||
				id->mnemo == i_EOR || id->mnemo == i_CMP) && mdsty &&
				(id->smode == Dreg || id->smode == imm || id->smode == immi))
			return true;
		if ((id->mnemo == i_MVMLE || id->mnemo == i_MVMEL) && (id->dmode == Aind || id->dmode == Aipi || id->dmode == Apdi))
			return true;
		if (id->mnemo == i_ADDX && id->smode == Dreg && id->dmode == Dreg)
			return true;
	}
	/* group 11: ADDA/SUBA/MOVEA/CMPA (no flags except CMPA) */
	if ((id->mnemo == i_ADDA || id->mnemo == i_SUBA || id->mnemo == i_MOVEA || id->mnemo == i_CMPA) && id->dmode == Areg &&
			(id->smode == Dreg || id->smode == Areg || id->smode == imm || id->smode == immi ||
			 id->smode == Aind || id->smode == Aipi || id->smode == Apdi ||
			 id->smode == Ad16 || id->smode == absw || id->smode == absl))
		return true;
	if (id->size != sz_long)
		return false;
	switch (id->mnemo) {
	case i_MOVE:
		return id->dmode == Dreg && (id->smode == Dreg || id->smode == Areg || id->smode == imm || id->smode == immi);
	case i_OR:
	case i_AND:
	case i_EOR:
		return id->smode == Dreg && id->dmode == Dreg;
	case i_NOT:
	case i_TST:
		return id->smode == Dreg;
	default:
		return false;
	}
}
