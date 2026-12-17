// Bluetooth-LE-Verbindung zum T-Embed über den Flipper-kompatiblen Serial-Dienst der Firmware
// (components/ble_serial). Nach dem Verbinden öffnet die Firmware selbst eine RPC-Sitzung – anders als
// über USB gibt es keine Konsole und kein „start_rpc_session“. Ziele heißen „ble:<Geräte-ID>“.
//
//   Dienst   8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000
//   TX       …61fe0000  Gerät → App (Indication)
//   RX       …62fe0000  App → Gerät (Write)
//   Flow     …63fe0000  freier Empfangspuffer im Gerät (uint32 big-endian, Notify)

import 'dart:async';
import 'dart:typed_data';

import 'package:flutter_blue_plus/flutter_blue_plus.dart';

import 'channel.dart';

final serialService = Guid('8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000');
final _txUuid = Guid('19ed82ae-ed21-4c9d-4145-228e61fe0000');
final _rxUuid = Guid('19ed82ae-ed21-4c9d-4145-228e62fe0000');
final _flowUuid = Guid('19ed82ae-ed21-4c9d-4145-228e63fe0000');

class BleFound {
  final String id, name;
  final int rssi;
  const BleFound(this.id, this.name, this.rssi);
  String get target => 'ble:$id';
}

class Ble {
  static Future<bool> get available async {
    try {
      return await FlutterBluePlus.isSupported;
    } catch (_) {
      return false;
    }
  }

  /// Sucht ein paar Sekunden nach T-Embeds mit dem Serial-Dienst.
  static Future<List<BleFound>> scan({Duration time = const Duration(seconds: 5)}) async {
    if (!await available) return const [];
    if (FlutterBluePlus.adapterStateNow != BluetoothAdapterState.on) {
      try {
        await FlutterBluePlus.adapterState
            .where((s) => s == BluetoothAdapterState.on)
            .first
            .timeout(const Duration(seconds: 3));
      } on TimeoutException {
        throw const ChannelException('Bluetooth ist ausgeschaltet');
      }
    }
    final found = <String, BleFound>{};
    final sub = FlutterBluePlus.onScanResults.listen((rs) {
      for (final r in rs) {
        final name = r.advertisementData.advName.isNotEmpty ? r.advertisementData.advName : r.device.platformName;
        found[r.device.remoteId.str] = BleFound(r.device.remoteId.str, name.isEmpty ? 'T-Embed' : name, r.rssi);
      }
    });
    try {
      await FlutterBluePlus.startScan(withServices: [serialService], timeout: time);
      await FlutterBluePlus.isScanning.where((s) => !s).first;
    } finally {
      await sub.cancel();
    }
    return found.values.toList()..sort((a, b) => b.rssi.compareTo(a.rssi));
  }
}

class BleChannel implements ByteChannel {
  @override
  final String name;
  final BluetoothDevice _dev;
  late BluetoothCharacteristic _rx;
  final _in = StreamController<Uint8List>.broadcast();
  final _subs = <StreamSubscription<dynamic>>[];
  bool _open = true;
  int _credit = 0; // so viele Bytes darf die App noch schicken
  int _chunk = 20;
  Completer<void>? _creditWait;
  Future<void> _writes = Future.value();

  BleChannel._(this.name, this._dev);

  static Future<BleChannel> open(String target) async {
    final id = target.substring('ble:'.length);
    final dev = BluetoothDevice.fromId(id);
    final ch = BleChannel._(target, dev);
    try {
      await dev.connect(license: License.nonprofit, timeout: const Duration(seconds: 15), mtu: 512);
      await ch._setup();
      return ch;
    } catch (e) {
      await ch.close();
      throw ChannelException('Bluetooth-Verbindung zu $id fehlgeschlagen: $e');
    }
  }

  Future<void> _setup() async {
    _subs.add(_dev.connectionState.listen((s) {
      if (s == BluetoothConnectionState.disconnected) _lost('Bluetooth getrennt');
    }));
    final svc = (await _dev.discoverServices()).firstWhere(
      (s) => s.uuid == serialService,
      orElse: () => throw const ChannelException('Kein T-Embed-Serial-Dienst (Bluetooth am Gerät aktiv?)'),
    );
    BluetoothCharacteristic c(Guid u) => svc.characteristics.firstWhere((x) => x.uuid == u);
    final tx = c(_txUuid), flow = c(_flowUuid);
    _rx = c(_rxUuid);
    _chunk = (_dev.mtuNow - 3).clamp(20, 509);
    _subs.add(tx.onValueReceived.listen((v) {
      if (!_in.isClosed && v.isNotEmpty) _in.add(Uint8List.fromList(v));
    }));
    _subs.add(flow.onValueReceived.listen(_onFlow));
    await tx.setNotifyValue(true);
    await flow.setNotifyValue(true);
    _onFlow(await flow.read());
  }

  void _onFlow(List<int> v) {
    if (v.length < 4) return;
    _credit = ByteData.sublistView(Uint8List.fromList(v)).getUint32(0);
    final w = _creditWait;
    if (_credit > 0 && w != null && !w.isCompleted) w.complete();
  }

  void _lost(String why) {
    if (!_open) return;
    _open = false;
    _creditWait?.completeError(ChannelException(why));
    if (!_in.isClosed) {
      _in.addError(ChannelException('$name: $why'));
      _in.close();
    }
  }

  @override
  Stream<Uint8List> get input => _in.stream;
  @override
  bool get isOpen => _open;

  @override
  void write(List<int> data) {
    if (!_open) throw const ChannelException('Verbindung geschlossen');
    final bytes = Uint8List.fromList(data);
    _writes = _writes.then((_) async {
      var off = 0;
      while (off < bytes.length && _open) {
        while (_credit <= 0) {
          _creditWait = Completer<void>();
          await _creditWait!.future.timeout(const Duration(seconds: 10));
        }
        final n = [_chunk, _credit, bytes.length - off].reduce((a, b) => a < b ? a : b);
        await _rx.write(bytes.sublist(off, off + n), withoutResponse: false);
        _credit -= n;
        off += n;
      }
    }).catchError((Object e) => _lost('$e'));
  }

  @override
  void setSignals({bool? dtr, bool? rts}) {} // gibt es über Bluetooth nicht

  @override
  Future<void> close() async {
    _open = false;
    for (final s in _subs) {
      await s.cancel();
    }
    try {
      await _dev.disconnect();
    } catch (_) {}
    if (!_in.isClosed) await _in.close();
  }
}
