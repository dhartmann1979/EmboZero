// T-Embed im selben WLAN: automatisch finden (mDNS „_tembed-rpc._tcp“) und mit Kopplung verbinden.
// Gegenstück in der Firmware: applications/services/desktop/helpers/wifi_rpc_server.c
// Ziele heißen „wifi:<host>:<port>“.

import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:multicast_dns/multicast_dns.dart';

import 'android_usb.dart';
import 'channel.dart';

const wifiRpcService = '_tembed-rpc._tcp.local';
const wifiRpcPort = 6574;

class NetFound {
  final String name, host, fw;
  final int port;
  const NetFound(this.name, this.host, this.port, this.fw);
  String get target => 'wifi:$host:$port';
}

class PairingRequired implements Exception {
  const PairingRequired();
}

/// Sucht T-Embeds im lokalen Netz.
Future<List<NetFound>> discoverNetwork({Duration time = const Duration(seconds: 3)}) async {
  await AndroidUsb.multicast(true);
  final client = MDnsClient(rawDatagramSocketFactory: (host, int port, {bool reuseAddress = true, bool reusePort = false, int ttl = 1}) =>
      RawDatagramSocket.bind(host, port, reuseAddress: true, reusePort: !Platform.isWindows && !Platform.isAndroid, ttl: ttl));
  final out = <String, NetFound>{};
  try {
    await client.start();
    await for (final ptr in client
        .lookup<PtrResourceRecord>(ResourceRecordQuery.serverPointer(wifiRpcService), timeout: time)) {
      await for (final srv in client.lookup<SrvResourceRecord>(ResourceRecordQuery.service(ptr.domainName),
          timeout: const Duration(seconds: 2))) {
        var fw = '';
        await for (final txt in client.lookup<TxtResourceRecord>(ResourceRecordQuery.text(ptr.domainName),
            timeout: const Duration(milliseconds: 800))) {
          for (final kv in txt.text.split('\n')) {
            if (kv.startsWith('fw=')) fw = kv.substring(3);
          }
        }
        var host = srv.target;
        await for (final a in client.lookup<IPAddressResourceRecord>(ResourceRecordQuery.addressIPv4(srv.target),
            timeout: const Duration(seconds: 2))) {
          host = a.address.address;
          break;
        }
        final name = ptr.domainName.split('.$wifiRpcService').first;
        out[host] = NetFound(name, host, srv.port, fw);
      }
    }
  } catch (_) {
    // kein Multicast möglich (z. B. Gast-WLAN) → nichts gefunden
  } finally {
    client.stop();
    await AndroidUsb.multicast(false);
  }
  return out.values.toList();
}

/// Verbindet sich und meldet sich an. Ohne Schlüssel wird gekoppelt: [onCode] bekommt den Code, den auch
/// das Gerät zeigt; dort „Ja“ drücken. Rückgabe: Kanal und (bei neuer Kopplung) der neue Schlüssel.
Future<(ByteChannel, String?)> openNetwork(
  String target, {
  String? key,
  String appName = 'Embo Zero Studio',
  void Function(String code)? onCode,
}) async {
  final hp = target.substring('wifi:'.length);
  final i = hp.lastIndexOf(':');
  final host = i > 0 ? hp.substring(0, i) : hp;
  final port = i > 0 ? int.parse(hp.substring(i + 1)) : wifiRpcPort;
  final s = await Socket.connect(host, port, timeout: const Duration(seconds: 5));
  s.setOption(SocketOption.tcpNoDelay, true);
  final lines = StreamController<String>();
  final rest = StreamController<Uint8List>(); // puffert Bytes, die mit dem „OK“ kamen
  var buf = <int>[];
  var handshake = true;
  final sub = s.listen((d) {
    if (!handshake) return rest.add(d);
    buf.addAll(d);
    int nl;
    while (handshake && (nl = buf.indexOf(10)) >= 0) {
      final l = utf8.decode(buf.sublist(0, nl)).trim();
      buf = buf.sublist(nl + 1);
      lines.add(l);
      if (l == 'OK' || l.startsWith('OK ')) {
        handshake = false;
        if (buf.isNotEmpty) rest.add(Uint8List.fromList(buf));
      }
    }
  }, onError: (Object e) => rest.addError(e), onDone: () {
    lines.close();
    rest.close();
  });
  final it = StreamIterator(lines.stream);
  Future<String> next(Duration t) async {
    if (!await it.moveNext().timeout(t)) throw const ChannelException('Gerät hat die Verbindung beendet');
    return it.current;
  }

  try {
    s.write('TEMBED1 ${key ?? 'PAIR'} ${appName.replaceAll('\n', ' ')}\n');
    var l = await next(const Duration(seconds: 8));
    String? newKey;
    if (l.startsWith('WAIT ')) {
      onCode?.call(l.substring(5));
      l = await next(const Duration(minutes: 2)); // Nutzer bestätigt am Gerät
      if (l.startsWith('OK ')) newKey = l.substring(3).trim();
    }
    if (l == 'DENIED') {
      throw key != null ? const PairingRequired() : const ChannelException('Kopplung am Gerät abgelehnt');
    }
    if (l == 'BUSY') throw const ChannelException('Gerät ist schon mit einer anderen App verbunden');
    if (l != 'OK' && newKey == null) throw ChannelException('Unerwartete Antwort: $l');
    return (_NetChannel(target, s, sub, rest), newKey);
  } catch (_) {
    await sub.cancel();
    s.destroy();
    rethrow;
  }
}

class _NetChannel implements ByteChannel {
  @override
  final String name;
  final Socket _s;
  final StreamSubscription<Uint8List> _sub;
  final StreamController<Uint8List> _in;
  bool _open = true;
  late final Stream<Uint8List> _bc = _in.stream.asBroadcastStream();
  _NetChannel(this.name, this._s, this._sub, this._in) {
    _in.done.then((_) => _open = false);
  }
  @override
  Stream<Uint8List> get input => _bc;
  @override
  bool get isOpen => _open;
  @override
  void write(List<int> data) {
    if (!_open) throw const ChannelException('Verbindung geschlossen');
    _s.add(data);
  }

  @override
  void setSignals({bool? dtr, bool? rts}) {}
  @override
  Future<void> close() async {
    _open = false;
    await _sub.cancel();
    _s.destroy();
    // nicht warten: ohne Zuhörer würde close() nie fertig
    if (!_in.isClosed) unawaited(_in.close());
  }
}
