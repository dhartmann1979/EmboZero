import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;
import 'package:port_studio/core/self_update.dart';
import 'package:port_studio/firmware/releases.dart';

Release rel(String v, {bool app = true, bool versionFile = true}) => Release(
  v,
  assets: {
    'furi_esp32.bin': 'x',
    if (app) 'Embo-Zero-Studio-linux-x86_64.tar.gz': 'x',
    if (app) 'Embo-Zero-Studio-windows-x86_64.zip': 'x',
    if (versionFile) fStudioVersion: v,
  },
);

void main() {
  test('Versionsvergleich: Fork-Builds, Vorabversionen, Zahlen', () {
    expect(isNewer('2.0.0-dh2', '2.0.0'), isTrue);
    expect(isNewer('2.0.0', '2.0.0-dh2'), isFalse);
    expect(isNewer('2.0.0-dh3', '2.0.0-dh2'), isTrue);
    expect(isNewer('2.0.0-dh10', '2.0.0-dh9'), isTrue);
    expect(isNewer('2.0.0-dh.10', '2.0.0-dh.9'), isTrue);
    expect(isNewer('2.0.0', '2.0.0-rc1'), isTrue);
    expect(isNewer('2.0.0-rc1', '2.0.0'), isFalse);
    expect(isNewer('2.0.1', '2.0.0-dh5'), isTrue);
    expect(isNewer('0.3.0', '0.2.0'), isTrue);
    expect(isNewer('0.2.0', '0.2.0'), isFalse);
  });

  test('App-Update: neuestes Release mit Paket entscheidet', () async {
    // Asset-URL dient hier als App-Version
    Future<String> read(Release r) async => {'2.0.0-dh4': '0.4.0', '2.0.0-dh3': '0.3.0'}[r.version] ?? '';
    final list = [rel('2.0.0-dh5', app: false), rel('2.0.0-dh4'), rel('2.0.0-dh3')];
    final u = await findAppUpdate(list, read, current: '0.3.0', os: 'linux');
    expect(u!.version, '0.4.0');
    expect(u.release.version, '2.0.0-dh4');
    expect(u.asset, 'Embo-Zero-Studio-linux-x86_64.tar.gz');
    expect(await findAppUpdate(list, read, current: '0.4.0', os: 'linux'), isNull);
    expect(await findAppUpdate(list, read, current: '0.5.0', os: 'linux'), isNull);
    expect(await findAppUpdate([rel('1', versionFile: false)], read, current: '0.1.0', os: 'linux'), isNull);
    expect(await findAppUpdate(list, read, current: '0.3.0', os: 'macos'), isNull); // kein macOS-Paket
  });

  test('Installationsziel je System', () {
    expect(installTarget('/opt/port-studio/port_studio', 'linux'), '/opt/port-studio');
    expect(
      installTarget('/Applications/Embo Zero Studio.app/Contents/MacOS/port_studio', 'macos'),
      '/Applications/Embo Zero Studio.app',
    );
  });

  test('Linux: Paket entpacken, Dateien ersetzen, Einstellungen/Symbole bleiben', () async {
    if (!Platform.isLinux) return;
    final tmp = await Directory.systemTemp.createTemp('ps-update');
    // "installierte" alte Version
    final target = Directory(p.join(tmp.path, 'install'))..createSync();
    File(p.join(target.path, 'port_studio')).writeAsStringSync('alt');
    Directory(p.join(target.path, 'lib')).createSync();
    File(p.join(target.path, 'lib', 'alt.so')).writeAsStringSync('alt');
    Directory(p.join(target.path, 'data')).createSync();
    Directory(p.join(target.path, 'icons')).createSync(); // von install.sh – muss bleiben
    // neues Paket wie im Release (Oberordner Embo-Zero-Studio-linux-x86_64)
    final pkg = Directory(p.join(tmp.path, 'pkg', 'Embo-Zero-Studio-linux-x86_64'))..createSync(recursive: true);
    File(p.join(pkg.path, 'port_studio')).writeAsStringSync('neu');
    Directory(p.join(pkg.path, 'lib')).createSync();
    File(p.join(pkg.path, 'lib', 'neu.so')).writeAsStringSync('neu');
    Directory(p.join(pkg.path, 'data', 'flutter_assets')).createSync(recursive: true);
    File(p.join(pkg.path, 'install.sh')).writeAsStringSync('#');
    final work = Directory(p.join(tmp.path, 'work'))..createSync();
    final archive = p.join(work.path, 'Embo-Zero-Studio-linux-x86_64.tar.gz');
    expect(
      (await Process.run('tar', ['-czf', archive, '-C', p.dirname(pkg.path), 'Embo-Zero-Studio-linux-x86_64'])).exitCode,
      0,
    );

    await extractPackage(archive, p.join(work.path, 'neu'), os: 'linux');
    final root = packageRoot(p.join(work.path, 'neu'), os: 'linux');
    expect(p.basename(root), 'Embo-Zero-Studio-linux-x86_64');
    // PID eines beendeten Prozesses → Skript läuft sofort los
    final dead = await Process.start('true', []);
    await dead.exitCode;
    final (cmd, args) = await writeUpdater(
      newRoot: root,
      target: target.path,
      pid: dead.pid,
      workDir: work.path,
      relaunch: false,
      os: 'linux',
    );
    final r = await Process.run(cmd, args);
    expect(r.exitCode, 0, reason: '${r.stdout}${r.stderr}');
    expect(File(p.join(target.path, 'port_studio')).readAsStringSync(), 'neu');
    expect(File(p.join(target.path, 'lib', 'neu.so')).existsSync(), isTrue);
    expect(File(p.join(target.path, 'lib', 'alt.so')).existsSync(), isFalse);
    expect(Directory(p.join(target.path, 'icons')).existsSync(), isTrue);
    expect(work.existsSync(), isFalse); // räumt hinter sich auf
    await tmp.delete(recursive: true);
  });

  test('macOS: altes Bundle „ESP32 Port Studio.app“ wird durch das umbenannte ersetzt', () async {
    final work = await Directory.systemTemp.createTemp('ps-mac');
    final (_, args) = await writeUpdater(
      newRoot: '/tmp/x/Embo Zero Studio.app',
      target: '/Applications/ESP32 Port Studio.app',
      pid: 1,
      workDir: work.path,
      os: 'macos',
    );
    final script = File(args.single).readAsStringSync();
    expect(script, contains("mv '/Applications/ESP32 Port Studio.app' '/Applications/ESP32 Port Studio.app.old'"));
    expect(script, contains("ditto '/tmp/x/Embo Zero Studio.app' '/Applications/Embo Zero Studio.app'"));
    expect(script, contains("open '/Applications/Embo Zero Studio.app'"));
    await work.delete(recursive: true);
  });

  test('Fork-Update-Kanal erst ab 2.0.0-dh3', () {
    expect(hasForkUpdateChannel('2.0.0'), isFalse); // Upstream
    expect(hasForkUpdateChannel('2.0.0-dh2'), isFalse);
    expect(hasForkUpdateChannel('2.0.0-dh3'), isTrue);
    expect(hasForkUpdateChannel('2.0.0-dh10'), isTrue);
    expect(hasForkUpdateChannel(''), isFalse);
    expect(hasForkUpdateChannel('2.5.0'), isTrue); // Embo Zero 2.5 ohne -dh
    expect(hasForkUpdateChannel('2.6.1'), isTrue);
    expect(isNewer('2.5.0', '2.0.0-dh27'), isTrue);
  });
}
