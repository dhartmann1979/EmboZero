// Embo: die Tamagotchi-Abteilung. Embos Werte und ihr Verlauf (24 h), Pflege per Klick, die Orte, die Embo aus
// den WLAN-Netzen in seiner Nähe wiedererkennt (Aufenthaltszeit, Tageszeiten, Zuhause), und der letzte Scan.
// Braucht Embo Zero ab 3.1.0 (Property „embopet“, Befehle embo.pet.* und embo.env.*).

import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../theme/n8_theme.dart';
import '../common.dart';
import '../widgets/line_chart.dart';
import '../widgets/n8_widgets.dart';

/// Ein Ort, wie die Firmware ihn meldet.
class EmboPlace {
  final int index;
  final String name, label;
  final bool named;
  final int minutes, visits, scans, networks, first, last;
  final List<int> hours;
  const EmboPlace({
    required this.index,
    required this.name,
    required this.label,
    required this.named,
    required this.minutes,
    required this.visits,
    required this.scans,
    required this.networks,
    required this.first,
    required this.last,
    required this.hours,
  });
}

class EmboNet {
  final String ssid;
  final int rssi, channel;
  const EmboNet(this.ssid, this.rssi, this.channel);
}

/// Momentaufnahme von „embopet“.
class EmboState {
  final int now, satiety, mood, energy, look, born;
  final bool sleeping, wifi, busy;
  final int current, home, arrived, lastScan, lastAps, scans;
  final String hereLabel;
  final List<EmboPlace> places;
  final List<EmboNet> scan;
  final int histStep, histEnd;
  final List<int> hSatiety, hMood, hEnergy, hPlace;

  EmboState._({
    required this.now,
    required this.satiety,
    required this.mood,
    required this.energy,
    required this.look,
    required this.born,
    required this.sleeping,
    required this.wifi,
    required this.busy,
    required this.current,
    required this.home,
    required this.arrived,
    required this.lastScan,
    required this.lastAps,
    required this.scans,
    required this.hereLabel,
    required this.places,
    required this.scan,
    required this.histStep,
    required this.histEnd,
    required this.hSatiety,
    required this.hMood,
    required this.hEnergy,
    required this.hPlace,
  });

  /// Schlüssel kommen als „pet.mood“, „place.0.name“ … (ohne den Kategorie-Präfix) oder mit „embopet.“ davor.
  static EmboState? fromProperty(Map<String, String> raw) {
    final p = <String, String>{
      for (final e in raw.entries) (e.key.startsWith('embopet.') ? e.key.substring(8) : e.key): e.value,
    };
    if (!p.containsKey('pet.mood')) return null;
    int n(String k, [int d = 0]) => int.tryParse(p[k] ?? '') ?? d;
    List<int> list(String k) =>
        (p[k] ?? '').split(',').where((x) => x.isNotEmpty).map((x) => int.tryParse(x) ?? 0).toList();
    final count = n('env.count');
    final places = [
      for (var i = 0; i < count; i++)
        EmboPlace(
          index: i,
          name: p['place.$i.name'] ?? 'Ort',
          label: p['place.$i.label'] ?? p['place.$i.name'] ?? 'Ort',
          named: p['place.$i.named'] == '1',
          minutes: n('place.$i.minutes'),
          visits: n('place.$i.visits'),
          scans: n('place.$i.scans'),
          networks: n('place.$i.networks'),
          first: n('place.$i.first'),
          last: n('place.$i.last'),
          hours: list('place.$i.hours'),
        ),
    ];
    final scan = <EmboNet>[];
    for (var i = 0; p.containsKey('scan.$i.rssi'); i++) {
      scan.add(EmboNet(p['scan.$i.ssid'] ?? '', n('scan.$i.rssi'), n('scan.$i.ch')));
    }
    return EmboState._(
      now: n('time.now'),
      satiety: n('pet.satiety'),
      mood: n('pet.mood'),
      energy: n('pet.energy'),
      look: n('pet.look'),
      born: n('pet.born'),
      sleeping: p['pet.sleeping'] == '1',
      wifi: p['env.wifi'] == '1',
      busy: p['env.busy'] == '1',
      current: n('env.current', -1),
      home: n('env.home', -1),
      arrived: n('env.arrived'),
      lastScan: n('env.last_scan'),
      lastAps: n('env.last_aps'),
      scans: n('env.scans'),
      hereLabel: p['env.label'] ?? 'unterwegs',
      places: places,
      scan: scan,
      histStep: n('hist.step', 900),
      histEnd: n('hist.end'),
      hSatiety: list('hist.satiety'),
      hMood: list('hist.mood'),
      hEnergy: list('hist.energy'),
      hPlace: list('hist.place'),
    );
  }

  /// Bild wie am Gerät (EmboPetLook: 0 froh, 1 hungrig, 2 müde, 3 beleidigt, 4 schläft).
  String get picture => switch (look) {
    1 => 'hungry',
    2 => 'tired',
    3 => 'sad',
    4 => 'sleeping',
    _ => 'happy',
  };

  String get moodText => switch (look) {
    1 => 'hat Hunger',
    2 => 'ist müde',
    3 => 'ist beleidigt',
    4 => 'schläft',
    _ => mood >= 70 ? 'ist bester Laune' : 'ist zufrieden',
  };

  int get totalMinutes => places.fold(0, (a, b) => a + b.minutes);
}

String fmtMinutes(int m) {
  if (m < 60) return '$m min';
  if (m < 1440) return '${m ~/ 60} h ${(m % 60).toString().padLeft(2, '0')}';
  return '${m ~/ 1440} T ${m % 1440 ~/ 60} h';
}

String fmtAgo(int now, int ts) {
  if (ts == 0 || now == 0) return 'nie';
  final s = now - ts;
  if (s < 90) return 'gerade eben';
  return 'vor ${fmtMinutes(s ~/ 60)}';
}

class EmboPage extends StatefulWidget {
  final AppController c;
  const EmboPage(this.c, {super.key});
  @override
  State<EmboPage> createState() => _EmboPageState();
}

class _EmboPageState extends State<EmboPage> {
  AppController get c => widget.c;
  EmboState? _s;
  bool? _supported;
  String _reply = '';
  Timer? _timer;
  bool _polling = false;

  @override
  void initState() {
    super.initState();
    _poll();
    _timer = Timer.periodic(const Duration(seconds: 3), (_) => _poll());
  }

  @override
  void dispose() {
    _timer?.cancel();
    super.dispose();
  }

  Future<void> _poll() async {
    final d = c.device;
    if (d == null || c.job != null || _polling) return;
    _polling = true;
    try {
      final s = EmboState.fromProperty(await d.property('embopet'));
      if (mounted) {
        setState(() {
          _s = s;
          _supported = s != null;
        });
      }
    } catch (_) {
      if (mounted && _s == null) setState(() => _supported = false);
    } finally {
      _polling = false;
    }
  }

  Future<String> _cmd(String cmd) async {
    final d = c.device;
    if (d == null) return '';
    try {
      final r = await d.property('embo.$cmd');
      return r.values.isEmpty ? 'ok' : r.values.first;
    } catch (e) {
      return 'Fehler: $e';
    }
  }

  static const _petText = {
    'ok': '',
    'full': 'Embo ist satt.',
    'too_tired': 'Embo ist zu müde zum Spielen.',
    'woke_up': 'Embo ist aufgewacht.',
    'fell_asleep': 'Embo schläft jetzt.',
    'little': 'Embo freut sich, aber gerade erst gestreichelt.',
  };

  Future<void> _pet(String action, String done) async {
    final r = await _cmd('pet.$action');
    setState(() => _reply = (_petText[r]?.isNotEmpty ?? false) ? _petText[r]! : (r == 'ok' ? done : r));
    await _poll();
  }

  Future<void> _scan() async {
    final r = await _cmd('env.scan');
    setState(() => _reply = switch (r) {
      'ok' => 'Embo schaut sich um …',
      'wifi_off' => 'Das WLAN des T-Embed ist aus. Am Gerät „Umschauen“ wählen, oder WLAN im Schnellmenü einschalten.',
      'busy' => 'Embo schaut sich gerade schon um.',
      _ => r,
    });
    await Future<void>.delayed(const Duration(seconds: 4));
    await _poll();
  }

  Future<void> _rename(EmboPlace p) async {
    final name = await askText(context, 'Ort benennen', label: 'Name (leer = automatisch)', value: p.named ? p.name : '');
    if (name == null) return;
    await _cmd('env.rename.${p.index}.${name.replaceAll('\n', ' ')}');
    await _poll();
  }

  Future<void> _forget(EmboPlace p) async {
    if (!await confirm(context, 'Ort vergessen?', '„${p.label}“ mit ${fmtMinutes(p.minutes)} Aufenthalt wird gelöscht.',
        ok: 'Vergessen', danger: true)) {
      return;
    }
    await _cmd('env.forget.${p.index}');
    await _poll();
  }

  @override
  Widget build(BuildContext context) {
    final d = c.device;
    if (d == null) return PageBody(children: [NeedsDevice(c)]);
    final l = N8Scope.of(context);
    final s = _s;
    if (_supported == false) {
      return PageBody(children: [
        Panel(
          'Embo',
          icon: Icons.pets,
          child: Hint(
            'Die Firmware ${d.firmwareVersion} kennt die Embo-Abteilung noch nicht. Ab Embo Zero 3.1.0 stehen hier Embos '
            'Werte mit Verlauf, die Pflege, die Orte, die Embo wiedererkennt, und sein letzter Scan. '
            'Unter „Firmware“ aktualisieren.',
            tone: N8Tone.warn,
          ),
        ),
      ]);
    }
    if (s == null) return const PageBody(children: [Hint('Frage Embo …')]);

    final narrow = MediaQuery.sizeOf(context).width < 900;
    final ageDays = s.born > 0 && s.now > s.born ? (s.now - s.born) ~/ 86400 : 0;

    Widget meter(String label, int v, Color color) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 5),
      child: Row(children: [
        SizedBox(width: 70, child: Text(label, style: TextStyle(color: l.textDim, fontSize: 12.5))),
        Expanded(
          child: ClipRRect(
            borderRadius: BorderRadius.circular(5),
            child: LinearProgressIndicator(value: v / 100, minHeight: 10, backgroundColor: l.surface(.10), color: color),
          ),
        ),
        SizedBox(
          width: 52,
          child: Text('$v %', textAlign: TextAlign.right, style: TextStyle(color: l.text, fontFamily: n8Mono, fontSize: 12.5)),
        ),
      ]),
    );
    const cFood = Color(0xFFFB923C), cMood = Color(0xFFFF5A7A), cEnergy = Color(0xFF34D399);

    final petPanel = Panel(
      'Embo',
      icon: Icons.pets,
      trailing: Text(ageDays == 0 ? 'neu geschlüpft' : '$ageDays Tage alt', style: TextStyle(color: l.textDim, fontSize: 12)),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Glass(
            padding: const EdgeInsets.all(8),
            radius: 18,
            child: Image.asset('assets/embo/${s.picture}.png', width: 136, height: 136, filterQuality: FilterQuality.medium),
          ),
          const SizedBox(width: 18),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text('Embo ${s.moodText}', style: TextStyle(color: l.text, fontSize: 18, fontWeight: FontWeight.w700)),
                Text(s.current >= 0 ? 'Gerade in ${s.hereLabel} · seit ${fmtMinutes(((s.now - s.arrived) ~/ 60).clamp(0, 1 << 30))}' : 'Ort unbekannt',
                    style: TextStyle(color: l.accent, fontSize: 12.5)),
                const SizedBox(height: 8),
                meter('Futter', s.satiety, cFood),
                meter('Laune', s.mood, cMood),
                meter('Energie', s.energy, cEnergy),
                const SizedBox(height: 10),
                Wrap(spacing: 8, runSpacing: 8, children: [
                  N8Button('Füttern', icon: Icons.restaurant, small: true, onPressed: () => _pet('feed', 'Mmh, lecker!')),
                  N8Button('Streicheln', icon: Icons.favorite_border, small: true, onPressed: () => _pet('pet', 'Schnurr …')),
                  N8Button('Spielen', icon: Icons.sports_esports_outlined, small: true, onPressed: () => _pet('play', 'Juhu!')),
                  N8Button(s.sleeping ? 'Aufwecken' : 'Schlafen legen',
                      icon: s.sleeping ? Icons.wb_sunny_outlined : Icons.bedtime_outlined,
                      small: true,
                      onPressed: () => _pet('sleep', s.sleeping ? 'Guten Morgen!' : 'Gute Nacht!')),
                ]),
                if (_reply.isNotEmpty) ...[const SizedBox(height: 8), Hint(_reply, icon: Icons.chat_bubble_outline)],
              ],
            ),
          ),
        ],
      ),
    );

    final hours = s.hSatiety.length;
    final histPanel = Panel(
      'Verlauf (24 Stunden)',
      icon: Icons.show_chart,
      trailing: Text('alle ${s.histStep ~/ 60} min', style: TextStyle(color: l.textDim, fontSize: 12)),
      child: hours < 2
          ? const Hint('Embo sammelt noch: alle 15 Minuten kommt ein Punkt dazu.')
          : LineChart(
              series: [
                ChartSeries('Futter', cFood, [for (final v in s.hSatiety) v.toDouble()]),
                ChartSeries('Laune', cMood, [for (final v in s.hMood) v.toDouble()]),
                ChartSeries('Energie', cEnergy, [for (final v in s.hEnergy) v.toDouble()]),
              ],
              min: 0,
              max: 100,
              unit: ' %',
              step: s.histStep.toDouble(),
              height: 190,
            ),
    );

    Widget tile(String label, String value, String sub, IconData icon) => Glass(
      padding: const EdgeInsets.fromLTRB(16, 14, 16, 14),
      child: Row(children: [
        Icon(icon, size: 22, color: l.accent2),
        const SizedBox(width: 12),
        Expanded(
          child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
            Text(label.toUpperCase(),
                style: TextStyle(color: l.textDim, fontSize: 10.5, letterSpacing: 1.1, fontWeight: FontWeight.w600)),
            const SizedBox(height: 2),
            Text(value,
                style: TextStyle(color: l.text, fontSize: 18, fontWeight: FontWeight.w700), overflow: TextOverflow.ellipsis),
            Text(sub, style: TextStyle(color: l.textFaint, fontSize: 11.5), overflow: TextOverflow.ellipsis),
          ]),
        ),
      ]),
    );
    final homeLabel = s.home >= 0 && s.home < s.places.length ? s.places[s.home].label : '–';
    final tiles = [
      tile('Hier', s.current >= 0 ? s.hereLabel : 'unterwegs', '${s.lastAps} Netze beim letzten Scan', Icons.place_outlined),
      tile('Zuhause', homeLabel, s.home >= 0 ? 'meiste Zeit nachts' : 'braucht eine Nacht', Icons.home_outlined),
      tile('Orte', '${s.places.length}', '${fmtMinutes(s.totalMinutes)} erfasst', Icons.map_outlined),
      tile('Umgeschaut', '${s.scans}×', 'zuletzt ${fmtAgo(s.now, s.lastScan)}', Icons.radar),
    ];

    final sorted = [...s.places]..sort((a, b) => b.minutes.compareTo(a.minutes));
    final total = s.totalMinutes;
    final placesPanel = Panel(
      'Orte',
      icon: Icons.map_outlined,
      count: '${s.places.length}',
      child: sorted.isEmpty
          ? const Hint('Noch keine Orte. Embo schaut sich alle 10 Minuten um, wenn das WLAN des T-Embed an ist und keine '
              'App läuft. Am Gerät geht es sofort mit „Umschauen“.')
          : Column(children: [
              for (final p in sorted) _PlaceRow(p, s, total, onRename: () => _rename(p), onForget: () => _forget(p)),
              const SizedBox(height: 6),
              const Hint('Die Balken rechts zeigen, zu welcher Tageszeit Embo dort war (0 bis 23 Uhr). „Zuhause“ ist der Ort '
                  'mit der meisten Zeit nachts. Gespeichert werden nur Prüfsummen der Netze und der Name des stärksten Netzes, '
                  'auf der SD-Karte (/ext/embo/places.dat).'),
            ]),
    );

    final scanPanel = Panel(
      'Letzter Scan',
      icon: Icons.radar,
      trailing: Text(fmtAgo(s.now, s.lastScan), style: TextStyle(color: l.textDim, fontSize: 12)),
      child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
        if (s.scan.isEmpty)
          const Hint('Seit dem Start noch kein Scan.')
        else
          for (final n in s.scan)
            Padding(
              padding: const EdgeInsets.symmetric(vertical: 3),
              child: Row(children: [
                Icon(Icons.wifi, size: 16, color: l.accent2),
                const SizedBox(width: 8),
                Expanded(
                  child: Text(n.ssid.isEmpty ? '(versteckt)' : n.ssid,
                      style: TextStyle(color: n.ssid.isEmpty ? l.textDim : l.text, fontSize: 12.5), overflow: TextOverflow.ellipsis),
                ),
                SizedBox(
                  width: 90,
                  child: ClipRRect(
                    borderRadius: BorderRadius.circular(4),
                    child: LinearProgressIndicator(
                      value: ((n.rssi + 100) / 70).clamp(0.02, 1.0),
                      minHeight: 6,
                      backgroundColor: l.surface(.10),
                      color: l.accent,
                    ),
                  ),
                ),
                SizedBox(
                  width: 110,
                  child: Text('${n.rssi} dBm · K ${n.channel}',
                      textAlign: TextAlign.right, style: TextStyle(color: l.textDim, fontFamily: n8Mono, fontSize: 12)),
                ),
              ]),
            ),
        const SizedBox(height: 10),
        Buttons([
          N8Button(s.busy ? 'Schaut sich um …' : 'Jetzt umschauen',
              icon: Icons.radar, small: true, kind: N8BtnKind.primary, onPressed: s.busy ? null : _scan),
          Text(s.wifi ? 'WLAN am Gerät ist an.' : 'WLAN am Gerät ist aus: Embo scannt nur am Gerät selbst.',
              style: TextStyle(color: l.textFaint, fontSize: 11.5)),
        ]),
      ]),
    );

    Widget grid(List<Widget> items, int cols) => Column(children: [
      for (var i = 0; i < items.length; i += cols) ...[
        if (i > 0) const SizedBox(height: 16),
        Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
          for (var k = 0; k < cols; k++) ...[
            if (k > 0) const SizedBox(width: 16),
            Expanded(child: i + k < items.length ? items[i + k] : const SizedBox()),
          ],
        ]),
      ],
    ]);

    return PageBody(children: [
      narrow ? Column(children: [petPanel, const SizedBox(height: 16), histPanel]) : grid([petPanel, histPanel], 2),
      grid(tiles, narrow ? 2 : 4),
      placesPanel,
      scanPanel,
    ]);
  }
}

class _PlaceRow extends StatelessWidget {
  final EmboPlace p;
  final EmboState s;
  final int total;
  final VoidCallback onRename, onForget;
  const _PlaceRow(this.p, this.s, this.total, {required this.onRename, required this.onForget});

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final here = p.index == s.current;
    final maxH = p.hours.fold<int>(1, (a, b) => b > a ? b : a);
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 6),
      child: Row(children: [
        Icon(p.index == s.home ? Icons.home_outlined : Icons.place_outlined, size: 20, color: here ? l.accent : l.textDim),
        const SizedBox(width: 10),
        Expanded(
          flex: 3,
          child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
            Text(p.label + (here ? '  · hier' : ''),
                style: TextStyle(color: here ? l.accent : l.text, fontSize: 13.5, fontWeight: FontWeight.w600),
                overflow: TextOverflow.ellipsis),
            Text(
                '${fmtMinutes(p.minutes)} · ${p.visits}× da · ${p.networks} Netze'
                '${p.label != p.name ? ' · ${p.name}' : ''}',
                style: TextStyle(color: l.textDim, fontSize: 11.5),
                overflow: TextOverflow.ellipsis),
            const SizedBox(height: 4),
            ClipRRect(
              borderRadius: BorderRadius.circular(4),
              child: LinearProgressIndicator(
                value: total == 0 ? 0 : (p.minutes / total).clamp(0.0, 1.0),
                minHeight: 6,
                backgroundColor: l.surface(.10),
                color: here ? l.accent : l.accent2,
              ),
            ),
          ]),
        ),
        const SizedBox(width: 16),
        // 24 Balken: Minuten je Tagesstunde
        SizedBox(
          width: 168,
          height: 34,
          child: Row(crossAxisAlignment: CrossAxisAlignment.end, children: [
            for (var h = 0; h < 24; h++)
              Expanded(
                child: Tooltip(
                  message: '$h Uhr: ${h < p.hours.length ? fmtMinutes(p.hours[h]) : '0 min'}',
                  child: Container(
                    margin: const EdgeInsets.symmetric(horizontal: .8),
                    height: 2 + 32 * ((h < p.hours.length ? p.hours[h] : 0) / maxH),
                    decoration: BoxDecoration(
                      color: (h >= 22 || h < 6) ? l.accent2.withValues(alpha: .85) : l.accent.withValues(alpha: .85),
                      borderRadius: BorderRadius.circular(2),
                    ),
                  ),
                ),
              ),
          ]),
        ),
        const SizedBox(width: 10),
        IconButton(tooltip: 'Benennen', icon: Icon(Icons.edit_outlined, size: 18, color: l.textDim), onPressed: onRename),
        IconButton(tooltip: 'Vergessen', icon: Icon(Icons.delete_outline, size: 18, color: l.textDim), onPressed: onForget),
      ]),
    );
  }
}
