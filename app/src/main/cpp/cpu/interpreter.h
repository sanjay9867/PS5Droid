#pragma once
#include "core/cpu_context.h"
#include "memory/fastmem.h"

namespace ps5::cpu {

class Interpreter {
public:
    static bool Step(CpuContext& ctx, mem::FastmemArena& mem);
};

} // namespace ps5::cpu
