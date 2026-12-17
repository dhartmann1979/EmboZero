// USB-Seriell unter Android: über die eigene Plattform-Brücke (android/…/UsbSerialBridge.kt), weil
// libserialport dort keinen Zugriff auf die USB-Geräte hat. Ziele heißen „usb:<Gerätename>“.

import 'dart:async';
import 'dart:io';

import 'package:flutter/services.dart';

import 'channel.dart';

class AndroidUsbDevice {
  final String name;
  final int vid, pid;
  final String product;
  const AndroidUsbDevice(this.name, this.vid, this.pid, this.product);
  String get target => 'usb:$name';
}

class AndroidUsb {
  static const _m = MethodChannel('tembed/usb');
  static const _e = EventChannel('tembed/usb/events');
  static StreamSubscription<dynamic>? _sub;
  static final _byId = <int, AndroidUsbChannel>{};

  /// Zuletzt bekannte Geräteliste (findPorts() ist synchron und liest hier).
  static List<AndroidUsbDevice> devices = const [];
  static final changes = StreamController<void>.broadcast();

  static bool get supported => Platform.isAndroid;

  static Future<void> init() async {
    if (!supported || _sub != null) return;
    _sub = _e.receiveBroadcastStream().listen((ev) {
      final m = (ev as Map).cast<String, Object?>();
      switch (m['type']) {
        case 'data':
          _byId[m['id']! as int]?._in.add(m['bytes']! as Uint8List);
        case 'closed':
          _byId.remove(m['id']! as int)?._lost(m['error'] as String? ?? 'Verbindung getrennt');
        case 'devices':
          refresh();
      }
    });
    await refresh();
    // Zur Sicherheit regelmäßig nachsehen (manche Geräte melden das Abstecken nicht zuverlässig).
    Timer.periodic(const Duration(seconds: 2), (_) => refresh());
  }

  static Future<void> refresh() async {
    try {
      final l = await _m.invokeListMethod<Map<Object?, Object?>>('list') ?? const [];
      final next = [
        for (final d in l)
          AndroidUsbDevice(d['name']! as String, d['vid']! as int, d['pid']! as int, (d['product'] as String?) ?? ''),
      ];
      final changed = next.map((d) => d.name).join() != devices.map((d) => d.name).join();
      devices = next;
      if (changed) changes.add(null);
    } catch (_) {}
  }

  /// Android filtert Multicast ohne MulticastLock (mDNS-Suche im WLAN).
  static Future<void> multicast(bool on) async {
    if (!supported) return;
    try {
      await _m.invokeMethod('multicastLock', {'on': on});
    } catch (_) {}
  }

  static Future<bool> canInstallApks() async => await _m.invokeMethod<bool>('canInstallApks') ?? false;
  static Future<void> openInstallSettings() => _m.invokeMethod('openInstallSettings');
  static Future<void> installApk(String path) => _m.invokeMethod('installApk', {'path': path});
}

class AndroidUsbChannel implements ByteChannel {
  @override
  final String name;
  final int _id;
  final _in = StreamController<Uint8List>.broadcast();
  bool _open = true;
  Future<void> _writes = Future.value();

  AndroidUsbChannel._(this.name, this._id);

  static Future<AndroidUsbChannel> open(String target, {int baud = 115200, bool? dtr, bool? rts}) async {
    await AndroidUsb.init();
    final dev = target.substring('usb:'.length);
    try {
      final id = await AndroidUsb._m.invokeMethod<int>('open', {
        'name': dev,
        'baud': baud,
        'dtr': dtr ?? true,
        'rts': rts ?? false,
      });
      final ch = AndroidUsbChannel._(target, id!);
      AndroidUsb._byId[id] = ch;
      return ch;
    } on PlatformException catch (e) {
      throw ChannelException(e.message ?? e.code);
    }
  }

  void _lost(String why) {
    _open = false;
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
    final bytes = data is Uint8List ? data : Uint8List.fromList(data);
    // Reihenfolge einhalten: jedes Schreiben wartet auf das vorige.
    _writes = _writes.then((_) async {
      if (!_open) return;
      try {
        await AndroidUsb._m.invokeMethod('write', {'id': _id, 'data': bytes});
      } on PlatformException catch (e) {
        _lost(e.message ?? 'Schreiben fehlgeschlagen');
      }
    });
  }

  @override
  void setSignals({bool? dtr, bool? rts}) {
    if (!_open) throw const ChannelException('Verbindung geschlossen');
    _writes = _writes.then((_) async {
      try {
        await AndroidUsb._m.invokeMethod('setSignals', {'id': _id, 'dtr': dtr, 'rts': rts});
      } on PlatformException catch (e) {
        _lost(e.message ?? 'Leitungen setzen fehlgeschlagen');
      }
    });
  }

  @override
  Future<void> close() async {
    if (!_open && _in.isClosed) return;
    _open = false;
    await _writes.catchError((_) {});
    AndroidUsb._byId.remove(_id);
    try {
      await AndroidUsb._m.invokeMethod('close', {'id': _id});
    } catch (_) {}
    if (!_in.isClosed) await _in.close();
  }
}
