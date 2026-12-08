package com.scratchlab.client

import android.media.midi.MidiDeviceService
import android.media.midi.MidiReceiver
import java.util.concurrent.CopyOnWriteArraySet

class ScratchUsbMidiService : MidiDeviceService() {

    companion object {
        private val receivers = CopyOnWriteArraySet<MidiReceiver>()

        fun sendMidi(bytes: ByteArray) {
            for (r in receivers) {
                try {
                    r.send(bytes, 0, bytes.size, System.nanoTime())
                } catch (_: Exception) {
                }
            }
        }
    }

    override fun onGetInputProcessors(): Array<MidiReceiver> {
        return arrayOf(object : MidiReceiver() {
            override fun onSend(msg: ByteArray?, offset: Int, count: Int, timestamp: Long) {
                // PC -> Android MIDI feedback gerekirse buradan işlenebilir
            }
        })
    }

    override fun onCreate() {
        super.onCreate()
        // Host (PC) uygulamalarının okuyacağı output port'ları MidiDeviceService üzerinden açılır
        outputPortReceivers?.let { ports ->
            for (p in ports) {
                receivers.add(p)
            }
        }
    }

    override fun onDestroy() {
        receivers.clear()
        super.onDestroy()
    }
}
