#include "memory/fastmem.h"
#include <sys/mman.h>
#include <signal.h>
#include <unistd.h>
#include <ucontext.h>
#include <atomic>
#include <cstring>

namespace ps5::mem {

namespace {
std::atomic<FastmemArena*> g_active_arena{nullptr};
struct sigaction g_prev_sigsegv{};

thread_local uintptr_t g_jit_fault_recovery_pc = 0;
thread_local uint64_t  g_last_fault_guest_va = 0;

void FastmemSigsegvHandler(int sig, siginfo_t* info, void* uctx_raw) {
    FastmemArena* arena = g_active_arena.load(std::memory_order_acquire);
    if (arena && info && info->si_addr) {
        uintptr_t fault_ptr = reinterpret_cast<uintptr_t>(info->si_addr);
        uintptr_t base_ptr  = reinterpret_cast<uintptr_t>(arena->Base());

        if (fault_ptr >= base_ptr && fault_ptr < base_ptr + kFastmemArenaSize) {
            g_last_fault_guest_va = static_cast<uint64_t>(fault_ptr - base_ptr);
#if defined(__aarch64__)
            if (g_jit_fault_recovery_pc != 0 && uctx_raw != nullptr) {
                auto* uc = reinterpret_cast<ucontext_t*>(uctx_raw);
                uc->uc_mcontext.pc = g_jit_fault_recovery_pc;
                return;
            }
#endif
        }
    }

    if (g_prev_sigsegv.sa_flags & SA_SIGINFO) {
        if (g_prev_sigsegv.sa_sigaction) {
            g_prev_sigsegv.sa_sigaction(sig, info, uctx_raw);
            return;
        }
    } else if (g_prev_sigsegv.sa_handler != SIG_DFL && g_prev_sigsegv.sa_handler != SIG_IGN) {
        g_prev_sigsegv.sa_handler(sig);
        return;
    }
    signal(sig, SIG_DFL);
    raise(sig);
}
} // namespace

FastmemArena::~FastmemArena() { Shutdown(); }

bool FastmemArena::Initialize() {
    long ps = sysconf(_SC_PAGESIZE);
    host_page_size_ = (ps > 0) ? static_cast<size_t>(ps) : 4096;

    void* mem = mmap(nullptr, kFastmemArenaSize, PROT_NONE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (mem == MAP_FAILED) {
        return false;
    }
    base_ = static_cast<uint8_t*>(mem);
    g_active_arena.store(this, std::memory_order_release);
    return InstallSignalHandler();
}

void FastmemArena::Shutdown() {
    if (base_) {
        g_active_arena.store(nullptr, std::memory_order_release);
        munmap(base_, kFastmemArenaSize);
        base_ = nullptr;
    }
}

bool FastmemArena::InstallSignalHandler() {
    if (sig_installed_) return true;
    struct sigaction sa{};
    sa.sa_sigaction = FastmemSigsegvHandler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGSEGV, &sa, &g_prev_sigsegv) != 0) {
        return false;
    }
    sig_installed_ = true;
    return true;
}

size_t FastmemArena::AlignUpHostPage(size_t v) const {
    return (v + host_page_size_ - 1) & ~(host_page_size_ - 1);
}

uint64_t FastmemArena::AlignDownHostPage(uint64_t v) const {
    return v & ~static_cast<uint64_t>(host_page_size_ - 1);
}

bool FastmemArena::MapRegion(uint64_t guest_addr, size_t size, int prot) {
    if (!base_ || guest_addr >= kFastmemArenaSize) return false;
    uint64_t aligned_start = AlignDownHostPage(guest_addr);
    size_t offset_in_page = static_cast<size_t>(guest_addr - aligned_start);
    size_t aligned_size = AlignUpHostPage(size + offset_in_page);
    if (aligned_start + aligned_size > kFastmemArenaSize) return false;
    return mprotect(base_ + aligned_start, aligned_size, prot) == 0;
}

bool FastmemArena::ProtectRegion(uint64_t guest_addr, size_t size, int prot) {
    return MapRegion(guest_addr, size, prot);
}

void FastmemArena::ReleasePhysicalPages(uint64_t guest_addr, size_t size) {
    if (!base_ || guest_addr >= kFastmemArenaSize) return;
    uint64_t aligned_start = AlignDownHostPage(guest_addr);
    size_t aligned_size = AlignUpHostPage(size + static_cast<size_t>(guest_addr - aligned_start));
    if (aligned_start + aligned_size <= kFastmemArenaSize) {
        madvise(base_ + aligned_start, aligned_size, MADV_DONTNEED);
    }
}

bool FastmemArena::WriteBytes(uint64_t guest_addr, const void* src, size_t len) {
    if (!base_ || guest_addr + len > kFastmemArenaSize) return false;
    std::memcpy(base_ + guest_addr, src, len);
    return true;
}

bool FastmemArena::ReadBytes(uint64_t guest_addr, void* dst, size_t len) const {
    if (!base_ || guest_addr + len > kFastmemArenaSize) return false;
    std::memcpy(dst, base_ + guest_addr, len);
    return true;
}

FastmemArena* FastmemArena::ActiveInstance() {
    return g_active_arena.load(std::memory_order_acquire);
}

void FastmemArena::SetJitFaultRecoveryPc(uintptr_t pc) {
    g_jit_fault_recovery_pc = pc;
}

uint64_t FastmemArena::LastFaultGuestVa() {
    return g_last_fault_guest_va;
}

} // namespace ps5::mem
