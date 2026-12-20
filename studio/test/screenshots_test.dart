// Bildschirmfotos der App gegen den Emulator (für Handbuch und Release-Notizen).
//   SCREENSHOTS=1 flutter test test/screenshots_test.dart --update-goldens
// Die Bilder landen in docs/screenshots/ (relativ zu studio/).

import 'dart:io';

import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' show Image, SizedBox, precacheImage;
import 'package:flutter_test/flutter_test.dart';
import 'package:port_studio/core/controller.dart';
import 'package:port_studio/core/hw_stats.dart';
import 'package:port_studio/main.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'emulator.dart';

Future<void> _font(String family, List<String> files) async {
  final l = FontLoader(family);
  for (final f in files) {
    l.addFont(Future.value(ByteData.sublistView(File(f).readAsBytesSync())));
  }
  await l.load();
}

void main() {
  final on = Platform.environment['SCREENSHOTS'] == '1';
  testWidgets('Screenshots', skip: !on, (tester) async {
    final sdk = Platform.environment['FLUTTER_ROOT'] ?? '';
    await _font('IBMPlexSans', [for (final w in [400, 600, 700]) 'assets/fonts/IBMPlexSans-$w.ttf']);
    await _font('JetBrainsMono', [for (final w in [400, 600, 700]) 'assets/fonts/JetBrainsMono-$w.ttf']);
    await _font('MaterialIcons', ['$sdk/bin/cache/artifacts/material_fonts/MaterialIcons-Regular.otf']);

    final tmp = Directory.systemTemp.createTempSync('shots');
    tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
      const MethodChannel('plugins.flutter.io/path_provider'),
      (call) async => tmp.path,
    );
    HttpOverrides.global = null; // echte Releases von GitHub laden (der Test-Binding blockt HTTP sonst)
    SharedPreferences.setMockInitialValues({'autoSync': false, 'appUpdates': false});
    final emu = await tester.runAsync(Emulator.start);
    // Inhalte für „Anpassen“: zwei WLAN-Netze und der Beispiel-Codeplug der FRN-App
    Directory('${emu!.ext.path}/wifi').createSync(recursive: true);
    File('${emu.ext.path}/wifi/N8-Heim.txt').writeAsStringSync('geheim123');
    File('${emu.ext.path}/wifi/Werkstatt.txt').writeAsStringSync('loetkolben');
    Directory('${emu.ext.path}/apps_data/frn').createSync(recursive: true);
    File('${emu.ext.path}/apps_data/frn/codeplug.n8cp').writeAsStringSync(File('test/data/codeplug.n8cp').readAsStringSync());
    final c = AppController();
    await tester.runAsync(() async {
      await c.init();
      c.settings.manualPort = emu.url;
      await c.connect();
      await c.loadReleases();
      await c.loadBundle();
      for (var i = 0; i < 100 && c.catalog.isEmpty; i++) {
        await Future<void>.delayed(const Duration(milliseconds: 200));
      }
      await c.refreshInstalled();
      for (var i = 0; i < 40 && c.hdImage.value == null; i++) {
        await Future<void>.delayed(const Duration(milliseconds: 100));
      }
      // Verlauf für die Statistik-Graphen (sonst eine Minute warten)
      for (var i = 0; i < 90; i++) {
        final t = DateTime.now().subtract(Duration(seconds: 90 - i));
        c.stats.history.add(parseStats(await c.device!.property('stats'), await c.device!.powerInfo(), t));
      }
      c.stats.supported = true;
    });
    expect(c.device, isNotNull);

    Future<void> shot(String name, Size size, {String? page, String? tab}) async {
      tester.view.physicalSize = size * 2;
      tester.view.devicePixelRatio = 2;
      await tester.pumpWidget(const SizedBox());
      await tester.pumpWidget(StudioApp(c));
      if (page != null) {
        await tester.tap(find.text(page).first);
      }
      if (tab != null) {
        await tester.pump(const Duration(milliseconds: 300));
        await tester.tap(find.text(tab).first);
      }
      for (var i = 0; i < 6; i++) {
        await tester.pump(const Duration(milliseconds: 200));
        await tester.runAsync(() => Future<void>.delayed(const Duration(milliseconds: 120)));
      }
      // Bilder (z. B. das Embo-Symbol) wirklich dekodieren, sonst bleiben sie im Golden leer
      await tester.runAsync(() async {
        for (final e in find.byType(Image).evaluate()) {
          await precacheImage((e.widget as Image).image, e);
        }
      });
      await tester.pump();
      await expectLater(find.byType(StudioApp), matchesGoldenFile('../docs/screenshots/$name.png'));
    }

    await shot('geraet', const Size(1280, 820));
    await shot('statistik', const Size(1280, 1180), page: 'Statistik');
    await shot('embo', const Size(1280, 1240), page: 'Embo');
    await shot('anpassen-theme', const Size(1280, 980), page: 'Anpassen');
    await shot('anpassen-wlan', const Size(1280, 820), page: 'Anpassen', tab: 'WLAN');
    await shot('anpassen-frn', const Size(1280, 1500), page: 'Anpassen', tab: 'FRN');
    await shot('dateien', const Size(1280, 820), page: 'Dateien');
    await shot('apps', const Size(1280, 820), page: 'Apps');
    await shot('sd-karte', const Size(1280, 820), page: 'SD-Karte');
    await shot('firmware', const Size(1280, 820), page: 'Firmware');
    await shot('flasher', const Size(1280, 820), page: 'Flasher');
    await shot('einstellungen', const Size(1280, 820), page: 'Einstellungen');
    await shot('android-geraet', const Size(400, 860));

    await tester.runAsync(() async {
      await c.disconnect();
      c.dispose();
      await emu.stop();
    });
  });
}
