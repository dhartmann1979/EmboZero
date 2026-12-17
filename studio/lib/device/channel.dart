// Byte-Kanal zum Gerät: USB-Seriell (libserialport, unter Android usb:<Gerät>) oder TCP (socket://host:port).

import 'dart:async';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_libserialport/flutter_libserialport.dart';

import 'android_usb.dart';
import 'ble.dart';

abstract class ByteChannel {
  String get name;

  /// Eingehende Bytes (Broadcast). Endet, wenn der Kanal zu ist oder das Gerät weg ist.
  Stream<Uint8List> get input;
  void write(List<int> data);
  void setSignals({bool? dtr, bool? rts});
  Future<void> close();
  bool get isOpen;

  static Future<ByteChannel> open(String target, {int baud = 115200, bool? dtr, bool? rts}) async {
    if (target.startsWith('socket://') || target.startsWith('tcp://')) {
      final uri = Uri.parse(target.replaceFirst('socket://', 'tcp://'));
      final s = await Socket.connect(uri.host, uri.port, timeout: const Duration(seconds: 5));
      s.setOption(SocketOption.tcpNoDelay, true);
      return TcpChannel(target, s);
    }
    if (target.startsWith('ble:')) return BleChannel.open(target);
    if (target.startsWith('usb:')) return AndroidUsbChannel.open(target, baud: baud, dtr: dtr, rts: rts);
    return SerialChannel.open(target, baud: baud, dtr: dtr, rts: rts);
  }
}

class ChannelException implements Exception {
  final String message;
  const ChannelException(this.message);
  @override
  String toString() => message;
}

class TcpChannel implements ByteChannel {
  @override
  final String name;
  final Socket _s;
  final _ctrl = StreamController<Uint8List>.broadcast();
  bool _open = true;

  TcpChannel(this.name, this._s) {
    _s.listen(
      _ctrl.add,
      onError: (Object e) {
        _open = false;
        _ctrl.addError(e);
        _ctrl.close();
      },
      onDone: () {
        _open = false;
        _ctrl.close();
      },
    );
  }

  @override
  Stream<Uint8List> get input => _ctrl.stream;
  @override
  bool get isOpen => _open;
  @override
  void write(List<int> data) {
    if (!_open) throw const ChannelException('Verbindung geschlossen');
    _s.add(data);
  }

  @override
  void setSignals({bool? dtr, bool? rts}) {}
  @override
  Future<void> close() async {
    _open = false;
    try {
      await _s.close();
    } catch (_) {}
    _s.destroy();
  }
}

/// Serieller Port über libserialport.
///
/// Gelesen wird bewusst NICHT mit `SerialPortReader`: Der liest in einem eigenen Isolate über den rohen
/// Zeiger auf den Port. `close()` beendet dieses Isolate nur asynchron (und gar nicht, wenn es noch startet),
/// der Port wird aber sofort freigegeben – das Isolate greift dann auf freigegebenen Speicher zu und die App
/// stürzt ohne Meldung ab (Segfault). Passiert bei jedem Öffnen/Schließen eines Ports, z. B. beim Wecken,
/// Verbinden, Trennen und Flashen. Stattdessen fragt ein Timer im Haupt-Isolate nicht-blockierend ab;
/// vor dem Freigeben wird er synchron gestoppt, damit kann nichts mehr auf den Port zugreifen.
class SerialChannel implements ByteChannel {
  @override
  final String name;
  final SerialPort _port;
  Timer? _poll;
  final _ctrl = StreamController<Uint8List>.broadcast();
  bool _open = true;
  bool _disposed = false;
  bool _dtr, _rts;
  final int _baud;

  static const _pollInterval = Duration(milliseconds: 2);
  static const _maxPerTick = 256 * 1024;

  SerialChannel._(this.name, this._port, this._baud, this._dtr, this._rts) {
    _poll = Timer.periodic(_pollInterval, (_) => _readAvailable());
  }

  void _readAvailable() {
    if (!_open || _disposed) return;
    try {
      var total = 0;
      while (total < _maxPerTick) {
        final n = _port.bytesAvailable;
        if (n < 0) throw ChannelException('$name: Gerät getrennt');
        if (n == 0) break;
        final data = _port.read(n); // nicht blockierend
        if (data.isEmpty) break;
        total += data.length;
        if (!_ctrl.isClosed) _ctrl.add(data);
      }
    } catch (e) {
      _fail(e is ChannelException ? e : ChannelException('$name: $e'));
    }
  }

  void _fail(ChannelException e) {
    _open = false;
    _poll?.cancel();
    _poll = null;
    if (!_ctrl.isClosed) {
      _ctrl.addError(e);
      _ctrl.close();
    }
  }

  static SerialChannel open(String path, {int baud = 115200, bool? dtr, bool? rts}) {
    final port = SerialPort(path);
    if (!port.openReadWrite()) {
      final err = SerialPort.lastError;
      port.dispose();
      throw ChannelException(
        '$path lässt sich nicht öffnen: ${err?.message ?? 'unbekannter Fehler'}'
        '${Platform.isLinux ? ' (Rechte? Gruppe dialout bzw. udev-Regel)' : ''}',
      );
    }
    final ch = SerialChannel._(path, port, baud, dtr ?? true, rts ?? false);
    ch._apply();
    return ch;
  }

  void _apply() {
    if (_disposed) return;
    final c = SerialPortConfig()
      ..baudRate = _baud
      ..bits = 8
      ..parity = SerialPortParity.none
      ..stopBits = 1
      ..xonXoff = SerialPortXonXoff.disabled
      ..cts = SerialPortCts.ignore
      ..dsr = SerialPortDsr.ignore
      ..dtr = _dtr ? SerialPortDtr.on : SerialPortDtr.off
      ..rts = _rts ? SerialPortRts.on : SerialPortRts.off;
    // Der Setter übernimmt die Konfiguration: libserialport gibt die vorige beim nächsten Setzen und den
    // Rest in SerialPort.dispose() selbst frei. Ein eigenes c.dispose() hier wäre ein doppeltes
    // sp_free_config → Heap-Korruption („double free or corruption“) und Absturz ohne Meldung beim
    // Verbinden, Wecken (DTR/RTS) oder Trennen.
    _port.config = c;
  }

  @override
  Stream<Uint8List> get input => _ctrl.stream;
  @override
  bool get isOpen => _open;

  @override
  void write(List<int> data) {
    if (!_open) throw const ChannelException('Verbindung geschlossen');
    final bytes = data is Uint8List ? data : Uint8List.fromList(data);
    var off = 0;
    while (off < bytes.length) {
      int n;
      try {
        n = _port.write(Uint8List.sublistView(bytes, off), timeout: 3000);
      } catch (e) {
        final err = ChannelException('$name: $e');
        _fail(err);
        throw err;
      }
      if (n <= 0) throw ChannelException('Schreiben auf $name fehlgeschlagen');
      off += n;
    }
  }

  @override
  void setSignals({bool? dtr, bool? rts}) {
    _dtr = dtr ?? _dtr;
    _rts = rts ?? _rts;
    try {
      _apply();
    } catch (e) {
      // Port weg (z. B. Reset meldet das USB-Gerät neu an): als Verbindungsabbruch melden.
      final err = ChannelException('$name: $e');
      _fail(err);
      throw err;
    }
  }

  @override
  Future<void> close() async {
    _open = false;
    // Erst den Lese-Timer stoppen (synchron), dann den Port freigeben – nie umgekehrt.
    _poll?.cancel();
    _poll = null;
    if (!_disposed) {
      _disposed = true;
      try {
        _port.close();
      } catch (_) {}
      try {
        _port.dispose();
      } catch (_) {}
    }
    if (!_ctrl.isClosed) await _ctrl.close();
  }
}

/// Puffert eingehende Bytes für zeilen-/markerbasierte Dialoge (CLI, ROM-Bootloader).
class ChannelBuffer {
  final ByteChannel ch;
  final _buf = BytesBuilder();
  late final StreamSubscription<Uint8List> _sub;
  Completer<void>? _wake;
  Object? _error;
  bool _done = false;

  ChannelBuffer(this.ch) {
    _sub = ch.input.listen(
      (d) {
        _buf.add(d);
        _wake?.complete();
        _wake = null;
      },
      onError: (Object e) {
        _error = e;
        _wake?.complete();
        _wake = null;
      },
      onDone: () {
        _done = true;
        _wake?.complete();
        _wake = null;
      },
    );
  }

  Uint8List take() => _buf.takeBytes();
  int get length => _buf.length;
  Uint8List peek() => _buf.toBytes();
  void clear() => _buf.clear();

  /// Wartet auf neue Daten (oder Timeout).
  Future<void> waitData(Duration timeout) async {
    if (_error != null) throw _error!;
    if (_done) throw const ChannelException('Verbindung geschlossen');
    _wake ??= Completer<void>();
    await _wake!.future.timeout(timeout, onTimeout: () {});
  }

  /// Liest, bis [marker] im Puffer steht; liefert alles bis einschließlich Marker.
  Future<Uint8List> readUntil(List<int> marker, Duration timeout) async {
    final end = DateTime.now().add(timeout);
    while (true) {
      final data = _buf.toBytes();
      final i = indexOf(data, marker);
      if (i >= 0) {
        _buf.clear();
        _buf.add(Uint8List.sublistView(data, i + marker.length));
        return Uint8List.sublistView(data, 0, i + marker.length);
      }
      final left = end.difference(DateTime.now());
      if (left.isNegative) {
        final tail = String.fromCharCodes(data.length > 60 ? data.sublist(data.length - 60) : data);
        throw TimeoutException(
          'Gerät antwortet nicht (erwartet „${String.fromCharCodes(marker).trim()}“, bekam „$tail“)',
        );
      }
      await waitData(left);
    }
  }

  Future<void> dispose() => _sub.cancel();
}

int indexOf(List<int> data, List<int> needle, [int start = 0]) {
  outer:
  for (var i = start; i <= data.length - needle.length; i++) {
    for (var j = 0; j < needle.length; j++) {
      if (data[i + j] != needle[j]) continue outer;
    }
    return i;
  }
  return -1;
}
