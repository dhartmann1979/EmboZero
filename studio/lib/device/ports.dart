// USB-Erkennung und Aufbau der RPC-Sitzung.
//
// Das Gerät meldet sich in zwei Rollen:
//  * Konsole: ESP32-S3 USB-Serial/JTAG (303a:1001) – Logs und Flashen. Die Firmware lauscht dort auf „qflipper“.
//  * qT-Embed-Bridge: nach „qflipper“ schaltet die Firmware auf ein TinyUSB-CDC mit Flipper-IDs (0483:5740) um. Dort läuft ein
//    Mini-CLI mit „start_rpc_session“ → Protobuf-RPC. DTR low beendet die Sitzung, kurz danach verlässt die Firmware
//    den Bridge-Modus von selbst.

import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_libserialport/flutter_libserialport.dart';

import 'android_usb.dart';
import 'channel.dart';
import '../proto/system.pb.dart' as sys;
import 'rpc.dart';

const espressifVid = 0x303A, usjPid = 0x1001;
// ROM-Download über USB-OTG (CDC): so meldet sich der ROM des ESP32-S3 (303a:0009), wenn die Firmware vor dem
// Neustart den USB-PHY noch auf TinyUSB stehen hatte (Firmware bis 2.0.0-dh11 beim „Reset in den Flash-Modus“).
// Gleiches esptool-Protokoll; RTS/DTR wirken dort nicht, der Neustart läuft per RTC-Watchdog. 0x0002 = ESP32-S2.
const romOtgPid = 0x0009, romOtgPidS2 = 0x0002;
bool isRomOtg(int vid, int pid) => vid == espressifVid && (pid == romOtgPid || pid == romOtgPidS2);
const bridgeVid = 0x0483, bridgePid = 0x5740;

enum PortRole { bridge, console }

class FoundPort {
  final String path;
  final PortRole role;
  final String description;
  const FoundPort(this.path, this.role, this.description);
  String get label => '$path (${role == PortRole.bridge ? 'qT-Embed-Bridge' : 'Konsole/Flashen'})';
}

PortRole? roleOf(int vid, int pid) => vid == bridgeVid && pid == bridgePid
    ? PortRole.bridge
    : vid == espressifVid && (pid == usjPid || pid == romOtgPid || pid == romOtgPidS2)
    ? PortRole.console
    : null;

List<FoundPort> findPorts() {
  final out = <FoundPort>[];
  if (AndroidUsb.supported) {
    for (final d in AndroidUsb.devices) {
      final r = roleOf(d.vid, d.pid);
      if (r != null) out.add(FoundPort(d.target, r, d.product));
    }
    return out;
  }
  List<String> names;
  try {
    names = SerialPort.availablePorts;
  } catch (_) {
    return out;
  }
  for (final name in names) {
    if (Platform.isMacOS && name.startsWith('/dev/tty.')) continue; // macOS listet jeden Port doppelt
    SerialPort? p;
    try {
      p = SerialPort(name);
      final vid = p.vendorId, pid = p.productId;
      if (vid == bridgeVid && pid == bridgePid) {
        out.add(FoundPort(name, PortRole.bridge, p.description ?? ''));
      } else if (vid == espressifVid && (pid == usjPid || pid == romOtgPid || pid == romOtgPidS2)) {
        out.add(FoundPort(name, PortRole.console, p.description ?? ''));
      }
    } catch (_) {
    } finally {
      p?.dispose();
    }
  }
  return out;
}

FoundPort? findBridge() => findPorts().where((p) => p.role == PortRole.bridge).firstOrNull;
FoundPort? findConsole() => findPorts().where((p) => p.role == PortRole.console).firstOrNull;

/// Schickt „qflipper“ an die USJ-Konsole. RTS bleibt aus (RTS = EN → Reset).
Future<String> sendWakeup(String path) async {
  final ch = await ByteChannel.open(path, dtr: true, rts: false);
  final buf = ChannelBuffer(ch);
  try {
    ch.write(ascii.encode('\r\nqflipper\r\n'));
    await Future<void>.delayed(const Duration(milliseconds: 300));
    return String.fromCharCodes(buf.take()).trim();
  } finally {
    await buf.dispose();
    await ch.close();
  }
}

final _prompt = ascii.encode('>: ');
final _rpcStart = ascii.encode('start_rpc_session\r');

/// Öffnet die Bridge (Pfad oder socket://host:port) und startet die RPC-Sitzung.
Future<RpcClient> openRpc(String target, {Duration timeout = const Duration(seconds: 5)}) async {
  // Bluetooth und Netzwerk (WLAN): Das Gerät startet die RPC-Sitzung selbst, es gibt keine Konsole davor.
  if (target.startsWith('ble:')) return RpcClient(await ByteChannel.open(target));
  final ch = await ByteChannel.open(target, baud: 230400, dtr: true, rts: false);
  final buf = ChannelBuffer(ch);
  try {
    try {
      await buf.readUntil(_prompt, const Duration(milliseconds: 1500));
    } on TimeoutException {
      ch.write([13]); // Prompt verpasst → neu anfordern
      try {
        await buf.readUntil(_prompt, const Duration(milliseconds: 2500));
      } on TimeoutException {
        // Kein Prompt: Die Bridge steckt evtl. noch in der RPC-Sitzung eines früheren Programms (Firmware bis 2.8.3
        // hat das DTR-Ende dann verpasst). Direkt mit Protobuf versuchen; das CR oben hat die alte Sitzung per
        // Dekodierfehler schon neu gestartet.
        final rpc = RpcClient(ch, initial: buf.take());
        await buf.dispose();
        for (var i = 0; i < 2; i++) {
          try {
            await rpc.call1((m) => m.systemPingRequest = sys.PingRequest(data: [1, 2, 3, 4]),
                timeout: const Duration(milliseconds: 1500), what: 'Ping');
            return rpc;
          } catch (_) {}
        }
        await rpc.close(sendStop: false);
        throw TimeoutException('Gerät antwortet nicht (weder Prompt „>:“ noch RPC)');
      }
    }
    buf.clear();
    ch.write(_rpcStart);
    await buf.readUntil([..._rpcStart, 10], timeout);
    final rest = buf.take();
    final rpc = RpcClient(ch, initial: rest);
    await buf.dispose();
    return rpc;
  } catch (_) {
    await buf.dispose();
    await ch.close();
    rethrow;
  }
}

class ConnectException implements Exception {
  final String message;
  const ConnectException(this.message);
  @override
  String toString() => message;
}

/// Sucht das Gerät, weckt es bei Bedarf in den Bridge-Modus und verbindet.
Future<RpcClient> connectDevice({
  Duration wait = const Duration(seconds: 12),
  bool wake = true,
  void Function(String)? status,
}) async {
  var end = DateTime.now().add(wait);
  final woke = <String>{};
  var bridgeReset = false;
  while (true) {
    final bridge = findBridge();
    if (bridge != null) {
      status?.call('Verbinde mit ${bridge.path} …');
      Object? last;
      for (var i = 0; i < 4; i++) {
        try {
          return await openRpc(bridge.path);
        } catch (e) {
          last = e;
          await Future<void>.delayed(const Duration(milliseconds: 800)); // CDC braucht nach dem Umschalten etwas
        }
      }
      if (!bridgeReset) {
        // Bridge antwortet gar nicht (z. B. totes CDC nach USB-Neuanmeldung): DTR fallen lassen. Ohne Host verlässt
        // die Firmware den qT-Embed-Modus nach 3 s, die Konsole erscheint wieder und wir wecken neu.
        bridgeReset = true;
        status?.call('qT-Embed-Bridge antwortet nicht – setze sie zurück …');
        await _dropDtr(bridge.path);
        final until = DateTime.now().add(const Duration(seconds: 10));
        while (findBridge() != null && DateTime.now().isBefore(until)) {
          await Future<void>.delayed(const Duration(milliseconds: 300));
        }
        woke.clear();
        end = DateTime.now().add(wait);
        continue;
      }
      throw ConnectException('qT-Embed-Bridge gefunden, aber keine RPC-Sitzung: $last. '
          'Am Gerät im Schnellmenü „qT-Embed“ aus- und wieder einschalten oder das Kabel kurz ziehen.');
    }
    final console = findConsole();
    if (console != null && wake && !woke.contains(console.path)) {
      status?.call('Gerät auf ${console.path} gefunden – schalte in den RPC-Modus …');
      try {
        await sendWakeup(console.path);
        woke.add(console.path);
      } catch (e) {
        throw ConnectException('${console.path} ist belegt (serieller Monitor offen?): $e');
      }
    }
    if (DateTime.now().isAfter(end)) {
      if (console != null) {
        throw const ConnectException('Gerät gefunden, aber es wechselt nicht in den RPC-Modus. Firmware zu alt? '
            'Dann einmal unter „Firmware“ komplett flashen oder im Schnellmenü „qT-Embed“ einschalten.');
      }
      throw const ConnectException('Kein Gerät gefunden. USB-Kabel (mit Datenleitungen) prüfen.');
    }
    await Future<void>.delayed(const Duration(milliseconds: 500));
  }
}

/// Öffnet die Bridge kurz und lässt DTR fallen (= Host weg).
Future<void> _dropDtr(String path) async {
  try {
    final ch = await ByteChannel.open(path, baud: 230400, dtr: true, rts: false);
    await Future<void>.delayed(const Duration(milliseconds: 200));
    ch.setSignals(dtr: false);
    await Future<void>.delayed(const Duration(milliseconds: 200));
    await ch.close();
  } catch (_) {}
}

Uint8List asciiBytes(String s) => Uint8List.fromList(ascii.encode(s));
