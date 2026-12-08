package com.scratchlab.client

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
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
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.sin

private const val TRANSPORT_REV = 1
private const val TRANSPORT_PAUSE = 2
private const val TRANSPORT_FWD = 3

object UsbMidiSender {
    fun sendPitchBend(channel: Int, deltaRad: Float) {
        val ch = channel.coerceIn(0, 15)
        // deltaRad [-0.35, +0.35] aralığını 14-bit [0, 16383] (merkez 8192) değerine çevir
        val norm = (deltaRad / 0.35f).coerceIn(-1f, 1f)
        val bend14 = ((norm * 8191f) + 8192f).toInt().coerceIn(0, 16383)
        val lsb = (bend14 and 0x7F).toByte()
        val msb = ((bend14 shr 7) and 0x7F).toByte()
        ScratchUsbMidiService.sendMidi(byteArrayOf((0xE0 or ch).toByte(), lsb, msb))
    }

    fun sendTouch(channel: Int, touched: Boolean) {
        val ch = channel.coerceIn(0, 15)
        val val7 = if (touched) 127.toByte() else 0.toByte()
        ScratchUsbMidiService.sendMidi(byteArrayOf((0xB0 or ch).toByte(), 1.toByte(), val7))
    }

    fun sendCrossfader(value: Float) {
        val val7 = (value.coerceIn(0f, 1f) * 127f).toInt().coerceIn(0, 127).toByte()
        ScratchUsbMidiService.sendMidi(byteArrayOf(0xB0.toByte(), 2.toByte(), val7))
    }

    fun sendTransport(channel: Int, action: Int) {
        val ch = channel.coerceIn(0, 15)
        val val7 = action.coerceIn(0, 127).toByte()
        ScratchUsbMidiService.sendMidi(byteArrayOf((0xB0 or ch).toByte(), 10.toByte(), val7))
    }
}

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        setContent {
            var posA by remember { mutableFloatStateOf(0f) }
            var posB by remember { mutableFloatStateOf(0f) }
            var crossfader by remember { mutableFloatStateOf(0.5f) }

            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .background(Color(0xFF14171C))
                    .padding(8.dp)
            ) {
                Text(
                    text = "USB MIDI MODE (DualScratch Controller)",
                    color = Color(0xFFB0BEC5),
                    fontSize = 12.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier.padding(bottom = 6.dp)
                )

                // ÜST KISIM: ÇİFT WAVEFORM ALANI
                Row(
                    modifier = Modifier.fillMaxWidth().height(64.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    WaveformPlaceholder(posA, Modifier.weight(1f).fillMaxHeight())
                    WaveformPlaceholder(posB, Modifier.weight(1f).fillMaxHeight())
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
                        onTouchChange = { touched -> UsbMidiSender.sendTouch(0, touched) },
                        onDeltaAngle = { delta ->
                            posA = (posA + delta / (2f * PI.toFloat() * 8f)).let { it - kotlin.math.floor(it) }
                            UsbMidiSender.sendPitchBend(0, delta)
                        },
                        modifier = Modifier.weight(1f).fillMaxHeight()
                    )

                    VerticalCrossfader(
                        value = crossfader,
                        onChange = { v ->
                            crossfader = v
                            UsbMidiSender.sendCrossfader(v)
                        },
                        modifier = Modifier.width(64.dp).fillMaxHeight()
                    )

                    PlatterPad(
                        playPos = posB,
                        onTouchChange = { touched -> UsbMidiSender.sendTouch(1, touched) },
                        onDeltaAngle = { delta ->
                            posB = (posB + delta / (2f * PI.toFloat() * 8f)).let { it - kotlin.math.floor(it) }
                            UsbMidiSender.sendPitchBend(1, delta)
                        },
                        modifier = Modifier.weight(1f).fillMaxHeight()
                    )
                }

                Spacer(Modifier.height(8.dp))

                // ALT KISIM: TRANSPORT BUTONLARI (<, ||, >)
                Row(
                    modifier = Modifier.fillMaxWidth().height(48.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    TransportRow(channel = 0, modifier = Modifier.weight(1f))
                    TransportRow(channel = 1, modifier = Modifier.weight(1f))
                }
            }
        }
    }
}

@Composable
private fun WaveformPlaceholder(playhead: Float, modifier: Modifier) {
    Canvas(
        modifier = modifier
            .background(Color(0xFF1F252D), RoundedCornerShape(6.dp))
            .border(1.dp, Color(0xFF3E4854), RoundedCornerShape(6.dp))
    ) {
        val playX = playhead.coerceIn(0f, 1f) * size.width
        drawLine(Color(0xFFF39C12), Offset(playX, 0f), Offset(playX, size.height), strokeWidth = 3f)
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
private fun TransportRow(channel: Int, modifier: Modifier) {
    Row(modifier = modifier, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        val btnMod = Modifier.weight(1f).fillMaxHeight()
        Button(onClick = { UsbMidiSender.sendTransport(channel, TRANSPORT_REV) }, modifier = btnMod, shape = RoundedCornerShape(6.dp)) {
            Text("<", fontWeight = FontWeight.Bold)
        }
        Button(
            onClick = { UsbMidiSender.sendTransport(channel, TRANSPORT_PAUSE) },
            modifier = btnMod,
            shape = RoundedCornerShape(6.dp),
            colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFE67E22))
        ) {
            Text("||", fontWeight = FontWeight.Bold)
        }
        Button(onClick = { UsbMidiSender.sendTransport(channel, TRANSPORT_FWD) }, modifier = btnMod, shape = RoundedCornerShape(6.dp)) {
            Text(">", fontWeight = FontWeight.Bold)
        }
    }
}
