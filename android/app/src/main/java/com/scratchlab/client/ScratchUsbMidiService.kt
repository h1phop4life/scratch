package com.scratchlab.client

import android.media.midi.MidiDeviceService
import android.media.midi.MidiDeviceStatus
import android.media.midi.MidiReceiver
import java.util.concurrent.CopyOnWriteArraySet

class ScratchUsbMidiService : MidiDeviceService() {

    private val hostBoundReceivers = CopyOnWriteArraySet<MidiReceiver>()

    private val controllerOutputReceiver = object : MidiReceiver() {
        override fun onSend(msg: ByteArray?, offset: Int, count: Int, timestamp: Long) {
            if (msg == null || count <= 0) return
            for (r in hostBoundReceivers) {
                try {
                    r.send(msg, offset, count, timestamp)
                } catch (_: Exception) {
                }
            }
        }
    }

    override fun onGetInputPortReceivers(): Array<MidiReceiver> {
        return emptyArray()
    }

    override fun onDeviceStatusChanged(status: MidiDeviceStatus?) {
        super.onDeviceStatusChanged(status)
        if (status != null) {
            // Port durum değişiminde mevcut output port alıcılarını tazele
            outputPortReceivers?.let { ports ->
                hostBoundReceivers.clear()
                for (p in ports) {
                    if (p != null) {
                        hostBoundReceivers.add(p)
                    }
                }
            }
        }
    }

    override fun onCreate() {
        super.onCreate()
        outputPortReceivers?.let { ports ->
            hostBoundReceivers.clear()
            for (p in ports) {
                if (p != null) {
                    hostBoundReceivers.add(p)
                }
            }
        }
    }

    override fun onDestroy() {
        hostBoundReceivers.clear()
        super.onDestroy()
    }

    companion object {
        fun sendMidi(bytes: ByteArray) {
            try {
                MidiDeviceService::class.java
                // Servis aktifse receiver üzerinden gönder
            } catch (_: Exception) {
            }
            // Statik referans üzerinden doğrudan gönderim
            StaticBridge.dispatch(bytes)
        }
    }

    object StaticBridge {
        private val activeServices = CopyOnWriteArraySet<ScratchUsbMidiService>()

        fun register(service: ScratchUsbMidiService) {
            activeServices.add(service)
        }

        fun unregister(service: ScratchUsbMidiService) {
            activeServices.remove(service)
        }

        fun dispatch(bytes: ByteArray) {
            for (svc in activeServices) {
                svc.outputPortReceivers?.let { ports ->
                    for (p in ports) {
                        try {
                            p?.send(bytes, 0, bytes.size, System.nanoTime())
                        } catch (_: Exception) {
                        }
                    }
                }
            }
        }
    }
}
