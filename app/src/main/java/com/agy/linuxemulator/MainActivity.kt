package com.agy.linuxemulator

import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.inputmethod.EditorInfo
import android.widget.ScrollView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.lifecycleScope
import com.agy.linuxemulator.databinding.ActivityMainBinding
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileOutputStream

class MainActivity : AppCompatActivity() {

    private lateinit var binding: ActivityMainBinding
    private lateinit var bridge: EmulatorBridge
    private var isRunning = false
    private var loadedIsoFile: File? = null

    private val pickIsoLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            importIsoFromUri(uri)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityMainBinding.inflate(layoutInflater)
        setContentView(binding.root)

        bridge = EmulatorBridge { text ->
            runOnUiThread {
                binding.tvTerminal.append(text)
                binding.terminalScroll.post {
                    binding.terminalScroll.fullScroll(ScrollView.FOCUS_DOWN)
                }
            }
        }

        binding.btnSelectIso.setOnClickListener {
            pickIsoLauncher.launch(arrayOf("application/x-iso9660-image", "application/octet-stream", "*/*"))
        }

        binding.btnBootStop.setOnClickListener {
            if (isRunning) {
                stopVm()
            } else {
                startVm()
            }
        }

        binding.btnSend.setOnClickListener {
            sendCurrentCommand()
        }

        binding.etCommand.setOnEditorActionListener { _, actionId, _ ->
            if (actionId == EditorInfo.IME_ACTION_SEND) {
                sendCurrentCommand()
                true
            } else {
                false
            }
        }
    }

    private fun importIsoFromUri(uri: Uri) {
        binding.tvIsoStatus.text = "Importing ISO..."
        binding.btnBootStop.isEnabled = false

        lifecycleScope.launch(Dispatchers.IO) {
            val fileName = queryFileName(uri) ?: "boot.iso"
            val destFile = File(filesDir, "boot.iso")

            contentResolver.openInputStream(uri)?.use { input ->
                FileOutputStream(destFile).use { output ->
                    input.copyTo(output, bufferSize = 64 * 1024)
                }
            }

            val result = bridge.nativeLoadIso(destFile.absolutePath)
            withContext(Dispatchers.Main) {
                if (result.startsWith("OK|")) {
                    val parts = result.split("|")
                    val volume = parts.getOrNull(1)?.ifEmpty { fileName } ?: fileName
                    val sizeMb = (parts.getOrNull(2)?.toLongOrNull() ?: 0L) / (1024L * 1024L)
                    val bootStatus = parts.getOrNull(3) ?: "unknown"

                    loadedIsoFile = destFile
                    binding.tvIsoStatus.text = "ISO: $volume ($sizeMb MB, $bootStatus)"
                    binding.btnBootStop.isEnabled = true
                } else {
                    binding.tvIsoStatus.text = "Invalid ISO: ${result.removePrefix("ERROR:")}"
                }
            }
        }
    }

    private fun startVm() {
        if (loadedIsoFile == null) return
        binding.tvTerminal.text = ""
        val started = bridge.nativeStart(512)
        if (started) {
            isRunning = true
            binding.btnBootStop.setText(R.string.stop_vm)
            binding.btnSelectIso.isEnabled = false
        }
    }

    private fun stopVm() {
        bridge.nativeStop()
        isRunning = false
        binding.btnBootStop.setText(R.string.boot_vm)
        binding.btnSelectIso.isEnabled = true
    }

    private fun sendCurrentCommand() {
        val cmd = binding.etCommand.text.toString()
        if (cmd.isNotEmpty() && isRunning) {
            bridge.nativeSendInput(cmd)
            binding.etCommand.text.clear()
        }
    }

    private fun queryFileName(uri: Uri): String? {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
            if (cursor.moveToFirst()) {
                val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (idx >= 0) return cursor.getString(idx)
            }
        }
        return null
    }

    override fun onDestroy() {
        super.onDestroy()
        if (isRunning) {
            bridge.nativeStop()
        }
    }
}
