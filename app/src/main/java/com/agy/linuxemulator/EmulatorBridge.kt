package com.agy.linuxemulator

class EmulatorBridge(private val outputListener: (String) -> Unit) {

    companion object {
        init {
            System.loadLibrary("linuxemulator")
        }
    }

    external fun nativeLoadIso(isoPath: String): String
    external fun nativeStart(ramMb: Int): Boolean
    external fun nativeSendInput(input: String)
    external fun nativeStop()

    @Suppress("unused") // Called from JNI native-lib.cpp
    fun onNativeOutput(text: String) {
        outputListener(text)
    }
}
