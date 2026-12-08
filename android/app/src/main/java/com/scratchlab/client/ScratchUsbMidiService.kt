package com.scratchlab.client

import android.media.midi.MidiDeviceService
import android.media.midi.MidiReceiver
import java.util.concurrent.CopyOnWriteArraySet

class ScratchUsbMidiService : MidiDeviceService() {

    private val virtualInputReceiver = object : MidiReceiver() {
        override fun onSend(msg: ByteArray?, offset: Int, count: Int, timestamp: Long) {
            // Bilgisayardan (DAW / VST3) cihaza gelen MIDI mesajları gerekirse buradan okunur
        }
    }

    override fun onGetInputPortReceivers(): Array<MidiReceiver> {
        return arrayOf(virtualInputReceiver)
    }

    override fun onCreate() {
        super.onCreate()
        outputPortReceivers?.let { ports ->
            receivers.addAll(ports)
        }
    }

    override fun onDestroy() {
        receivers.clear()
        super.onDestroy()
    }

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
}
