import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:port_studio/device/network.dart';

/// Nachbau des Handshakes aus der Firmware (wifi_rpc_server.c): Kopplung und Anmeldung per Schlüssel.
Future<ServerSocket> fakeDevice({required bool allow, String key = 'abcd'}) async {
  final srv = await ServerSocket.bind(InternetAddress.loopbackIPv4, 0);
  srv.listen((s) async {
    final lines = s.cast<List<int>>().transform(utf8.decoder).transform(const LineSplitter());
    final it = StreamIterator(lines);
    await it.moveNext();
    final parts = it.current.split(' ');
    if (parts[0] != 'TEMBED1') return s.destroy();
    final ok = parts[1] == 'PAIR' ? allow : parts[1] == key;
    if (parts[1] == 'PAIR') {
      s.write('WAIT 042133\n');
      await Future<void>.delayed(const Duration(milliseconds: 50));
    }
    if (!ok) {
      s.write('DENIED\n');
      await s.flush();
      return s.destroy();
    }
    s.write(parts[1] == 'PAIR' ? 'OK $key\n' : 'OK\n');
    s.write('RPC'); // erste RPC-Bytes direkt hinter dem Handshake
    if (await it.moveNext()) s.write(it.current); // Echo-Test
    await s.flush();
  });
  return srv;
}

void main() {
  test('Kopplung: Code anzeigen, Schlüssel übernehmen, Daten durchreichen', () async {
    final srv = await fakeDevice(allow: true);
    String? code;
    final (ch, key) = await openNetwork('wifi:127.0.0.1:${srv.port}', onCode: (c) => code = c);
    expect(code, '042133');
    expect(key, 'abcd');
    final got = StringBuffer();
    final sub = ch.input.listen((d) => got.write(ascii.decode(d)));
    ch.write(ascii.encode('ping\n'));
    await Future<void>.delayed(const Duration(milliseconds: 200));
    expect(got.toString(), 'RPCping');
    await sub.cancel();
    await ch.close();
    await srv.close();
  });

  test('Bekannter Schlüssel: direkt verbunden; unbekannter: neu koppeln nötig', () async {
    final srv = await fakeDevice(allow: true);
    final (ch, key) = await openNetwork('wifi:127.0.0.1:${srv.port}', key: 'abcd');
    expect(key, isNull);
    await ch.close();
    await expectLater(openNetwork('wifi:127.0.0.1:${srv.port}', key: 'falsch'), throwsA(isA<PairingRequired>()));
    await srv.close();
  });

  test('Kopplung am Gerät abgelehnt', () async {
    final srv = await fakeDevice(allow: false);
    await expectLater(openNetwork('wifi:127.0.0.1:${srv.port}'), throwsA(anything));
    await srv.close();
  });
}
