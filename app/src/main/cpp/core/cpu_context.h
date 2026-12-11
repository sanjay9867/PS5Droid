#pragma once
#include <cstdint>
#include <cstddef>

namespace ps5::cpu {

enum class Reg : uint8_t {
    RAX = 0, RCX = 1, RDX = 2, RBX = 3,
    RSP = 4, RBP = 5, RSI = 6, RDI = 7,
    R8  = 8, R9  = 9, R10 = 10, R11 = 11,
    R12 = 12, R13 = 13, R14 = 14, R15 = 15,
    NONE = 0xFF
};

enum class ExitReason : uint32_t {
    None = 0,
    BlockEnd = 1,
    Syscall = 2,
    UnhandledOpcode = 3,
    MemoryFault = 4,
    Halt = 5
};

constexpr uint64_t RFLAG_CF = 1ULL << 0;
constexpr uint64_t RFLAG_ZF = 1ULL << 6;
constexpr uint64_t RFLAG_SF = 1ULL << 7;
constexpr uint64_t RFLAG_OF = 1ULL << 11;

struct alignas(16) XmmReg {
    uint64_t lo = 0;
    uint64_t hi = 0;
};

struct alignas(64) CpuContext {
    uint64_t gpr[16]{};              // offset 0x000
    uint64_t rip = 0;                // offset 0x080
    uint64_t rflags = 0x202;         // offset 0x088
    uint64_t fault_addr = 0;         // offset 0x090
    uint32_t exit_reason = 0;        // offset 0x098
    uint32_t pad0 = 0;               // offset 0x09C
    uint8_t* fastmem_base = nullptr; // offset 0x0A0
    uint64_t fastmem_mask = 0;       // offset 0x0A8
    XmmReg   xmm[16]{};              // offset 0x0B0
};

static_assert(offsetof(CpuContext, gpr) == 0x000);
static_assert(offsetof(CpuContext, rip) == 0x080);
static_assert(offsetof(CpuContext, rflags) == 0x088);
static_assert(offsetof(CpuContext, exit_reason) == 0x098);
static_assert(offsetof(CpuContext, fastmem_base) == 0x0A0);
static_assert(offsetof(CpuContext, fastmem_mask) == 0x0A8);

} // namespace ps5::cpu
