#include "hle/kernel.h"
#include <android/log.h>
#include <sys/mman.h>
#include <algorithm>
#include <vector>

namespace ps5::hle {

namespace {
constexpr const char* kLogTag = "PS5DroidHLE";
}

KernelHle::KernelHle() {
    table_.fill(nullptr);
    RegisterDefaults();
}

void KernelHle::Register(uint32_t sysno, SyscallFn fn) {
    if (sysno < kMaxSyscalls) table_[sysno] = fn;
}

void KernelHle::RegisterDefaults() {
    Register(1,   &SysExit);   // FreeBSD/Orbis sys_exit
    Register(4,   &SysWrite);  // FreeBSD/Orbis sys_write
    Register(454, &SysUmtxOp); // FreeBSD/Orbis _umtx_op
    Register(477, &SysMmap);   // FreeBSD/Orbis sys_mmap
}

void KernelHle::Dispatch(cpu::CpuContext& ctx, mem::FastmemArena& mem) {
    uint64_t sysno = ctx.gpr[static_cast<size_t>(cpu::Reg::RAX)];
    if (sysno >= kMaxSyscalls || !table_[sysno]) {
        ctx.gpr[static_cast<size_t>(cpu::Reg::RAX)] = 78; // ENOSYS
        ctx.rflags |= cpu::RFLAG_CF;
        return;
    }

    int64_t res = table_[sysno](*this, ctx, mem);
    if (res < 0) {
        ctx.gpr[static_cast<size_t>(cpu::Reg::RAX)] = static_cast<uint64_t>(-res);
        ctx.rflags |= cpu::RFLAG_CF;
    } else {
        ctx.gpr[static_cast<size_t>(cpu::Reg::RAX)] = static_cast<uint64_t>(res);
        ctx.rflags &= ~cpu::RFLAG_CF;
    }
}

int64_t KernelHle::SysExit(KernelHle&, cpu::CpuContext& ctx, mem::FastmemArena&) {
    ctx.exit_reason = static_cast<uint32_t>(cpu::ExitReason::Halt);
    return 0;
}

int64_t KernelHle::SysWrite(KernelHle& k, cpu::CpuContext& ctx, mem::FastmemArena& mem) {
    uint64_t fd  = ctx.gpr[static_cast<size_t>(cpu::Reg::RDI)];
    uint64_t ptr = ctx.gpr[static_cast<size_t>(cpu::Reg::RSI)] & mem::kFastmemAddrMask;
    uint64_t len = std::min<uint64_t>(ctx.gpr[static_cast<size_t>(cpu::Reg::RDX)], 4096);

    if (fd != 1 && fd != 2) return -9; // EBADF

    std::string buf(static_cast<size_t>(len), '\0');
    if (!mem.ReadBytes(ptr, buf.data(), buf.size())) {
        return -14; // EFAULT
    }

    __android_log_print(ANDROID_LOG_INFO, kLogTag, "[guest stdout] %s", buf.c_str());
    k.AppendStdout(buf);
    return static_cast<int64_t>(len);
}

int64_t KernelHle::SysMmap(KernelHle&, cpu::CpuContext& ctx, mem::FastmemArena& mem) {
    uint64_t addr = ctx.gpr[static_cast<size_t>(cpu::Reg::RDI)];
    uint64_t len  = ctx.gpr[static_cast<size_t>(cpu::Reg::RSI)];
    if (addr == 0) addr = 0x10000000ULL;
    if (!mem.MapRegion(addr, static_cast<size_t>(len), PROT_READ | PROT_WRITE)) {
        return -12; // ENOMEM
    }
    return static_cast<int64_t>(addr);
}

int64_t KernelHle::SysUmtxOp(KernelHle&, cpu::CpuContext&, mem::FastmemArena&) {
    // Extension point: bridge FreeBSD UMTX_OP_WAIT_UINT_PRIVATE / WAKE onto Linux SYS_futex.
    return 0;
}

} // namespace ps5::hle
