package com.scratchlab.client

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger
import java.util.concurrent.atomic.AtomicReference
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.sin

private const val MAGIC_SCR2 = 0x53435232
private const val PACKET_CONTROL: Byte = 0x01
private const val PACKET_PLAYHEAD: Byte = 0x02
private const val PACKET_WAVEFORM: Byte = 0x03

private const val TRANSPORT_NONE: Byte = 0
private const val TRANSPORT_REV: Byte = 1
private const val TRANSPORT_PAUSE: Byte = 2
private const val TRANSPORT_FWD: Byte = 3

class ScratchUdpBridge(private val port: Int = 9876) {
    private val socket = DatagramSocket(port).apply { soTimeout = 20 }
    private val running = AtomicBoolean(true)

    private val hostRef = AtomicReference("127.0.0.1")
    private val deckATouch = AtomicBoolean(false)
    private val deckBTouch = AtomicBoolean(false)
    private val deckADelta = AtomicReference(0f)
    private val deckBDelta = AtomicReference(0f)
    private val transA = AtomicInteger(TRANSPORT_NONE.toInt())
    private val transB = AtomicInteger(TRANSPORT_NONE.toInt())
    private val xfadeRef = AtomicReference(0.5f)

    var onPlayheadUpdate: ((posA: Float, posB: Float) -> Unit)? = null
    var onWaveformUpdate: ((deckIndex: Int, peaks: FloatArray) -> Unit)? = null

    private val sendThread = Thread {
        val outBuf = ByteBuffer.allocate(24).order(ByteOrder.LITTLE_ENDIAN)
        while (running.get()) {
            try {
                val ip = InetAddress.getByName(hostRef.get().trim().ifEmpty { "127.0.0.1" })
                val dA = deckADelta.getAndSet(0f)
                val dB = deckBDelta.getAndSet(0f)
                val tA = transA.getAndSet(TRANSPORT_NONE.toInt()).toByte()
                val tB = transB.getAndSet(TRANSPORT_NONE.toInt()).toByte()

                outBuf.clear()
                outBuf.putInt(MAGIC_SCR2)
                outBuf.put(PACKET_CONTROL)
                outBuf.put(if (deckATouch.get()) 1.toByte() else 0.toByte())
                outBuf.put(if (deckBTouch.get()) 1.toByte() else 0.toByte())
                outBuf.put(tA)
                outBuf.put(tB)
                outBuf.put(0).put(0).put(0)
                outBuf.putFloat(dA)
                outBuf.putFloat(dB)
                outBuf.putFloat(xfadeRef.get())

                val arr = outBuf.array()
                socket.send(DatagramPacket(arr, arr.size, ip, port))
                Thread.sleep(6)
            } catch (_: Exception) {
                Thread.sleep(25)
            }
        }
    }.apply { isDaemon = true; start() }

    private val recvThread = Thread {
        val buf = ByteArray(512)
        while (running.get()) {
            try {
                val pkt = DatagramPacket(buf, buf.size)
                socket.receive(pkt)
                if (pkt.length < 6) continue

                val bb = ByteBuffer.wrap(buf, 0, pkt.length).order(ByteOrder.LITTLE_ENDIAN)
                val magic = bb.int
                if (magic != MAGIC_SCR2) continue

                when (bb.get()) {
                    PACKET_PLAYHEAD -> {
                        if (pkt.length >= 16) {
                            bb.position(8)
                            val pA = bb.float
                            val pB = bb.float
                            onPlayheadUpdate?.invoke(pA, pB)
                        }
                    }
                    PACKET_WAVEFORM -> {
                        if (pkt.length >= 264) {
                            val deckIdx = bb.get().toInt()
                            bb.position(8)
                            val peaks = FloatArray(256)
                            for (i in 0 until 256) {
                                peaks[i] = (bb.get().toInt() and 0xFF) / 255f
                            }
                            onWaveformUpdate?.invoke(deckIdx, peaks)
                        }
                    }
                }
            } catch (_: Exception) {
            }
        }
    }.apply { isDaemon = true; start() }

    fun setHost(host: String) = hostRef.set(host)
    fun setDeckTouch(deck: Int, touched: Boolean) {
        if (deck == 0) deckATouch.set(touched) else deckBTouch.set(touched)
    }
    fun addDeckDelta(deck: Int, deltaRad: Float) {
        if (deck == 0) deckADelta.updateAndGet { it + deltaRad }
        else deckBDelta.updateAndGet { it + deltaRad }
    }
    fun setTransport(deck: Int, action: Byte) {
        if (deck == 0) transA.set(action.toInt()) else transB.set(action.toInt())
    }
    fun setCrossfader(value: Float) = xfadeRef.set(value.coerceIn(0f, 1f))

    fun close() {
        running.set(false)
        socket.close()
    }
}

class MainActivity : ComponentActivity() {
    private lateinit var bridge: ScratchUdpBridge

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        bridge = ScratchUdpBridge(9876)

        setContent {
            var hostIp by remember { mutableStateOf("127.0.0.1") }
            var posA by remember { mutableFloatStateOf(0f) }
            var posB by remember { mutableFloatStateOf(0f) }
            var waveA by remember { mutableStateOf(FloatArray(256)) }
            var waveB by remember { mutableStateOf(FloatArray(256)) }
            var crossfader by remember { mutableFloatStateOf(0.5f) }

            LaunchedEffect(Unit) {
                bridge.onPlayheadUpdate = { a, b ->
                    posA = a
                    posB = b
                }
                bridge.onWaveformUpdate = { idx, peaks ->
                    if (idx == 0) waveA = peaks else waveB = peaks
                }
            }

            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .background(Color(0xFF14171C))
                    .padding(8.dp)
            ) {
                // ÜST BAĞLANTI SATIRI (USB adb forward için 127.0.0.1 veya LAN IP)
                Row(
                    modifier = Modifier.fillMaxWidth().height(44.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    OutlinedTextField(
                        value = hostIp,
                        onValueChange = {
                            hostIp = it
                            bridge.setHost(it)
                        },
                        singleLine = true,
                        label = { Text("PC IP (USB: 127.0.0.1)", fontSize = 11.sp) },
                        modifier = Modifier.weight(1f).height(44.dp)
                    )
                }

                Spacer(Modifier.height(6.dp))

                // ÜST KISIM: ÇİFT WAVEFORM
                Row(
                    modifier = Modifier.fillMaxWidth().height(64.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    WaveformBox(waveA, posA, Modifier.weight(1f).fillMaxHeight())
                    WaveformBox(waveB, posB, Modifier.weight(1f).fillMaxHeight())
                }

                Spacer(Modifier.height(8.dp))

                // ORTA KISIM: SOL PLATTER + DİKEY CROSSFADER + SAĞ PLATTER
                Row(
                    modifier = Modifier.fillMaxWidth().weight(1f),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    PlatterPad(
                        playPos = posA,
                        onTouchChange = { bridge.setDeckTouch(0, it) },
                        onDeltaAngle = { bridge.addDeckDelta(0, it) },
                        modifier = Modifier.weight(1f).fillMaxHeight()
                    )

                    VerticalCrossfader(
                        value = crossfader,
                        onChange = {
                            crossfader = it
                            bridge.setCrossfader(it)
                        },
                        modifier = Modifier.width(64.dp).fillMaxHeight()
                    )

                    PlatterPad(
                        playPos = posB,
                        onTouchChange = { bridge.setDeckTouch(1, it) },
                        onDeltaAngle = { bridge.addDeckDelta(1, it) },
                        modifier = Modifier.weight(1f).fillMaxHeight()
                    )
                }

                Spacer(Modifier.height(8.dp))

                // ALT KISIM: TRANSPORT BUTONLARI (<, ||, >)
                Row(
                    modifier = Modifier.fillMaxWidth().height(48.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    TransportRow(deckIndex = 0, bridge = bridge, modifier = Modifier.weight(1f))
                    TransportRow(deckIndex = 1, bridge = bridge, modifier = Modifier.weight(1f))
                }
            }
        }
    }

    override fun onDestroy() {
        bridge.close()
        super.onDestroy()
    }
}

@Composable
private fun WaveformBox(peaks: FloatArray, playhead: Float, modifier: Modifier) {
    Canvas(
        modifier = modifier
            .background(Color(0xFF1F252D), RoundedCornerShape(6.dp))
            .border(1.dp, Color(0xFF3E4854), RoundedCornerShape(6.dp))
    ) {
        val w = size.width
        val h = size.height
        val midY = h / 2f
        val barW = w / 256f

        for (i in 0 until 256) {
            val amp = peaks.getOrElse(i) { 0f } * (h * 0.44f)
            val x = i * barW
            drawLine(
                color = Color(0xFF9EC5C5),
                start = Offset(x, midY - amp),
                end = Offset(x, midY + amp),
                strokeWidth = (barW * 0.8f).coerceAtLeast(1.5f)
            )
        }
        val playX = playhead.coerceIn(0f, 1f) * w
        drawLine(Color(0xFFF39C12), Offset(playX, 0f), Offset(playX, h), strokeWidth = 3f)
    }
}

@Composable
private fun PlatterPad(
    playPos: Float,
    onTouchChange: (Boolean) -> Unit,
    onDeltaAngle: (Float) -> Unit,
    modifier: Modifier
) {
    var lastAngle by remember { mutableFloatStateOf(0f) }

    Canvas(
        modifier = modifier
            .pointerInput(Unit) {
                detectTapGestures(
                    onPress = { offset ->
                        val c = Offset(size.width / 2f, size.height / 2f)
                        lastAngle = atan2(offset.y - c.y, offset.x - c.x)
                        onTouchChange(true)
                        tryAwaitRelease()
                        onTouchChange(false)
                    }
                )
            }
            .pointerInput(Unit) {
                detectDragGestures(
                    onDragStart = { offset ->
                        val c = Offset(size.width / 2f, size.height / 2f)
                        lastAngle = atan2(offset.y - c.y, offset.x - c.x)
                        onTouchChange(true)
                    },
                    onDragEnd = { onTouchChange(false) },
                    onDragCancel = { onTouchChange(false) },
                    onDrag = { change, _ ->
                        change.consume()
                        val c = Offset(size.width / 2f, size.height / 2f)
                        val cur = atan2(change.position.y - c.y, change.position.x - c.x)
                        var delta = cur - lastAngle
                        if (delta > PI.toFloat()) delta -= (2f * PI.toFloat())
                        if (delta < -PI.toFloat()) delta += (2f * PI.toFloat())
                        lastAngle = cur
                        onDeltaAngle(delta)
                    }
                )
            }
    ) {
        val diameter = min(size.width, size.height) - 12f
        val topLeft = Offset((size.width - diameter) / 2f, (size.height - diameter) / 2f)
        val center = Offset(size.width / 2f, size.height / 2f)

        drawCircle(Color(0xFF141619), radius = diameter / 2f, center = center)
        drawCircle(Color(0xFFE67E22), radius = diameter * 0.15f, center = center)

        val angle = playPos * 2f * PI.toFloat() * 12f
        val r = diameter * 0.46f
        drawLine(
            color = Color.White,
            start = center,
            end = Offset(center.x + cos(angle) * r, center.y + sin(angle) * r),
            strokeWidth = 4f
        )
    }
}

@Composable
private fun VerticalCrossfader(value: Float, onChange: (Float) -> Unit, modifier: Modifier) {
    Canvas(
        modifier = modifier
            .background(Color(0xFF1E2229), RoundedCornerShape(8.dp))
            .pointerInput(Unit) {
                detectDragGestures { change, _ ->
                    change.consume()
                    val norm = (change.position.y / size.height.coerceAtLeast(1)).coerceIn(0f, 1f)
                    onChange(norm)
                }
            }
    ) {
        val trackX = size.width / 2f
        drawLine(Color(0xFF4A525D), Offset(trackX, 16f), Offset(trackX, size.height - 16f), strokeWidth = 8f)

        val thumbH = 36f
        val thumbY = (16f + value * (size.height - 32f - thumbH)).coerceIn(0f, size.height - thumbH)
        drawRoundRect(
            color = Color(0xFFE67E22),
            topLeft = Offset(6f, thumbY),
            size = Size(size.width - 12f, thumbH),
            cornerRadius = CornerRadius(6f, 6f)
        )
    }
}

@Composable
private fun TransportRow(deckIndex: Int, bridge: ScratchUdpBridge, modifier: Modifier) {
    Row(modifier = modifier, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        val btnMod = Modifier.weight(1f).fillMaxHeight()
        Button(onClick = { bridge.setTransport(deckIndex, TRANSPORT_REV) }, modifier = btnMod, shape = RoundedCornerShape(6.dp)) {
            Text("<", fontWeight = FontWeight.Bold)
        }
        Button(
            onClick = { bridge.setTransport(deckIndex, TRANSPORT_PAUSE) },
            modifier = btnMod,
            shape = RoundedCornerShape(6.dp),
            colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFE67E22))
        ) {
            Text("||", fontWeight = FontWeight.Bold)
        }
        Button(onClick = { bridge.setTransport(deckIndex, TRANSPORT_FWD) }, modifier = btnMod, shape = RoundedCornerShape(6.dp)) {
            Text(">", fontWeight = FontWeight.Bold)
        }
    }
}
