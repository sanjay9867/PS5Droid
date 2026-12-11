#pragma once
#include "core/cpu_context.h"
#include "cpu/block_cache.h"
#include "cpu/arm64_emitter.h"
#include "memory/fastmem.h"
#include <functional>

namespace ps5::cpu {

struct JitConfig {
    bool strict_tso_memory = true;
    uint32_t max_block_insns = 64;
};

struct JitStats {
    uint64_t blocks_executed = 0;
    size_t unique_blocks_compiled = 0;
    size_t jit_bytes_emitted = 0;
};

class JitCompiler {
public:
    using SyscallCallback = std::function<void(CpuContext&)>;

    JitCompiler(mem::FastmemArena& mem, JitConfig cfg = {});
    bool Initialize();

    ExitReason Run(CpuContext& ctx, const SyscallCallback& on_syscall,
                   uint64_t max_blocks = 10000, JitStats* out_stats = nullptr);

    void FlushCache() { cache_.FlushAll(); }

private:
    JitBlockFn CompileBlock(uint64_t start_rip);
    void EmitPrologue(Arm64Emitter& e);
    void EmitEpilogue(Arm64Emitter& e, bool write_rip, uint64_t next_rip, ExitReason reason);

    uint32_t LoadGuestReg(Arm64Emitter& e, Reg r, uint32_t scratch);
    void StoreGuestReg(Arm64Emitter& e, Reg r, uint32_t host_reg);
    void EmitSyncZfSf(Arm64Emitter& e);

    mem::FastmemArena& mem_;
    JitConfig cfg_;
    BlockCache cache_;
};

} // namespace ps5::cpu
