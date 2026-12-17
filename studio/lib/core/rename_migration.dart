// Übergang von „ESP32 Port Studio“ (bis App 0.4.3) zu „T-Embed Flipper Zero Studio“.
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

/// Kopiert den Inhalt des alten Windows-Datenordners (…\ESP32 Port Studio) in [newDir],
/// solange dort noch keine Einstellungen liegen. Der alte Ordner bleibt unangetastet.
Future<bool> migrateSupportDir(String newDir) async {
  final oldDir = Directory(p.join(p.dirname(newDir), legacyAppName));
  if (p.equals(oldDir.path, newDir) || !oldDir.existsSync()) return false;
  if (File(p.join(newDir, 'shared_preferences.json')).existsSync()) return false;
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
    if (!s.contains(legacyAppName)) return false;
    f.writeAsStringSync(s.replaceAll(legacyAppName, appName));
    return true;
  } catch (_) {
    return false; // z. B. systemweit installiert ohne Schreibrechte – nicht schlimm
  }
}
