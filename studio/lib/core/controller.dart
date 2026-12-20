// Zentrale Steuerung: Verbindung, Aufträge mit Fortschritt, Releases, SD-Inhalt, Apps.

import 'dart:async';
import 'dart:io';
import 'dart:ui' as ui;

import 'package:flutter/foundation.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';
import 'package:url_launcher/url_launcher.dart';

import '../content/sd_content.dart';
import '../device/channel.dart';
import '../device/android_usb.dart';
import '../device/device.dart';
import '../device/device_config.dart';
import '../device/hd_screen.dart';
import '../device/network.dart';
import '../device/ports.dart';
import '../device/rpc.dart';
import '../firmware/esp_flasher.dart';
import '../firmware/image.dart';
import '../firmware/releases.dart';
import '../theme/n8_theme.dart';
import '../version.dart';
import 'hw_stats.dart';
import 'self_update.dart';
import 'settings.dart';

class Job {
  final String title;
  String text = '';
  double? progress; // null = unbestimmt
  bool cancelled = false;
  Job(this.title);
}

class LogLine {
  final DateTime time;
  final String text;
  final bool error;
  LogLine(this.text, {this.error = false}) : time = DateTime.now();
}

class AppController extends ChangeNotifier {
  final settings = AppSettings();
  Device? device;
  bool connecting = false;
  String connectStatus = '';
  bool holdConnection = false; // z. B. während des Flashens
  bool flashModeHold = false; // Gerät absichtlich im Flash-Modus: nicht automatisch verbinden
  Map<String, String> power = {};
  (int, int)? sdSpace;

  Job? job;
  final _jobQueue = <Future<void> Function()>[];
  bool _jobRunning = false;
  final log = <LogLine>[];
  final message = ValueNotifier<String?>(null);
  final frame = ValueNotifier<Uint8List?>(null);
  /// Farbbild des Displays (HD-Firmware); null bei Mono-Bild.
  final hdImage = ValueNotifier<ui.Image?>(null);
  /// Farbe des LED-Rings am Gerät (0xRRGGBB, null = aus); nur gültig, wenn [deviceLedKnown].
  int? deviceLed;
  bool deviceLedKnown = false;
  HdScreen? _hd;
  bool _hdDecoding = false, _hdDirty = false;
  /// Abgeschnittene Farbbilder (Firmware bis 2.7.0); ab zwei Mono-Bild bis zum nächsten Verbinden.
  int _hdFails = 0;
  bool _hdMono = false;
  DateTime? _hdPartialSince;
  bool streaming = false;
  /// Hardware-Statistik (Seite „Statistik“), Verlauf bleibt beim Seitenwechsel erhalten.
  final stats = HwStats();

  List<Release> releases = [];
  Release? release;
  String releasesError = '';
  bool loadingReleases = false;
  Source? _source;

  SdBundle? bundle;
  String bundleRelease = ''; // Release-Version, aus der [bundle] stammt (leer = ZIP/Ordner)
  List<AppInfo> catalog = [];
  List<AppInfo> installed = [];
  bool appsLoading = false;

  // Automatische Updates
  AppUpdate? appUpdate;
  String cardVersion = ''; // /ext/version.txt des verbundenen Geräts
  bool cardChecked = false; // cardVersion wurde gelesen (leer = noch nie abgeglichen)
  Device? _autoSyncedFor;
  Timer? _releaseTimer;

  Timer? _poll;
  // Protokolldatei (überlebt einen Absturz) und Marker für „App läuft“: Fehlt beim Start das saubere Ende,
  // meldet die App den letzten unerwarteten Abbruch und wo das Protokoll liegt.
  File? logFile;
  File? _runMarker;
  DateTime _lastFrame = DateTime.fromMillisecondsSinceEpoch(0);
  bool _restartingStream = false;

  N8Look get look => N8Look(
    presetByKey(settings.preset),
    n8Fonts.firstWhere((f) => f.key == settings.font, orElse: () => n8Fonts.first),
    scale: settings.scale,
    effects: settings.effects,
  );

  /// Android: erst nach App-Updates sehen und ggf. installieren, dann mit dem T-Embed verbinden.
  /// Solange true, verbindet sich die App nicht automatisch.
  bool startupGate = Platform.isAndroid;
  /// Art der aktuellen Verbindung: USB, WLAN oder Bluetooth.
  String connection = '';
  String startupStep = '';

  Future<void> init() async {
    await settings.load();
    await _openLog();
    if (Platform.isAndroid) {
      await AndroidUsb.init();
      AndroidUsb.changes.stream.listen((_) => _tick());
      unawaited(_startupCheck());
    } else {
      unawaited(loadReleases());
    }
    _poll = Timer.periodic(const Duration(seconds: 2), (_) => _tick());
    Future<void>.delayed(const Duration(milliseconds: 300), _tick);
    // Läuft die App lange, alle 6 Stunden nach neuen Releases sehen (GitHub erlaubt 60 Abfragen/Stunde).
    _releaseTimer = Timer.periodic(const Duration(hours: 6), (_) {
      if (job == null) unawaited(loadReleases(keepSelection: true));
    });
  }

  @override
  void dispose() {
    _poll?.cancel();
    _releaseTimer?.cancel();
    stats.dispose();
    device?.close();
    super.dispose();
  }

  void changed() => notifyListeners();

  Future<void> saveSettings() async {
    await settings.save();
    notifyListeners();
  }

  void info(String t) {
    log.add(LogLine(t));
    if (log.length > 2000) log.removeRange(0, 500);
    debugPrint(t);
    _writeLog(t);
  }

  void _writeLog(String t) {
    final f = logFile;
    if (f == null) return;
    try {
      f.writeAsStringSync('${DateTime.now().toIso8601String()} $t\n', mode: FileMode.append, flush: true);
    } catch (_) {}
  }

  Future<void> _openLog() async {
    try {
      final dir = await getApplicationSupportDirectory();
      await dir.create(recursive: true);
      final f = File(p.join(dir.path, 'port_studio.log'));
      // Klein halten: über 1 MB → alte Datei als .1 behalten, neu beginnen.
      if (f.existsSync() && f.lengthSync() > 1024 * 1024) {
        f.renameSync(p.join(dir.path, 'port_studio.log.1'));
      }
      logFile = f;
      final marker = File(p.join(dir.path, 'running'));
      final crashed = marker.existsSync();
      marker.writeAsStringSync('$pid $appVersion ${DateTime.now().toIso8601String()}');
      _runMarker = marker;
      info('$appName $appVersion gestartet (${Platform.operatingSystem}), Protokoll: ${f.path}');
      if (crashed) {
        Future<void>.delayed(const Duration(seconds: 1), () {
          say(
            '$appName wurde beim letzten Mal unerwartet beendet. Das Protokoll liegt unter ${f.path} – '
            'bitte bei einem Fehlerbericht mitschicken.',
            error: true,
          );
        });
      }
    } catch (e) {
      debugPrint('Protokolldatei: $e');
    }
  }

  /// Sauberes Ende (Fenster geschlossen, App-Update): Marker entfernen.
  void markCleanExit() {
    try {
      _runMarker?.deleteSync();
    } catch (_) {}
  }

  /// Unbehandelte Fehler ins Protokoll statt still zu verschwinden.
  void logError(Object e, StackTrace? s) => info('Unbehandelter Fehler: $e${s == null ? '' : '\n$s'}');

  void say(String t, {bool error = false}) {
    log.add(LogLine(t, error: error));
    // Meldungen auch ins Protokoll: sonst fehlten z. B. die Absturzberichte des Geräts in port_studio.log.
    _writeLog(error ? 'FEHLER: $t' : t);
    message.value = t;
    notifyListeners();
  }

  // ── Aufträge ──────────────────────────────────────────────────────
  /// Führt [fn] nacheinander mit anderen Aufträgen aus (das Gerät kann nur eins zur Zeit).
  Future<T?> run<T>(String title, Future<T> Function(Job job) fn, {bool quiet = false, bool showError = true}) {
    final c = Completer<T?>();
    _jobQueue.add(() async {
      final j = Job(title);
      if (!quiet) {
        job = j;
        notifyListeners();
      }
      try {
        c.complete(await fn(j));
      } catch (e, s) {
        info('$title fehlgeschlagen: $e\n$s');
        if (showError) say('$title: $e', error: true);
        c.complete(null);
      } finally {
        if (!quiet && job == j) job = null;
        notifyListeners();
      }
    });
    _pump();
    return c.future;
  }

  Future<void> _pump() async {
    if (_jobRunning) return;
    _jobRunning = true;
    while (_jobQueue.isNotEmpty) {
      await _jobQueue.removeAt(0)();
    }
    _jobRunning = false;
  }

  void progress(Job j, int done, int total, [String? text]) {
    j.progress = total > 0 ? (done / total).clamp(0, 1).toDouble() : null;
    if (text != null) j.text = text;
    notifyListeners();
  }

  void status(Job j, String text) {
    j.text = text;
    info(text);
    notifyListeners();
  }

  void cancelJob() {
    job?.cancelled = true;
    notifyListeners();
  }

  Future<void> _startupCheck() async {
    startupStep = 'Suche nach App-Updates …';
    notifyListeners();
    try {
      await loadReleases().timeout(const Duration(seconds: 20));
      await checkAppUpdate().timeout(const Duration(seconds: 20));
    } catch (e) {
      info('Update-Prüfung beim Start: $e');
    }
    if (appUpdate == null) {
      leaveStartupGate();
    } else {
      startupStep = '$appName ${appUpdate!.version} ist verfügbar.';
      notifyListeners();
    }
  }

  /// Ohne (weiteres) Update weiter zum Verbinden.
  void leaveStartupGate() {
    startupGate = false;
    startupStep = '';
    notifyListeners();
    _tick();
  }

  // ── Verbindung ────────────────────────────────────────────────────
  void _tick() {
    if (startupGate) return;
    _streamWatchdog();
    if (flashModeHold && job == null && findConsole() == null) flashModeHold = false; // abgesteckt
    if (device != null || connecting || holdConnection || flashModeHold || !settings.autoconnect) return;
    if (settings.manualPort.isNotEmpty || findPorts().isNotEmpty) {
      connect(quiet: true);
    } else if (settings.lastWireless.startsWith('wifi:') &&
        DateTime.now().difference(_lastWirelessTry) > const Duration(seconds: 30)) {
      // Kein USB-Gerät: das zuletzt gekoppelte T-Embed im WLAN versuchen (ohne neue Kopplung).
      _lastWirelessTry = DateTime.now();
      final host = settings.lastWireless.substring(5, settings.lastWireless.lastIndexOf(':'));
      if (settings.wifiKeys.containsKey(host)) connect(quiet: true, target: settings.lastWireless);
    }
  }

  /// Code der laufenden WLAN-Kopplung (wird auch am Gerät angezeigt), sonst leer.
  String pairCode = '';
  DateTime _lastWirelessTry = DateTime(2000);

  /// Verbindung über WLAN oder Bluetooth (wifi:host:port, ble:id) – auch aus der Gerätesuche.
  Future<void> connectWireless(String target, {bool quiet = false}) => connect(quiet: quiet, target: target);

  Future<RpcClient> _openWireless(String target) async {
    if (target.startsWith('ble:')) return openRpc(target);
    final host = target.substring(5, target.lastIndexOf(':'));
    Future<RpcClient> attempt(String? key) async {
      final (ch, newKey) = await openNetwork(
        target,
        key: key,
        appName: '$appName (${Platform.operatingSystem})',
        onCode: (c) {
          pairCode = c;
          connectStatus = 'Am T-Embed „Ja“ drücken – Code $c';
          notifyListeners();
        },
      );
      pairCode = '';
      if (newKey != null) {
        settings.wifiKeys[host] = newKey;
        await settings.save();
        info('WLAN-Kopplung mit $host gespeichert.');
      }
      return RpcClient(ch);
    }

    try {
      return await attempt(settings.wifiKeys[host]);
    } on PairingRequired {
      settings.wifiKeys.remove(host); // Gerät kennt den Schlüssel nicht mehr → neu koppeln
      return attempt(null);
    } finally {
      pairCode = '';
    }
  }

  Future<void> connect({bool quiet = false, String? target}) async {
    if (device != null || connecting) return;
    connecting = true;
    connectStatus = 'Suche Gerät …';
    notifyListeners();
    RpcClient? rpc;
    final wireless = target != null && (target.startsWith('wifi:') || target.startsWith('ble:'));
    try {
      rpc = wireless
          ? await _openWireless(target)
          : (target ?? settings.manualPort).isNotEmpty
          ? await openRpc(target ?? settings.manualPort)
          : await connectDevice(
              wake: settings.wake,
              status: (s) {
                connectStatus = s;
                notifyListeners();
              },
            );
      // Bluetooth bleibt bei 512-Byte-Paketen (Flusskontrolle des BLE-Seriell-Dienstes).
      final dev = Device(rpc, writeChunk: target != null && target.startsWith('ble:') ? 512 : chunkSize);
      await dev.deviceInfo();
      rpc.onClosed = (reason) => _lost(dev, reason);
      device = dev;
      rpc = null; // gehört jetzt dem Gerät
      connectStatus = '';
      connection = wireless ? (target.startsWith('ble:') ? 'Bluetooth' : 'WLAN') : 'USB';
      if (wireless && settings.lastWireless != target) {
        settings.lastWireless = target;
        unawaited(settings.save());
      }
      info('Verbunden: Firmware ${dev.firmwareVersion} (${dev.board})');
      if (dev.lastCrash.isNotEmpty) {
        say('Das Gerät ist vor dem letzten Start abgestürzt (${dev.resetReason}): ${dev.lastCrash}', error: true);
      } else if (dev.resetReason.isNotEmpty) {
        info('Letzter Neustart des Geräts: ${dev.resetReason}');
      }
      // Live-Bild zuerst: die Aufträge laufen nacheinander, und die App-Liste kann bei vielen Apps dauern.
      // Über Bluetooth reicht die Bandbreite nicht für das Live-Bild und den SD-Abgleich.
      final ble = connection == 'Bluetooth';
      if (settings.autostream && !ble) unawaited(startStream());
      unawaited(refreshStatus());
      unawaited(refreshInstalled());
      final r = release;
      if (settings.firmwareNotice && r != null && isNewer(r.version, dev.firmwareVersion)) {
        say(
          hasForkUpdateChannel(dev.firmwareVersion)
              ? 'Neue Firmware ${r.version} verfügbar (installiert: ${dev.firmwareVersion}) – Firmware → Update installieren.'
              : 'Firmware ${dev.firmwareVersion} holt WLAN-Updates noch vom Ursprungsprojekt. '
                    'Flasher → ${r.version} flashen stellt auf Embo Zero um.',
        );
      }
      unawaited(refreshCardVersion());
      if (!ble) unawaited(autoSync());
    } catch (e) {
      // Halb aufgebaute Verbindung schließen. Sonst blieb der Port offen, der nächste Versuch öffnete ihn
      // ein zweites Mal und beide Leser teilten sich die Bytes – danach kam weder Antwort noch Bild an.
      final r = rpc;
      if (r != null) unawaited(r.close(sendStop: false).catchError((_) {}));
      connectStatus = '$e';
      if (!quiet) say('$e', error: true);
    } finally {
      connecting = false;
      notifyListeners();
    }
  }

  void _lost(Device dev, String reason) {
    if (device != dev) return;
    device = null;
    cardVersion = '';
    cardChecked = false;
    streaming = false;
    frame.value = null;
    _resetHd();
    _hdFails = 0;
    _hdMono = false;
    sdSpace = null;
    power = {};
    installed = [];
    connectStatus = reason;
    info('Getrennt: $reason');
    notifyListeners();
  }

  Future<void> disconnect([String reason = 'Getrennt']) async {
    final dev = device;
    if (dev == null) return;
    device = null;
    streaming = false;
    frame.value = null;
    _resetHd();
    _hdFails = 0;
    _hdMono = false;
    dev.rpc.onClosed = null;
    connectStatus = reason;
    notifyListeners();
    await dev.close();
  }

  Future<void> refreshStatus() => run(
    'Status',
    (j) async {
      final d = device;
      if (d == null) return;
      try {
        sdSpace = await d.storageInfo('/ext');
      } catch (_) {
        sdSpace = null;
      }
      try {
        power = await d.powerInfo();
      } catch (_) {}
      try {
        // LED-Ring ums Drehrad: das Studio zeigt ihn in der Gerätefarbe (Firmware ab 3.0.0)
        final t = await d.readTheme();
        deviceLed = t.hasLed ? t.ledShown : null;
        deviceLedKnown = t.hasLed;
      } catch (_) {
        deviceLedKnown = false;
      }
    },
    quiet: true,
    showError: false,
  );

  /// Gerät-Auftrag: bricht mit Meldung ab, wenn nichts verbunden ist.
  Future<T?> deviceJob<T>(String title, Future<T> Function(Device d, Job j) fn, {bool quiet = false}) {
    final d = device;
    if (d == null) {
      say('Kein Gerät verbunden.', error: true);
      return Future.value(null);
    }
    return run(title, (j) => fn(d, j), quiet: quiet);
  }

  // ── Bildschirm ────────────────────────────────────────────────────
  Future<void> startStream() async {
    if (streaming || device == null) return;
    streaming = true;
    _lastFrame = DateTime.now();
    notifyListeners();
    final ok = await deviceJob('Live-Bild', (d, j) async {
      await d.screenStart(_onFrame, hd: !_hdMono);
      return true;
    }, quiet: true);
    if (ok != true) {
      streaming = false;
      notifyListeners();
    }
  }

  void _onFrame(Uint8List f) {
    if (HdScreen.isHd(f)) {
      final hd = _hd ??= HdScreen();
      if (!hd.apply(f)) {
        // Abgeschnittenes Farbbild: so schickt es Firmware bis 2.7.0 (106 KB in einem 64-KB-Feld).
        if (++_hdFails >= 2 && !_hdMono) unawaited(_monoFallback());
        return;
      }
      // Erst ein vollständiges Bild zählt: fehlt ein Streifen, fordert der Wächter das ganze Bild neu an.
      if (!hd.complete) {
        _hdPartialSince ??= DateTime.now();
        return;
      }
      _hdPartialSince = null;
      _lastFrame = DateTime.now();
      if (frame.value != HdScreen.marker) frame.value = HdScreen.marker;
      _hdDirty = true;
      _hdDecode();
      return;
    }
    _lastFrame = DateTime.now();
    _resetHd();
    if (!listEquals(frame.value, f)) frame.value = f; // gleiches Bild nicht neu zeichnen
  }

  /// Farbbild in ein ui.Image wandeln; kommen Teilbilder schneller, als gewandelt wird, wird nur das letzte gezeigt.
  void _hdDecode() {
    final hd = _hd;
    if (_hdDecoding || !_hdDirty || hd == null) return;
    _hdDecoding = true;
    _hdDirty = false;
    ui.decodeImageFromPixels(Uint8List.fromList(hd.rgba), HdScreen.width, HdScreen.height, ui.PixelFormat.rgba8888,
        (img) {
      _hdDecoding = false;
      if (_hd != hd) {
        img.dispose();
        return;
      }
      final old = hdImage.value;
      hdImage.value = img;
      old?.dispose();
      _hdDecode();
    });
  }

  void _resetHd() {
    _hdPartialSince = null;
    if (_hd == null && hdImage.value == null) return;
    _hd = null;
    _hdDirty = false;
    final old = hdImage.value;
    hdImage.value = null;
    old?.dispose();
  }

  /// Kommt länger kein Bild, Stream neu anfordern. Die Firmware baut die RPC-Sitzung nach einem Fehler neu auf,
  /// dann läuft der Stream dort nicht mehr. Bei unverändertem Bild schickt sie nichts – ein erneutes Starten ist
  /// harmlos (ALREADY_STARTED).
  void _streamWatchdog() {
    if (!streaming || device == null || _restartingStream || job != null) return;
    final now = DateTime.now();
    // Kein Bild seit 6 s – oder seit 3 s nur Teile eines Farbbilds (ein Streifen ging verloren):
    // Stream erneut anfordern, die Firmware schickt dann das ganze Bild noch einmal.
    final partial = _hdPartialSince != null && now.difference(_hdPartialSince!) > const Duration(seconds: 3);
    if (!partial && now.difference(_lastFrame) < const Duration(seconds: 6)) return;
    _restartingStream = true;
    _lastFrame = now;
    _hdPartialSince = null;
    run(
      'Live-Bild',
      (j) async {
        final d = device;
        if (d != null && streaming) await d.screenStart(_onFrame, hd: !_hdMono);
      },
      quiet: true,
      showError: false,
    ).whenComplete(() => _restartingStream = false);
  }

  /// Firmware bis 2.7.0: Farbbild abschalten und das klassische 128x64-Bild holen (bis zum nächsten Verbinden).
  Future<void> _monoFallback() async {
    _hdMono = true;
    info('Farbbild kommt abgeschnitten an (Firmware vor 2.8.0) – Live-Bild in 128x64.');
    await run(
      'Live-Bild',
      (j) async {
        final d = device;
        if (d == null || !streaming) return;
        await d.screenStop();
        _resetHd();
        await d.screenStart(_onFrame, hd: false);
      },
      quiet: true,
      showError: false,
    );
  }

  Future<void> stopStream() async {
    if (!streaming) return;
    streaming = false;
    notifyListeners();
    await deviceJob('Live-Bild', (d, j) => d.screenStop(), quiet: true);
  }

  Future<void> press(String key, {bool long = false}) =>
      deviceJob('Taste', (d, j) => d.sendInput(key, long: long), quiet: true);

  // ── Releases / SD-Inhalt ──────────────────────────────────────────
  Future<void> loadReleases({bool keepSelection = false}) async {
    loadingReleases = true;
    releasesError = '';
    notifyListeners();
    try {
      _source = Source.parse(settings.source);
      final all = await _source!.releases();
      final selected = release?.version;
      final newest = releases.firstOrNull?.version;
      releases = all.where((r) => settings.prerelease || !r.prerelease).toList();
      // Eigene Auswahl behalten – außer es ist inzwischen ein neueres Release erschienen.
      final keep = keepSelection && releases.firstOrNull?.version == newest;
      release = (keep ? releases.where((r) => r.version == selected).firstOrNull : null) ?? releases.firstOrNull;
      // Katalog laden bzw. auf das neueste Release nachziehen (nicht, wenn eine eigene ZIP geladen ist).
      final r = release;
      if (r != null &&
          settings.autoCatalog &&
          r.has(fSdcard) &&
          (bundle == null || (bundleRelease.isNotEmpty && bundleRelease != r.version))) {
        unawaited(loadBundle());
      }
      unawaited(checkAppUpdate());
    } catch (e) {
      releases = [];
      release = null;
      releasesError = '$e';
      info('Releases: $e');
    } finally {
      loadingReleases = false;
      notifyListeners();
    }
  }

  void selectRelease(Release r) {
    release = r;
    notifyListeners();
  }

  Future<Uint8List> fetch(String name, Job j, {Release? from}) {
    final r = from ?? release ?? (throw const SourceError('Kein Release geladen'));
    return (_source ?? Source.parse(settings.source)).fetch(
      r,
      name,
      progress: (d, t) => progress(j, d, t, 'Lade $name …'),
    );
  }

  /// SD-Inhalt laden: aus dem Release (path == null), einer .zip oder einem Ordner.
  Future<void> loadBundle([String? path]) async {
    var from = '';
    final b = await run('SD-Inhalt laden', (j) async {
      if (path != null) return SdBundle.load(path);
      final r = release ?? (throw const SourceError('Kein Release geladen – Quelle in den Einstellungen prüfen'));
      if (!r.has(fSdcard)) throw SourceError('Release ${r.version} enthält keine sdcard.zip');
      from = r.version;
      return SdBundle.fromZip(await fetch(fSdcard, j), 'sdcard.zip (${r.version})');
    });
    if (b == null) return;
    bundle = b;
    bundleRelease = from;
    appsLoading = true;
    notifyListeners();
    await Future<void>.delayed(Duration.zero);
    catalog = b.apps();
    appsLoading = false;
    info('App-Katalog: ${catalog.length} Apps aus ${b.label}');
    notifyListeners();
    unawaited(autoSync());
  }

  // ── Automatische Updates ───────────────────────────────────────────
  /// SD-Karte inkl. Apps auf den Stand des Releases bringen – einmal pro Verbindung, nur mit dem
  /// SD-Inhalt eines Releases und nur, wenn die Firmware nicht älter ist als dieses Release (neue Apps
  /// brauchen die passende Firmware-API). Arbeitet wie das WLAN-Update des Geräts (files.txt-Delta).
  Future<void> autoSync({bool force = false}) async {
    final dev = device, b = bundle;
    if (dev == null || b == null || bundleRelease.isEmpty) return;
    if (!force && (!settings.autoSync || _autoSyncedFor == dev)) return;
    if (isNewer(bundleRelease, dev.firmwareVersion)) {
      info('SD-Abgleich wartet: Firmware ${dev.firmwareVersion} ist älter als das Release $bundleRelease.');
      return;
    }
    _autoSyncedFor = dev;
    final n = await deviceJob('SD-Karte aktualisieren', (d, j) async {
      status(j, 'Lese Stand der Karte …');
      final (ver, manifest) = await readCardState(d);
      cardVersion = ver;
      cardChecked = true;
      if (!force && ver == b.version && ver.isNotEmpty) {
        info('SD-Karte ist auf dem Stand $ver.');
        return 0;
      }
      final plan = await planSync(
        d,
        b,
        cardManifest: manifest,
        status: (s) => status(j, s),
        cancelled: () => j.cancelled,
      );
      if (j.cancelled) return 0;
      final count = await applySync(
        d,
        b,
        plan,
        progress: (a, t, path) => progress(j, a, t, path),
        cancelled: () => j.cancelled,
      );
      if (!j.cancelled && b.version.isNotEmpty) cardVersion = b.version;
      return count;
    });
    if (n != null && n > 0) {
      say('SD-Karte aktualisiert: $n Datei(en) aus Release $bundleRelease.');
      await refreshInstalled();
      await refreshStatus();
    } else {
      notifyListeners();
    }
  }

  /// Liest den Stand der SD-Karte (/ext/version.txt) für die Anzeige.
  Future<void> refreshCardVersion() async {
    final v = await deviceJob('Stand der Karte', (d, j) async => (await readCardState(d)).$1, quiet: true);
    if (v != null) {
      cardVersion = v;
      cardChecked = true;
      notifyListeners();
    }
  }

  /// Nach einer neueren Version von Embo Zero Studio sehen (nur bei GitHub-Quellen).
  Future<void> checkAppUpdate() async {
    final src = _source;
    if (!settings.appUpdates || src is! GitHubSource) return;
    try {
      final u = await findAppUpdate(releases, (r) async => String.fromCharCodes(await src.fetch(r, fStudioVersion)));
      appUpdate = (u != null && u.version != settings.skippedAppVersion) ? u : null;
      if (appUpdate != null) info('$appName ${appUpdate!.version} verfügbar (installiert: $appVersion).');
      notifyListeners();
    } catch (e) {
      info('App-Update-Prüfung: $e');
    }
  }

  Future<void> skipAppUpdate() async {
    final u = appUpdate;
    if (u == null) return;
    settings.skippedAppVersion = u.version;
    appUpdate = null;
    await saveSettings();
  }

  String releasePage(Release r) {
    final src = _source;
    final repo = src is GitHubSource ? src.repo : appRepo;
    return 'https://github.com/$repo/releases/tag/v${r.version}';
  }

  /// Lädt das App-Paket, prüft es, ersetzt die Programmdateien über ein Hilfsskript und startet neu.
  Future<void> installAppUpdate() async {
    final u = appUpdate;
    if (u == null) return;
    if (Platform.isAndroid) return _installAndroidUpdate(u);
    final target = installTarget();
    if (!canWrite(p.dirname(target)) || !canWrite(target)) {
      say(
        'Keine Schreibrechte für $target – bitte das neue Paket von der Release-Seite installieren '
        '(Linux: sudo ./install.sh).',
        error: true,
      );
      await launchUrl(Uri.parse(releasePage(u.release)));
      return;
    }
    final ok = await run('$appName ${u.version}', (j) async {
      final data = await fetch(u.asset, j, from: u.release);
      status(j, 'Entpacke …');
      final work = await Directory(p.join((await getTemporaryDirectory()).path, 'port-studio-update-${u.version}'))
          .create(recursive: true);
      final archive = File(p.join(work.path, u.asset));
      await archive.writeAsBytes(data);
      final out = p.join(work.path, 'neu');
      await extractPackage(archive.path, out);
      final root = packageRoot(out);
      final (cmd, args) = await writeUpdater(newRoot: root, target: target, pid: pid, workDir: work.path);
      await Process.start(cmd, args, mode: ProcessStartMode.detached);
      return true;
    });
    if (ok != true) return;
    info('Update auf ${u.version} vorbereitet – App startet neu.');
    await disconnect('App-Update');
    await Future<void>.delayed(const Duration(milliseconds: 300));
    markCleanExit();
    exit(0);
  }

  Future<void> _installAndroidUpdate(AppUpdate u) async {
    if (!await AndroidUsb.canInstallApks()) {
      say('Bitte „Apps aus dieser Quelle installieren“ für $appName erlauben und dann erneut tippen.');
      await AndroidUsb.openInstallSettings();
      return;
    }
    await run('$appName ${u.version}', (j) async {
      final data = await fetch(u.asset, j, from: u.release); // prüft die SHA-256 aus dem Release
      final dir = await Directory(p.join((await getTemporaryDirectory()).path, 'updates')).create(recursive: true);
      final apk = File(p.join(dir.path, u.asset));
      await apk.writeAsBytes(data, flush: true);
      status(j, 'Starte Installation …');
      await AndroidUsb.installApk(apk.path);
      return true;
    });
  }

  /// [md5]: Prüfsummen vom Gerät rechnen lassen (genau, aber bei vielen Apps langsam). Ohne wird über die
  /// Dateigröße verglichen.
  Future<void> refreshInstalled({bool md5 = false}) async {
    final l = await deviceJob('Installierte Apps', (d, j) => installedApps(d, withMd5: md5), quiet: true);
    if (l != null) {
      installed = l;
      notifyListeners();
    }
  }

  // ── Firmware ──────────────────────────────────────────────────────
  Future<bool> otaUpdate(Uint8List image) async {
    final ok = await deviceJob('Firmware-Update', (d, j) async {
      final img = checkFirmware(image);
      if (!d.hasOta) {
        throw const ImageError('Das Gerät hat noch das alte Partitionslayout – bitte einmal „Komplett flashen“.');
      }
      status(j, 'Lade Firmware ${img.version} auf die SD-Karte …');
      await d.startOtaUpdate(image, progress: (a, b) => progress(j, a, b, 'Upload furi_esp32.bin'));
      return true;
    });
    if (ok == true) {
      await disconnect('Update läuft auf dem Gerät …');
      say('Update gestartet – das Gerät flasht sich selbst und startet neu.');
    }
    return ok == true;
  }

  /// Kein verbundenes Gerät, aber die RPC-Bridge (0483:5740) ist da, z. B. weil die App gerade nicht verbunden
  /// war: kurz eine RPC-Sitzung öffnen und daraus in den Download-Modus neu starten. Ohne das meldete das Flashen
  /// „Kein Gerät gefunden“, obwohl der T-Embed angesteckt war und lief.
  Future<bool> _dfuViaBridge(Job j) async {
    final bridge = findBridge();
    if (bridge == null) return false;
    status(j, 'Gerät über ${bridge.path} in den Download-Modus schicken …');
    RpcClient? rpc;
    try {
      rpc = await connectDevice(wait: const Duration(seconds: 6), wake: false);
      Device(rpc).reboot('dfu');
      await Future<void>.delayed(const Duration(milliseconds: 300));
      await rpc.close(sendStop: false);
      info('DFU-Neustart über die Bridge ${bridge.path} angefordert');
      return true;
    } catch (e) {
      info('DFU über die Bridge fehlgeschlagen: $e');
      try {
        await rpc?.close(sendStop: false);
      } catch (_) {}
      return false;
    }
  }

  /// Wartet auf den Download-Port (ROM: 303a:1001 über USJ oder 303a:0009 über USB-OTG).
  Future<FoundPort?> _waitForConsole(Duration max) async {
    final end = DateTime.now().add(max);
    FoundPort? c;
    while ((c = findConsole()) == null) {
      if (DateTime.now().isAfter(end)) return null;
      await Future<void>.delayed(const Duration(milliseconds: 300));
    }
    return c;
  }

  /// T-Embed ohne BOOT-Taste in den Flash-(Download-)Modus schicken.
  /// Verbunden: per RPC-Neustart (DFU). Sonst über die USB-Konsole mit der Reset-Sequenz von esptool (DTR/RTS).
  Future<bool> resetToFlashMode() async {
    holdConnection = true;
    final dev = device;
    if (dev != null) {
      dev.rpc.onClosed = null;
      device = null;
      streaming = false;
      frame.value = null;
      _resetHd();
      _hdFails = 0;
      _hdMono = false;
      notifyListeners();
    }
    final ok = await run('Reset in den Flash-Modus', (j) async {
      if (dev != null) {
        status(j, 'Gerät startet in den Flash-Modus …');
        dev.reboot('dfu');
        await dev.rpc.close(sendStop: false);
      } else if (findConsole() == null && await _dfuViaBridge(j)) {
        // über die Bridge neu gestartet – unten auf den ROM-Port warten
      } else {
        final console = findConsole();
        if (console == null) {
          throw const FlashError('Kein T-Embed am USB gefunden. Gerät anschließen und erneut versuchen.');
        }
        status(j, 'Reset über ${console.path} …');
        final ch = await ByteChannel.open(console.path, dtr: false, rts: false);
        final f = EspRomFlasher(ch);
        try {
          await f.resetIntoBootloader();
        } on ChannelException {
          // Port meldet sich beim Reset neu an – erwartet.
        } finally {
          await f.dispose();
          await ch.close();
        }
      }
      // Warten, bis der Download-Port da ist und der ROM-Bootloader antwortet. Unter Linux prüft ModemManager
      // neue ttyACM-Ports einige Sekunden lang – daher großzügig warten und mehrfach synchronisieren.
      final end = DateTime.now().add(const Duration(seconds: 30));
      await Future<void>.delayed(const Duration(milliseconds: 800));
      while (DateTime.now().isBefore(end)) {
        final c = findConsole();
        if (c != null) {
          await Future<void>.delayed(const Duration(milliseconds: 500));
          final ch = await ByteChannel.open(c.path, dtr: false, rts: false);
          final f = EspRomFlasher(ch);
          try {
            await f.connect(allowReset: false);
            info('T-Embed im Flash-Modus an ${c.path}');
            return true;
          } catch (_) {
            // noch nicht bereit
          } finally {
            await f.dispose();
            await ch.close();
          }
        }
        await Future<void>.delayed(const Duration(milliseconds: 500));
      }
      throw const FlashError(
        'Der Bootloader antwortet nicht. BOOT-Taste halten, USB einstecken, loslassen – oder erneut versuchen.',
      );
    });
    notifyListeners();
    holdConnection = false;
    flashModeHold = ok == true;
    if (ok == true) say('T-Embed ist im Flash-Modus. Jetzt flashen – oder „Normal starten“.');
    return ok == true;
  }

  /// Aus dem Flash-Modus normal starten (Reset per RTC-Watchdog, wie am Ende des Flashens).
  Future<bool> resetToFirmware() async {
    final ok = await run('Normal starten', (j) async {
      final console = findConsole();
      if (console == null) throw const FlashError('Kein T-Embed im Flash-Modus gefunden.');
      final ch = await ByteChannel.open(console.path, dtr: false, rts: false);
      final f = EspRomFlasher(ch);
      try {
        // Erst mit dem ROM verbinden: der Neustart läuft per RTC-Watchdog (Registerzugriff), ein RTS-Reset
        // würde den T-Embed wieder im Download-Modus starten.
        try {
          await f.connect(allowReset: false);
        } on FlashError {
          // ROM antwortet nicht – hardReset() fällt auf RTS zurück
        }
        await f.hardReset();
      } finally {
        await f.dispose();
        await ch.close();
      }
      return true;
    });
    flashModeHold = false;
    notifyListeners();
    if (ok == true) say('T-Embed startet neu – die App verbindet sich gleich wieder.');
    return ok == true;
  }

  /// Neuestes Release mit allen Dateien für den Komplett-Flash (Bootloader, Partitionen, Firmware).
  Release? get latestFlashable => releases.where((r) => r.canFullFlash).firstOrNull;

  /// Komplett-Flash eines Releases aus der eingestellten Quelle (Standard: der Fork).
  Future<bool> flashRelease(Release r) {
    final src = Source.parse(settings.source);
    return fullFlash((j) async {
      Future<Uint8List> get(String n) => src.fetch(r, n, progress: (a, b) => progress(j, a, b, 'Lade $n …'));
      return (await get(fBootloader), await get(fPartitions), await get(fFirmware));
    });
  }

  /// Komplett-Flash (Bootloader + Partitionen + Firmware) über den ROM-Bootloader.
  Future<bool> fullFlash(Future<(Uint8List, Uint8List, Uint8List)> Function(Job j) load) async {
    holdConnection = true;
    flashModeHold = false;
    final dev = device;
    if (dev != null) {
      dev.rpc.onClosed = null;
      device = null;
      streaming = false;
      frame.value = null;
      _resetHd();
      _hdFails = 0;
      _hdMono = false;
      notifyListeners();
    }
    final ok = await run('Komplett flashen', (j) async {
      final (boot, parts, fw) = await load(j);
      final plan = planFullFlash(boot, parts, fw);
      var console = findConsole();
      var fromDfu = false;
      if (console == null) {
        if (dev != null) {
          status(j, 'Gerät startet in den Download-Modus …');
          dev.reboot('dfu');
          await dev.rpc.close(sendStop: false);
        } else if (!await _dfuViaBridge(j)) {
          throw const FlashError('Kein Gerät gefunden. USB-Kabel prüfen – oder BOOT-Taste halten und einstecken.');
        }
        fromDfu = true;
        console = await _waitForConsole(const Duration(seconds: 30));
        if (console == null) {
          throw const FlashError('Kein Download-Port erschienen. BOOT halten, einstecken und erneut versuchen.');
        }
        await Future<void>.delayed(const Duration(milliseconds: 600));
      } else if (dev != null) {
        await dev.rpc.close(sendStop: false);
      }
      // Der Reset in den Download-Modus kann den USB-Port neu anmelden lassen (alter Port weg, neuer kommt).
      // Dann einmal auf den neuen Port warten und ohne weiteren Reset erneut verbinden.
      for (var attempt = 0;; attempt++) {
        status(j, 'Flashe über ${console!.path} …');
        final ch = await ByteChannel.open(console.path, dtr: false, rts: false);
        final f = EspRomFlasher(ch, status: (s) => status(j, s));
        try {
          await f.flash(
            plan,
            flashSize: flashSizeFromHeader(boot),
            progress: (a, b) => progress(j, a, b),
            allowReset: attempt == 0,
          );
          break;
        } catch (e) {
          final lost = !ch.isOpen || e is ChannelException || '$e'.contains('Verbindung verloren');
          if (attempt > 0 || !lost) rethrow;
          info('Port während des Resets verloren ($e) – warte auf den Download-Port …');
        } finally {
          await f.dispose();
          await ch.close();
        }
        final end = DateTime.now().add(const Duration(seconds: 15));
        await Future<void>.delayed(const Duration(milliseconds: 800));
        while ((console = findConsole()) == null) {
          if (DateTime.now().isAfter(end)) {
            throw const FlashError('Download-Port nach dem Reset verschwunden. BOOT halten, einstecken, erneut flashen.');
          }
          await Future<void>.delayed(const Duration(milliseconds: 300));
        }
        await Future<void>.delayed(const Duration(milliseconds: 600));
      }
      info('Komplett-Flash fertig${fromDfu ? ' (über DFU-Neustart)' : ''}');
      return true;
    });
    holdConnection = false;
    notifyListeners();
    if (ok == true) say('Flashen abgeschlossen – das Gerät startet neu.');
    return ok == true;
  }
}
