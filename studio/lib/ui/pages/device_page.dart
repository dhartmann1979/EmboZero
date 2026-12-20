// Gerät: Live-Bild im gezeichneten T-Embed (Drehrad bedienbar), LED-Ring-Anzeigen, Statuswerte.

import 'dart:io';

import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../theme/n8_theme.dart';
import '../common.dart';
import '../widgets/hardware.dart';
import '../widgets/lcd_view.dart';
import '../widgets/n8_widgets.dart';

class DevicePage extends StatefulWidget {
  final AppController c;
  const DevicePage(this.c, {super.key});
  @override
  State<DevicePage> createState() => _DevicePageState();
}

class _DevicePageState extends State<DevicePage> {
  final _focus = FocusNode();
  AppController get c => widget.c;

  @override
  void dispose() {
    _focus.dispose();
    super.dispose();
  }

  KeyEventResult _key(FocusNode _, KeyEvent e) {
    if (e is! KeyDownEvent || c.device == null) return KeyEventResult.ignored;
    final k = switch (e.logicalKey) {
      LogicalKeyboardKey.arrowUp => 'up',
      LogicalKeyboardKey.arrowDown => 'down',
      LogicalKeyboardKey.arrowLeft => 'left',
      LogicalKeyboardKey.arrowRight => 'right',
      LogicalKeyboardKey.enter || LogicalKeyboardKey.space => 'ok',
      LogicalKeyboardKey.backspace || LogicalKeyboardKey.escape => 'back',
      _ => null,
    };
    if (k == null) return KeyEventResult.ignored;
    c.press(k, long: HardwareKeyboard.instance.isShiftPressed);
    return KeyEventResult.handled;
  }

  Future<void> _screenshot() async {
    final f = c.frame.value;
    if (f == null) return;
    final img = c.hdImage.value;
    final png = img != null ? await hdPng(img) : await lcdPng(f, N8Scope.of(context).accent);
    final ts = DateTime.now().toIso8601String().substring(0, 19).replaceAll(':', '-');
    final path = await pickSave('screenshot-$ts.png');
    if (path == null) return;
    await File(path).writeAsBytes(png);
    c.say('Bildschirmfoto gespeichert: $path');
  }

  @override
  Widget build(BuildContext context) {
    final d = c.device;
    if (d == null) return PageBody(children: [NeedsDevice(c)]);
    final l = N8Scope.of(context);
    final wide = MediaQuery.sizeOf(context).width > 980;
    final screen = Panel(
      'Live-Bild · Drehrad = Navigation',
      icon: Icons.monitor,
      trailing: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Text(
            'Live',
            style: TextStyle(color: l.textDim, fontSize: 13, fontWeight: FontWeight.w600),
          ),
          Transform.scale(
            scale: .78,
            child: Switch(value: c.streaming, onChanged: (v) => v ? c.startStream() : c.stopStream()),
          ),
        ],
      ),
      child: Focus(
        focusNode: _focus,
        autofocus: true,
        onKeyEvent: _key,
        child: GestureDetector(
          onTap: _focus.requestFocus,
          child: LayoutBuilder(
            builder: (context, box) => Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                const SizedBox(height: 6),
                Center(
                  child: TEmbedBody(
                    width: box.maxWidth.clamp(280, 900),
                    ledColor: !c.deviceLedKnown
                        ? null
                        : (c.deviceLed == null ? const Color(0x00000000) : Color(0xFF000000 | c.deviceLed!)),
                    onKey: (k, {bool long = false}) {
                      _focus.requestFocus();
                      c.press(k, long: long);
                    },
                    screen: LcdView(
                      frame: c.frame,
                      hd: c.hdImage,
                      placeholder: c.streaming ? 'Warte auf Bild …' : 'Live-Bild aus',
                    ),
                  ),
                ),
                const SizedBox(height: 16),
                Buttons([
                  N8Button('Links', icon: Icons.keyboard_arrow_left, small: true, onPressed: () => c.press('left')),
                  N8Button('Rechts', icon: Icons.keyboard_arrow_right, small: true, onPressed: () => c.press('right')),
                  GestureDetector(
                    onLongPress: () => c.press('back', long: true),
                    child: N8Button('Zurück', icon: Icons.undo, small: true, onPressed: () => c.press('back')),
                  ),
                  N8Button(
                    'Foto',
                    icon: Icons.photo_camera_outlined,
                    small: true,
                    onPressed: c.frame.value == null ? null : _screenshot,
                  ),
                ]),
                const SizedBox(height: 10),
                Text(
                  'Mausrad oder Wischen am Drehrad = hoch/runter · Antippen = OK · lange drücken = langer Druck · '
                  'Tastatur: Pfeile, Enter, Esc',
                  textAlign: TextAlign.center,
                  style: TextStyle(color: l.textFaint, fontSize: 11.5),
                ),
              ],
            ),
          ),
        ),
      ),
    );

    final battery = int.tryParse(c.power['charge_level'] ?? c.power['charge.level'] ?? '');
    final space = c.sdSpace;
    final gauges = Panel(
      'Zustand',
      icon: Icons.speed,
      child: Wrap(
        alignment: WrapAlignment.spaceAround,
        spacing: 16,
        runSpacing: 12,
        children: [
          LedRing(size: 118, value: battery == null ? 0 : battery / 100, label: battery == null ? '–' : '$battery %', sub: 'AKKU'),
          LedRing(
            size: 118,
            value: space == null || space.$1 == 0 ? 0 : 1 - space.$2 / space.$1,
            label: space == null ? '–' : '${(space.$2 / (1 << 30)).round()} GB',
            sub: 'SD FREI',
          ),
        ],
      ),
    );

    final info = d.info;
    final p = c.power;
    final sd = c.sdSpace;
    final status = Panel(
      'Gerät',
      icon: Icons.memory,
      trailing: N8Button(
        '',
        icon: Icons.refresh,
        small: true,
        onPressed: () async {
          await c.deviceJob('Geräteinfo', (d, j) => d.deviceInfo(refresh: true), quiet: true);
          await c.refreshStatus();
          c.changed();
        },
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          KV('Firmware', '${d.firmwareName} ${d.firmwareVersion}'.trim()),
          KV('Board', d.board),
          KV('Name', info['hardware_name'] ?? ''),
          KV('OTA-Update', d.hasOta ? 'möglich' : 'altes Layout – einmal komplett flashen'),
          KV(
            'API',
            '${info['firmware_api_major'] ?? info['firmware_api.major'] ?? '?'}.${info['firmware_api_minor'] ?? info['firmware_api.minor'] ?? '?'}',
          ),
          if (sd != null) KV('SD-Karte', '${fmtSize(sd.$2)} frei von ${fmtSize(sd.$1)}'),
          if (p['charge_level'] != null || p['charge.level'] != null)
            KV(
              'Akku',
              '${p['charge_level'] ?? p['charge.level']} %${(p['charge_state'] ?? p['charge.state'] ?? '').isEmpty ? '' : ' (${p['charge_state'] ?? p['charge.state']})'}',
            ),
          const SizedBox(height: 14),
          Buttons([
            N8Button(
              'Uhrzeit setzen',
              icon: Icons.schedule,
              small: true,
              onPressed: () => c.deviceJob('Uhrzeit', (d, j) async {
                await d.setDateTimeNow();
                c.say('Uhrzeit vom Rechner übernommen.');
              }),
            ),
            N8Button(
              'Neustart',
              icon: Icons.restart_alt,
              small: true,
              onPressed: () async {
                d.reboot();
                await c.disconnect('Gerät startet neu …');
              },
            ),
            N8Button('Trennen', icon: Icons.link_off, small: true, onPressed: () => c.disconnect()),
          ]),
          const SizedBox(height: 12),
          ExpansionTile(
            tilePadding: EdgeInsets.zero,
            title: Text(
              'Alle Werte',
              style: TextStyle(color: l.textDim, fontSize: 13, fontWeight: FontWeight.w600),
            ),
            children: [
              for (final e in [...info.entries, ...p.entries]) KV(e.key, e.value, mono: true),
            ],
          ),
        ],
      ),
    );

    if (!wide) return PageBody(children: [screen, gauges, status]);
    return PageBody(
      children: [
        Row(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Expanded(flex: 6, child: screen),
            const SizedBox(width: 16),
            Expanded(
              flex: 5,
              child: Column(children: [gauges, const SizedBox(height: 16), status]),
            ),
          ],
        ),
      ],
    );
  }
}
