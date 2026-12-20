// SD-Karten-Inhalt (sdcard.zip / sdcard-Ordner), Abgleich mit der Karte und FAP-Apps.

import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:archive/archive.dart';
import 'package:crypto/crypto.dart' as crypto;
import 'package:path/path.dart' as p;

import '../device/device.dart';
import '../device/device_config.dart';

const sdRoot = '/ext';
const appsDir = 'apps';
// Stand der Karte – dieselben Dateien wie beim WLAN-Update auf dem Gerät (wlan_sd_update.c).
const sdVersionFile = 'version.txt';
const sdManifestFile = 'files.txt';
const _skip = {'.DS_Store', 'Thumbs.db'};

class BundleFile {
  final String path; // relativ, mit "/"
  final int size;
  final Uint8List Function() _load;
  String? _md5, _sha256;
  BundleFile(this.path, this.size, this._load);
  Uint8List data() => _load();
  String get md5 => _md5 ??= md5Hex(data());
  String get sha256 => _sha256 ??= crypto.sha256.convert(data()).toString();
}

/// files.txt: eine Zeile `sha256 größe pfad` pro Datei (buildSD.py). Ergebnis: Pfad → sha256.
Map<String, String> parseManifest(String text) {
  final out = <String, String>{};
  for (final line in const LineSplitter().convert(text)) {
    final m = RegExp(r'^([0-9a-fA-F]{64}) (\d+) (.+)$').firstMatch(line.trimRight());
    if (m != null) out[m.group(3)!] = m.group(1)!.toLowerCase();
  }
  return out;
}

class SdBundle {
  final Map<String, BundleFile> files;
  final String label;
  SdBundle(Iterable<BundleFile> f, this.label) : files = {for (final x in f) x.path: x};

  static SdBundle fromZip(Uint8List data, [String label = 'sdcard.zip']) {
    final arc = ZipDecoder().decodeBytes(data);
    final entries = arc.files
        .where((f) => f.isFile && !_skip.contains(pp.basename(f.name)) && !f.name.startsWith('__MACOSX/'))
        .toList();
    // Häufiger Fehler: alles steckt in einem Ordner „sdcard/“ → Präfix abschneiden
    var prefix = '';
    final tops = entries.map((f) => f.name.split('/').first).toSet();
    if (tops.length == 1 && entries.every((f) => f.name.contains('/'))) prefix = '${tops.first}/';
    return SdBundle(
      entries.map((f) => BundleFile(f.name.substring(prefix.length), f.size, () => f.readBytes() ?? Uint8List(0))),
      label,
    );
  }

  static SdBundle fromDir(String root, [String? label]) {
    final files = <BundleFile>[];
    for (final e in Directory(root).listSync(recursive: true, followLinks: false)) {
      if (e is! File || _skip.contains(p.basename(e.path))) continue;
      final rel = p.relative(e.path, from: root).replaceAll(r'\', '/');
      files.add(BundleFile(rel, e.lengthSync(), e.readAsBytesSync));
    }
    files.sort((a, b) => a.path.compareTo(b.path));
    return SdBundle(files, label ?? root);
  }

  static Future<SdBundle> load(String path) async => await FileSystemEntity.isDirectory(path)
      ? fromDir(path)
      : fromZip(await File(path).readAsBytes(), p.basename(path));

  int get totalSize => files.values.fold(0, (s, f) => s + f.size);

  /// Version des Inhalts (version.txt im Bundle), leer wenn unbekannt.
  String get version {
    final f = files[sdVersionFile];
    return f == null ? '' : utf8.decode(f.data(), allowMalformed: true).trim();
  }

  /// Prüfsummen aus files.txt (falls vorhanden), sonst selbst berechnet.
  Map<String, String> get manifest => _manifest ??= () {
    final f = files[sdManifestFile];
    final m = f == null ? <String, String>{} : parseManifest(utf8.decode(f.data(), allowMalformed: true));
    return {
      for (final x in files.values)
        if (x.path != sdManifestFile) x.path: m[x.path] ?? x.sha256,
    };
  }();
  Map<String, String>? _manifest;

  List<AppInfo> apps() =>
      [
        for (final f in files.values)
          if (f.path.startsWith('$appsDir/') && f.path.endsWith('.fap')) AppInfo.fromBytes(f.data(), f.path),
      ]..sort(
        (a, b) => (
          a.category.toLowerCase(),
          a.name.toLowerCase(),
        ).toString().compareTo((b.category.toLowerCase(), b.name.toLowerCase()).toString()),
      );

  /// Zugehörige Daten einer App (`apps_assets/<appid>/…`).
  List<BundleFile> assetsFor(String appid) =>
      files.values.where((f) => f.path.startsWith('apps_assets/$appid/')).toList();
}

class SyncItem {
  final String path, reason;
  final int size;
  const SyncItem(this.path, this.reason, this.size);
}

/// Stand der Karte: Inhalt von /ext/version.txt und /ext/files.txt (vom letzten vollständigen Abgleich,
/// egal ob aus der App oder per WLAN-Update auf dem Gerät).
Future<(String version, Map<String, String> manifest)> readCardState(Device dev) async {
  Future<String> text(String name) async {
    try {
      if (await dev.stat(pp.join(sdRoot, name)) == null) return '';
      return utf8.decode(await dev.read(pp.join(sdRoot, name)), allowMalformed: true);
    } catch (_) {
      return '';
    }
  }

  return ((await text(sdVersionFile)).trim(), parseManifest(await text(sdManifestFile)));
}

/// Vergleicht das Bundle mit der Karte (ein Listing pro Ordner).
///
/// Mit [cardManifest] (files.txt der Karte) arbeitet der Abgleich wie das WLAN-Update des Geräts:
/// Dateien, die sich im Release seit dem letzten Abgleich nicht geändert haben, bleiben unangetastet –
/// auch wenn man sie auf der Karte selbst bearbeitet hat. Neue und im Release geänderte Dateien werden
/// übertragen, fehlende immer. Ohne Manifest entscheidet die Dateigröße (bzw. MD5).
Future<List<SyncItem>> planSync(
  Device dev,
  SdBundle b, {
  bool verifyMd5 = false,
  Map<String, String>? cardManifest,
  void Function(String)? status,
  bool Function()? cancelled,
}) async {
  final useManifest = cardManifest != null && cardManifest.isNotEmpty;
  final want = useManifest ? b.manifest : const <String, String>{};
  final byDir = <String, List<BundleFile>>{};
  for (final f in b.files.values) {
    byDir.putIfAbsent(pp.dirname(f.path), () => []).add(f);
  }
  final plan = <SyncItem>[];
  for (final rel in byDir.keys.toList()..sort()) {
    if (cancelled?.call() ?? false) break;
    final remote = rel == '.' ? sdRoot : pp.join(sdRoot, rel);
    status?.call('Prüfe $remote');
    Map<String, Entry> listing;
    try {
      listing = {
        for (final e in await dev.list(remote, md5: verifyMd5))
          if (!e.isDir) e.name: e,
      };
    } catch (_) {
      listing = {};
    }
    for (final f in byDir[rel]!..sort((a, c) => a.path.compareTo(c.path))) {
      if (_isMeta(f.path)) continue; // Stand der Karte – schreibt applySync zum Schluss
      final r = listing[pp.basename(f.path)];
      if (r == null) {
        plan.add(SyncItem(f.path, 'neu', f.size));
      } else if (useManifest) {
        final before = cardManifest[f.path];
        if (before == null || before != want[f.path]) plan.add(SyncItem(f.path, 'geändert', f.size));
      } else if (r.size != f.size || (verifyMd5 && r.md5.isNotEmpty && r.md5 != f.md5)) {
        plan.add(SyncItem(f.path, 'geändert', f.size));
      }
    }
  }
  return plan;
}

bool _isMeta(String path) => path == sdVersionFile || path == sdManifestFile;

/// Überträgt [plan]. Ist alles durchgelaufen, schreibt die Funktion zum Schluss files.txt und version.txt
/// des Bundles – so gilt die Karte erst als aktuell, wenn wirklich alle Dateien angekommen sind (ein
/// Abbruch mittendrin wird beim nächsten Mal nachgeholt, auch vom WLAN-Update des Geräts).
Future<int> applySync(
  Device dev,
  SdBundle b,
  List<SyncItem> plan, {
  void Function(int done, int total, String path)? progress,
  bool Function()? cancelled,
}) async {
  final total = plan.fold<int>(0, (s, i) => s + i.size);
  var done = 0, count = 0;
  final made = <String>{};
  var complete = true;
  var ledAt = DateTime.fromMillisecondsSinceEpoch(0);
  for (final item in plan) {
    if (cancelled?.call() ?? false) {
      complete = false;
      break;
    }
    if (_isMeta(item.path)) continue;
    final remote = pp.join(sdRoot, item.path);
    final d = pp.dirname(remote);
    if (made.add(d)) await dev.makedirs(d);
    final base = done;
    // Gesamtfortschritt auf dem LED-Ring des Geräts (höchstens einmal pro Sekunde)
    if (total > 0 && DateTime.now().difference(ledAt) > const Duration(seconds: 1)) {
      ledAt = DateTime.now();
      await dev.ledProgress(done * 100 ~/ total);
    }
    await dev.write(remote, b.files[item.path]!.data(), progress: (c, _) => progress?.call(base + c, total, item.path));
    done += item.size;
    count++;
  }
  await dev.ledProgress(-1);
  if (complete) {
    for (final name in [sdManifestFile, sdVersionFile]) {
      final f = b.files[name];
      if (f != null) await dev.write(pp.join(sdRoot, name), f.data());
    }
  }
  return count;
}

// ── FAP-Metadaten ──────────────────────────────────────────────────────────
const _fapMagic = 0x52474448;

class AppInfo {
  final String path; // relativ zu /ext, z. B. apps/Games/snake.fap
  final String name;
  final int size, appVersion;
  final String api, md5;
  final List<List<bool>>? icon; // 10×10
  const AppInfo(this.path, this.name, {this.size = 0, this.appVersion = 0, this.api = '', this.md5 = '', this.icon});

  String get appid => pp.basenameWithoutExtension(path);
  String get category {
    final parts = path.split('/');
    return parts.length > 2 ? parts.sublist(1, parts.length - 1).join('/') : 'Sonstige';
  }

  String get remotePath => pp.join(sdRoot, path);

  static AppInfo fromBytes(Uint8List data, String path) {
    final m = readFapManifest(data);
    return AppInfo(
      path,
      (m['name'] as String?) ?? pp.basenameWithoutExtension(path),
      size: data.length,
      appVersion: (m['app_version'] as int?) ?? 0,
      api: (m['api'] as String?) ?? '',
      md5: md5Hex(data),
      icon: m['icon'] as List<List<bool>>?,
    );
  }
}

Uint8List? _elfSection(Uint8List d, String wanted) {
  if (d.length < 52 || d[0] != 0x7F || d[1] != 0x45 || d[2] != 0x4C || d[3] != 0x46 || d[4] != 1) return null;
  final e = d[5] == 1 ? Endian.little : Endian.big;
  final bd = ByteData.sublistView(d);
  final shoff = bd.getUint32(0x20, e);
  final shentsize = bd.getUint16(0x2E, e), shnum = bd.getUint16(0x30, e), shstrndx = bd.getUint16(0x32, e);
  if (shoff == 0 || shstrndx >= shnum) return null;
  int sh(int i, int field) => bd.getUint32(shoff + i * shentsize + field * 4, e);
  final strOff = sh(shstrndx, 4);
  for (var i = 0; i < shnum; i++) {
    final nameOff = strOff + sh(i, 0);
    var end = nameOff;
    while (end < d.length && d[end] != 0) {
      end++;
    }
    if (latin1.decode(d.sublist(nameOff, end)) == wanted) {
      final off = sh(i, 4), size = sh(i, 5);
      return Uint8List.sublistView(d, off, off + size);
    }
  }
  return null;
}

Map<String, Object> readFapManifest(Uint8List data) {
  Uint8List? sec;
  try {
    sec = _elfSection(data, '.fapmeta');
  } catch (_) {}
  if (sec == null || sec.length < 52) return {};
  final bd = ByteData.sublistView(sec);
  if (bd.getUint32(0, Endian.little) != _fapMagic) return {};
  final nameRaw = sec.sublist(20, 52);
  final z = nameRaw.indexOf(0);
  final out = <String, Object>{
    'name': utf8.decode(z >= 0 ? nameRaw.sublist(0, z) : nameRaw, allowMalformed: true),
    'app_version': bd.getUint32(16, Endian.little),
    'api': '${bd.getUint16(10, Endian.little)}.${bd.getUint16(8, Endian.little)}',
  };
  if (sec.length > 53 && sec[52] != 0) {
    final icon = decodeIcon(sec.sublist(53, sec.length < 85 ? sec.length : 85));
    if (icon != null) out['icon'] = icon;
  }
  return out;
}

/// Flipper-Icon: 1 Byte Kopf (0 = unkomprimiert), dann XBM (LSB zuerst, Zeilen auf Byte gerundet).
List<List<bool>>? decodeIcon(List<int> raw, {int w = 10, int h = 10}) {
  if (raw.isEmpty || raw[0] != 0) return null;
  final stride = (w + 7) ~/ 8;
  if (raw.length - 1 < stride * h) return null;
  return [
    for (var y = 0; y < h; y++) [for (var x = 0; x < w; x++) (raw[1 + y * stride + x ~/ 8] >> (x % 8)) & 1 == 1],
  ];
}

/// Alle .fap unter /ext/apps.
Future<List<AppInfo>> installedApps(Device dev, {bool withMd5 = false}) async {
  final out = <AppInfo>[];
  try {
    // Ein Listing pro Ordner (mit MD5 nur auf Wunsch – das rechnet das Gerät für jede Datei aus).
    await for (final (dir, _, files) in dev.walk(pp.join(sdRoot, appsDir), md5: withMd5)) {
      for (final f in files.where((f) => f.name.endsWith('.fap'))) {
        out.add(
          AppInfo(
            pp.relative(pp.join(dir, f.name), from: sdRoot),
            pp.basenameWithoutExtension(f.name),
            size: f.size,
            md5: f.md5,
          ),
        );
      }
    }
  } catch (_) {
    return [];
  }
  return out;
}

Future<void> installApp(
  Device dev,
  Uint8List data,
  String relPath, {
  Iterable<BundleFile> extra = const [],
  void Function(int, int)? progress,
}) async {
  final remote = pp.join(sdRoot, relPath);
  await dev.makedirs(pp.dirname(remote));
  await dev.write(remote, data, progress: progress);
  for (final f in extra) {
    await dev.uploadIfChanged(f.data(), pp.join(sdRoot, f.path));
  }
}

Future<void> uninstallApp(Device dev, String relPath) => dev.delete(pp.join(sdRoot, relPath));
