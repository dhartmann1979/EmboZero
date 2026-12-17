// Android-Start: erst App-Update prüfen und installieren, dann mit dem T-Embed verbinden.

import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../theme/n8_theme.dart';
import '../../version.dart';
import 'hardware.dart';
import 'n8_widgets.dart';

class StartupGate extends StatelessWidget {
  final AppController c;
  const StartupGate(this.c, {super.key});

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final u = c.appUpdate;
    final job = c.job;
    Widget step(String title, String sub, int state) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 6),
      child: Row(
        children: [
          Container(
            width: 22,
            height: 22,
            decoration: BoxDecoration(
              shape: BoxShape.circle,
              color: state == 1 ? N8Colors.green : null,
              border: state == 1 ? null : Border.all(color: state == 2 ? l.accent : l.surface(.2), width: 2),
              boxShadow: state == 2 ? [BoxShadow(color: l.accent, blurRadius: 10)] : null,
            ),
            child: state == 1 ? const Icon(Icons.check, size: 14, color: Color(0xFF06210F)) : null,
          ),
          const SizedBox(width: 12),
          Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(title, style: TextStyle(color: l.text, fontWeight: FontWeight.w600, fontSize: 14)),
              Text(sub, style: TextStyle(color: l.textDim, fontSize: 12)),
            ],
          ),
        ],
      ),
    );
    return Center(
      child: SingleChildScrollView(
        padding: const EdgeInsets.all(20),
        child: ConstrainedBox(
          constraints: const BoxConstraints(maxWidth: 420),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Row(
                children: [
                  const N8Logo(size: 46),
                  const SizedBox(width: 12),
                  Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text('T-Embed', style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: 17)),
                      Text('Flipper Zero Studio', style: TextStyle(color: l.accent2, fontWeight: FontWeight.w600, fontSize: 13)),
                    ],
                  ),
                ],
              ),
              const SizedBox(height: 20),
              Container(
                padding: const EdgeInsets.all(18),
                decoration: brushed(l, radius: 20),
                child: Column(
                  children: [
                    Text('VOR DEM VERBINDEN', style: TextStyle(color: l.textDim, fontFamily: n8Mono, fontSize: 10.5, letterSpacing: 2)),
                    const SizedBox(height: 12),
                    LedRing(
                      size: 150,
                      value: job?.progress ?? (u == null ? null : 1),
                      label: job?.progress != null ? '${(job!.progress! * 100).round()} %' : (u == null ? '' : 'NEU'),
                      sub: job != null ? 'LADE APP' : (u == null ? 'PRÜFE' : u.version),
                    ),
                    const SizedBox(height: 12),
                    Text(
                      u == null ? 'Suche nach Updates …' : 'App-Update ${u.version}',
                      style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: 17),
                    ),
                    const SizedBox(height: 4),
                    Text(
                      u == null ? c.startupStep : 'Installiert: $appVersion · danach Verbindung zum T-Embed',
                      textAlign: TextAlign.center,
                      style: TextStyle(color: l.textDim, fontSize: 12.5),
                    ),
                    if (u != null) ...[
                      const SizedBox(height: 14),
                      Wrap(
                        spacing: 8,
                        alignment: WrapAlignment.center,
                        children: [
                          N8Button(
                            'Jetzt installieren',
                            icon: Icons.system_update_alt,
                            kind: N8BtnKind.primary,
                            onPressed: job == null ? c.installAppUpdate : null,
                          ),
                          N8Button('Später', onPressed: job == null ? c.leaveStartupGate : null),
                        ],
                      ),
                    ],
                  ],
                ),
              ),
              const SizedBox(height: 14),
              Container(
                padding: const EdgeInsets.all(16),
                decoration: brushed(l, radius: 20),
                child: Column(
                  children: [
                    step('App', u == null ? 'wird geprüft' : '${u.version} verfügbar', u == null ? 2 : (job != null ? 2 : 0)),
                    step('T-Embed', 'per USB-C, WLAN oder Bluetooth – danach Firmware-Check', 0),
                  ],
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
