// Selbstupdate von T-Embed Flipper Zero Studio über die GitHub-Releases.
//
// Jedes Release enthält das App-Paket für jedes System und `T-Embed-Flipper-Zero-Studio-version.txt` (App-Version aus
// pubspec.yaml). Ist dort eine neuere Version als [appVersion], lädt die App das Paket (SHA-256 aus der
// GitHub-API wird geprüft), entpackt es in einen temporären Ordner und startet ein kleines Hilfsskript:
// Es wartet, bis die App beendet ist, ersetzt die Programmdateien und startet die neue Version.
//
//   Linux:   T-Embed-Flipper-Zero-Studio-linux-x86_64.tar.gz → port_studio, lib/, data/ im Installationsordner
//   Windows: T-Embed-Flipper-Zero-Studio-windows-x86_64.zip  → Inhalt des Programmordners
//   macOS:   T-Embed-Flipper-Zero-Studio-macos.zip           → „T-Embed Flipper Zero Studio.app“
//
// Ist der Installationsordner nicht beschreibbar (z. B. /opt/port-studio nach `sudo ./install.sh`), meldet
// die App das und öffnet stattdessen die Release-Seite.

import 'dart:io';

import 'package:path/path.dart' as p;

import '../firmware/releases.dart';
import '../version.dart';

const fStudioVersion = 'T-Embed-Flipper-Zero-Studio-version.txt';

String? studioAssetName([String? os]) => switch (os ?? Platform.operatingSystem) {
  'linux' => 'T-Embed-Flipper-Zero-Studio-linux-x86_64.tar.gz',
  'windows' => 'T-Embed-Flipper-Zero-Studio-windows-x86_64.zip',
  'macos' => 'T-Embed-Flipper-Zero-Studio-macos.zip',
  'android' => 'T-Embed-Flipper-Zero-Studio-android.apk',
  _ => null,
};

class AppUpdate {
  final String version;
  final Release release;
  final String asset;
  const AppUpdate(this.version, this.release, this.asset);
}

/// Sucht in [releases] (neueste zuerst) das neueste App-Paket für dieses System, das neuer ist als [current].
/// [readVersion] liefert den Inhalt von T-Embed-Flipper-Zero-Studio-version.txt eines Releases.
Future<AppUpdate?> findAppUpdate(
  List<Release> releases,
  Future<String> Function(Release r) readVersion, {
  String current = appVersion,
  String? os,
}) async {
  final asset = studioAssetName(os);
  if (asset == null) return null;
  for (final r in releases) {
    if (!r.has(asset) || !r.has(fStudioVersion)) continue;
    final v = (await readVersion(r)).trim();
    if (v.isEmpty) continue;
    // Das neueste Release mit App-Paket ist maßgeblich – ältere Releases nicht weiter durchsuchen.
    return isNewer(v, current) ? AppUpdate(v, r, asset) : null;
  }
  return null;
}

/// Ordner, der beim Update ersetzt wird.
///   Linux/Windows: Ordner der ausführbaren Datei.  macOS: das .app-Bundle.
String installTarget([String? exe, String? os]) {
  exe ??= Platform.resolvedExecutable;
  final dir = p.dirname(exe);
  if ((os ?? Platform.operatingSystem) == 'macos') {
    // …/T-Embed Flipper Zero Studio.app/Contents/MacOS/port_studio
    return p.dirname(p.dirname(dir));
  }
  return dir;
}

/// true, wenn der Benutzer in [dir] schreiben darf (Probe-Datei).
bool canWrite(String dir) {
  try {
    final f = File(p.join(dir, '.port-studio-write-test'));
    f.writeAsStringSync('x');
    f.deleteSync();
    return true;
  } catch (_) {
    return false;
  }
}

class UpdateError implements Exception {
  final String message;
  const UpdateError(this.message);
  @override
  String toString() => message;
}

/// Entpackt das heruntergeladene Paket [archive] nach [dest] mit den Bordmitteln des Systems
/// (tar unter Linux und Windows 10+, ditto unter macOS – erhält Rechte und Symlinks im .app-Bundle).
Future<void> extractPackage(String archive, String dest, {String? os}) async {
  os ??= Platform.operatingSystem;
  await Directory(dest).create(recursive: true);
  final (cmd, args) = switch (os) {
    'macos' => ('ditto', ['-x', '-k', archive, dest]),
    'linux' => ('tar', ['-xzf', archive, '-C', dest]),
    _ => ('tar', ['-xf', archive, '-C', dest]),
  };
  final r = await Process.run(cmd, args);
  if (r.exitCode != 0) throw UpdateError('Entpacken fehlgeschlagen ($cmd): ${r.stderr}'.trim());
}

/// Findet im entpackten Paket den Ordner mit den Programmdateien.
String packageRoot(String extracted, {String? os}) {
  os ??= Platform.operatingSystem;
  final dir = Directory(extracted);
  bool has(Directory d, String name) =>
      File(p.join(d.path, name)).existsSync() || Directory(p.join(d.path, name)).existsSync();
  final candidates = [dir, ...dir.listSync().whereType<Directory>()];
  for (final d in candidates) {
    switch (os) {
      case 'macos':
        if (p.extension(d.path) == '.app') return d.path;
      case 'windows':
        if (has(d, 'port_studio.exe')) return d.path;
      default:
        if (has(d, 'port_studio') && has(d, 'lib') && has(d, 'data')) return d.path;
    }
  }
  throw UpdateError('Das Paket enthält keine Programmdateien von $appName.');
}

/// Hilfsskript, das nach dem Beenden der App [newRoot] über [target] kopiert und die App neu startet.
/// Rückgabe: (Programm, Argumente) zum Start.
Future<(String, List<String>)> writeUpdater({
  required String newRoot,
  required String target,
  required int pid,
  required String workDir,
  bool relaunch = true,
  String? os,
}) async {
  os ??= Platform.operatingSystem;
  if (os == 'windows') {
    final script = File(p.join(workDir, 'update.cmd'));
    await script.writeAsString(
      [
        '@echo off',
        'rem T-Embed Flipper Zero Studio – Update (wartet auf das Ende der App, kopiert, startet neu)',
        ':wait',
        'tasklist /FI "PID eq $pid" 2>nul | find "$pid" >nul',
        'if not errorlevel 1 (',
        '  timeout /t 1 /nobreak >nul',
        '  goto wait',
        ')',
        'robocopy "$newRoot" "$target" /E /R:5 /W:1 /NFL /NDL /NJH /NJS /NP >nul',
        if (relaunch) 'start "" "${p.join(target, 'port_studio.exe')}"',
        '',
      ].join('\r\n'),
    );
    return ('cmd.exe', ['/c', script.path]);
  }
  String q(String s) => "'${s.replaceAll("'", "'\\''")}'";
  // macOS: das neue Bundle bekommt seinen eigenen Namen (z. B. nach der Umbenennung von
  // „ESP32 Port Studio.app“ in „T-Embed Flipper Zero Studio.app“), das alte verschwindet.
  final macDest = p.posix.join(p.posix.dirname(target), p.posix.basename(newRoot)); // Skript läuft nur auf macOS
  final copy = os == 'macos'
      ? [
          'rm -rf ${q('$target.old')}',
          'mv ${q(target)} ${q('$target.old')}',
          'if ditto ${q(newRoot)} ${q(macDest)}; then rm -rf ${q('$target.old')}; else rm -rf ${q(macDest)}; mv ${q('$target.old')} ${q(target)}; exit 1; fi',
          'xattr -dr com.apple.quarantine ${q(macDest)} 2>/dev/null || true',
          if (relaunch) 'open ${q(macDest)}',
        ]
      : [
          // Nur die Programmdateien ersetzen (Symbole/Startmenü-Einträge von install.sh bleiben).
          'rm -rf ${q(p.join(target, 'lib.new'))} ${q(p.join(target, 'data.new'))}',
          'cp -a ${q(p.join(newRoot, 'lib'))} ${q(p.join(target, 'lib.new'))}',
          'cp -a ${q(p.join(newRoot, 'data'))} ${q(p.join(target, 'data.new'))}',
          'cp -a ${q(p.join(newRoot, 'port_studio'))} ${q(p.join(target, 'port_studio.new'))}',
          'rm -rf ${q(p.join(target, 'lib'))} ${q(p.join(target, 'data'))}',
          'mv ${q(p.join(target, 'lib.new'))} ${q(p.join(target, 'lib'))}',
          'mv ${q(p.join(target, 'data.new'))} ${q(p.join(target, 'data'))}',
          'mv -f ${q(p.join(target, 'port_studio.new'))} ${q(p.join(target, 'port_studio'))}',
          'chmod +x ${q(p.join(target, 'port_studio'))}',
          if (relaunch) '(${q(p.join(target, 'port_studio'))} >/dev/null 2>&1 &)',
        ];
  final script = File(p.join(workDir, 'update.sh'));
  await script.writeAsString(
    [
      '#!/bin/sh',
      '# T-Embed Flipper Zero Studio – Update (wartet auf das Ende der App, kopiert, startet neu)',
      'set -e',
      'i=0',
      'while kill -0 $pid 2>/dev/null; do sleep 0.3; i=\$((i+1)); [ \$i -gt 200 ] && exit 1; done',
      ...copy,
      'rm -rf ${q(workDir)}',
      '',
    ].join('\n'),
  );
  await Process.run('chmod', ['+x', script.path]);
  return ('/bin/sh', [script.path]);
}
