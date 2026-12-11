#include "cpu/x86_decoder.h"
#include <array>
#include <cstring>

namespace ps5::cpu {

namespace {
constexpr std::array<DecodeEntry, 256> BuildPrimaryTable() {
    std::array<DecodeEntry, 256> t{};
    for (auto& e : t) e = {Opcode::INVALID, false, false};

    t[0x90] = {Opcode::NOP, false, false};
    t[0x01] = {Opcode::ADD_R64_R64, true, false};
    t[0x29] = {Opcode::SUB_R64_R64, true, false};
    t[0x31] = {Opcode::XOR_R64_R64, true, false};
    t[0x39] = {Opcode::CMP_R64_R64, true, false};
    t[0x89] = {Opcode::MOV_R64_R64, true, false};
    t[0x8B] = {Opcode::MOV_R64_MEM, true, false};
    t[0xC3] = {Opcode::RET, false, true};
    t[0xE9] = {Opcode::JMP_REL32, false, true};

    for (int i = 0; i < 8; ++i) {
        t[0xB8 + i] = {Opcode::MOV_R64_IMM64, false, false};
    }
    return t;
}

constexpr auto kPrimaryTable = BuildPrimaryTable();

template <typename T>
T ReadLE(const uint8_t* p) {
    T val{};
    std::memcpy(&val, p, sizeof(T));
    return val;
}
} // namespace

DecodedInst X86Decoder::Decode(const uint8_t* code, size_t max_len) {
    DecodedInst inst{};
    if (!code || max_len == 0) return inst;

    size_t pos = 0;
    uint8_t rex = 0;

    if ((code[pos] & 0xF0) == 0x40) {
        rex = code[pos++];
        if (pos >= max_len) return inst;
    }

    const bool rex_w = (rex & 0x08) != 0;
    const uint8_t rex_r = (rex & 0x04) ? 8 : 0;
    const uint8_t rex_b = (rex & 0x01) ? 8 : 0;

    uint8_t op = code[pos++];

    if (op == 0x0F) {
        if (pos >= max_len) return inst;
        uint8_t op2 = code[pos++];
        if (op2 == 0x05) {
            inst.opcode = Opcode::SYSCALL;
            inst.length = static_cast<uint8_t>(pos);
            inst.terminates_block = true;
            return inst;
        }
        if (op2 == 0x84 || op2 == 0x85) {
            if (pos + 4 > max_len) return inst;
            inst.opcode = (op2 == 0x84) ? Opcode::JE_REL32 : Opcode::JNE_REL32;
            inst.imm = ReadLE<int32_t>(code + pos);
            pos += 4;
            inst.length = static_cast<uint8_t>(pos);
            inst.terminates_block = true;
            return inst;
        }
        return inst;
    }

    const DecodeEntry entry = kPrimaryTable[op];
    if (entry.opcode == Opcode::INVALID) {
        return inst;
    }

    inst.opcode = entry.opcode;
    inst.terminates_block = entry.terminates;

    if (entry.opcode == Opcode::NOP || entry.opcode == Opcode::RET) {
        inst.length = static_cast<uint8_t>(pos);
        return inst;
    }

    if (entry.opcode == Opcode::JMP_REL32) {
        if (pos + 4 > max_len) return DecodedInst{};
        inst.imm = ReadLE<int32_t>(code + pos);
        pos += 4;
        inst.length = static_cast<uint8_t>(pos);
        return inst;
    }

    if (entry.opcode == Opcode::MOV_R64_IMM64) {
        if (!rex_w || pos + 8 > max_len) return DecodedInst{};
        inst.dst = static_cast<Reg>((op - 0xB8) | rex_b);
        inst.imm = ReadLE<int64_t>(code + pos);
        pos += 8;
        inst.length = static_cast<uint8_t>(pos);
        return inst;
    }

    if (entry.has_modrm) {
        if (!rex_w || pos >= max_len) return DecodedInst{};
        uint8_t modrm = code[pos++];
        uint8_t mod = (modrm >> 6) & 0x3;
        uint8_t reg_field = ((modrm >> 3) & 0x7) | rex_r;
        uint8_t rm_field  = (modrm & 0x7) | rex_b;

        if (mod == 3) {
            if (op == 0x8B) {
                inst.opcode = Opcode::MOV_R64_R64;
                inst.dst = static_cast<Reg>(reg_field);
                inst.src = static_cast<Reg>(rm_field);
            } else {
                inst.dst = static_cast<Reg>(rm_field);
                inst.src = static_cast<Reg>(reg_field);
            }
            inst.length = static_cast<uint8_t>(pos);
            return inst;
        }

        if ((rm_field & 7) == 4 || (mod == 0 && (rm_field & 7) == 5)) {
            return DecodedInst{};
        }

        int32_t disp = 0;
        if (mod == 1) {
            if (pos + 1 > max_len) return DecodedInst{};
            disp = static_cast<int8_t>(code[pos++]);
        } else if (mod == 2) {
            if (pos + 4 > max_len) return DecodedInst{};
            disp = ReadLE<int32_t>(code + pos);
            pos += 4;
        }

        if (op == 0x89) {
            inst.opcode = Opcode::MOV_MEM_R64;
            inst.dst = static_cast<Reg>(rm_field);
            inst.src = static_cast<Reg>(reg_field);
            inst.imm = disp;
            inst.length = static_cast<uint8_t>(pos);
            return inst;
        }
        if (op == 0x8B) {
            inst.opcode = Opcode::MOV_R64_MEM;
            inst.dst = static_cast<Reg>(reg_field);
            inst.src = static_cast<Reg>(rm_field);
            inst.imm = disp;
            inst.length = static_cast<uint8_t>(pos);
            return inst;
        }
        return DecodedInst{};
    }

    return DecodedInst{};
}

} // namespace ps5::cpu
