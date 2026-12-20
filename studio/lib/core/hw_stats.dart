// Hardware-Statistik: fragt die Firmware (ab Embo Zero 2.8.0, Eigenschaft „stats“) einmal pro Sekunde ab und
// hält die letzten Minuten als Verlauf für die Graphen.

import 'dart:async';

import 'package:flutter/foundation.dart';

import '../device/device.dart';
import '../device/rpc.dart';
import '../proto/flipper.pb.dart' show CommandStatus;

class HwSample {
  final DateTime time;
  final double? cpu0, cpu1, temp, battery, batteryMv, rssi;
  final int? heapFree, heapTotal, psramFree, psramTotal;
  const HwSample(
    this.time, {
    this.cpu0,
    this.cpu1,
    this.temp,
    this.battery,
    this.batteryMv,
    this.rssi,
    this.heapFree,
    this.heapTotal,
    this.psramFree,
    this.psramTotal,
  });

  double? get heapUsedPct => heapFree == null || heapTotal == null || heapTotal == 0 ? null : 100 * (1 - heapFree! / heapTotal!);
  double? get psramUsedPct =>
      psramFree == null || psramTotal == null || psramTotal == 0 ? null : 100 * (1 - psramFree! / psramTotal!);
}

class HwTask {
  final String name;
  final double cpu;
  final int stackFree, core;
  const HwTask(this.name, this.cpu, this.stackFree, this.core);
}

/// Werte aus der Eigenschaft „stats“ lesen (Schlüssel wie `cpu.load0`).
HwSample parseStats(Map<String, String> s, Map<String, String> power, DateTime t) {
  double? d(String k) => double.tryParse(s[k] ?? '');
  int? i(String k) => int.tryParse(s[k] ?? '');
  final batt = power['charge_level'] ?? power['charge.level'];
  final mv = power['battery_voltage'] ?? power['battery.voltage'];
  return HwSample(
    t,
    cpu0: d('cpu.load0'),
    cpu1: d('cpu.load1'),
    temp: d('temp.chip'),
    rssi: s['wifi.connected'] == '1' ? d('wifi.rssi') : null,
    battery: double.tryParse(batt ?? ''),
    // Firmware meldet mV, ältere Emulatoren/Geräte Volt
    batteryMv: switch (double.tryParse(mv ?? '')) { null => null, final v when v < 100 => v * 1000, final v => v },
    heapFree: i('heap.free'),
    heapTotal: i('heap.total'),
    psramFree: i('psram.free'),
    psramTotal: i('psram.total'),
  );
}

List<HwTask> parseTasks(Map<String, String> s) {
  final out = <HwTask>[];
  for (var n = 0; n < 32; n++) {
    final name = s['task.$n.name'];
    if (name == null) break;
    out.add(HwTask(
      name,
      double.tryParse(s['task.$n.cpu'] ?? '') ?? 0,
      int.tryParse(s['task.$n.stack'] ?? '') ?? 0,
      int.tryParse(s['task.$n.core'] ?? '') ?? -1,
    ));
  }
  return out;
}

class HwStats extends ChangeNotifier {
  /// Länge des Verlaufs (Sekunden bei einer Abfrage pro Sekunde).
  static const keep = 300;

  final history = <HwSample>[];
  Map<String, String> latest = {};
  List<HwTask> tasks = [];
  /// null = noch nicht gefragt, false = Firmware zu alt.
  bool? supported;
  String error = '';
  bool paused = false;

  Timer? _timer;
  Device? _device;
  bool _busy = false;
  int _tick = 0;
  Map<String, String> _power = {};
  /// Liefert das verbundene Gerät, wenn gerade abgefragt werden darf (keine Übertragung läuft).
  Device? Function()? source;

  bool get running => _timer != null;

  void start(Device? Function() src) {
    source = src;
    _timer ??= Timer.periodic(const Duration(seconds: 1), (_) => _poll());
    _poll();
  }

  void stop() {
    _timer?.cancel();
    _timer = null;
  }

  void clear() {
    history.clear();
    tasks = [];
    latest = {};
    supported = null;
    error = '';
    notifyListeners();
  }

  Future<void> _poll() async {
    if (_busy || paused) return;
    final d = source?.call();
    if (d == null) return;
    if (!identical(d, _device)) {
      // anderes Gerät: alten Verlauf verwerfen (nicht beim ersten Mal, da kann schon Verlauf da sein)
      if (_device != null) history.clear();
      _device = d;
      supported = null;
      _power = {};
    }
    if (supported == false) return;
    _busy = true;
    try {
      final s = await d.property('stats');
      if (_tick++ % 5 == 0) {
        try {
          _power = await d.powerInfo();
        } catch (_) {}
      }
      supported = true;
      error = '';
      latest = s;
      tasks = parseTasks(s);
      history.add(parseStats(s, _power, DateTime.now()));
      if (history.length > keep) history.removeRange(0, history.length - keep);
    } on RpcError catch (e) {
      if (e.status == CommandStatus.ERROR_INVALID_PARAMETERS) {
        supported = false;
      } else {
        error = '$e';
      }
    } catch (e) {
      error = '$e';
    } finally {
      _busy = false;
      notifyListeners();
    }
  }

  @override
  void dispose() {
    stop();
    super.dispose();
  }
}
