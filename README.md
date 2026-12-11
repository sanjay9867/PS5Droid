# PS5Droid — PlayStation 5 Emulator Scaffold for Android (arm64-v8a)

Staged engineering scaffold for an x86-64 (AMD Zen 2) -> ARM64 dynamic recompiler,
Vulkan 1.3 mobile GPU capability prober, Fastmem guard-page memory subsystem, and
Orbis/FreeBSD HLE syscall dispatcher targeting Android 10+ (minSdk 29, arm64-v8a only).

> **Legal Notice:** Contains zero DRM circumvention, zero key extraction, and zero
> proprietary firmware/game assets. Only unencrypted homebrew or user-supplied legal files.

## Included in This Scaffold
- **Stage 2 CPU JIT:** Real x86-64 decoder, bit-exact AArch64 machine-code emitter,
  W^X `BlockCache`, GPR register mapper (`RAX..RDI -> X19..X26`), x86-TSO `LDAR/STLR`,
  and fallback interpreter.
- **Stage 2 Memory:** 4 GiB `FastmemArena` (`PROT_NONE` + `mprotect` + `SIGSEGV` handler)
  with runtime `sysconf(_SC_PAGESIZE)` support for 4 KB and 16 KB Android kernels.
- **Stage 3 GPU:** Vulkan 1.3 mobile capability probe (`AdrenoStock` / `AdrenoTurnip` /
  `Mali` / `PowerVR` / `Xclipse`, dynamic rendering, subgroup sizes, BCn, mesh shader, ray query).
- **Stage 4 HLE:** FreeBSD/Orbis syscall dispatcher (`sys_exit`, `sys_write`, `sys_mmap`, `_umtx_op`).
- **Stage 6 Android App:** Live on-device JIT + HLE self-test runner, SAF folder picker,
  `AThermalManager` headroom reader, and `onTrimMemory` / `onPause` lifecycle hooks.

## Building via GitHub Actions
Push this repository to GitHub (`main` branch). The workflow in `.github/workflows/build-apk.yml`
automatically installs Android NDK r30 LTS + CMake 3.22.1, compiles `libps5droid_core.so` for
`arm64-v8a` with 16 KB ELF alignment, and uploads `ps5droid-arm64-debug-apk` under **Actions**.
