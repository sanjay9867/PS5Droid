#pragma once
#include "core/cpu_context.h"
#include "memory/fastmem.h"
#include <array>
#include <cstdint>
#include <string>

namespace ps5::hle {

using SyscallFn = int64_t (*)(class KernelHle& kernel, cpu::CpuContext& ctx, mem::FastmemArena& mem);

class KernelHle {
public:
    static constexpr size_t kMaxSyscalls = 1024;

    KernelHle();

    void Dispatch(cpu::CpuContext& ctx, mem::FastmemArena& mem);
    void Register(uint32_t sysno, SyscallFn fn);

    void AppendStdout(const std::string& text) { stdout_capture_ += text; }
    const std::string& StdoutCapture() const { return stdout_capture_; }

private:
    void RegisterDefaults();

    static int64_t SysExit(KernelHle& k, cpu::CpuContext& ctx, mem::FastmemArena& mem);
    static int64_t SysWrite(KernelHle& k, cpu::CpuContext& ctx, mem::FastmemArena& mem);
    static int64_t SysMmap(KernelHle& k, cpu::CpuContext& ctx, mem::FastmemArena& mem);
    static int64_t SysUmtxOp(KernelHle& k, cpu::CpuContext& ctx, mem::FastmemArena& mem);

    std::array<SyscallFn, kMaxSyscalls> table_{};
    std::string stdout_capture_;
};

} // namespace ps5::hle
