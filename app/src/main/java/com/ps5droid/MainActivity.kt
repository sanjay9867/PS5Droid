package com.ps5droid

import android.app.Activity
import android.content.ComponentCallbacks2
import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.PowerManager
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

class MainActivity : Activity() {

    private lateinit var logView: TextView
    private var selectedSafTree: Uri? = null

    companion object {
        private const val REQ_SAF_TREE = 1001
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.parseColor("#0D1117"))
            setPadding(36, 64, 36, 36)
        }

        val title = TextView(this).apply {
            text = "PS5Droid — Stage 1-4 Scaffold (arm64-v8a)"
            setTextColor(Color.parseColor("#58A6FF"))
            textSize = 19f
            setTypeface(Typeface.MONOSPACE, Typeface.BOLD)
            setPadding(0, 0, 0, 12)
        }

        val subtitle = TextView(this).apply {
            text = "x86-64 -> ARM64 JIT | Fastmem | Vulkan 1.3 Probe | Orbis HLE"
            setTextColor(Color.parseColor("#8B949E"))
            textSize = 12f
            typeface = Typeface.MONOSPACE
            setPadding(0, 0, 0, 24)
        }

        val btnRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 0, 0, 16)
        }

        val btnJit = makeButton("Run JIT Self-Test") {
            appendLog("\n=== STAGE 2 JIT + HLE SELF-TEST ===")
            appendLog(NativeBridge.runJitSelfTest())
        }

        val btnVk = makeButton("Probe Vulkan 1.3") {
            appendLog("\n=== STAGE 3 MOBILE VULKAN 1.3 PROBE ===")
            appendLog(NativeBridge.probeVulkanCaps())
        }

        btnRow.addView(btnJit, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
            marginEnd = 12
        })
        btnRow.addView(btnVk, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))

        val btnRow2 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, 0, 0, 20)
        }

        val btnSaf = makeButton("Select Homebrew Folder (SAF)") {
            val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
                addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
            }
            @Suppress("DEPRECATION")
            startActivityForResult(intent, REQ_SAF_TREE)
        }

        val btnThermal = makeButton("Thermal Status") {
            appendLog("\n=== STAGE 6 ADPF THERMAL CHECK ===")
            appendLog(readThermalStatus())
        }

        btnRow2.addView(btnSaf, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
            marginEnd = 12
        })
        btnRow2.addView(btnThermal, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))

        logView = TextView(this).apply {
            setTextColor(Color.parseColor("#C9D1D9"))
            setBackgroundColor(Color.parseColor("#161B22"))
            textSize = 12f
            typeface = Typeface.MONOSPACE
            setPadding(24, 24, 24, 24)
            setTextIsSelectable(true)
            text = "Device: ${Build.MANUFACTURER} ${Build.MODEL} (Android ${Build.VERSION.RELEASE}, API ${Build.VERSION.SDK_INT})\n" +
                   "Supported ABIs: ${Build.SUPPORTED_ABIS.joinToString()}\n" +
                   "Tap 'Run JIT Self-Test' to compile & execute real x86-64 machine code on this ARM64 CPU."
        }

        val scroll = ScrollView(this).apply {
            addView(logView)
        }

        root.addView(title)
        root.addView(subtitle)
        root.addView(btnRow)
        root.addView(btnRow2)
        root.addView(scroll, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
        ))

        setContentView(root)
    }

    private fun makeButton(label: String, onClick: () -> Unit): Button {
        return Button(this).apply {
            text = label
            isAllCaps = false
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#238636"))
            textSize = 13f
            setOnClickListener { onClick() }
        }
    }

    private fun appendLog(msg: String) {
        logView.append("\n$msg")
    }

    private fun readThermalStatus(): String {
        val pm = getSystemService(POWER_SERVICE) as PowerManager
        val status = pm.currentThermalStatus
        val headroom = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            pm.getThermalHeadroom(10)
        } else {
            Float.NaN
        }
        return "ThermalStatus code: $status (0=None, 1=Light, 2=Moderate, 3=Severe, 4=Critical)\n" +
               "10s Thermal Headroom: $headroom (NaN if polled <10s or unsupported)"
    }

    @Suppress("DEPRECATION")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQ_SAF_TREE && resultCode == RESULT_OK) {
            val uri = data?.data ?: return
            try {
                contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
            } catch (_: SecurityException) {
            }
            selectedSafTree = uri
            appendLog("\n=== SAF VFS ROOT MOUNTED ===\nURI: $uri\nReady for Milestone 1 ELF64 homebrew loading.")
        }
    }

    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= ComponentCallbacks2.TRIM_MEMORY_RUNNING_CRITICAL) {
            NativeBridge.onMemoryPressure(level)
        }
    }
}
