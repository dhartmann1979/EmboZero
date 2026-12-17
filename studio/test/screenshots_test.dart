// Bildschirmfotos der App gegen den Emulator (für Handbuch und Release-Notizen).
//   SCREENSHOTS=1 flutter test test/screenshots_test.dart --update-goldens
// Die Bilder landen in docs/screenshots/ (relativ zu studio/).

import 'dart:io';

import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' show Image, SizedBox, precacheImage;
import 'package:flutter_test/flutter_test.dart';
import 'package:port_studio/core/controller.dart';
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
    final c = AppController();
    await tester.runAsync(() async {
      await c.init();
      c.settings.manualPort = emu!.url;
      await c.connect();
      await c.loadReleases();
      await c.loadBundle();
      for (var i = 0; i < 100 && c.catalog.isEmpty; i++) {
        await Future<void>.delayed(const Duration(milliseconds: 200));
      }
      await c.refreshInstalled();
      for (var i = 0; i < 40 && c.frame.value == null; i++) {
        await Future<void>.delayed(const Duration(milliseconds: 100));
      }
    });
    expect(c.device, isNotNull);

    Future<void> shot(String name, Size size, {String? page}) async {
      tester.view.physicalSize = size * 2;
      tester.view.devicePixelRatio = 2;
      await tester.pumpWidget(const SizedBox());
      await tester.pumpWidget(StudioApp(c));
      if (page != null) {
        await tester.tap(find.text(page).first);
      }
      for (var i = 0; i < 6; i++) {
        await tester.pump(const Duration(milliseconds: 200));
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
      await emu!.stop();
    });
  });
}
