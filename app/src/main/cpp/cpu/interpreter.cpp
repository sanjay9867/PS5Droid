#include "cpu/interpreter.h"
#include "cpu/x86_decoder.h"

namespace ps5::cpu {

namespace {
void UpdateBasicFlags(CpuContext& ctx, uint64_t res) {
    ctx.rflags &= ~(RFLAG_ZF | RFLAG_SF);
    if (res == 0) ctx.rflags |= RFLAG_ZF;
    if (res >> 63) ctx.rflags |= RFLAG_SF;
}
} // namespace

bool Interpreter::Step(CpuContext& ctx, mem::FastmemArena& mem) {
    uint8_t buf[15]{};
    if (!mem.ReadBytes(ctx.rip, buf, sizeof(buf))) {
        ctx.exit_reason = static_cast<uint32_t>(ExitReason::MemoryFault);
        ctx.fault_addr = ctx.rip;
        return false;
    }

    DecodedInst inst = X86Decoder::Decode(buf, sizeof(buf));
    if (inst.opcode == Opcode::INVALID) {
        ctx.exit_reason = static_cast<uint32_t>(ExitReason::UnhandledOpcode);
        return false;
    }

    uint64_t next_rip = ctx.rip + inst.length;
    auto r = [&](Reg reg) -> uint64_t& { return ctx.gpr[static_cast<size_t>(reg)]; };

    switch (inst.opcode) {
        case Opcode::NOP: break;
        case Opcode::MOV_R64_IMM64: r(inst.dst) = static_cast<uint64_t>(inst.imm); break;
        case Opcode::MOV_R64_R64:   r(inst.dst) = r(inst.src); break;
        case Opcode::ADD_R64_R64: {
            uint64_t res = r(inst.dst) + r(inst.src);
            r(inst.dst) = res;
            UpdateBasicFlags(ctx, res);
            break;
        }
        case Opcode::SUB_R64_R64: {
            uint64_t res = r(inst.dst) - r(inst.src);
            r(inst.dst) = res;
            UpdateBasicFlags(ctx, res);
            break;
        }
        case Opcode::XOR_R64_R64: {
            uint64_t res = r(inst.dst) ^ r(inst.src);
            r(inst.dst) = res;
            UpdateBasicFlags(ctx, res);
            break;
        }
        case Opcode::CMP_R64_R64: {
            UpdateBasicFlags(ctx, r(inst.dst) - r(inst.src));
            break;
        }
        case Opcode::MOV_R64_MEM: {
            uint64_t addr = (r(inst.src) + static_cast<uint64_t>(inst.imm)) & mem::kFastmemAddrMask;
            uint64_t val = 0;
            if (!mem.ReadBytes(addr, &val, sizeof(val))) return false;
            r(inst.dst) = val;
            break;
        }
        case Opcode::MOV_MEM_R64: {
            uint64_t addr = (r(inst.dst) + static_cast<uint64_t>(inst.imm)) & mem::kFastmemAddrMask;
            uint64_t val = r(inst.src);
            if (!mem.WriteBytes(addr, &val, sizeof(val))) return false;
            break;
        }
        case Opcode::JMP_REL32:
            next_rip = static_cast<uint64_t>(static_cast<int64_t>(next_rip) + inst.imm);
            break;
        case Opcode::JE_REL32:
            if (ctx.rflags & RFLAG_ZF)
                next_rip = static_cast<uint64_t>(static_cast<int64_t>(next_rip) + inst.imm);
            break;
        case Opcode::JNE_REL32:
            if (!(ctx.rflags & RFLAG_ZF))
                next_rip = static_cast<uint64_t>(static_cast<int64_t>(next_rip) + inst.imm);
            break;
        case Opcode::RET: {
            uint64_t sp = ctx.gpr[static_cast<size_t>(Reg::RSP)] & mem::kFastmemAddrMask;
            uint64_t ret_addr = 0;
            if (!mem.ReadBytes(sp, &ret_addr, sizeof(ret_addr))) return false;
            ctx.gpr[static_cast<size_t>(Reg::RSP)] += 8;
            next_rip = ret_addr;
            break;
        }
        case Opcode::SYSCALL:
            ctx.rip = next_rip;
            ctx.exit_reason = static_cast<uint32_t>(ExitReason::Syscall);
            return true;
        default:
            ctx.exit_reason = static_cast<uint32_t>(ExitReason::UnhandledOpcode);
            return false;
    }

    ctx.rip = next_rip;
    ctx.exit_reason = static_cast<uint32_t>(ExitReason::BlockEnd);
    return true;
}

} // namespace ps5::cpu
