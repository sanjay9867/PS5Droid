#pragma once
#include "core/cpu_context.h"
#include <cstdint>
#include <cstddef>

namespace ps5::cpu {

enum class Opcode : uint16_t {
    INVALID = 0,
    NOP,
    MOV_R64_IMM64,
    MOV_R64_R64,
    MOV_R64_MEM,
    MOV_MEM_R64,
    ADD_R64_R64,
    SUB_R64_R64,
    XOR_R64_R64,
    CMP_R64_R64,
    JMP_REL32,
    JE_REL32,
    JNE_REL32,
    RET,
    SYSCALL,
};

struct DecodedInst {
    Opcode opcode = Opcode::INVALID;
    Reg dst = Reg::NONE;
    Reg src = Reg::NONE;
    int64_t imm = 0;
    uint8_t length = 0;
    bool terminates_block = false;
};

struct DecodeEntry {
    Opcode opcode;
    bool has_modrm;
    bool terminates;
};

class X86Decoder {
public:
    static DecodedInst Decode(const uint8_t* code, size_t max_len);
};

} // namespace ps5::cpu
