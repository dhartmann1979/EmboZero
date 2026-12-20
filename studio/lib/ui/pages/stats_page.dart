// Statistik: Hardware-Werte des T-Embed live mit Verlauf (CPU je Kern, Speicher, Temperatur, Akku, WLAN)
// und die rechenintensivsten Tasks. Braucht Embo Zero ab 2.8.0.

import 'dart:convert';

import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../core/hw_stats.dart';
import '../../theme/n8_theme.dart';
import '../common.dart';
import '../widgets/line_chart.dart';
import '../widgets/n8_widgets.dart';

/// Zwei gut unterscheidbare Reihenfarben (geprüfte Standardpalette, je Hell/Dunkel).
Color seriesColor(N8Look l, int i) => switch (i) {
  0 => l.light ? const Color(0xFF257DE0) : const Color(0xFF338CED),
  _ => l.light ? const Color(0xFFF47230) : const Color(0xFFE76624),
};

String fmtUptime(int s) {
  final d = s ~/ 86400, h = s % 86400 ~/ 3600, m = s % 3600 ~/ 60;
  if (d > 0) return '$d T $h h';
  if (h > 0) return '$h h $m min';
  return '$m min ${s % 60} s';
}

class StatsPage extends StatefulWidget {
  final AppController c;
  const StatsPage(this.c, {super.key});
  @override
  State<StatsPage> createState() => _StatsPageState();
}

class _StatsPageState extends State<StatsPage> {
  AppController get c => widget.c;
  HwStats get s => c.stats;

  /// Zeilen aus /ext/embo/crash.log (neueste zuerst), null = noch nicht gelesen.
  List<String>? _crashes;

  @override
  void initState() {
    super.initState();
    s.addListener(_changed);
    s.start(() => c.job == null ? c.device : null);
    _loadCrashes();
  }

  Future<void> _loadCrashes() async {
    final d = c.device;
    if (d == null) return;
    List<String> lines;
    try {
      final data = await d.read('/ext/embo/crash.log');
      lines = utf8.decode(data, allowMalformed: true).split('\n').where((x) => x.trim().isNotEmpty).toList().reversed.toList();
    } catch (_) {
      lines = const []; // keine Datei = kein Absturz aufgezeichnet (oder Firmware vor 2.8.3)
    }
    if (mounted) setState(() => _crashes = lines);
  }

  @override
  void dispose() {
    s.removeListener(_changed);
    s.stop();
    super.dispose();
  }

  void _changed() {
    if (mounted) setState(() {});
  }

  @override
  Widget build(BuildContext context) {
    final d = c.device;
    if (d == null) return PageBody(children: [NeedsDevice(c)]);
    final l = N8Scope.of(context);
    if (s.supported == false) {
      return PageBody(children: [
        Panel(
          'Statistik',
          icon: Icons.query_stats,
          child: Hint(
            'Die Firmware ${d.firmwareVersion} liefert noch keine Hardware-Werte. Ab Embo Zero 2.8.0 '
            'stehen hier CPU-Last je Kern, Speicher, Temperatur, Akku und WLAN als Verlauf. '
            'Unter „Firmware“ aktualisieren.',
            tone: N8Tone.warn,
          ),
        ),
      ]);
    }
    final h = s.history;
    final last = h.isEmpty ? null : h.last;
    final v = s.latest;
    final wide = MediaQuery.sizeOf(context).width > 1100;
    final accent = l.accent;

    Widget tile(String label, String value, String sub, IconData icon) => Glass(
      padding: const EdgeInsets.fromLTRB(16, 14, 16, 14),
      child: Row(
        children: [
          Icon(icon, size: 22, color: l.accent2),
          const SizedBox(width: 12),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(label.toUpperCase(),
                    style: TextStyle(color: l.textDim, fontSize: 10.5, letterSpacing: 1.1, fontWeight: FontWeight.w600)),
                const SizedBox(height: 2),
                Text(value, style: TextStyle(color: l.text, fontSize: 20, fontWeight: FontWeight.w700)),
                Text(sub, style: TextStyle(color: l.textFaint, fontSize: 11.5), overflow: TextOverflow.ellipsis),
              ],
            ),
          ),
        ],
      ),
    );

    String pct(double? x) => x == null ? '–' : '${x.round()} %';
    final heapFree = int.tryParse(v['heap.free'] ?? ''), heapMin = int.tryParse(v['heap.min'] ?? '');
    final psFree = int.tryParse(v['psram.free'] ?? '');
    final up = int.tryParse(v['uptime.s'] ?? '');
    final tiles = [
      tile('CPU', last?.cpu0 == null ? '–' : '${last!.cpu0!.round()} · ${last.cpu1?.round() ?? '–'} %',
          'Kern 0 · Kern 1 · ${v['cpu.mhz'] ?? '?'} MHz', Icons.memory),
      tile('RAM frei', heapFree == null ? '–' : fmtSize(heapFree), heapMin == null ? 'intern' : 'Tiefstwert ${fmtSize(heapMin)}',
          Icons.dns_outlined),
      tile('PSRAM frei', psFree == null ? '–' : fmtSize(psFree), 'von ${fmtSize(int.tryParse(v['psram.total'] ?? '') ?? 0)}',
          Icons.storage),
      tile('Temperatur', last?.temp == null ? '–' : '${last!.temp!.toStringAsFixed(1)} °C', 'Chip (ESP32-S3)', Icons.thermostat),
      tile('Laufzeit', up == null ? '–' : fmtUptime(up), '${v['tasks.count'] ?? '?'} Tasks', Icons.timer_outlined),
      tile('WLAN', v['wifi.connected'] == '1' ? '${v['wifi.rssi']} dBm' : 'aus',
          v['wifi.connected'] == '1' ? '${v['wifi.ssid']} · ${v['wifi.ip'] ?? ''}' : 'nicht verbunden', Icons.wifi),
    ];

    Panel chart(String title, IconData icon, LineChart child, {String? now}) => Panel(
      title,
      icon: icon,
      trailing: now == null ? null : Text(now, style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontFamily: n8Mono)),
      child: child,
    );

    final charts = [
      chart(
        'CPU-Last',
        Icons.speed,
        LineChart(series: [
          ChartSeries('Kern 0', seriesColor(l, 0), [for (final x in h) x.cpu0]),
          ChartSeries('Kern 1', seriesColor(l, 1), [for (final x in h) x.cpu1]),
        ], min: 0, max: 100, unit: ' %'),
      ),
      chart(
        'RAM belegt (intern)',
        Icons.dns_outlined,
        LineChart(series: [ChartSeries('RAM', accent, [for (final x in h) x.heapUsedPct])], min: 0, max: 100, unit: ' %'),
        now: pct(last?.heapUsedPct),
      ),
      chart(
        'PSRAM belegt',
        Icons.storage,
        LineChart(series: [ChartSeries('PSRAM', accent, [for (final x in h) x.psramUsedPct])], min: 0, max: 100, unit: ' %'),
        now: pct(last?.psramUsedPct),
      ),
      chart(
        'Temperatur',
        Icons.thermostat,
        LineChart(series: [ChartSeries('Temperatur', accent, [for (final x in h) x.temp])], unit: ' °C', decimals: 1, minSpan: 4),
        now: last?.temp == null ? '–' : '${last!.temp!.toStringAsFixed(1)} °C',
      ),
      chart(
        'Akku',
        Icons.battery_std,
        LineChart(series: [ChartSeries('Akku', accent, [for (final x in h) x.battery])], min: 0, max: 100, unit: ' %'),
        now: last?.battery == null ? '–' : '${last!.battery!.round()} %${last.batteryMv == null ? '' : ' · ${(last.batteryMv! / 1000).toStringAsFixed(2)} V'}',
      ),
      chart(
        'WLAN-Signal',
        Icons.wifi,
        LineChart(series: [ChartSeries('Signal', accent, [for (final x in h) x.rssi])], min: -100, max: -20, unit: ' dBm'),
        now: last?.rssi == null ? 'aus' : '${last!.rssi!.round()} dBm',
      ),
    ];

    final taskPanel = Panel(
      'Rechenzeit je Task',
      icon: Icons.list_alt,
      count: '${s.tasks.length}',
      child: s.tasks.isEmpty
          ? const Hint('Kommt mit der nächsten Messung.')
          : Column(
              children: [
                for (final t in s.tasks)
                  Padding(
                    padding: const EdgeInsets.symmetric(vertical: 4),
                    child: Row(
                      children: [
                        SizedBox(
                          width: 150,
                          child: Text(t.name,
                              style: TextStyle(color: l.text, fontFamily: n8Mono, fontSize: 12.5), overflow: TextOverflow.ellipsis),
                        ),
                        Expanded(
                          child: ClipRRect(
                            borderRadius: BorderRadius.circular(4),
                            child: LinearProgressIndicator(
                              value: (t.cpu / 100).clamp(0, 1),
                              minHeight: 8,
                              backgroundColor: l.surface(.10),
                              color: t.core == 1 ? seriesColor(l, 1) : seriesColor(l, 0),
                            ),
                          ),
                        ),
                        SizedBox(
                          width: 64,
                          child: Text('${t.cpu.toStringAsFixed(1)} %',
                              textAlign: TextAlign.right, style: TextStyle(color: l.text, fontFamily: n8Mono, fontSize: 12.5)),
                        ),
                        SizedBox(
                          width: 110,
                          child: Text('Kern ${t.core < 0 ? 'beide' : t.core} · ${t.stackFree} B',
                              textAlign: TextAlign.right, style: TextStyle(color: l.textDim, fontSize: 11.5)),
                        ),
                      ],
                    ),
                  ),
                const SizedBox(height: 6),
                const Hint('Balkenfarbe = Kern (blau 0, orange 1). Rechts der kleinste freie Stack seit dem Start.'),
              ],
            ),
    );

    final crashes = _crashes;
    final crashPanel = Panel(
      'Abstürze',
      icon: Icons.report_gmailerrorred_outlined,
      count: crashes == null ? null : '${crashes.length}',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text('Letzter Neustart: ${d.resetReason.isEmpty ? 'unbekannt' : d.resetReason}'
              '${d.lastCrash.isEmpty ? '' : ' · ${d.lastCrash}'}',
              style: TextStyle(color: d.lastCrash.isEmpty ? l.textDim : l.text, fontSize: 12.5)),
          const SizedBox(height: 8),
          if (crashes == null)
            const Hint('Lese /ext/embo/crash.log …')
          else if (crashes.isEmpty)
            const Hint('Keine Abstürze aufgezeichnet.', tone: N8Tone.ok)
          else
            for (final x in crashes.take(12))
              Padding(
                padding: const EdgeInsets.symmetric(vertical: 2),
                child: SelectableText(x, style: TextStyle(color: l.text, fontFamily: n8Mono, fontSize: 12)),
              ),
          const SizedBox(height: 6),
          const Hint('Das Gerät schreibt nach jedem Absturz (Panic, Watchdog, Unterspannung) eine Zeile auf die SD-Karte. '
              'Bei einem Fehlerbericht bitte mitschicken.'),
        ],
      ),
    );

    Widget grid(List<Widget> items, int cols) => Column(
      children: [
        for (var i = 0; i < items.length; i += cols) ...[
          if (i > 0) const SizedBox(height: 16),
          Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              for (var k = 0; k < cols; k++) ...[
                if (k > 0) const SizedBox(width: 16),
                Expanded(child: i + k < items.length ? items[i + k] : const SizedBox()),
              ],
            ],
          ),
        ],
      ],
    );

    final narrow = MediaQuery.sizeOf(context).width < 700;
    return PageBody(children: [
      grid(tiles, wide ? 3 : (narrow ? 1 : 2)),
      if (s.error.isNotEmpty) Hint('Letzte Abfrage: ${s.error}', tone: N8Tone.warn),
      grid(charts, narrow ? 1 : 2),
      taskPanel,
      crashPanel,
      Buttons([
        N8Button(s.paused ? 'Weiter' : 'Anhalten',
            icon: s.paused ? Icons.play_arrow : Icons.pause, small: true, onPressed: () => setState(() => s.paused = !s.paused)),
        N8Button('Verlauf leeren', icon: Icons.delete_sweep_outlined, small: true, onPressed: s.clear),
        Text('Eine Messung pro Sekunde, Verlauf ${HwStats.keep ~/ 60} Minuten. Pausiert während Übertragungen.',
            style: TextStyle(color: l.textFaint, fontSize: 11.5)),
      ]),
    ]);
  }
}
