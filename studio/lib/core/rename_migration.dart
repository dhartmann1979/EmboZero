// Übergang von den alten Namen „ESP32 Port Studio“ (bis App 0.4.3) und „T-Embed Flipper Zero Studio“
// (bis zur Umbenennung des Projekts in „Embo Zero“) zu „Embo Zero Studio“.
//
// App-ID, Programmname (port_studio) und Installationsordner bleiben gleich, damit Selbstupdate,
// Protokoll- und Einstellungspfade unter Linux und macOS weiter stimmen. Zwei Stellen hängen aber
// am sichtbaren Namen und werden hier einmalig nachgezogen:
//   Windows: Einstellungen/Protokoll liegen unter %APPDATA%\<Firma>\<Produktname> → alten Ordner übernehmen.
//   Linux:   Der Startmenü-Eintrag von install.sh bleibt beim Selbstupdate stehen → Name darin ersetzen.

import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

import '../version.dart';

/// Frühere Namen der App, neuester zuerst.
const legacyAppNames = ['T-Embed Flipper Zero Studio', 'ESP32 Port Studio'];
const legacyAppName = 'ESP32 Port Studio';
const desktopId = 'de.dien8schicht.port_studio';

Future<void> migrateFromPortStudio() async {
  try {
    if (Platform.isWindows) {
      await migrateSupportDir((await getApplicationSupportDirectory()).path);
    } else if (Platform.isLinux) {
      final home = Platform.environment['HOME'] ?? '';
      final data = Platform.environment['XDG_DATA_HOME'] ?? p.join(home, '.local', 'share');
      for (final f in [
        p.join(data, 'applications', '$desktopId.desktop'),
        p.join(data, 'metainfo', '$desktopId.metainfo.xml'),
        '/usr/share/applications/$desktopId.desktop',
        '/usr/share/metainfo/$desktopId.metainfo.xml',
      ]) {
        renameInFile(f);
      }
    }
  } catch (e) {
    debugPrint('Umbenennung (Übergang): $e');
  }
}

/// Kopiert den Inhalt des jüngsten alten Windows-Datenordners (…\T-Embed Flipper Zero Studio bzw.
/// …\ESP32 Port Studio) in [newDir], solange dort noch keine Einstellungen liegen. Alte Ordner bleiben unangetastet.
Future<bool> migrateSupportDir(String newDir) async {
  if (File(p.join(newDir, 'shared_preferences.json')).existsSync()) return false;
  Directory? oldDir;
  for (final name in legacyAppNames) {
    final d = Directory(p.join(p.dirname(newDir), name));
    if (!p.equals(d.path, newDir) && d.existsSync()) {
      oldDir = d;
      break;
    }
  }
  if (oldDir == null) return false;
  await Directory(newDir).create(recursive: true);
  for (final e in oldDir.listSync(recursive: true)) {
    final rel = p.relative(e.path, from: oldDir.path);
    final dest = p.join(newDir, rel);
    if (e is Directory) {
      Directory(dest).createSync(recursive: true);
    } else if (e is File && !File(dest).existsSync()) {
      Directory(p.dirname(dest)).createSync(recursive: true);
      e.copySync(dest);
    }
  }
  return true;
}

/// Ersetzt den alten Namen in einer Datei, sofern sie existiert und beschreibbar ist.
bool renameInFile(String path) {
  final f = File(path);
  try {
    if (!f.existsSync()) return false;
    final s = f.readAsStringSync();
    var t = s;
    for (final name in legacyAppNames) {
      t = t.replaceAll(name, appName);
    }
    if (t == s) return false;
    f.writeAsStringSync(t);
    return true;
  } catch (_) {
    return false; // z. B. systemweit installiert ohne Schreibrechte – nicht schlimm
  }
}
