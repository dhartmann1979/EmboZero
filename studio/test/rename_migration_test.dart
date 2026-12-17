import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;
import 'package:port_studio/core/rename_migration.dart';

void main() {
  test('Windows: Einstellungen aus dem alten Ordner „ESP32 Port Studio“ übernehmen', () async {
    final tmp = await Directory.systemTemp.createTemp('rename');
    final old = Directory(p.join(tmp.path, legacyAppName))..createSync();
    File(p.join(old.path, 'shared_preferences.json')).writeAsStringSync('{"x":1}');
    File(p.join(old.path, 'port_studio.log')).writeAsStringSync('log');
    final neu = p.join(tmp.path, 'Embo Zero Studio');
    expect(await migrateSupportDir(neu), isTrue);
    expect(File(p.join(neu, 'shared_preferences.json')).readAsStringSync(), '{"x":1}');
    expect(File(p.join(old.path, 'shared_preferences.json')).existsSync(), isTrue);
    // zweiter Start: nichts mehr zu tun
    expect(await migrateSupportDir(neu), isFalse);
    await tmp.delete(recursive: true);
  });

  test('Windows: der jüngere Ordner „T-Embed Flipper Zero Studio“ hat Vorrang', () async {
    final tmp = await Directory.systemTemp.createTemp('rename');
    final alt = Directory(p.join(tmp.path, 'ESP32 Port Studio'))..createSync();
    File(p.join(alt.path, 'shared_preferences.json')).writeAsStringSync('{"x":1}');
    final juenger = Directory(p.join(tmp.path, 'T-Embed Flipper Zero Studio'))..createSync();
    File(p.join(juenger.path, 'shared_preferences.json')).writeAsStringSync('{"x":2}');
    final neu = p.join(tmp.path, 'Embo Zero Studio');
    expect(await migrateSupportDir(neu), isTrue);
    expect(File(p.join(neu, 'shared_preferences.json')).readAsStringSync(), '{"x":2}');
    await tmp.delete(recursive: true);
  });

  test('Linux: Eintrag „T-Embed Flipper Zero Studio“ wird umbenannt', () async {
    final tmp = await Directory.systemTemp.createTemp('rename');
    final f = File(p.join(tmp.path, '$desktopId.desktop'))
      ..writeAsStringSync('[Desktop Entry]\nName=T-Embed Flipper Zero Studio\nExec=port-studio\n');
    expect(renameInFile(f.path), isTrue);
    expect(f.readAsStringSync(), contains('Name=Embo Zero Studio'));
    await tmp.delete(recursive: true);
  });

  test('Linux: Startmenü-Eintrag bekommt den neuen Namen', () async {
    final tmp = await Directory.systemTemp.createTemp('rename');
    final f = File(p.join(tmp.path, '$desktopId.desktop'))
      ..writeAsStringSync('[Desktop Entry]\nName=ESP32 Port Studio\nExec=port-studio\n');
    expect(renameInFile(f.path), isTrue);
    expect(f.readAsStringSync(), contains('Name=Embo Zero Studio'));
    expect(f.readAsStringSync(), contains('Exec=port-studio'));
    expect(renameInFile(f.path), isFalse);
    expect(renameInFile(p.join(tmp.path, 'fehlt.desktop')), isFalse);
    await tmp.delete(recursive: true);
  });
}
