/*
 * Copyright 2016-2020, Intel Corporation
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in
 *       the documentation and/or other materials provided with the
 *       distribution.
 *
 *     * Neither the name of the copyright holder nor the names of its
 *       contributors may be used to endorse or promote products derived
 *       from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "intercept.h"

#include <Zydis/Zydis.h>
#include <dlfcn.h>

static void *zydis;
static ZydisDecoder decoder;
static __typeof__(ZydisDecoderDecodeInstruction) *decode;

void
intercept_disasm_init(void)
{
	zydis = dlopen(ZYDIS_SONAME, RTLD_NOW | RTLD_LOCAL);
	if (!zydis)
		xabort(dlerror());

	__typeof__(ZydisDecoderInit) *init = dlsym(zydis, "ZydisDecoderInit");
	__typeof__(ZydisDecoderEnableMode) *enable_mode =
	    dlsym(zydis, "ZydisDecoderEnableMode");
	decode = dlsym(zydis, "ZydisDecoderDecodeInstruction");
	if (!init || !enable_mode || !decode)
		xabort("missing Zydis decoder symbol");

	if (!ZYAN_SUCCESS(init(&decoder, ZYDIS_MACHINE_MODE_LONG_64,
	    ZYDIS_STACK_WIDTH_64)) ||
	    !ZYAN_SUCCESS(enable_mode(&decoder, ZYDIS_DECODER_MODE_MINIMAL,
	    ZYAN_TRUE)))
		xabort("failed to initialize Zydis");
}

void
intercept_disasm_destroy(void)
{
	if (dlclose(zydis) != 0)
		xabort(dlerror());
}

struct intercept_disasm_result
intercept_disasm_next_instruction(const unsigned char *code, size_t size)
{
	struct intercept_disasm_result result = {.address = code};
	ZydisDecodedInstruction ins;

	if (!ZYAN_SUCCESS(decode(&decoder, NULL, code, size, &ins)))
		return result;

	result.is_set = true;
	result.length = ins.length;
	result.is_syscall = ins.mnemonic == ZYDIS_MNEMONIC_SYSCALL;
	result.is_endbr = ins.mnemonic == ZYDIS_MNEMONIC_ENDBR64;
	result.is_nop = ins.mnemonic == ZYDIS_MNEMONIC_NOP;
	result.is_ret = ins.mnemonic == ZYDIS_MNEMONIC_RET;
	result.is_call = ins.mnemonic == ZYDIS_MNEMONIC_CALL;

	/* Minimal mode exposes branch immediates and memory displacements. */
	result.is_jump = result.is_call || ins.mnemonic == ZYDIS_MNEMONIC_JMP ||
	    ins.raw.imm[0].is_relative;
	if (ins.raw.imm[0].is_relative) {
		result.rip_disp = (int32_t)ins.raw.imm[0].value.s;
	} else if (result.is_jump && ins.raw.modrm.mod == 3) {
		result.is_indirect_jump = true;
		return result;
	} else if (result.is_jump || (ins.attributes & ZYDIS_ATTRIB_IS_RELATIVE)) {
		/* Preserve the patcher's conservative treatment of memory jumps. */
		result.rip_disp = (int32_t)ins.raw.disp.value;
	} else {
		return result;
	}

	result.is_rel_jump = result.is_jump;
	result.has_ip_relative_opr = true;
	uintptr_t target = (uintptr_t)(code + ins.length) + result.rip_disp;
	if (ins.address_width == 32 && !ins.raw.imm[0].is_relative)
		target = (uint32_t)target;
	result.rip_ref_addr = (const unsigned char *)target;

	/* The patcher can replace only a 64-bit LEA with movabs. */
	if (ins.mnemonic == ZYDIS_MNEMONIC_LEA && ins.operand_width == 64) {
		result.is_lea_rip = true;
		result.arg_register_bits = (ins.raw.rex.R << 3) | ins.raw.modrm.reg;
	}
	return result;
}
