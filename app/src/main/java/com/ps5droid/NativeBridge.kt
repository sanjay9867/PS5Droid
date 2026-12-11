package com.ps5droid

object NativeBridge {
    init {
        System.loadLibrary("ps5droid_core")
    }

    external fun runJitSelfTest(): String
    external fun probeVulkanCaps(): String
    external fun onMemoryPressure(level: Int): String
}
