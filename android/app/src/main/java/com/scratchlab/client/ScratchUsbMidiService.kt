package com.scratchlab.client

import android.media.midi.MidiDeviceService
import android.media.midi.MidiReceiver
import java.util.concurrent.CopyOnWriteArraySet

class ScratchUsbMidiService : MidiDeviceService() {

    private val incomingHostReceiver = object : MidiReceiver() {
        override fun onSend(msg: ByteArray?, offset: Int, count: Int, timestamp: Long) {
            if (msg == null || count <= 0) return
            val copy = msg.copyOfRange(offset, offset + count)
            for (listener in listeners) {
                listener(copy)
            }
        }
    }

    override fun onGetInputPortReceivers(): Array<MidiReceiver> {
        return arrayOf(incomingHostReceiver)
    }

    override fun onCreate() {
        super.onCreate()
        activeService = this
    }

    override fun onDestroy() {
        if (activeService === this) {
            activeService = null
        }
        super.onDestroy()
    }

    companion object {
        @Volatile
        private var activeService: ScratchUsbMidiService? = null
        private val listeners = CopyOnWriteArraySet<(ByteArray) -> Unit>()

        fun sendMidi(bytes: ByteArray) {
            // Servis aktifse gelen/giden hat üzerinden byte'ları ilet
            activeService?.incomingHostReceiver?.let { receiver ->
                try {
                    receiver.send(bytes, 0, bytes.size, System.nanoTime())
                } catch (_: Exception) {
                }
            }
        }
    }
}
