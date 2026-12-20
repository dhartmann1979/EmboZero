// USB-Flasher: bringt den T-Embed ohne esptool oder Web-Flasher auf den neuesten Stand von Embo Zero.
//
// Komplett-Flash (Bootloader + Partitionstabelle + Firmware) über den ROM-Bootloader des ESP32-S3. Das ist der
// Umstiegsweg für Geräte mit Upstream- oder älterer Fork-Firmware, deren WLAN-Update noch beim Ursprungsprojekt
// nachfragt, und die Rettung, wenn ein Update schiefging. Die SD-Karte bleibt unberührt; nach dem Neustart gleicht
// die App sie automatisch ab (Einstellung „SD-Karte aktuell halten“).

import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../device/ports.dart';
import '../../firmware/releases.dart';
import '../common.dart';
import '../widgets/n8_widgets.dart';

class FlasherPage extends StatefulWidget {
  final AppController c;
  const FlasherPage(this.c, {super.key});
  @override
  State<FlasherPage> createState() => _FlasherPageState();
}

class _FlasherPageState extends State<FlasherPage> {
  AppController get c => widget.c;
  List<FoundPort> ports = const [];
  Timer? _scan;

  @override
  void initState() {
    super.initState();
    _rescan();
    // Ports regelmäßig neu lesen: so erscheint ein Gerät im Download-Modus (BOOT gehalten) von selbst.
    _scan = Timer.periodic(const Duration(seconds: 2), (_) => _rescan());
  }

  @override
  void dispose() {
    _scan?.cancel();
    super.dispose();
  }

  void _rescan() {
    if (c.job != null) return; // während des Flashens den Port nicht anfassen
    final p = findPorts();
    if (!mounted) return;
    if (p.length != ports.length || [for (var i = 0; i < p.length; i++) p[i].path != ports[i].path].any((x) => x)) {
      setState(() => ports = p);
    }
  }

  Future<void> _flash(Release r) async {
    final d = c.device;
    if (!await confirm(
      context,
      'T-Embed mit ${r.version} flashen?',
      'Bootloader, Partitionstabelle und Firmware ${r.version} werden per USB neu geschrieben'
          '${d != null ? ' (installiert: ${d.firmwareVersion})' : ''}. '
          'Die SD-Karte bleibt unberührt, Einstellungen im internen Speicher können zurückgesetzt werden.\n\n'
          'Danach holt das Gerät Updates per WLAN direkt von Embo Zero, und die App gleicht die SD-Karte ab.',
      ok: 'Jetzt flashen',
      danger: true,
    )) {
      return;
    }
    await c.flashRelease(r);
  }

  @override
  Widget build(BuildContext context) {
    final d = c.device;
    final r = c.latestFlashable;
    final console = ports.where((p) => p.role == PortRole.console).toList();
    final bridge = ports.where((p) => p.role == PortRole.bridge).toList();
    final installed = d?.firmwareVersion ?? '';
    final fork = d != null && hasForkUpdateChannel(installed);
    final busy = c.job != null;

    final (N8Tone tone, String state) = d != null
        ? (N8Tone.ok, 'Verbunden – Firmware $installed')
        : c.flashModeHold && console.isNotEmpty
        ? (N8Tone.info, 'Im Flash-Modus (${console.first.path}) – bereit zum Flashen')
        : console.isNotEmpty
        ? (N8Tone.info, 'Gerät am USB erkannt (${console.first.path}) – bereit zum Flashen')
        : bridge.isNotEmpty
        ? (N8Tone.warn, 'Gerät gefunden, noch nicht verbunden')
        : (N8Tone.idle, 'Kein Gerät am USB');

    return PageBody(
      children: [
        Panel(
          'USB-Flasher',
          icon: Icons.bolt,
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              const Hint(
                'Flasht den T-Embed direkt aus der App, ganz ohne esptool oder Web-Flasher. Damit steigst du von '
                'älterer Firmware oder der des Ursprungsprojekts auf Embo Zero um, und es rettet ein Gerät nach einem '
                'fehlgeschlagenen Update.',
              ),
              const SizedBox(height: 12),
              Align(
                alignment: Alignment.centerLeft,
                child: N8Chip(state, tone: tone, icon: Icons.usb),
              ),
              const SizedBox(height: 10),
              KV('Neueste Firmware', r == null ? (c.loadingReleases ? 'wird geladen …' : 'nicht gefunden') : r.version),
              KV('Quelle', c.settings.source),
              if (d != null)
                KV(
                  'WLAN-Update',
                  fork ? 'von Embo Zero (aktiv)' : 'fragt noch beim Ursprungsprojekt – einmal per USB flashen',
                ),
              if (d != null && !fork) ...[
                const SizedBox(height: 8),
                const Hint(
                  'Diese Firmware kennt den Update-Kanal von Embo Zero noch nicht. Ein WLAN-Update am Gerät lädt '
                  'deshalb nicht deine Releases. Einmal hier flashen, danach laufen alle Updates über Embo Zero.',
                  icon: Icons.warning_amber_rounded,
                  tone: N8Tone.warn,
                ),
              ],
              if (c.releasesError.isNotEmpty) ...[
                const SizedBox(height: 8),
                Hint(c.releasesError, icon: Icons.error_outline, tone: N8Tone.bad),
              ],
              const SizedBox(height: 14),
              Buttons([
                N8Button(
                  r == null ? 'Neueste Firmware flashen' : '${r.version} flashen',
                  icon: Icons.bolt,
                  kind: N8BtnKind.primary,
                  onPressed: r != null && !busy ? () => _flash(r) : null,
                ),
                N8Button(
                  'Reset in den Flash-Modus',
                  icon: Icons.restart_alt,
                  onPressed: !busy && (d != null || console.isNotEmpty) && !c.flashModeHold ? c.resetToFlashMode : null,
                ),
                if (c.flashModeHold)
                  N8Button('Normal starten', icon: Icons.play_arrow, onPressed: busy ? null : c.resetToFirmware),
                N8Button(
                  'Releases neu laden',
                  icon: Icons.refresh,
                  onPressed: c.loadingReleases || busy ? null : c.loadReleases,
                ),
              ]),
            ],
          ),
        ),
        Panel(
          'So klappt es',
          icon: Icons.checklist,
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              const Hint(
                '1. T-Embed per USB-C anschließen. Ist er verbunden, schaltet die App ihn selbst in den Download-Modus.',
                icon: Icons.looks_one_outlined,
              ),
              const SizedBox(height: 6),
              const Hint(
                '2. Reagiert das Gerät nicht: „Reset in den Flash-Modus“ schaltet es ohne BOOT-Taste per USB um. '
                'Klappt auch das nicht: BOOT-Taste halten, USB einstecken, loslassen.',
                icon: Icons.looks_two_outlined,
              ),
              const SizedBox(height: 6),
              const Hint(
                '3. Auf „flashen“ klicken und warten, bis das Gerät neu startet (etwa 1–2 Minuten). '
                'Danach verbindet sich die App wieder und gleicht die SD-Karte ab.',
                icon: Icons.looks_3_outlined,
              ),
              const SizedBox(height: 6),
              const Hint(
                'Linux: Fehlt der Zugriff auf den Port, den Benutzer in die Gruppe „dialout“ (bzw. „uucp“) '
                'aufnehmen und neu anmelden.',
              ),
              if (ports.isNotEmpty) ...[
                const SizedBox(height: 12),
                for (final p in ports)
                  KV(p.role == PortRole.bridge ? 'qT-Embed-Bridge' : 'Konsole/Flashen', p.path, mono: true),
              ],
            ],
          ),
        ),
      ],
    );
  }
}
