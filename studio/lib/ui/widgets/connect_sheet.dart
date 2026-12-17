// Verbinden: USB (automatisch), T-Embeds im WLAN (mDNS) und per Bluetooth – in einem Dialog.

import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../../core/controller.dart';
import '../../device/ble.dart';
import '../../device/network.dart';
import '../../theme/n8_theme.dart';
import 'hardware.dart';
import 'n8_widgets.dart';

Future<void> showConnectSheet(BuildContext context, AppController c) => showDialog<void>(
  context: context,
  builder: (_) => N8Scope(look: N8Scope.of(context), child: _ConnectSheet(c)),
);

class _ConnectSheet extends StatefulWidget {
  final AppController c;
  const _ConnectSheet(this.c);
  @override
  State<_ConnectSheet> createState() => _ConnectSheetState();
}

class _ConnectSheetState extends State<_ConnectSheet> {
  List<NetFound> net = [];
  List<BleFound> ble = [];
  bool netBusy = true, bleBusy = false, bleAvail = false;
  String bleError = '';

  @override
  void initState() {
    super.initState();
    _scanNet();
    Ble.available.then((v) {
      if (mounted) setState(() => bleAvail = v);
    });
  }

  Future<void> _scanNet() async {
    setState(() => netBusy = true);
    final r = await discoverNetwork();
    if (mounted) setState(() => (net = r, netBusy = false));
  }

  Future<void> _scanBle() async {
    setState(() => (bleBusy = true, bleError = ''));
    try {
      final r = await Ble.scan();
      if (mounted) setState(() => ble = r);
    } catch (e) {
      if (mounted) setState(() => bleError = '$e');
    } finally {
      if (mounted) setState(() => bleBusy = false);
    }
  }

  void _go(Future<void> Function() f) {
    Navigator.of(context).pop();
    unawaited(f());
  }

  @override
  Widget build(BuildContext context) {
    final l = N8Scope.of(context);
    final c = widget.c;
    Widget head(IconData i, String t, {Widget? trailing}) => Padding(
      padding: const EdgeInsets.only(top: 14, bottom: 6),
      child: Row(
        children: [
          Icon(i, size: 17, color: l.accent),
          const SizedBox(width: 8),
          Expanded(
            child: Text(t, style: TextStyle(color: l.textDim, fontFamily: n8Mono, fontSize: 11.5, letterSpacing: 1.6)),
          ),
          ?trailing,
        ],
      ),
    );
    Widget tile(String title, String sub, VoidCallback onTap, {bool paired = false}) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 3),
      child: Material(
        color: Colors.black.withValues(alpha: l.light ? .04 : .25),
        borderRadius: BorderRadius.circular(12),
        child: InkWell(
          borderRadius: BorderRadius.circular(12),
          onTap: onTap,
          child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
            child: Row(
              children: [
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(title, style: TextStyle(color: l.text, fontWeight: FontWeight.w600, fontSize: 14)),
                      Text(sub, style: TextStyle(color: l.textDim, fontFamily: n8Mono, fontSize: 11)),
                    ],
                  ),
                ),
                if (paired) Icon(Icons.verified_outlined, size: 18, color: l.accent2),
                const SizedBox(width: 6),
                Icon(Icons.chevron_right, color: l.textDim),
              ],
            ),
          ),
        ),
      ),
    );
    Widget busy(String t) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 8),
      child: Row(children: [const LedRing(size: 26, leds: 12), const SizedBox(width: 10), Text(t, style: TextStyle(color: l.textDim, fontSize: 13))]),
    );
    Widget none(String t) => Padding(
      padding: const EdgeInsets.symmetric(vertical: 6),
      child: Text(t, style: TextStyle(color: l.textFaint, fontSize: 12.5)),
    );

    return Dialog(
      child: Container(
        constraints: const BoxConstraints(maxWidth: 460, maxHeight: 640),
        padding: const EdgeInsets.fromLTRB(20, 18, 20, 16),
        decoration: brushed(l, radius: 22),
        child: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Text('Mit T-Embed verbinden', style: TextStyle(color: l.text, fontWeight: FontWeight.w700, fontSize: 18)),
              head(Icons.usb, 'USB'),
              tile('Per Kabel', 'Automatisch suchen und verbinden', () => _go(() => c.connect())),
              head(
                Icons.wifi,
                'WLAN – GLEICHES NETZ',
                trailing: IconButton(icon: const Icon(Icons.refresh, size: 18), onPressed: netBusy ? null : _scanNet),
              ),
              if (netBusy) busy('Suche im Netzwerk …'),
              if (!netBusy && net.isEmpty) none('Kein T-Embed gefunden. Am Gerät WLAN verbinden (Einstellungen → WLAN).'),
              for (final n in net)
                tile(
                  n.name,
                  '${n.host}${n.fw.isEmpty ? '' : ' · Firmware ${n.fw}'}',
                  () => _go(() => c.connectWireless(n.target)),
                  paired: c.settings.wifiKeys.containsKey(n.host),
                ),
              if (bleAvail) ...[
                head(
                  Icons.bluetooth,
                  'BLUETOOTH',
                  trailing: IconButton(icon: const Icon(Icons.search, size: 18), onPressed: bleBusy ? null : _scanBle),
                ),
                if (bleBusy) busy('Suche Geräte in der Nähe …'),
                if (bleError.isNotEmpty) none(bleError),
                if (!bleBusy && ble.isEmpty && bleError.isEmpty)
                  none('Lupe antippen. Am T-Embed muss Bluetooth eingeschaltet sein (WLAN ist dann aus).'),
                for (final b in ble) tile(b.name, 'Signal ${b.rssi} dBm', () => _go(() => c.connectWireless(b.target))),
              ],
              const SizedBox(height: 12),
              Align(
                alignment: Alignment.centerRight,
                child: N8Button('Schließen', small: true, onPressed: () => Navigator.of(context).pop()),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
