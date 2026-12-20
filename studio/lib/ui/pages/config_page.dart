// Anpassen: Theme, WLAN-Netze und FRN-Zugang des T-Embed bequem am Rechner einstellen.

import 'dart:io';

import 'package:file_selector/file_selector.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../device/device.dart';
import '../../device/device_config.dart';
import '../../device/rpc.dart';
import '../../proto/flipper.pb.dart' show CommandStatus;
import '../../theme/n8_theme.dart';
import '../common.dart';
import '../widgets/n8_widgets.dart';

class ConfigPage extends StatefulWidget {
  final AppController c;
  const ConfigPage(this.c, {super.key});
  @override
  State<ConfigPage> createState() => _ConfigPageState();
}

class _ConfigPageState extends State<ConfigPage> {
  AppController get c => widget.c;
  String tab = 'theme';

  // Theme
  DeviceTheme? theme;
  bool themeOld = false; // Firmware ohne Eigenschaft „theme“
  String customHex = '';

  // WLAN
  List<WifiNetwork>? nets;
  String? pending;

  // FRN
  FrnCodeplug? frn;
  bool frnNew = false;
  int frnRev = 0; // erzwingt neue Felder nach Laden/Import

  Device? _loadedFor;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addPostFrameCallback((_) => _load());
  }

  Future<void> _load() async {
    final d = c.device;
    if (d == null) return;
    _loadedFor = d;
    switch (tab) {
      case 'theme':
        await c.deviceJob('Theme lesen', (d, j) async {
          try {
            theme = await d.readTheme();
            themeOld = false;
            c.deviceLed = theme!.ledShown;
            c.deviceLedKnown = theme!.hasLed;
          } on RpcError catch (e) {
            if (e.status != CommandStatus.ERROR_INVALID_PARAMETERS) rethrow;
            themeOld = true;
            theme = DeviceTheme();
          }
          customHex = theme!.custom == null ? '' : theme!.custom!.toRadixString(16).padLeft(6, '0').toUpperCase();
        }, quiet: true);
      case 'wifi':
        await c.deviceJob('WLAN-Netze lesen', (d, j) async {
          nets = await d.wifiNetworks();
          pending = await d.pendingWifi();
        }, quiet: true);
      case 'frn':
        await c.deviceJob('FRN-Codeplug lesen', (d, j) async {
          final cp = await d.readFrn();
          frnNew = cp == null;
          frn = cp ?? FrnCodeplug.empty();
          frnRev++;
        }, quiet: true);
    }
    if (mounted) setState(() {});
  }

  void _tab(String t) {
    setState(() => tab = t);
    _load();
  }

  @override
  Widget build(BuildContext context) {
    final d = c.device;
    if (d == null) return PageBody(children: [NeedsDevice(c)]);
    if (!identical(d, _loadedFor)) WidgetsBinding.instance.addPostFrameCallback((_) => _load());
    final body = switch (tab) {
      'wifi' => _wifi(context, d),
      'frn' => _frn(context, d),
      _ => _theme(context, d),
    };
    return PageBody(children: [
      Center(
        child: N8Seg<String>(
          items: const [('theme', 'Theme'), ('wifi', 'WLAN'), ('frn', 'FRN')],
          value: tab,
          onChanged: _tab,
        ),
      ),
      ...body,
    ]);
  }

  // ── Theme ────────────────────────────────────────────────────────────
  List<Widget> _theme(BuildContext context, Device d) {
    final l = N8Scope.of(context);
    final t = theme;
    if (t == null) return [const Panel('Theme', icon: Icons.palette_outlined, child: Hint('Lese das Theme vom Gerät …'))];
    Widget card(int i) {
      final p = themeProfiles[i];
      final sel = t.custom == null && t.profile == i;
      return GestureDetector(
        onTap: () => setState(() {
          t.profile = i;
          t.custom = null;
          customHex = '';
        }),
        child: MouseRegion(
          cursor: SystemMouseCursors.click,
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 150),
            width: 168,
            padding: const EdgeInsets.all(8),
            decoration: BoxDecoration(
              borderRadius: BorderRadius.circular(14),
              color: l.surface(sel ? .14 : .06),
              border: Border.all(color: sel ? l.accent : l.glassBorder, width: sel ? 2 : 1),
            ),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Container(
                  height: 62,
                  width: double.infinity,
                  decoration: BoxDecoration(color: Color(0xFF000000 | p.field), borderRadius: BorderRadius.circular(8)),
                  padding: const EdgeInsets.all(8),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text('Embo Zero',
                          style: TextStyle(color: Color(0xFF000000 | p.ink), fontFamily: n8Mono, fontWeight: FontWeight.w700, fontSize: 12)),
                      const Spacer(),
                      Container(height: 3, width: 70, color: Color(0xFF000000 | p.ink)),
                      const SizedBox(height: 4),
                      Container(height: 3, width: 46, color: Color(0xFF000000 | p.ink).withValues(alpha: .6)),
                    ],
                  ),
                ),
                const SizedBox(height: 7),
                Text(p.name, style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: 13)),
                Text(p.about, style: TextStyle(color: l.textDim, fontSize: 11), maxLines: 1, overflow: TextOverflow.ellipsis),
              ],
            ),
          ),
        ),
      );
    }

    final hexOk = RegExp(r'^[0-9a-fA-F]{6}$').hasMatch(customHex);
    return [
      if (themeOld)
        Hint('Die Firmware ${d.firmwareVersion} kann das Theme nicht melden und nicht vom Studio annehmen. '
            'Ab Embo Zero 2.8.0 geht beides.', tone: N8Tone.warn),
      Panel(
        'Farbprofil',
        icon: Icons.palette_outlined,
        child: Wrap(spacing: 12, runSpacing: 12, children: [for (var i = 0; i < themeProfiles.length; i++) card(i)]),
      ),
      Panel(
        'Eigene Farbe',
        icon: Icons.colorize,
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Row(
              crossAxisAlignment: CrossAxisAlignment.end,
              children: [
                Expanded(
                  child: N8Field(
                    key: ValueKey('hex-${t.custom}'),
                    label: 'Feldfarbe (Hex, z. B. 1E90FF)',
                    value: customHex,
                    mono: true,
                    formatters: [FilteringTextInputFormatter.allow(RegExp('[0-9a-fA-F]')), LengthLimitingTextInputFormatter(6)],
                    onChanged: (v) => setState(() {
                      customHex = v;
                      if (RegExp(r'^[0-9a-fA-F]{6}$').hasMatch(v)) t.custom = int.parse(v, radix: 16);
                    }),
                  ),
                ),
                const SizedBox(width: 12),
                Container(
                  width: 48,
                  height: 46,
                  decoration: BoxDecoration(
                    color: hexOk ? Color(0xFF000000 | int.parse(customHex, radix: 16)) : l.surface(.08),
                    borderRadius: BorderRadius.circular(10),
                    border: Border.all(color: l.glassBorder),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 10),
            Wrap(spacing: 8, runSpacing: 8, children: [
              for (final rgb in [0x1E90FF, 0xFF5F6D, 0x22C55E, 0xFACC15, 0xA855F7, 0x14B8A6, 0xF97316, 0xE5E7EB])
                GestureDetector(
                  onTap: () => setState(() {
                    t.custom = rgb;
                    customHex = rgb.toRadixString(16).padLeft(6, '0').toUpperCase();
                  }),
                  child: Container(
                    width: 28,
                    height: 28,
                    decoration: BoxDecoration(
                      color: Color(0xFF000000 | rgb),
                      shape: BoxShape.circle,
                      border: Border.all(color: t.custom == rgb ? l.text : l.glassBorder, width: t.custom == rgb ? 2 : 1),
                    ),
                  ),
                ),
            ]),
            const SizedBox(height: 8),
            const Hint('Eine eigene Farbe ersetzt das Profil; die Schrift wird schwarz wie im Farbwähler am Gerät.'),
          ],
        ),
      ),
      if (t.hasLed)
        Panel(
          'LED-Ring',
          icon: Icons.blur_circular,
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Wrap(spacing: 8, runSpacing: 8, children: [
                for (final (rgb, name) in ledColors)
                  Tooltip(
                    message: name,
                    child: GestureDetector(
                      onTap: () => setState(() => t.ledColor = rgb),
                      child: Container(
                        width: 28,
                        height: 28,
                        decoration: BoxDecoration(
                          color: rgb == 0 ? l.surface(.06) : Color(0xFF000000 | rgb),
                          shape: BoxShape.circle,
                          border: Border.all(
                              color: t.ledColor == rgb ? l.text : l.glassBorder, width: t.ledColor == rgb ? 2 : 1),
                        ),
                        child: rgb == 0 ? Icon(Icons.block, size: 16, color: l.textDim) : null,
                      ),
                    ),
                  ),
              ]),
              const SizedBox(height: 10),
              N8Slider(
                label: 'Helligkeit',
                valueText: '${t.ledBrightness} %',
                value: t.ledBrightness.toDouble().clamp(0, 100),
                min: 0,
                max: 100,
                divisions: 20,
                onChanged: (v) => setState(() => t.ledBrightness = v.round()),
              ),
              N8Select<int>(
                label: 'Effekt',
                value: t.ledEffect.clamp(0, ledEffects.length - 1),
                items: [for (var i = 0; i < ledEffects.length; i++) (i, ledEffects[i])],
                onChanged: (v) => setState(() => t.ledEffect = v ?? t.ledEffect),
              ),
              const SizedBox(height: 8),
              const Hint('Wie Sound & Display → LED am Gerät. Bei Übertragungen und beim Laden zeigt der Ring '
                  'zusätzlich den Fortschritt.'),
            ],
          ),
        ),
      if (t.hd)
        Panel(
          'Darstellung',
          icon: Icons.aspect_ratio,
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              N8Select<int>(
                label: 'Bildschirm-Skalierung',
                value: t.scale,
                items: [for (final (v, n) in themeScales) (v, n)],
                onChanged: (v) => setState(() => t.scale = v ?? t.scale),
              ),
              const SizedBox(height: 8),
              N8Switch(
                label: 'Native HD-Menüs',
                value: t.nativeMenus,
                onChanged: (v) => setState(() => t.nativeMenus = v),
              ),
              N8Switch(
                label: 'Feste HD-Statusleiste',
                value: t.hdStatusBar,
                onChanged: (v) => setState(() => t.hdStatusBar = v),
              ),
            ],
          ),
        ),
      Buttons([
        N8Button(
          'Aufs Gerät übertragen',
          icon: Icons.send_to_mobile,
          kind: N8BtnKind.primary,
          onPressed: themeOld || (customHex.isNotEmpty && !hexOk)
              ? null
              : () => c.deviceJob('Theme übertragen', (d, j) async {
                  try {
                    await d.applyTheme(t);
                    c.say('Theme übertragen.');
                  } on RpcError catch (e) {
                    if (e.status == CommandStatus.ERROR_APP_SYSTEM_LOCKED) {
                      c.say('Am Gerät läuft gerade eine App. Bitte zum Hauptbildschirm zurück und erneut übertragen.',
                          error: true);
                      return;
                    }
                    rethrow;
                  }
                  await Future<void>.delayed(const Duration(milliseconds: 600));
                  theme = await d.readTheme();
                  c.deviceLed = theme!.ledShown;
                  c.deviceLedKnown = theme!.hasLed;
                  c.changed();
                  if (mounted) setState(() {});
                }),
        ),
        N8Button('Neu lesen', icon: Icons.refresh, small: true, onPressed: _load),
      ]),
    ];
  }

  // ── WLAN ─────────────────────────────────────────────────────────────
  Future<void> _editWifi({WifiNetwork? net}) async {
    final d = c.device;
    if (d == null) return;
    var ssid = net?.ssid ?? '';
    var pw = '';
    if (net != null) pw = await c.deviceJob('Passwort lesen', (d, j) => d.wifiPassword(net), quiet: true) ?? '';
    if (!mounted) return;
    final ok = await showN8Dialog<bool>(
      context,
      title: net == null ? 'WLAN-Netz hinzufügen' : 'WLAN-Netz bearbeiten',
      subtitle: 'Das T-Embed speichert das Passwort auf der SD-Karte (/ext/wifi) und nutzt es beim Verbinden.',
      body: (ctx) => Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          if (net == null)
            N8Field(label: 'Netzname (SSID)', value: ssid, icon: Icons.wifi, onChanged: (v) => ssid = v)
          else
            KV('Netz', net.ssid),
          const SizedBox(height: 10),
          N8Field(label: 'Passwort', value: pw, password: true, icon: Icons.key, onChanged: (v) => pw = v),
        ],
      ),
      actions: (ctx) => [
        N8Button('Abbrechen', onPressed: () => Navigator.pop(ctx, false)),
        N8Button('Speichern', kind: N8BtnKind.primary, onPressed: () => Navigator.pop(ctx, true)),
      ],
    );
    if (ok != true) return;
    ssid = ssid.trim();
    if (ssid.isEmpty || ssid.length > 32) {
      c.say('Der Netzname muss 1 bis 32 Zeichen lang sein.', error: true);
      return;
    }
    if (pw.isNotEmpty && (pw.length < 8 || pw.length > 63)) {
      c.say('Ein WPA-Passwort hat 8 bis 63 Zeichen.', error: true);
      return;
    }
    await c.deviceJob('WLAN speichern', (d, j) async {
      if (pw.isEmpty) {
        // offenes Netz: keine Passwortdatei, nur als nächstes Netz vormerken
        if (net != null) await d.deleteWifi(net);
        await d.connectWifiNext(ssid);
        c.say('Offenes Netz „$ssid“ vorgemerkt.');
      } else {
        await d.saveWifi(ssid, pw);
        c.say('WLAN „$ssid“ gespeichert.');
      }
    });
    await _load();
  }

  List<Widget> _wifi(BuildContext context, Device d) {
    final l = N8Scope.of(context);
    final list = nets;
    final cur = c.stats.latest['wifi.connected'] == '1' ? c.stats.latest['wifi.ssid'] : null;
    return [
      Panel(
        'Gespeicherte WLAN-Netze',
        icon: Icons.wifi,
        count: list == null ? null : '${list.length}',
        trailing: N8Button('Netz hinzufügen', icon: Icons.add, small: true, onPressed: () => _editWifi()),
        child: list == null
            ? const Hint('Lese die Netze vom Gerät …')
            : list.isEmpty
            ? const Hint('Noch keine Netze gespeichert. Mit „Netz hinzufügen“ ein WLAN samt Passwort anlegen.')
            : Column(
                children: [
                  for (final n in list)
                    Container(
                      margin: const EdgeInsets.only(bottom: 8),
                      padding: const EdgeInsets.fromLTRB(14, 10, 10, 10),
                      decoration: BoxDecoration(
                        color: l.surface(.06),
                        borderRadius: BorderRadius.circular(12),
                        border: Border.all(color: l.glassBorder),
                      ),
                      child: Row(
                        children: [
                          Icon(n.ssid == cur ? Icons.wifi : Icons.wifi_lock, color: n.ssid == cur ? l.accent2 : l.textDim, size: 20),
                          const SizedBox(width: 12),
                          Expanded(
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                Text(n.ssid, style: TextStyle(color: l.text, fontWeight: FontWeight.w700)),
                                Text(
                                  n.ssid == cur
                                      ? 'verbunden'
                                      : pending == n.ssid
                                      ? 'wird beim nächsten WLAN-Start verbunden'
                                      : 'gespeichert',
                                  style: TextStyle(color: l.textDim, fontSize: 12),
                                ),
                              ],
                            ),
                          ),
                          Buttons([
                            N8Button('Als Nächstes verbinden',
                                icon: Icons.link,
                                small: true,
                                onPressed: () async {
                                  await c.deviceJob('WLAN vormerken', (d, j) => d.connectWifiNext(n.ssid));
                                  await _load();
                                }),
                            N8Button('', icon: Icons.edit_outlined, small: true, onPressed: () => _editWifi(net: n)),
                            N8Button('',
                                icon: Icons.delete_outline,
                                small: true,
                                kind: N8BtnKind.danger,
                                onPressed: () async {
                                  if (!await confirm(context, 'Netz löschen?', '„${n.ssid}“ und sein Passwort vom Gerät entfernen.',
                                      ok: 'Löschen', danger: true)) {
                                    return;
                                  }
                                  await c.deviceJob('WLAN löschen', (d, j) => d.deleteWifi(n));
                                  await _load();
                                }),
                          ]),
                        ],
                      ),
                    ),
                ],
              ),
      ),
      const Hint(
        '„Als Nächstes verbinden“ wirkt beim nächsten Einschalten des WLANs am Gerät (Schnellmenü oder Neustart) '
        'und braucht Embo Zero ab 2.8.0. Ältere Firmware nutzt die gespeicherten Passwörter, wenn man das Netz '
        'am Gerät auswählt.',
      ),
    ];
  }

  // ── FRN ──────────────────────────────────────────────────────────────
  Widget _field(String label, Map<String, dynamic> m, String key, {bool number = false, bool password = false, String? help}) =>
      N8Field(
        key: ValueKey('$frnRev-$label-${identityHashCode(m)}'),
        label: label,
        value: '${m[key] ?? ''}',
        password: password,
        help: help,
        keyboard: number ? TextInputType.number : null,
        formatters: number ? [FilteringTextInputFormatter.allow(RegExp(r'-?\d*'))] : null,
        onChanged: (v) => m[key] = number ? (int.tryParse(v) ?? 0) : v,
      );

  Widget _row(List<Widget> children) => Padding(
    padding: const EdgeInsets.only(bottom: 10),
    child: LayoutBuilder(
      builder: (_, box) => box.maxWidth < 560
          ? Column(children: [for (final w in children) Padding(padding: const EdgeInsets.only(bottom: 10), child: w)])
          : Row(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                for (var i = 0; i < children.length; i++) ...[
                  if (i > 0) const SizedBox(width: 12),
                  Expanded(child: children[i]),
                ],
              ],
            ),
    ),
  );

  Future<void> _importFrn() async {
    final f = await openFile(acceptedTypeGroups: [const XTypeGroup(label: 'N8-Codeplug', extensions: ['n8cp', 'json'])]);
    if (f == null) return;
    try {
      final cp = FrnCodeplug.parse(await f.readAsString());
      setState(() {
        frn = cp;
        frnRev++;
      });
      c.say('Codeplug geladen – mit „Aufs Gerät schreiben“ übernehmen.');
    } catch (e) {
      c.say('Kein gültiger N8-Codeplug: $e', error: true);
    }
  }

  Future<void> _exportFrn() async {
    final cp = frn;
    if (cp == null) return;
    final path = await pickSave('embo-frn.n8cp');
    if (path == null) return;
    await File(path).writeAsString(cp.encode());
    c.say('Gespeichert: $path');
  }

  List<Widget> _frn(BuildContext context, Device d) {
    final l = N8Scope.of(context);
    final cp = frn;
    if (cp == null) return [const Panel('FRN', icon: Icons.record_voice_over, child: Hint('Lese den FRN-Codeplug …'))];
    final s = cp.settings, a = cp.account;
    final servers = cp.servers.whereType<Map<String, dynamic>>().toList();
    final channels = cp.channels.whereType<Map<String, dynamic>>().toList();
    int idx(String k, int def) => (s[k] is num) ? (s[k] as num).toInt() : def;
    bool flag(String k, bool def) => s[k] is bool ? s[k] as bool : def;
    double dbl(String k, double def) => s[k] is num ? (s[k] as num).toDouble() : def;
    final serverItems = [for (var i = 0; i < servers.length; i++) (i, '${servers[i]['name'] ?? 'Server ${i + 1}'}')];

    return [
      if (frnNew)
        const Hint('Auf der SD-Karte liegt noch kein FRN-Codeplug. Unten stehen die Standardwerte der FRN-App; '
            'nach dem Ausfüllen „Aufs Gerät schreiben“.'),
      Panel(
        'Zugang',
        icon: Icons.badge_outlined,
        child: Column(
          children: [
            _row([_field('Rufzeichen', a, 'callsign'), _field('Name', a, 'opName')]),
            _row([
              _field('E-Mail', a, 'email'),
              N8Field(
                key: ValueKey('$frnRev-pw'),
                label: 'FRN-Kennwort',
                value: cp.password,
                password: true,
                onChanged: (v) => cp.password = v,
              ),
            ]),
            _row([_field('Ort', a, 'city'), _field('Land', a, 'country')]),
            _row([
              _field('Band / Kanal', a, 'band', help: '„PC Only“ für den T-Embed, bei Gateways z. B. „446.00625 FM CTC 67.0“'),
              _field('Beschreibung', a, 'description'),
            ]),
          ],
        ),
      ),
      Panel(
        'Server',
        icon: Icons.dns_outlined,
        count: '${servers.length}',
        trailing: N8Button('Server hinzufügen', icon: Icons.add, small: true, onPressed: () => setState(() {
          cp.servers.add(<String, dynamic>{'name': 'Neuer Server', 'host': '', 'port': 10024, 'backupHost': '', 'backupPort': 10024, 'room': ''});
          frnRev++;
        })),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            for (var i = 0; i < servers.length; i++)
              Container(
                margin: const EdgeInsets.only(bottom: 10),
                padding: const EdgeInsets.fromLTRB(14, 12, 14, 2),
                decoration: BoxDecoration(
                  color: l.surface(.05),
                  borderRadius: BorderRadius.circular(12),
                  border: Border.all(color: idx('serverIndex', 0) == i ? l.accent : l.glassBorder),
                ),
                child: Column(
                  children: [
                    _row([
                      _field('Name', servers[i], 'name'),
                      _field('Raum', servers[i], 'room'),
                    ]),
                    _row([_field('Server', servers[i], 'host'), _field('Port', servers[i], 'port', number: true)]),
                    _row([
                      _field('Ausweich-Server', servers[i], 'backupHost'),
                      _field('Ausweich-Port', servers[i], 'backupPort', number: true),
                    ]),
                    Align(
                      alignment: Alignment.centerRight,
                      child: Padding(
                        padding: const EdgeInsets.only(bottom: 10),
                        child: N8Button('Entfernen',
                            icon: Icons.delete_outline,
                            small: true,
                            kind: N8BtnKind.danger,
                            onPressed: servers.length <= 1
                                ? null
                                : () => setState(() {
                                    cp.servers.remove(servers[i]);
                                    // Kanäle zeigen per Index auf Server: nachrücken
                                    for (final ch in channels) {
                                      final si = (ch['server'] as num?)?.toInt() ?? 0;
                                      if (si > i) ch['server'] = si - 1;
                                      if (si == i) ch['server'] = 0;
                                    }
                                    if (idx('serverIndex', 0) >= cp.servers.length) s['serverIndex'] = 0;
                                    frnRev++;
                                  })),
                      ),
                    ),
                  ],
                ),
              ),
            if (serverItems.isNotEmpty)
              N8Select<int>(
                label: 'Aktiver Server',
                value: idx('serverIndex', 0).clamp(0, serverItems.length - 1),
                items: serverItems,
                onChanged: (v) => setState(() => s['serverIndex'] = v ?? 0),
              ),
          ],
        ),
      ),
      Panel(
        'Kanäle',
        icon: Icons.forum_outlined,
        count: '${channels.length}',
        trailing: N8Button('Kanal hinzufügen', icon: Icons.add, small: true, onPressed: () => setState(() {
          cp.channels.add(<String, dynamic>{'name': 'Kanal ${channels.length + 1}', 'server': idx('serverIndex', 0), 'room': '', 'skip': false});
          frnRev++;
        })),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            if (channels.isEmpty) const Hint('Keine Kanäle: die App nutzt dann den aktiven Server mit seinem Raum.'),
            for (var i = 0; i < channels.length; i++)
              Padding(
                padding: const EdgeInsets.only(bottom: 4),
                child: Row(
                  crossAxisAlignment: CrossAxisAlignment.end,
                  children: [
                    Expanded(flex: 3, child: _field('Name', channels[i], 'name')),
                    const SizedBox(width: 10),
                    Expanded(flex: 3, child: _field('Raum', channels[i], 'room')),
                    const SizedBox(width: 10),
                    if (serverItems.isNotEmpty)
                      Expanded(
                        flex: 3,
                        child: N8Select<int>(
                          label: 'Server',
                          value: ((channels[i]['server'] as num?)?.toInt() ?? 0).clamp(0, serverItems.length - 1),
                          items: serverItems,
                          onChanged: (v) => setState(() => channels[i]['server'] = v ?? 0),
                        ),
                      ),
                    const SizedBox(width: 6),
                    Tooltip(
                      message: 'Beim Durchschalten überspringen',
                      child: Checkbox(
                        value: channels[i]['skip'] == true,
                        onChanged: (v) => setState(() => channels[i]['skip'] = v == true),
                      ),
                    ),
                    N8Button('', icon: Icons.delete_outline, small: true, kind: N8BtnKind.danger, onPressed: () => setState(() {
                      cp.channels.remove(channels[i]);
                      for (final k in ['homeChannel', 'emboChannel']) {
                        final v = idx(k, k == 'emboChannel' ? -1 : 0);
                        if (v > i) s[k] = v - 1;
                        if (v == i) s[k] = k == 'emboChannel' ? -1 : 0;
                      }
                      frnRev++;
                    })),
                  ],
                ),
              ),
            if (channels.isNotEmpty) ...[
              const SizedBox(height: 8),
              _row([
                N8Select<int>(
                  label: 'Heimatkanal',
                  value: idx('homeChannel', 0).clamp(0, channels.length - 1),
                  items: [for (var i = 0; i < channels.length; i++) (i, '${channels[i]['name']}')],
                  onChanged: (v) => setState(() => s['homeChannel'] = v ?? 0),
                ),
                N8Select<int>(
                  label: 'Start-Kanal am T-Embed',
                  value: idx('emboChannel', -1).clamp(-1, channels.length - 1),
                  items: [(-1, 'Kein Kanal (aktiver Server)'), for (var i = 0; i < channels.length; i++) (i, '${channels[i]['name']}')],
                  onChanged: (v) => setState(() => s['emboChannel'] = v ?? -1),
                ),
              ]),
            ],
          ],
        ),
      ),
      Panel(
        'Betrieb und Audio',
        icon: Icons.tune,
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            N8Seg<int>(
              items: const [(0, 'QRV · verfügbar'), (1, 'QRL · nicht verfügbar'), (2, 'QRT · abwesend')],
              value: idx('status', 0).clamp(0, 2),
              onChanged: (v) => setState(() => s['status'] = v),
            ),
            const SizedBox(height: 8),
            N8Slider(
              label: 'Lautstärke',
              valueText: '${(dbl('rxVolume', .7) * 100).round()} %',
              value: dbl('rxVolume', .7).clamp(0, 1),
              min: 0,
              max: 1,
              divisions: 20,
              onChanged: (v) => setState(() => s['rxVolume'] = double.parse(v.toStringAsFixed(2))),
            ),
            N8Slider(
              label: 'Mikrofon-Verstärkung',
              valueText: '${dbl('txGainDb', 0).round()} dB',
              value: dbl('txGainDb', 0).clamp(-12, 24),
              min: -12,
              max: 24,
              divisions: 36,
              onChanged: (v) => setState(() => s['txGainDb'] = v.round()),
            ),
            N8Slider(
              label: 'Sendezeit-Begrenzung',
              valueText: '${idx('txTimeoutSec', 180)} s',
              value: idx('txTimeoutSec', 180).clamp(10, 900).toDouble(),
              min: 10,
              max: 900,
              divisions: 89,
              onChanged: (v) => setState(() => s['txTimeoutSec'] = v.round()),
            ),
            N8Switch(label: 'Beim Start automatisch verbinden', value: flag('autoConnect', false),
                onChanged: (v) => setState(() => s['autoConnect'] = v)),
            N8Switch(label: 'Ausweich-Server nutzen', value: flag('useBackup', true),
                onChanged: (v) => setState(() => s['useBackup'] = v)),
            N8Switch(label: 'Automatische Pegelregelung (AGC)', value: flag('agc', true),
                onChanged: (v) => setState(() => s['agc'] = v)),
            N8Switch(label: 'Ton bei Sendefreigabe', value: flag('grantBeep', true),
                onChanged: (v) => setState(() => s['grantBeep'] = v)),
            N8Switch(label: 'Roger-Piep nach dem Senden', value: flag('rogerBeep', false),
                onChanged: (v) => setState(() => s['rogerBeep'] = v)),
            N8Switch(label: 'N8-Client darf per WLAN konfigurieren (CPS)', value: flag('cpsWlan', true),
                onChanged: (v) => setState(() => s['cpsWlan'] = v)),
            N8Switch(label: 'FRN-Kennwort vom N8-Client per WLAN annehmen', value: flag('emboCpsPassword', false),
                onChanged: (v) => setState(() => s['emboCpsPassword'] = v)),
          ],
        ),
      ),
      Buttons([
        N8Button('Aufs Gerät schreiben', icon: Icons.save_alt, kind: N8BtnKind.primary, onPressed: () async {
          final missing = (a['callsign'] ?? '').toString().trim().isEmpty || (a['email'] ?? '').toString().trim().isEmpty;
          if (missing && !await confirm(context, 'Angaben unvollständig', 'Rufzeichen oder E-Mail fehlen. Trotzdem schreiben?')) return;
          await c.deviceJob('FRN-Codeplug schreiben', (d, j) async {
            await d.writeFrn(cp);
            frnNew = false;
            c.say('FRN-Codeplug geschrieben. In der FRN-App „Neu laden“ wählen oder die App neu starten.');
          });
          if (mounted) setState(() {});
        }),
        N8Button('Neu lesen', icon: Icons.refresh, small: true, onPressed: _load),
        N8Button('Aus Datei laden', icon: Icons.file_open_outlined, small: true, onPressed: _importFrn),
        N8Button('Als Datei sichern', icon: Icons.save_outlined, small: true, onPressed: _exportFrn),
      ]),
      const Hint(
        'Format: Codeplug des N8-Clients (.n8cp). Dieselbe Datei kann der N8-Client im CPS-Modus über WLAN schreiben '
        'oder hier exportiert und im N8-Client geöffnet werden. Das Kennwort steht nur in der Datei auf der SD-Karte.',
      ),
    ];
  }
}
