// T-Embed Flipper Zero Studio – Desktop-App für den Flipper-Zero-Port auf dem LilyGo T-Embed CC1101:
// Firmware flashen, SD-Karte abgleichen, Apps installieren, Dateien verwalten, Live-Bild.

import 'dart:ui' show AppExitResponse, PlatformDispatcher;

import 'package:material_ui/material_ui.dart';

import 'core/controller.dart';
import 'core/rename_migration.dart';
import 'theme/n8_theme.dart';
import 'ui/pages/home_shell.dart';
import 'version.dart';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  await migrateFromPortStudio(); // vor dem Laden der Einstellungen
  final c = AppController();
  await c.init();
  // Fehler protokollieren (Datei port_studio.log), statt sie nur auf der Konsole auszugeben.
  final flutterError = FlutterError.onError;
  FlutterError.onError = (d) {
    c.logError(d.exception, d.stack);
    flutterError?.call(d);
  };
  PlatformDispatcher.instance.onError = (e, s) {
    c.logError(e, s);
    return true; // behandelt: die App läuft weiter
  };
  // Fenster normal geschlossen → kein „unerwartet beendet“ beim nächsten Start.
  AppLifecycleListener(
    onExitRequested: () async {
      c.markCleanExit();
      return AppExitResponse.exit;
    },
    onDetach: c.markCleanExit,
  );
  runApp(StudioApp(c));
}

class StudioApp extends StatelessWidget {
  final AppController c;
  const StudioApp(this.c, {super.key});
  @override
  Widget build(BuildContext context) => ListenableBuilder(
    listenable: c,
    builder: (context, _) {
      final look = c.look;
      return N8Scope(
        look: look,
        child: MaterialApp(
          title: appName,
          debugShowCheckedModeBanner: false,
          theme: look.materialTheme(),
          builder: (context, child) => MediaQuery(
            data: MediaQuery.of(context).copyWith(textScaler: TextScaler.linear(look.scale)),
            child: N8Scope(look: look, child: child!),
          ),
          home: HomeShell(c),
        ),
      );
    },
  );
}
