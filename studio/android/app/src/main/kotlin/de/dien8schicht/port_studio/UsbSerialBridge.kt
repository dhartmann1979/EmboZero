package de.dien8schicht.port_studio

// USB-Seriell für Android ohne Fremdbibliothek: Der T-Embed meldet sich mit CDC-ACM-Schnittstellen
// (ESP32-S3 USB-Serial-JTAG = Konsole/Flashen, TinyUSB-CDC = RPC-Bridge). Die App spricht sie über die
// USB-Host-API an: Bulk-Endpunkte lesen/schreiben, SET_LINE_CODING (Baudrate) und
// SET_CONTROL_LINE_STATE (DTR/RTS – beim ESP32-S3 auch Reset/Flash-Modus) per Control-Transfer.
//
// Kanäle:  MethodChannel "tembed/usb"     list, open, write, setSignals, close, installApk, canInstallApks
//          EventChannel  "tembed/usb/events"  {type:"data",id,bytes} | {type:"closed",id,error} | {type:"devices"}

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import android.hardware.usb.UsbManager
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import androidx.core.content.ContextCompat
import androidx.core.content.FileProvider
import io.flutter.plugin.common.BinaryMessenger
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodCall
import io.flutter.plugin.common.MethodChannel
import java.io.File
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger

class UsbSerialBridge(private val ctx: Context, messenger: BinaryMessenger) :
    MethodChannel.MethodCallHandler, EventChannel.StreamHandler {

    private val usb = ctx.getSystemService(Context.USB_SERVICE) as UsbManager
    private val main = Handler(Looper.getMainLooper())
    private val methods = MethodChannel(messenger, "tembed/usb")
    private val events = EventChannel(messenger, "tembed/usb/events")
    private var sink: EventChannel.EventSink? = null
    private val ports = HashMap<Int, Port>()
    private val nextId = AtomicInteger(1)
    private val pendingPermission = HashMap<String, MutableList<(Boolean) -> Unit>>()

    private var mcLock: android.net.wifi.WifiManager.MulticastLock? = null
    private val actionPermission = ctx.packageName + ".USB_PERMISSION"

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            when (i.action) {
                actionPermission -> {
                    val dev = device(i) ?: return
                    val ok = i.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false) || usb.hasPermission(dev)
                    pendingPermission.remove(dev.deviceName)?.forEach { it(ok) }
                }
                UsbManager.ACTION_USB_DEVICE_ATTACHED -> emit(mapOf("type" to "devices"))
                UsbManager.ACTION_USB_DEVICE_DETACHED -> {
                    val dev = device(i)
                    ports.values.filter { it.dev.deviceName == dev?.deviceName }.forEach { it.fail("Gerät getrennt") }
                    emit(mapOf("type" to "devices"))
                }
            }
        }
    }

    init {
        methods.setMethodCallHandler(this)
        events.setStreamHandler(this)
        val f = IntentFilter().apply {
            addAction(actionPermission)
            addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED)
            addAction(UsbManager.ACTION_USB_DEVICE_DETACHED)
        }
        ContextCompat.registerReceiver(ctx, receiver, f, ContextCompat.RECEIVER_NOT_EXPORTED)
    }

    fun dispose() {
        ports.values.toList().forEach { it.close() }
        ports.clear()
        try { ctx.unregisterReceiver(receiver) } catch (_: Exception) {}
        methods.setMethodCallHandler(null)
        events.setStreamHandler(null)
    }

    @Suppress("DEPRECATION")
    private fun device(i: Intent): UsbDevice? =
        if (Build.VERSION.SDK_INT >= 33) i.getParcelableExtra(UsbManager.EXTRA_DEVICE, UsbDevice::class.java)
        else i.getParcelableExtra(UsbManager.EXTRA_DEVICE)

    override fun onListen(arguments: Any?, s: EventChannel.EventSink?) { sink = s }
    override fun onCancel(arguments: Any?) { sink = null }

    private fun emit(m: Map<String, Any?>) = main.post { sink?.success(m) }

    override fun onMethodCall(call: MethodCall, result: MethodChannel.Result) {
        try {
            when (call.method) {
                "list" -> result.success(usb.deviceList.values.map {
                    mapOf(
                        "name" to it.deviceName, "vid" to it.vendorId, "pid" to it.productId,
                        "product" to (try { it.productName } catch (_: Exception) { null } ?: ""),
                        "permission" to usb.hasPermission(it),
                    )
                })
                "open" -> open(call, result)
                "write" -> {
                    val p = ports[call.argument<Int>("id")!!] ?: return result.error("closed", "Verbindung geschlossen", null)
                    val data = call.argument<ByteArray>("data")!!
                    Thread {
                        val err = p.write(data)
                        main.post { if (err == null) result.success(null) else result.error("io", err, null) }
                    }.start()
                }
                "setSignals" -> {
                    val p = ports[call.argument<Int>("id")!!] ?: return result.error("closed", "Verbindung geschlossen", null)
                    call.argument<Boolean>("dtr")?.let { p.dtr = it }
                    call.argument<Boolean>("rts")?.let { p.rts = it }
                    val err = p.applyLineState()
                    if (err == null) result.success(null) else result.error("io", err, null)
                }
                "close" -> {
                    ports.remove(call.argument<Int>("id")!!)?.close()
                    result.success(null)
                }
                "multicastLock" -> {
                    val wifi = ctx.applicationContext.getSystemService(Context.WIFI_SERVICE) as android.net.wifi.WifiManager
                    if (call.argument<Boolean>("on") == true) {
                        if (mcLock == null) mcLock = wifi.createMulticastLock("tembed-mdns").apply { setReferenceCounted(false) }
                        mcLock?.acquire()
                    } else mcLock?.release()
                    result.success(null)
                }
                "canInstallApks" -> result.success(
                    Build.VERSION.SDK_INT < 26 || ctx.packageManager.canRequestPackageInstalls()
                )
                "openInstallSettings" -> {
                    if (Build.VERSION.SDK_INT >= 26) {
                        ctx.startActivity(
                            Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + ctx.packageName))
                                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                        )
                    }
                    result.success(null)
                }
                "installApk" -> {
                    val f = File(call.argument<String>("path")!!)
                    val uri = FileProvider.getUriForFile(ctx, ctx.packageName + ".files", f)
                    ctx.startActivity(
                        Intent(Intent.ACTION_VIEW).setDataAndType(uri, "application/vnd.android.package-archive")
                            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
                    )
                    result.success(null)
                }
                else -> result.notImplemented()
            }
        } catch (e: Exception) {
            result.error("usb", e.message ?: e.toString(), null)
        }
    }

    private fun open(call: MethodCall, result: MethodChannel.Result) {
        val name = call.argument<String>("name")!!
        val dev = usb.deviceList[name] ?: return result.error("missing", "$name ist nicht mehr angeschlossen", null)
        val go = { ok: Boolean ->
            if (!ok) result.error("permission", "USB-Zugriff auf den T-Embed wurde nicht erlaubt", null)
            else try {
                val p = Port(nextId.getAndIncrement(), dev, call.argument<Int>("baud") ?: 115200,
                    call.argument<Boolean>("dtr") ?: true, call.argument<Boolean>("rts") ?: false)
                p.start()
                ports[p.id] = p
                result.success(p.id)
            } catch (e: Exception) {
                result.error("open", "$name lässt sich nicht öffnen: ${e.message}", null)
            }
        }
        if (usb.hasPermission(dev)) return go(true)
        val waiting = pendingPermission.getOrPut(dev.deviceName) { mutableListOf() }
        waiting.add(go)
        if (waiting.size == 1) {
            val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
            val pi = PendingIntent.getBroadcast(ctx, 0, Intent(actionPermission).setPackage(ctx.packageName), flags)
            usb.requestPermission(dev, pi)
        }
    }

    /** Eine geöffnete CDC-ACM-Schnittstelle. */
    private inner class Port(val id: Int, val dev: UsbDevice, private val baud: Int, var dtr: Boolean, var rts: Boolean) {
        private lateinit var conn: UsbDeviceConnection
        private var ctrl: UsbInterface? = null
        private lateinit var data: UsbInterface
        private lateinit var epIn: UsbEndpoint
        private lateinit var epOut: UsbEndpoint
        private val running = AtomicBoolean(true)
        private var reader: Thread? = null

        fun start() {
            conn = usb.openDevice(dev) ?: throw IllegalStateException("openDevice fehlgeschlagen")
            // Daten-Schnittstelle (CDC-Data, notfalls jede mit Bulk-IN/OUT) und zugehörige Steuer-Schnittstelle
            var d: UsbInterface? = null
            for (i in 0 until dev.interfaceCount) {
                val itf = dev.getInterface(i)
                if (itf.interfaceClass == UsbConstants.USB_CLASS_COMM && ctrl == null) ctrl = itf
                if (d == null && bulkPair(itf) != null &&
                    (itf.interfaceClass == UsbConstants.USB_CLASS_CDC_DATA || itf.interfaceClass == 0xFF)) d = itf
            }
            if (d == null) for (i in 0 until dev.interfaceCount) {
                val itf = dev.getInterface(i)
                if (bulkPair(itf) != null) { d = itf; break }
            }
            data = d ?: throw IllegalStateException("keine serielle Schnittstelle gefunden")
            val (i, o) = bulkPair(data)!!
            epIn = i; epOut = o
            ctrl?.let { conn.claimInterface(it, true) }
            if (!conn.claimInterface(data, true)) throw IllegalStateException("Schnittstelle belegt")
            setLineCoding()
            applyLineState()
            reader = Thread({ readLoop() }, "usb-read-$id").apply { isDaemon = true; start() }
        }

        private fun bulkPair(itf: UsbInterface): Pair<UsbEndpoint, UsbEndpoint>? {
            var i: UsbEndpoint? = null; var o: UsbEndpoint? = null
            for (k in 0 until itf.endpointCount) {
                val ep = itf.getEndpoint(k)
                if (ep.type != UsbConstants.USB_ENDPOINT_XFER_BULK) continue
                if (ep.direction == UsbConstants.USB_DIR_IN) i = ep else o = ep
            }
            return if (i != null && o != null) Pair(i, o) else null
        }

        private val ctrlIndex get() = (ctrl ?: data).id

        private fun setLineCoding() {
            val b = byteArrayOf(
                (baud and 0xFF).toByte(), (baud shr 8 and 0xFF).toByte(), (baud shr 16 and 0xFF).toByte(),
                (baud shr 24 and 0xFF).toByte(), 0, 0, 8,
            )
            conn.controlTransfer(0x21, 0x20, 0, ctrlIndex, b, b.size, 1000) // SET_LINE_CODING
        }

        fun applyLineState(): String? {
            val v = (if (dtr) 1 else 0) or (if (rts) 2 else 0)
            val r = conn.controlTransfer(0x21, 0x22, v, ctrlIndex, null, 0, 1000) // SET_CONTROL_LINE_STATE
            return if (r < 0 && !running.get()) "Verbindung geschlossen" else null
        }

        private fun readLoop() {
            val buf = ByteArray(maxOf(epIn.maxPacketSize, 64) * 64)
            var errors = 0
            while (running.get()) {
                val n = conn.bulkTransfer(epIn, buf, buf.size, 200)
                if (n > 0) {
                    errors = 0
                    emit(mapOf("type" to "data", "id" to id, "bytes" to buf.copyOf(n)))
                } else if (n < 0) {
                    // -1 heißt auch „Zeitüberschreitung ohne Daten“; ist das Gerät weg, fehlt es in der Liste.
                    if (usb.deviceList[dev.deviceName] == null && ++errors > 2) { fail("Gerät getrennt"); return }
                }
            }
        }

        fun write(b: ByteArray): String? {
            var off = 0
            while (off < b.size) {
                val n = conn.bulkTransfer(epOut, b, off, minOf(b.size - off, 16384), 3000)
                if (n <= 0) return "Schreiben fehlgeschlagen"
                off += n
            }
            return null
        }

        fun fail(msg: String) {
            if (!running.get()) return
            close()
            ports.remove(id)
            emit(mapOf("type" to "closed", "id" to id, "error" to msg))
        }

        fun close() {
            if (!running.getAndSet(false)) return
            try { reader?.join(400) } catch (_: Exception) {}
            try { conn.releaseInterface(data) } catch (_: Exception) {}
            ctrl?.let { try { conn.releaseInterface(it) } catch (_: Exception) {} }
            try { conn.close() } catch (_: Exception) {}
        }
    }
}
