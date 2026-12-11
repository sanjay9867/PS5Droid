#include "cpu/jit_compiler.h"
#include "cpu/x86_decoder.h"
#include "cpu/interpreter.h"
#include <vector>

namespace ps5::cpu {

namespace {
constexpr uint32_t REG_FASTMEM = 27;
constexpr uint32_t REG_CTX     = 28;
constexpr uint32_t TMP0        = 9;
constexpr uint32_t TMP1        = 10;
constexpr uint32_t TMP2        = 11;
constexpr uint32_t TMP3        = 12;

bool IsMappedInHostReg(Reg r) { return static_cast<uint8_t>(r) < 8; }
uint32_t MappedHostReg(Reg r) { return 19u + static_cast<uint32_t>(r); }
uint32_t GprOffset(Reg r)     { return static_cast<uint32_t>(r) * 8u; }
} // namespace

JitCompiler::JitCompiler(mem::FastmemArena& mem, JitConfig cfg)
    : mem_(mem), cfg_(cfg) {}

bool JitCompiler::Initialize() {
    return cache_.Initialize();
}

void JitCompiler::EmitPrologue(Arm64Emitter& e) {
    e.StpPre(29, 30, -16);
    e.StpPre(27, 28, -16);
    e.StpPre(25, 26, -16);
    e.StpPre(23, 24, -16);
    e.StpPre(21, 22, -16);
    e.StpPre(19, 20, -16);

    e.Mov(REG_CTX, 0);
    e.Ldr(REG_FASTMEM, REG_CTX, offsetof(CpuContext, fastmem_base));

    for (uint32_t i = 0; i < 8; ++i) {
        e.Ldr(19u + i, REG_CTX, i * 8u);
    }
}

void JitCompiler::EmitEpilogue(Arm64Emitter& e, bool write_rip, uint64_t next_rip, ExitReason reason) {
    for (uint32_t i = 0; i < 8; ++i) {
        e.Str(19u + i, REG_CTX, i * 8u);
    }

    if (write_rip) {
        e.MovImm64(TMP0, next_rip);
        e.Str(TMP0, REG_CTX, offsetof(CpuContext, rip));
    }
    e.Movz(TMP0, static_cast<uint16_t>(reason), 0);
    e.StrW(TMP0, REG_CTX, offsetof(CpuContext, exit_reason));

    e.LdpPost(19, 20, 16);
    e.LdpPost(21, 22, 16);
    e.LdpPost(23, 24, 16);
    e.LdpPost(25, 26, 16);
    e.LdpPost(27, 28, 16);
    e.LdpPost(29, 30, 16);
    e.Ret();
}

uint32_t JitCompiler::LoadGuestReg(Arm64Emitter& e, Reg r, uint32_t scratch) {
    if (IsMappedInHostReg(r)) return MappedHostReg(r);
    e.Ldr(scratch, REG_CTX, GprOffset(r));
    return scratch;
}

void JitCompiler::StoreGuestReg(Arm64Emitter& e, Reg r, uint32_t host_reg) {
    if (IsMappedInHostReg(r)) {
        uint32_t dst = MappedHostReg(r);
        if (dst != host_reg) e.Mov(dst, host_reg);
    } else {
        e.Str(host_reg, REG_CTX, GprOffset(r));
    }
}

void JitCompiler::EmitSyncZfSf(Arm64Emitter& e) {
    e.Cset(TMP2, A64Cond::EQ);
    e.Cset(TMP3, A64Cond::MI);
    e.Ldr(TMP0, REG_CTX, offsetof(CpuContext, rflags));
    e.MovImm64(TMP1, ~(RFLAG_ZF | RFLAG_SF));
    e.And(TMP0, TMP0, TMP1);
    for (int i = 0; i < 6; ++i) e.Add(TMP2, TMP2, TMP2);
    for (int i = 0; i < 7; ++i) e.Add(TMP3, TMP3, TMP3);
    e.Orr(TMP0, TMP0, TMP2);
    e.Orr(TMP0, TMP0, TMP3);
    e.Str(TMP0, REG_CTX, offsetof(CpuContext, rflags));
}

JitBlockFn JitCompiler::CompileBlock(uint64_t start_rip) {
    std::vector<uint32_t> code;
    code.reserve(256);
    Arm64Emitter e(code);

    EmitPrologue(e);

    uint64_t cur_rip = start_rip;
    uint32_t compiled_insns = 0;

    while (compiled_insns < cfg_.max_block_insns) {
        uint8_t raw[15]{};
        if (!mem_.ReadBytes(cur_rip, raw, sizeof(raw))) {
            EmitEpilogue(e, true, cur_rip, ExitReason::MemoryFault);
            return cache_.Insert(start_rip, code);
        }

        DecodedInst inst = X86Decoder::Decode(raw, sizeof(raw));
        if (inst.opcode == Opcode::INVALID) {
            EmitEpilogue(e, true, cur_rip, ExitReason::UnhandledOpcode);
            return cache_.Insert(start_rip, code);
        }

        uint64_t next_rip = cur_rip + inst.length;
        ++compiled_insns;

        switch (inst.opcode) {
            case Opcode::NOP:
                break;

            case Opcode::MOV_R64_IMM64: {
                uint32_t target = IsMappedInHostReg(inst.dst) ? MappedHostReg(inst.dst) : TMP0;
                e.MovImm64(target, static_cast<uint64_t>(inst.imm));
                StoreGuestReg(e, inst.dst, target);
                break;
            }

            case Opcode::MOV_R64_R64: {
                uint32_t s = LoadGuestReg(e, inst.src, TMP0);
                StoreGuestReg(e, inst.dst, s);
                break;
            }

            case Opcode::ADD_R64_R64: {
                uint32_t d = LoadGuestReg(e, inst.dst, TMP0);
                uint32_t s = LoadGuestReg(e, inst.src, TMP1);
                uint32_t out = IsMappedInHostReg(inst.dst) ? d : TMP0;
                e.Adds(out, d, s);
                StoreGuestReg(e, inst.dst, out);
                EmitSyncZfSf(e);
                break;
            }

            case Opcode::SUB_R64_R64: {
                uint32_t d = LoadGuestReg(e, inst.dst, TMP0);
                uint32_t s = LoadGuestReg(e, inst.src, TMP1);
                uint32_t out = IsMappedInHostReg(inst.dst) ? d : TMP0;
                e.Subs(out, d, s);
                StoreGuestReg(e, inst.dst, out);
                EmitSyncZfSf(e);
                break;
            }

            case Opcode::XOR_R64_R64: {
                uint32_t d = LoadGuestReg(e, inst.dst, TMP0);
                uint32_t s = LoadGuestReg(e, inst.src, TMP1);
                uint32_t out = IsMappedInHostReg(inst.dst) ? d : TMP0;
                e.Eor(out, d, s);
                e.Subs(Arm64Emitter::XZR, out, Arm64Emitter::XZR);
                StoreGuestReg(e, inst.dst, out);
                EmitSyncZfSf(e);
                break;
            }

            case Opcode::CMP_R64_R64: {
                uint32_t d = LoadGuestReg(e, inst.dst, TMP0);
                uint32_t s = LoadGuestReg(e, inst.src, TMP1);
                e.Subs(Arm64Emitter::XZR, d, s);
                EmitSyncZfSf(e);
                break;
            }

            case Opcode::MOV_R64_MEM: {
                uint32_t base = LoadGuestReg(e, inst.src, TMP0);
                e.MovImm64(TMP1, static_cast<uint64_t>(inst.imm));
                e.Add(TMP0, base, TMP1);
                e.Ldr(TMP1, REG_CTX, offsetof(CpuContext, fastmem_mask));
                e.And(TMP0, TMP0, TMP1);
                uint32_t out = IsMappedInHostReg(inst.dst) ? MappedHostReg(inst.dst) : TMP2;
                if (cfg_.strict_tso_memory) {
                    e.Add(TMP0, REG_FASTMEM, TMP0);
                    e.Ldar(out, TMP0);
                } else {
                    e.LdrReg(out, REG_FASTMEM, TMP0);
                }
                StoreGuestReg(e, inst.dst, out);
                break;
            }

            case Opcode::MOV_MEM_R64: {
                uint32_t base = LoadGuestReg(e, inst.dst, TMP0);
                uint32_t val  = LoadGuestReg(e, inst.src, TMP2);
                e.MovImm64(TMP1, static_cast<uint64_t>(inst.imm));
                e.Add(TMP0, base, TMP1);
                e.Ldr(TMP1, REG_CTX, offsetof(CpuContext, fastmem_mask));
                e.And(TMP0, TMP0, TMP1);
                if (cfg_.strict_tso_memory) {
                    e.Add(TMP0, REG_FASTMEM, TMP0);
                    e.Stlr(val, TMP0);
                } else {
                    e.StrReg(val, REG_FASTMEM, TMP0);
                }
                break;
            }

            case Opcode::JMP_REL32: {
                uint64_t target = static_cast<uint64_t>(static_cast<int64_t>(next_rip) + inst.imm);
                EmitEpilogue(e, true, target, ExitReason::BlockEnd);
                return cache_.Insert(start_rip, code);
            }

            case Opcode::JE_REL32:
            case Opcode::JNE_REL32: {
                uint64_t taken = static_cast<uint64_t>(static_cast<int64_t>(next_rip) + inst.imm);
                e.Ldr(TMP0, REG_CTX, offsetof(CpuContext, rflags));
                e.Movz(TMP1, static_cast<uint16_t>(RFLAG_ZF), 0);
                e.And(TMP0, TMP0, TMP1);
                e.Subs(Arm64Emitter::XZR, TMP0, Arm64Emitter::XZR);

                e.MovImm64(TMP0, next_rip);
                size_t skip_pos = e.Position();
                A64Cond skip_cond = (inst.opcode == Opcode::JE_REL32) ? A64Cond::EQ : A64Cond::NE;
                e.BCond(skip_cond, 0);
                e.MovImm64(TMP0, taken);
                size_t end_taken = e.Position();

                int32_t delta = static_cast<int32_t>(end_taken - skip_pos);
                uint32_t imm19 = static_cast<uint32_t>(delta & 0x7FFFF);
                code[skip_pos] = 0x54000000u | (imm19 << 5) | static_cast<uint32_t>(skip_cond);

                e.Str(TMP0, REG_CTX, offsetof(CpuContext, rip));
                EmitEpilogue(e, false, 0, ExitReason::BlockEnd);
                return cache_.Insert(start_rip, code);
            }

            case Opcode::RET: {
                uint32_t rsp_reg = MappedHostReg(Reg::RSP);
                e.Ldr(TMP1, REG_CTX, offsetof(CpuContext, fastmem_mask));
                e.And(TMP0, rsp_reg, TMP1);
                e.LdrReg(TMP2, REG_FASTMEM, TMP0);
                e.AddImm(rsp_reg, rsp_reg, 8);
                e.Str(TMP2, REG_CTX, offsetof(CpuContext, rip));
                EmitEpilogue(e, false, 0, ExitReason::BlockEnd);
                return cache_.Insert(start_rip, code);
            }

            case Opcode::SYSCALL: {
                EmitEpilogue(e, true, next_rip, ExitReason::Syscall);
                return cache_.Insert(start_rip, code);
            }

            default:
                EmitEpilogue(e, true, cur_rip, ExitReason::UnhandledOpcode);
                return cache_.Insert(start_rip, code);
        }

        cur_rip = next_rip;
    }

    EmitEpilogue(e, true, cur_rip, ExitReason::BlockEnd);
    return cache_.Insert(start_rip, code);
}

ExitReason JitCompiler::Run(CpuContext& ctx, const SyscallCallback& on_syscall,
                            uint64_t max_blocks, JitStats* out_stats) {
    ctx.fastmem_base = mem_.Base();
    ctx.fastmem_mask = mem::kFastmemAddrMask;

    uint64_t executed = 0;
    ExitReason final_reason = ExitReason::BlockEnd;

    for (uint64_t i = 0; i < max_blocks; ++i) {
        JitBlockFn fn = cache_.Lookup(ctx.rip);
        if (!fn) {
            fn = CompileBlock(ctx.rip);
        }
        fn(&ctx);
        ++executed;

        auto reason = static_cast<ExitReason>(ctx.exit_reason);
        if (reason == ExitReason::BlockEnd) {
            continue;
        }
        if (reason == ExitReason::Syscall) {
            if (on_syscall) on_syscall(ctx);
            if (static_cast<ExitReason>(ctx.exit_reason) == ExitReason::Halt) {
                final_reason = ExitReason::Halt;
                break;
            }
            continue;
        }
        if (reason == ExitReason::UnhandledOpcode) {
            if (!Interpreter::Step(ctx, mem_)) {
                final_reason = static_cast<ExitReason>(ctx.exit_reason);
                break;
            }
            if (static_cast<ExitReason>(ctx.exit_reason) == ExitReason::Syscall && on_syscall) {
                on_syscall(ctx);
                if (static_cast<ExitReason>(ctx.exit_reason) == ExitReason::Halt) {
                    final_reason = ExitReason::Halt;
                    break;
                }
            }
            continue;
        }
        final_reason = reason;
        break;
    }

    if (out_stats) {
        out_stats->blocks_executed = executed;
        out_stats->unique_blocks_compiled = cache_.BlockCount();
        out_stats->jit_bytes_emitted = cache_.BytesUsed();
    }
    return final_reason;
}

} // namespace ps5::cpu
