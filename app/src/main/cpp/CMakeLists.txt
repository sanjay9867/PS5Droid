cmake_minimum_required(VERSION 3.22.1)
project(ps5droid_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT "${ANDROID_ABI}" STREQUAL "arm64-v8a")
    message(FATAL_ERROR "ps5droid supports arm64-v8a ONLY. 32-bit ABIs are unsupported.")
endif()

add_library(ps5droid_core SHARED
    jni_entry.cpp
    memory/fastmem.cpp
    cpu/x86_decoder.cpp
    cpu/interpreter.cpp
    cpu/jit_compiler.cpp
    hle/kernel.cpp
)

target_include_directories(ps5droid_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Mandatory 16 KB ELF segment alignment for Android 15+ compliance
target_link_options(ps5droid_core PRIVATE
    -Wl,-z,max-page-size=16384
    -Wl,-z,common-page-size=16384
)

target_compile_options(ps5droid_core PRIVATE
    -Wall -Wextra -Wno-unused-parameter -O2
)

find_library(log-lib log)
find_library(android-lib android)
find_library(vulkan-lib vulkan)

target_link_libraries(ps5droid_core PRIVATE
    ${log-lib}
    ${android-lib}
    ${vulkan-lib}
)
