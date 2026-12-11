#include <jni.h>
#include <sys/mman.h>
#include <vulkan/vulkan.h>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "core/cpu_context.h"
#include "memory/fastmem.h"
#include "cpu/jit_compiler.h"
#include "gpu/vk_caps.h"
#include "hle/kernel.h"

namespace {

void PushU64(std::vector<uint8_t>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
}

void PushI32(std::vector<uint8_t>& out, int32_t v) {
    uint32_t u = static_cast<uint32_t>(v);
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((u >> (i * 8)) & 0xFF));
}

std::vector<uint8_t> BuildGuestSelfTestProgram(uint64_t data_addr, uint64_t msg_addr, uint64_t msg_len) {
    std::vector<uint8_t> c;

    // 48 B8 <0>         : MOV RAX, 0
    c.insert(c.end(), {0x48, 0xB8}); PushU64(c, 0);
    // 48 B9 <10>        : MOV RCX, 10
    c.insert(c.end(), {0x48, 0xB9}); PushU64(c, 10);
    // 49 B8 <1>         : MOV R8, 1
    c.insert(c.end(), {0x49, 0xB8}); PushU64(c, 1);
    // 49 B9 <0>         : MOV R9, 0
    c.insert(c.end(), {0x49, 0xB9}); PushU64(c, 0);

    size_t loop_pos = c.size();
    // 48 01 C8          : ADD RAX, RCX
    c.insert(c.end(), {0x48, 0x01, 0xC8});
    // 4C 29 C1          : SUB RCX, R8
    c.insert(c.end(), {0x4C, 0x29, 0xC1});
    // 4C 39 C9          : CMP RCX, R9
    c.insert(c.end(), {0x4C, 0x39, 0xC9});
    // 0F 85 rel32       : JNE loop_pos
    c.insert(c.end(), {0x0F, 0x85});
    int32_t rel = static_cast<int32_t>(loop_pos) - static_cast<int32_t>(c.size() + 4);
    PushI32(c, rel);

    // 48 BB <data_addr> : MOV RBX, data_addr
    c.insert(c.end(), {0x48, 0xBB}); PushU64(c, data_addr);
    // 48 89 03          : MOV [RBX], RAX
    c.insert(c.end(), {0x48, 0x89, 0x03});
    // 48 8B 13          : MOV RDX, [RBX]
    c.insert(c.end(), {0x48, 0x8B, 0x13});
    // 49 89 D2          : MOV R10, RDX
    c.insert(c.end(), {0x49, 0x89, 0xD2});

    // FreeBSD sys_write(1, msg_addr, msg_len)
    c.insert(c.end(), {0x48, 0xB8}); PushU64(c, 4);
    c.insert(c.end(), {0x48, 0xBF}); PushU64(c, 1);
    c.insert(c.end(), {0x48, 0xBE}); PushU64(c, msg_addr);
    c.insert(c.end(), {0x48, 0xBA}); PushU64(c, msg_len);
    c.insert(c.end(), {0x0F, 0x05});

    // FreeBSD sys_exit(0)
    c.insert(c.end(), {0x48, 0xB8}); PushU64(c, 1);
    c.insert(c.end(), {0x48, 0xBF}); PushU64(c, 0);
    c.insert(c.end(), {0x0F, 0x05});

    return c;
}

} // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps5droid_NativeBridge_runJitSelfTest(JNIEnv* env, jobject) {
    std::ostringstream out;

    ps5::mem::FastmemArena mem;
    if (!mem.Initialize()) {
        return env->NewStringUTF("ERROR: FastmemArena::Initialize() failed.");
    }

    constexpr uint64_t kCodeAddr = 0x00400000ULL;
    constexpr uint64_t kDataAddr = 0x00500000ULL;
    constexpr uint64_t kMsgAddr  = 0x00500100ULL;

    if (!mem.MapRegion(kCodeAddr, 0x10000, PROT_READ | PROT_WRITE) ||
        !mem.MapRegion(kDataAddr, 0x10000, PROT_READ | PROT_WRITE)) {
        return env->NewStringUTF("ERROR: FastmemArena::MapRegion() failed.");
    }

    const std::string msg = "Hello from PS5 x86-64 guest JIT running on ARM64!";
    mem.WriteBytes(kMsgAddr, msg.data(), msg.size());

    auto prog = BuildGuestSelfTestProgram(kDataAddr, kMsgAddr, msg.size());
    mem.WriteBytes(kCodeAddr, prog.data(), prog.size());

    ps5::cpu::JitCompiler jit(mem, ps5::cpu::JitConfig{.strict_tso_memory = true});
    if (!jit.Initialize()) {
        return env->NewStringUTF("ERROR: JitCompiler::Initialize() failed (W^X mmap).");
    }

    ps5::hle::KernelHle kernel;
    ps5::cpu::CpuContext ctx{};
    ctx.rip = kCodeAddr;
    ctx.gpr[static_cast<size_t>(ps5::cpu::Reg::RSP)] = kDataAddr + 0x8000;

    ps5::cpu::JitStats stats{};
    auto t0 = std::chrono::steady_clock::now();
    auto reason = jit.Run(ctx, [&](ps5::cpu::CpuContext& c) {
        kernel.Dispatch(c, mem);
    }, 10000, &stats);
    auto t1 = std::chrono::steady_clock::now();
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();

    uint64_t mem_val = 0;
    mem.ReadBytes(kDataAddr, &mem_val, sizeof(mem_val));
    uint64_t r10_val = ctx.gpr[static_cast<size_t>(ps5::cpu::Reg::R10)];

    bool pass = (reason == ps5::cpu::ExitReason::Halt) &&
                (mem_val == 55) &&
                (r10_val == 55) &&
                (kernel.StdoutCapture() == msg);

    out << "Status: " << (pass ? "PASS (Real x86-64 -> ARM64 Execution Verified)" : "FAIL") << "\n"
        << "Host Page Size: " << mem.HostPageSize() << " bytes\n"
        << "TSO Memory Mode: LDAR/STLR enabled\n"
        << "Guest Sum(1..10) via R10: " << r10_val << " (expected 55)\n"
        << "Fastmem Round-Trip [0x500000]: " << mem_val << " (expected 55)\n"
        << "Guest sys_write Output: \"" << kernel.StdoutCapture() << "\"\n"
        << "Blocks Executed: " << stats.blocks_executed
        << " | Unique Blocks: " << stats.unique_blocks_compiled
        << " | ARM64 Code Emitted: " << stats.jit_bytes_emitted << " bytes\n"
        << "Compile + Execute Time: " << us << " us";

    return env->NewStringUTF(out.str().c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps5droid_NativeBridge_probeVulkanCaps(JNIEnv* env, jobject) {
    std::ostringstream out;

    VkApplicationInfo app_info{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app_info.pApplicationName = "PS5Droid";
    app_info.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.pEngineName = "PS5Droid-GPU";
    app_info.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app_info;

    VkInstance instance = VK_NULL_HANDLE;
    VkResult res = vkCreateInstance(&ci, nullptr, &instance);
    if (res != VK_SUCCESS) {
        app_info.apiVersion = VK_API_VERSION_1_1;
        res = vkCreateInstance(&ci, nullptr, &instance);
    }
    if (res != VK_SUCCESS || instance == VK_NULL_HANDLE) {
        return env->NewStringUTF("ERROR: vkCreateInstance failed on this device.");
    }

    uint32_t dev_count = 0;
    vkEnumeratePhysicalDevices(instance, &dev_count, nullptr);
    if (dev_count == 0) {
        vkDestroyInstance(instance, nullptr);
        return env->NewStringUTF("ERROR: No Vulkan physical devices found.");
    }

    std::vector<VkPhysicalDevice> devs(dev_count);
    vkEnumeratePhysicalDevices(instance, &dev_count, devs.data());

    auto caps = ps5::gpu::ProbeMobileVulkan(devs[0]);
    vkDestroyInstance(instance, nullptr);

    auto yn = [](bool b) { return b ? "YES" : "NO"; };
    out << "GPU Device: " << caps.device_name << "\n"
        << "Vendor Class: " << ps5::gpu::VendorName(caps.vendor) << "\n"
        << "Vulkan API: " << VK_API_VERSION_MAJOR(caps.api_version) << "."
        << VK_API_VERSION_MINOR(caps.api_version) << "."
        << VK_API_VERSION_PATCH(caps.api_version)
        << " (1.3 Target: " << yn(caps.vulkan_1_3) << ")\n"
        << "Dynamic Rendering: " << yn(caps.dynamic_rendering) << "\n"
        << "Subgroup Size Control: " << yn(caps.subgroup_size_control)
        << " (min=" << caps.min_subgroup_size << ", max=" << caps.max_subgroup_size << ")\n"
        << "Buffer Device Address: " << yn(caps.buffer_device_address) << "\n"
        << "Descriptor Buffer (EXT): " << yn(caps.descriptor_buffer) << "\n"
        << "Graphics Pipeline Library (GPL): " << yn(caps.graphics_pipeline_library) << "\n"
        << "Hardware BCn Textures: " << yn(caps.bc_texture_compression) << "\n"
        << "Geometry Shader: " << yn(caps.geometry_shader)
        << " | Tessellation: " << yn(caps.tessellation_shader) << "\n"
        << "Mesh Shader (NGG path): " << yn(caps.mesh_shader)
        << " | Ray Query: " << yn(caps.ray_query);

    return env->NewStringUTF(out.str().c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ps5droid_NativeBridge_onMemoryPressure(JNIEnv* env, jobject, jint level) {
    std::string msg = "TrimMemory signal received (level=" + std::to_string(level) + ")";
    return env->NewStringUTF(msg.c_str());
}
