#pragma once
#include <cstdint>
#include <cstddef>

namespace ps5::mem {

constexpr size_t kFastmemArenaSize = 4ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr uint64_t kFastmemAddrMask = kFastmemArenaSize - 1ULL;

class FastmemArena {
public:
    FastmemArena() = default;
    ~FastmemArena();

    FastmemArena(const FastmemArena&) = delete;
    FastmemArena& operator=(const FastmemArena&) = delete;

    bool Initialize();
    void Shutdown();

    bool MapRegion(uint64_t guest_addr, size_t size, int prot);
    bool ProtectRegion(uint64_t guest_addr, size_t size, int prot);
    void ReleasePhysicalPages(uint64_t guest_addr, size_t size);

    uint8_t* Base() const { return base_; }
    size_t HostPageSize() const { return host_page_size_; }

    bool WriteBytes(uint64_t guest_addr, const void* src, size_t len);
    bool ReadBytes(uint64_t guest_addr, void* dst, size_t len) const;

    static FastmemArena* ActiveInstance();
    static void SetJitFaultRecoveryPc(uintptr_t pc);
    static uint64_t LastFaultGuestVa();

private:
    bool InstallSignalHandler();
    size_t AlignUpHostPage(size_t v) const;
    uint64_t AlignDownHostPage(uint64_t v) const;

    uint8_t* base_ = nullptr;
    size_t host_page_size_ = 4096;
    bool sig_installed_ = false;
};

} // namespace ps5::mem
