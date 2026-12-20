import 'dart:convert';
import 'dart:io';
import 'dart:math';
import 'dart:typed_data';

import 'package:crypto/crypto.dart' as crypto;
import 'package:flutter_test/flutter_test.dart';
import 'package:port_studio/content/sd_content.dart';
import 'package:port_studio/device/device.dart';
import 'package:port_studio/device/device_config.dart';
import 'package:port_studio/device/ports.dart';
import 'package:port_studio/device/rpc.dart';
import 'package:port_studio/proto/flipper.pb.dart';
import 'package:port_studio/proto/system.pb.dart';
import 'package:port_studio/ui/pages/embo_page.dart';

import 'emulator.dart';

void main() {
  test('Varint und Rahmen', () {
    for (final n in [0, 1, 127, 128, 300, 1 << 21, 0xFFFFFFFF]) {
      final e = encodeVarint(n);
      expect(decodeVarint(e), (n, e.length));
    }
    final blob = <int>[];
    for (var i = 1; i <= 3; i++) {
      blob.addAll(frame(Main(commandId: i, systemPingRequest: PingRequest(data: List.filled(300, i)))));
    }
    final dec = FrameDecoder();
    final out = <Main>[];
    for (var i = 0; i < blob.length; i += 7) {
      out.addAll(dec.feed(blob.sublist(i, min(i + 7, blob.length))));
    }
    expect(out.map((m) => m.commandId), [1, 2, 3]);
    expect(out[2].systemPingRequest.data.length, 300);
  });

  test('Decoder übersteht Müll und kaputte Nachrichten', () {
    final dec = FrameDecoder();
    final good1 = frame(Main(commandId: 7, systemPingRequest: PingRequest(data: [1, 2, 3])));
    final good2 = frame(Main(commandId: 8, systemPingRequest: PingRequest(data: [4])));
    // Ein Rahmen mit kaputtem Inhalt, dann gültige Nachrichten: der Decoder muss weiterlaufen.
    final broken = [3, 0x0A, 0xFF, 0xFF];
    final out = dec.feed([...broken, ...good1, ...good2]);
    expect(out.map((m) => m.commandId), [7, 8]);
    expect(dec.badFrames, 1);
    // Unsinnige Länge (> 64 KB) wird byteweise übersprungen statt ewig auf Daten zu warten.
    final dec2 = FrameDecoder();
    expect(dec2.feed([0x80, 0x80, 0x80, 0x80, 0x01]), isEmpty);
    expect(dec2.skippedBytes, greaterThan(0));
  });

  final skip = Emulator.python() == null ? 'Python-Emulator nicht verfügbar' : null;

  test('Bridge ohne Prompt (hängt noch in alter RPC-Sitzung): Verbinden per Ping', () async {
    final emu = await Emulator.start(rpcMode: true);
    try {
      final dev = Device(await openRpc(emu.url));
      await dev.deviceInfo();
      expect(await dev.ping(), isTrue);
      await dev.close();
    } finally {
      await emu.stop();
    }
  }, skip: skip, timeout: const Timeout(Duration(seconds: 30)));

  group('gegen Emulator', () {
    late Emulator emu;
    late Device dev;
    setUp(() async {
      emu = await Emulator.start();
      dev = Device(await openRpc(emu.url));
      await dev.deviceInfo();
    });
    tearDown(() async {
      await dev.close();
      await emu.stop();
    });

    test('Info und Ping', () async {
      expect(await dev.ping(), isTrue);
      expect(dev.firmwareVersion, '2.0.0');
      expect(dev.board, 'lilygo_t_embed_cc1101');
      expect(dev.hasOta, isTrue);
    });

    test('Schreiben, Lesen, Liste, Löschen', () async {
      final data = Uint8List.fromList(List.generate(512 * 9 + 17, (i) => i * 7 & 0xFF));
      var last = 0;
      await dev.makedirs('/ext/t/deep');
      await dev.write('/ext/t/deep/a.bin', data, progress: (d, t) => last = d);
      expect(last, data.length);
      expect(await dev.read('/ext/t/deep/a.bin'), data);
      expect(await dev.md5('/ext/t/deep/a.bin'), md5Hex(data));
      final l = await dev.list('/ext/t/deep', md5: true);
      expect(l.single.size, data.length);
      expect(l.single.md5, md5Hex(data));
      await dev.rename('/ext/t/deep/a.bin', '/ext/t/deep/b.bin');
      expect(await dev.stat('/ext/t/deep/a.bin'), isNull);
      await expectLater(dev.delete('/ext/t'), throwsA(isA<RpcError>()));
      await dev.delete('/ext/t', recursive: true);
      expect(await dev.stat('/ext/t'), isNull);
    });

    test('Leere Datei und viele Einträge', () async {
      await dev.write('/ext/empty.txt', []);
      expect(await dev.read('/ext/empty.txt'), isEmpty);
      await dev.mkdir('/ext/many');
      for (var i = 0; i < 20; i++) {
        await dev.write('/ext/many/f$i.txt', [i]);
      }
      expect((await dev.list('/ext/many')).length, 20);
    });

    test('uploadIfChanged und Download-Baum', () async {
      expect(await dev.uploadIfChanged([1, 2, 3], '/ext/x/y.bin'), isTrue);
      expect(await dev.uploadIfChanged([1, 2, 3], '/ext/x/y.bin'), isFalse);
      final tmp = await Directory.systemTemp.createTemp();
      expect(await dev.downloadTree('/ext/x', tmp.path), 1);
      expect(File('${tmp.path}/y.bin').readAsBytesSync(), [1, 2, 3]);
      await tmp.delete(recursive: true);
    });

    test('Bildschirm und Tasten', () async {
      final frames = <Uint8List>[];
      await dev.screenStart(frames.add);
      for (var i = 0; i < 50 && frames.isEmpty; i++) {
        await Future<void>.delayed(const Duration(milliseconds: 100));
      }
      await dev.screenStop();
      final rows = frameToRows(frames.first);
      expect(rows.length, 64);
      expect(rows.expand((r) => r).where((p) => p).length, greaterThan(200)); // Embo-Standbild des Emulators
      await dev.sendInput('ok');
    });

    test('SD-Abgleich wie das WLAN-Update: Delta über files.txt, Stand zuletzt', () async {
      String sha(List<int> d) => crypto.sha256.convert(d).toString();
      SdBundle bundle(Map<String, List<int>> files, String version) {
        final all = {...files, 'version.txt': utf8.encode(version)};
        final manifest = [for (final e in all.entries) '${sha(e.value)} ${e.value.length} ${e.key}'].join('\n');
        all['files.txt'] = utf8.encode('$manifest\n');
        return SdBundle([for (final e in all.entries) BundleFile(e.key, e.value.length, () => Uint8List.fromList(e.value))], 't');
      }

      final v1 = bundle({'apps/Games/a.fap': [1, 1], 'conf/user.txt': [5]}, '1.0');
      // Erstabgleich ohne Manifest: alles neu, Stand zum Schluss geschrieben
      var (ver, man) = await readCardState(dev);
      expect(ver, isEmpty);
      var plan = await planSync(dev, v1, cardManifest: man);
      expect(plan.map((i) => i.path), ['apps/Games/a.fap', 'conf/user.txt']);
      await applySync(dev, v1, plan);
      (ver, man) = await readCardState(dev);
      expect(ver, '1.0');
      expect(man.length, 3);

      // Benutzer ändert seine Datei auf der Karte; Release 1.1 ändert nur die App
      await dev.write('/ext/conf/user.txt', [9, 9, 9]);
      final v2 = bundle({'apps/Games/a.fap': [2, 2, 2], 'conf/user.txt': [5], 'apps/Tools/b.fap': [7]}, '1.1');
      plan = await planSync(dev, v2, cardManifest: man);
      expect(plan.map((i) => '${i.reason}:${i.path}'), ['geändert:apps/Games/a.fap', 'neu:apps/Tools/b.fap']);

      // Abbruch: Stand der Karte bleibt beim alten Release
      await applySync(dev, v2, plan, cancelled: () => true);
      expect((await readCardState(dev)).$1, '1.0');
      await applySync(dev, v2, plan);
      expect((await readCardState(dev)).$1, '1.1');
      expect(await dev.read('/ext/conf/user.txt'), [9, 9, 9]); // eigene Änderung bleibt
      expect(await dev.read('/ext/apps/Games/a.fap'), [2, 2, 2]);
      expect(await planSync(dev, v2, cardManifest: (await readCardState(dev)).$2), isEmpty);
    });

    test('LED-Ring: Farbe lesen, Fortschritt melden', () async {
      final t = await dev.readTheme();
      expect(t.ledColor, 0x46D26E);
      expect(t.ledBrightness, 60);
      expect(t.ledCount, 8);
      expect(t.ledShown, 0x46D26E);
      expect(t.args, contains('led=46D26E ledbright=60 ledeffect=0'));
      await dev.ledProgress(42);
      await dev.ledProgress(-1);
    });

    test('Embo-Abteilung: Werte, Orte, Pflege, Umbenennen', () async {
      var s = EmboState.fromProperty(await dev.property('embopet'))!;
      expect(s.places.length, 4);
      expect(s.hereLabel, 'Zuhause');
      expect(s.places.first.hours.length, 24);
      expect(s.hSatiety.length, 96);
      expect(s.scan.first.ssid, 'FRITZ!Box 7590 KL');
      final before = s.mood;
      expect((await dev.property('embo.pet.pet')).values.first, 'ok');
      expect((await dev.property('embo.pet.sleep')).values.first, 'fell_asleep');
      await dev.property('embo.env.rename.2.Funkclub Mitte');
      s = EmboState.fromProperty(await dev.property('embopet'))!;
      expect(s.mood, greaterThan(before));
      expect(s.sleeping, isTrue);
      expect(s.places[2].label, 'Funkclub Mitte');
      expect(s.places[2].named, isTrue);
      await dev.property('embo.env.forget.3');
      s = EmboState.fromProperty(await dev.property('embopet'))!;
      expect(s.places.length, 3);
    });

    test('OTA-Update', () async {
      final img = Uint8List(4096)..[0] = 0xE9;
      await dev.startOtaUpdate(img);
      expect(File('${emu.ext.path}/update/furi_esp32.bin').readAsBytesSync(), img);
    });
  }, skip: skip);
}
