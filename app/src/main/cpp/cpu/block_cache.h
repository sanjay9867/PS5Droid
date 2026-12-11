#pragma once
#include "core/cpu_context.h"
#include <sys/mman.h>
#include <unistd.h>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace ps5::cpu {

using JitBlockFn = void (*)(CpuContext* ctx);

class BlockCache {
public:
    explicit BlockCache(size_t capacity_bytes = 32 * 1024 * 1024)
        : capacity_(capacity_bytes) {}

    ~BlockCache() { Shutdown(); }

    bool Initialize() {
        long ps = sysconf(_SC_PAGESIZE);
        page_size_ = (ps > 0) ? static_cast<size_t>(ps) : 4096;
        capacity_ = (capacity_ + page_size_ - 1) & ~(page_size_ - 1);

        void* p = mmap(nullptr, capacity_, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) return false;
        arena_ = static_cast<uint8_t*>(p);
        write_cursor_ = 0;
        return true;
    }

    void Shutdown() {
        if (arena_) {
            munmap(arena_, capacity_);
            arena_ = nullptr;
        }
        blocks_.clear();
    }

    JitBlockFn Lookup(uint64_t guest_rip) const {
        auto it = blocks_.find(guest_rip);
        return (it != blocks_.end()) ? it->second : nullptr;
    }

    JitBlockFn Insert(uint64_t guest_rip, const std::vector<uint32_t>& code) {
        size_t bytes = code.size() * sizeof(uint32_t);
        size_t aligned_cursor = (write_cursor_ + 15) & ~size_t(15);
        if (!arena_ || aligned_cursor + bytes > capacity_) {
            FlushAll();
            aligned_cursor = 0;
        }

        uintptr_t start_page = reinterpret_cast<uintptr_t>(arena_ + aligned_cursor) & ~(page_size_ - 1);
        uintptr_t end_addr = reinterpret_cast<uintptr_t>(arena_ + aligned_cursor + bytes);
        size_t span = ((end_addr - start_page) + page_size_ - 1) & ~(page_size_ - 1);

        mprotect(reinterpret_cast<void*>(start_page), span, PROT_READ | PROT_WRITE);
        uint8_t* dst = arena_ + aligned_cursor;
        std::memcpy(dst, code.data(), bytes);

        __builtin___clear_cache(reinterpret_cast<char*>(dst),
                                reinterpret_cast<char*>(dst + bytes));

        mprotect(reinterpret_cast<void*>(start_page), span, PROT_READ | PROT_EXEC);

        write_cursor_ = aligned_cursor + bytes;
        auto fn = reinterpret_cast<JitBlockFn>(dst);
        blocks_[guest_rip] = fn;
        return fn;
    }

    void FlushAll() {
        blocks_.clear();
        write_cursor_ = 0;
    }

    size_t BlockCount() const { return blocks_.size(); }
    size_t BytesUsed() const { return write_cursor_; }

private:
    uint8_t* arena_ = nullptr;
    size_t capacity_ = 0;
    size_t page_size_ = 4096;
    size_t write_cursor_ = 0;
    std::unordered_map<uint64_t, JitBlockFn> blocks_;
};

} // namespace ps5::cpu
