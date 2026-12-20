// Hauptfenster im T-Embed-Look: Seitenleiste (breit) bzw. untere Leiste (schmal, Android), Statuszeile,
// Seiten, Auftragsleiste mit LED-Ring.

import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../firmware/releases.dart';
import '../../theme/n8_theme.dart';
import '../../version.dart';
import '../common.dart';
import '../widgets/connect_sheet.dart';
import '../widgets/hardware.dart';
import '../widgets/n8_widgets.dart';
import '../widgets/startup_gate.dart';
import 'apps_page.dart';
import 'config_page.dart';
import 'device_page.dart';
import 'files_page.dart';
import 'firmware_page.dart';
import 'flasher_page.dart';
import 'sd_page.dart';
import 'settings_page.dart';
import 'embo_page.dart';
import 'stats_page.dart';

class HomeShell extends StatefulWidget {
  final AppController c;
  const HomeShell(this.c, {super.key});
  @override
  State<HomeShell> createState() => _HomeShellState();
}

class _HomeShellState extends State<HomeShell> {
  String page = 'device';
  AppController get c => widget.c;

  @override
  void initState() {
    super.initState();
    c.message.addListener(_toast);
  }

  @override
  void dispose() {
    c.message.removeListener(_toast);
    super.dispose();
  }

  void _toast() {
    final m = c.message.value;
    if (m == null || !mounted) return;
    c.message.value = null;
    ScaffoldMessenger.of(context)
      ..hideCurrentSnackBar()
      ..showSnackBar(SnackBar(content: Text(m), duration: const Duration(seconds: 5)));
  }

  @override
  Widget build(BuildContext context) {
    final w = MediaQuery.sizeOf(context).width;
    final compact = w < 980;
    final d = c.device;
    final updates = mergeApps(c.catalog, c.installed).where((r) => r.state == AppState.update).length;
    final fwNew = d != null && c.release != null && isNewer(c.release!.version, d.firmwareVersion);
    // Firmware ohne Fork-Update-Kanal (Upstream oder vor dh3): WLAN-Updates kämen vom Original → Umstieg anbieten.
    final oldFw = d != null && !hasForkUpdateChannel(d.firmwareVersion);
    final items = [
      const N8MenuItem('device', 'Gerät', Icons.developer_board),
      const N8MenuItem('stats', 'Statistik', Icons.query_stats),
      const N8MenuItem('embo', 'Embo', Icons.pets),
      const N8MenuItem('config', 'Anpassen', Icons.palette_outlined),
      const N8MenuItem('files', 'Dateien', Icons.folder_outlined),
      N8MenuItem('apps', 'Apps', Icons.extension_outlined, badge: updates),
      const N8MenuItem('sd', 'SD-Karte', Icons.sd_card_outlined),
      N8MenuItem('firmware', 'Firmware', Icons.system_update_alt, badge: fwNew ? 1 : 0),
      N8MenuItem('flasher', 'Flasher', Icons.bolt, badge: oldFw ? 1 : 0),
      const N8MenuItem('settings', 'Einstellungen', Icons.tune),
    ];
    final sd = c.sdSpace;
    final batt = c.power['charge_level'] ?? c.power['charge.level'];
    final strip = <StripItem>[
      d != null
          ? const StripItem(N8Tone.ok, 'Verbunden')
          : c.connecting
          ? StripItem(N8Tone.warn, c.connectStatus.isEmpty ? 'Verbinde …' : c.connectStatus)
          : StripItem(
              N8Tone.idle,
              'Nicht verbunden',
              value: c.connectStatus.isEmpty ? null : c.connectStatus,
              long: true,
            ),
      if (d != null) StripItem(N8Tone.plain, 'Firmware', value: d.firmwareVersion),
      if (d != null && d.board.isNotEmpty)
        StripItem(N8Tone.plain, 'Board', value: d.board.replaceFirst('lilygo_', ''), long: true),
      if (sd != null) StripItem(N8Tone.plain, 'SD frei', value: fmtSize(sd.$2)),
      if (batt != null) StripItem(N8Tone.plain, 'Akku', value: '$batt %'),
    ];
    final job = c.job;
    final stripRight = <StripItem>[
      if (c.release != null) StripItem(N8Tone.plain, 'Release', value: c.release!.version, long: true),
      if (job != null)
        StripItem(N8Tone.warn, job.title, value: job.progress == null ? null : '${(job.progress! * 100).round()} %'),
    ];

    final body = switch (page) {
      'stats' => StatsPage(c),
      'embo' => EmboPage(c),
      'config' => ConfigPage(c),
      'files' => FilesPage(c),
      'apps' => AppsPage(c),
      'sd' => SdPage(c),
      'firmware' => FirmwarePage(c),
      'flasher' => FlasherPage(c),
      'settings' => SettingsPage(c),
      _ => DevicePage(c),
    };

    final banner = (c.appUpdate != null && !c.startupGate) || (fwNew && page != 'firmware' && page != 'flasher')
        ? _UpdateBanner(
            c,
            fwNew: fwNew && page != 'firmware' && page != 'flasher',
            oldFw: oldFw,
            onFirmware: () => setState(() => page = oldFw ? 'flasher' : 'firmware'),
          )
        : null;
    final content = Column(
      children: [
        _StatusBar(c, title: items.firstWhere((m) => m.key == page).label, compact: compact, left: strip, right: stripRight),
        ?banner,
        Expanded(
          child: Center(
            child: ConstrainedBox(
              constraints: const BoxConstraints(maxWidth: 1280),
              child: KeyedSubtree(key: ValueKey(page), child: body),
            ),
          ),
        ),
        if (job != null) _JobBar(c, job),
      ],
    );
    void go(String k) => setState(() => page = k);
    return Scaffold(
      backgroundColor: Colors.transparent,
      body: N8Background(
        child: SafeArea(
          child: c.startupGate
              ? StartupGate(c)
              : compact
              ? Column(
                  children: [
                    Expanded(child: content),
                    _BottomNav(items: items, active: page, onSelect: go),
                  ],
                )
              : Row(
                  crossAxisAlignment: CrossAxisAlignment.stretch,
                  children: [
                    _Sidebar(c, items: items, active: page, onSelect: go),
                    Expanded(child: content),
                  ],
                ),
        ),
      ),
    );
  }
}

/// Seitenleiste (breite Fenster): Marke, Menü, Verbindungskarte.
class _Sidebar extends StatelessWidget {
  final AppController c;
  final List<N8MenuItem> items;
  final String active;
  final ValueChanged<String> onSelect;
  const _Sidebar(this.c, {required this.items, required this.active, required this.onSelect});

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    return Container(
      width: 236,
      margin: const EdgeInsets.fromLTRB(14, 14, 0, 14),
      padding: const EdgeInsets.fromLTRB(12, 18, 12, 12),
      decoration: brushed(l, radius: 22),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(6, 0, 6, 18),
            child: Row(
              children: [
                const N8Logo(size: 42),
                const SizedBox(width: 10),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text('Embo Zero', style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: 15.5, height: 1.1)),
                      Text('Studio', style: TextStyle(color: l.accent2, fontWeight: FontWeight.w600, fontSize: 12.5)),
                    ],
                  ),
                ),
              ],
            ),
          ),
          for (final m in items) _NavTile(m, selected: m.key == active, onTap: () => onSelect(m.key)),
          const Spacer(),
          _ConnectionCard(c),
        ],
      ),
    );
  }
}

class _NavTile extends StatelessWidget {
  final N8MenuItem m;
  final bool selected;
  final VoidCallback onTap;
  const _NavTile(this.m, {required this.selected, required this.onTap});
  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final fg = selected ? l.accent2 : l.textDim;
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 2),
      child: Material(
        color: Colors.transparent,
        child: InkWell(
          borderRadius: BorderRadius.circular(12),
          onTap: onTap,
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 160),
            padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
            decoration: BoxDecoration(
              borderRadius: BorderRadius.circular(12),
              gradient: selected
                  ? LinearGradient(colors: [l.accent.withValues(alpha: .20), l.accent.withValues(alpha: .04)])
                  : null,
              border: selected ? Border(left: BorderSide(color: l.accent, width: 3)) : null,
            ),
            child: Row(
              children: [
                Icon(m.icon, size: 19, color: fg),
                const SizedBox(width: 12),
                Expanded(
                  child: Text(m.label, style: TextStyle(color: selected ? l.accent2 : l.text.withValues(alpha: .82), fontWeight: FontWeight.w600, fontSize: 14)),
                ),
                if (m.badge > 0) CountBadge(m.badge),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

/// Verbindungszustand unten in der Seitenleiste, mit Knopf zum Verbinden/Trennen.
class _ConnectionCard extends StatelessWidget {
  final AppController c;
  const _ConnectionCard(this.c);
  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final d = c.device;
    final tone = d != null ? N8Colors.green : (c.connecting ? N8Colors.amber : N8Colors.grey);
    final title = d != null ? 'Verbunden · ${c.connection}' : (c.connecting ? 'Verbinde …' : 'Nicht verbunden');
    final sub = d != null ? 'Firmware ${d.firmwareVersion}' : (c.connectStatus.isEmpty ? 'USB, WLAN oder Bluetooth' : c.connectStatus);
    return Container(
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: Colors.black.withValues(alpha: l.light ? .04 : .25),
        borderRadius: BorderRadius.circular(14),
        border: Border.all(color: l.light ? const Color(0x14000000) : l.surface(.12)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Row(
            children: [
              Container(
                width: 8,
                height: 8,
                decoration: BoxDecoration(shape: BoxShape.circle, color: tone, boxShadow: [BoxShadow(color: tone, blurRadius: 8)]),
              ),
              const SizedBox(width: 8),
              Expanded(child: Text(title, style: TextStyle(color: l.text, fontWeight: FontWeight.w600, fontSize: 12.5))),
            ],
          ),
          const SizedBox(height: 4),
          Text(sub, maxLines: 2, overflow: TextOverflow.ellipsis, style: TextStyle(color: l.textDim, fontFamily: n8Mono, fontSize: 10.5)),
          const SizedBox(height: 10),
          d == null
              ? N8Button(
                  c.connecting ? 'Verbinde …' : 'Verbinden',
                  icon: Icons.link,
                  kind: N8BtnKind.primary,
                  small: true,
                  expand: true,
                  onPressed: c.connecting ? null : () => showConnectSheet(context, c),
                )
              : N8Button('Trennen', icon: Icons.link_off, small: true, expand: true, onPressed: () => c.disconnect()),
        ],
      ),
    );
  }
}

/// Statusleiste oben: Seitentitel und Gerätewerte in Monoschrift (wie die Statuszeile des Geräts).
class _StatusBar extends StatelessWidget {
  final AppController c;
  final String title;
  final bool compact;
  final List<StripItem> left, right;
  const _StatusBar(this.c, {required this.title, required this.compact, required this.left, required this.right});
  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    Widget item(StripItem s) => Padding(
      padding: const EdgeInsets.only(left: 16),
      child: Text.rich(
        TextSpan(
          children: [
            if (s.value != null) TextSpan(text: '${s.label} ', style: TextStyle(color: l.textDim)),
            TextSpan(
              text: s.value ?? s.label,
              style: TextStyle(color: s.tone == N8Tone.plain ? l.accent2 : toneColor(s.tone), fontWeight: FontWeight.w600),
            ),
          ],
        ),
        maxLines: 1,
        overflow: TextOverflow.ellipsis,
        style: const TextStyle(fontFamily: n8Mono, fontSize: 11.5),
      ),
    );
    final d = c.device;
    return Container(
      height: compact ? 54 : 48,
      margin: EdgeInsets.fromLTRB(14, compact ? 8 : 14, 14, 0),
      padding: const EdgeInsets.symmetric(horizontal: 16),
      decoration: brushed(l, radius: 14),
      child: Row(
        children: [
          if (compact) ...[const N8Logo(size: 30), const SizedBox(width: 10)],
          Text(title, style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: 15)),
          Expanded(
            child: ClipRect(
              child: SingleChildScrollView(
                scrollDirection: Axis.horizontal,
                reverse: true,
                child: Row(
                  children: [
                    for (final s in compact ? [...left.where((s) => s.label == 'Akku'), ...right.where((s) => s.tone == N8Tone.warn)] : [...left.skip(1), ...right])
                      item(s),
                  ],
                ),
              ),
            ),
          ),
          if (compact) ...[
            const SizedBox(width: 8),
            d == null
                ? N8Button('', icon: Icons.link, kind: N8BtnKind.primary, small: true, onPressed: c.connecting ? null : () => showConnectSheet(context, c))
                : N8Button('', icon: Icons.link_off, small: true, onPressed: () => c.disconnect()),
          ],
        ],
      ),
    );
  }
}

/// Untere Navigationsleiste (schmale Fenster, Android).
class _BottomNav extends StatelessWidget {
  final List<N8MenuItem> items;
  final String active;
  final ValueChanged<String> onSelect;
  const _BottomNav({required this.items, required this.active, required this.onSelect});
  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    return Container(
      height: 66,
      margin: const EdgeInsets.fromLTRB(10, 6, 10, 10),
      decoration: brushed(l, radius: 22),
      child: Row(
        children: [
          for (final m in items)
            Expanded(
              child: InkWell(
                borderRadius: BorderRadius.circular(16),
                onTap: () => onSelect(m.key),
                child: Column(
                  mainAxisAlignment: MainAxisAlignment.center,
                  children: [
                    Badge(
                      isLabelVisible: m.badge > 0,
                      label: Text('${m.badge}'),
                      backgroundColor: l.accent,
                      child: Icon(m.icon, size: 21, color: m.key == active ? l.accent2 : l.textDim),
                    ),
                    const SizedBox(height: 3),
                    Text(
                      m.key == 'settings' ? 'Optionen' : m.label,
                      maxLines: 1,
                      overflow: TextOverflow.fade,
                      softWrap: false,
                      style: TextStyle(color: m.key == active ? l.accent2 : l.textDim, fontSize: 10, fontWeight: FontWeight.w600),
                    ),
                  ],
                ),
              ),
            ),
        ],
      ),
    );
  }
}

/// Hinweis auf neue Versionen: App-Selbstupdate und Firmware des verbundenen Geräts.
class _UpdateBanner extends StatelessWidget {
  final AppController c;
  final bool fwNew;
  final bool oldFw; // Firmware ohne Fork-Update-Kanal → Komplett-Flash über den Flasher
  final VoidCallback onFirmware;
  const _UpdateBanner(this.c, {required this.fwNew, required this.oldFw, required this.onFirmware});

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final u = c.appUpdate;
    Widget row(IconData icon, String text, List<Widget> actions) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 3),
      child: Row(
        children: [
          Icon(icon, size: 18, color: l.accent),
          const SizedBox(width: 10),
          Expanded(
            child: Text(
              text,
              style: TextStyle(color: l.text, fontSize: 13, fontWeight: FontWeight.w600),
            ),
          ),
          ...actions,
        ],
      ),
    );
    return Padding(
      padding: const EdgeInsets.fromLTRB(18, 10, 18, 0),
      child: Center(
        child: ConstrainedBox(
          constraints: const BoxConstraints(maxWidth: 1280),
          child: Glass(
            padding: const EdgeInsets.fromLTRB(14, 8, 10, 8),
            radius: 16,
            child: Column(
              mainAxisSize: MainAxisSize.min,
              children: [
                if (u != null)
                  row(Icons.auto_awesome, '$appName ${u.version} ist da (installiert: $appVersion).', [
                    N8Button('Später', small: true, onPressed: c.skipAppUpdate),
                    const SizedBox(width: 6),
                    N8Button(
                      'Jetzt aktualisieren',
                      icon: Icons.system_update_alt,
                      small: true,
                      kind: N8BtnKind.primary,
                      onPressed: c.job == null ? c.installAppUpdate : null,
                    ),
                  ]),
                if (fwNew)
                  row(
                    Icons.memory,
                    oldFw
                        ? 'Firmware ${c.release!.version} verfügbar. Installiert ist ${c.device!.firmwareVersion}: '
                              'einmal per USB flashen, danach kommen Updates von Embo Zero.'
                        : 'Firmware ${c.release!.version} für den T-Embed verfügbar (installiert: ${c.device!.firmwareVersion}).',
                    [
                      N8Button(
                        oldFw ? 'Zum Flasher' : 'Zur Firmware',
                        icon: Icons.arrow_forward,
                        small: true,
                        kind: N8BtnKind.primary,
                        onPressed: onFirmware,
                      ),
                    ],
                  ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _JobBar extends StatelessWidget {
  final AppController c;
  final Job job;
  const _JobBar(this.c, this.job);
  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    return Padding(
      padding: const EdgeInsets.fromLTRB(18, 0, 18, 14),
      child: Glass(
        padding: const EdgeInsets.fromLTRB(12, 10, 10, 10),
        child: Row(
          children: [
            LedRing(size: 44, value: job.progress),
            const SizedBox(width: 12),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                mainAxisSize: MainAxisSize.min,
                children: [
                  Row(
                    children: [
                      Text(
                        job.title,
                        style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: 13.5),
                      ),
                      const SizedBox(width: 10),
                      Expanded(
                        child: Text(
                          job.text,
                          maxLines: 1,
                          overflow: TextOverflow.ellipsis,
                          style: TextStyle(color: l.textDim, fontSize: 12.5, fontFamily: n8Mono),
                        ),
                      ),
                      if (job.progress != null)
                        Text(
                          '${(job.progress! * 100).round()} %',
                          style: TextStyle(color: l.accent, fontWeight: FontWeight.w700, fontSize: 13),
                        ),
                    ],
                  ),
                  const SizedBox(height: 8),
                  ClipRRect(
                    borderRadius: BorderRadius.circular(99),
                    child: LinearProgressIndicator(
                      value: job.progress,
                      minHeight: 6,
                      backgroundColor: l.inputBg,
                      color: l.accent,
                    ),
                  ),
                ],
              ),
            ),
            const SizedBox(width: 12),
            N8Button(
              job.cancelled ? 'Bricht ab …' : 'Abbrechen',
              small: true,
              onPressed: job.cancelled ? null : c.cancelJob,
            ),
          ],
        ),
      ),
    );
  }
}
