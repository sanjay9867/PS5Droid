#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

namespace ps5::cpu {

enum class A64Cond : uint32_t {
    EQ = 0x0, NE = 0x1, CS = 0x2, CC = 0x3,
    MI = 0x4, PL = 0x5, VS = 0x6, VC = 0x7,
    LT = 0xB, GE = 0xA, LE = 0xD, GT = 0xC
};

class Arm64Emitter {
public:
    static constexpr uint32_t XZR = 31;
    static constexpr uint32_t SP  = 31;

    explicit Arm64Emitter(std::vector<uint32_t>& out) : buf_(out) {}

    size_t Position() const { return buf_.size(); }
    void EmitRaw(uint32_t insn) { buf_.push_back(insn); }

    void Movz(uint32_t rd, uint16_t imm16, uint32_t hw = 0) {
        EmitRaw(0xD2800000u | ((hw & 3u) << 21) | (uint32_t(imm16) << 5) | (rd & 31u));
    }

    void Movk(uint32_t rd, uint16_t imm16, uint32_t hw) {
        EmitRaw(0xF2800000u | ((hw & 3u) << 21) | (uint32_t(imm16) << 5) | (rd & 31u));
    }

    void MovImm64(uint32_t rd, uint64_t val) {
        Movz(rd, static_cast<uint16_t>(val & 0xFFFFu), 0);
        if (uint16_t h1 = static_cast<uint16_t>((val >> 16) & 0xFFFFu)) Movk(rd, h1, 1);
        if (uint16_t h2 = static_cast<uint16_t>((val >> 32) & 0xFFFFu)) Movk(rd, h2, 2);
        if (uint16_t h3 = static_cast<uint16_t>((val >> 48) & 0xFFFFu)) Movk(rd, h3, 3);
    }

    void Mov(uint32_t rd, uint32_t rm) {
        EmitRaw(0xAA0003E0u | ((rm & 31u) << 16) | (rd & 31u));
    }

    void Add(uint32_t rd, uint32_t rn, uint32_t rm) {
        EmitRaw(0x8B000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u));
    }
    void Adds(uint32_t rd, uint32_t rn, uint32_t rm) {
        EmitRaw(0xAB000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u));
    }
    void AddImm(uint32_t rd, uint32_t rn, uint32_t imm12) {
        EmitRaw(0x91000000u | ((imm12 & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rd & 31u));
    }
    void Sub(uint32_t rd, uint32_t rn, uint32_t rm) {
        EmitRaw(0xCB000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u));
    }
    void Subs(uint32_t rd, uint32_t rn, uint32_t rm) {
        EmitRaw(0xEB000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u));
    }
    void Eor(uint32_t rd, uint32_t rn, uint32_t rm) {
        EmitRaw(0xCA000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u));
    }
    void Orr(uint32_t rd, uint32_t rn, uint32_t rm) {
        EmitRaw(0xAA000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u));
    }
    void And(uint32_t rd, uint32_t rn, uint32_t rm) {
        EmitRaw(0x8A000000u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rd & 31u));
    }

    void Cset(uint32_t rd, A64Cond cond) {
        uint32_t inv = (static_cast<uint32_t>(cond) ^ 1u) & 0xFu;
        EmitRaw(0x9A9F07E0u | (inv << 12) | (rd & 31u));
    }

    void Ldr(uint32_t rt, uint32_t rn, uint32_t byte_offset) {
        EmitRaw(0xF9400000u | (((byte_offset >> 3) & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rt & 31u));
    }
    void Str(uint32_t rt, uint32_t rn, uint32_t byte_offset) {
        EmitRaw(0xF9000000u | (((byte_offset >> 3) & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rt & 31u));
    }
    void StrW(uint32_t rt, uint32_t rn, uint32_t byte_offset) {
        EmitRaw(0xB9000000u | (((byte_offset >> 2) & 0xFFFu) << 10) | ((rn & 31u) << 5) | (rt & 31u));
    }

    void LdrReg(uint32_t rt, uint32_t rn, uint32_t rm) {
        EmitRaw(0xF8606800u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rt & 31u));
    }
    void StrReg(uint32_t rt, uint32_t rn, uint32_t rm) {
        EmitRaw(0xF8206800u | ((rm & 31u) << 16) | ((rn & 31u) << 5) | (rt & 31u));
    }

    void Ldar(uint32_t rt, uint32_t rn) {
        EmitRaw(0xC8DFFC00u | ((rn & 31u) << 5) | (rt & 31u));
    }
    void Stlr(uint32_t rt, uint32_t rn) {
        EmitRaw(0xC89FFC00u | ((rn & 31u) << 5) | (rt & 31u));
    }
    void DmbIsh() { EmitRaw(0xD5033BBFu); }

    void StpPre(uint32_t rt1, uint32_t rt2, int32_t byte_offset) {
        uint32_t imm7 = static_cast<uint32_t>((byte_offset >> 3) & 0x7F);
        EmitRaw(0xA9800000u | (imm7 << 15) | ((rt2 & 31u) << 10) | (SP << 5) | (rt1 & 31u));
    }
    void LdpPost(uint32_t rt1, uint32_t rt2, int32_t byte_offset) {
        uint32_t imm7 = static_cast<uint32_t>((byte_offset >> 3) & 0x7F);
        EmitRaw(0xA8C00000u | (imm7 << 15) | ((rt2 & 31u) << 10) | (SP << 5) | (rt1 & 31u));
    }

    void BCond(A64Cond cond, int32_t insn_offset) {
        uint32_t imm19 = static_cast<uint32_t>(insn_offset & 0x7FFFF);
        EmitRaw(0x54000000u | (imm19 << 5) | (static_cast<uint32_t>(cond) & 0xFu));
    }
    void Ret() { EmitRaw(0xD65F03C0u); }

private:
    std::vector<uint32_t>& buf_;
};

} // namespace ps5::cpu
