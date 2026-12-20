#!/usr/bin/env python3
"""Acts like the N8-Client desktop (lib/core/cps_client.dart + cps_discovery.dart) against the device service."""
import json, socket, sys, time, urllib.request, urllib.error
pin_file = sys.argv[1]
base = 'http://127.0.0.1:47800'
def req(method, path, body=None, token=None):
    r = urllib.request.Request(base + path, method=method, data=None if body is None else json.dumps(body).encode())
    r.add_header('Content-Type', 'application/json')
    if token: r.add_header('Authorization', 'Bearer ' + token)
    try:
        with urllib.request.urlopen(r, timeout=10) as resp: return resp.status, json.loads(resp.read())
    except urllib.error.HTTPError as e: return e.code, json.loads(e.read())
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.settimeout(2)
u.sendto(b'N8CPS?1', ('127.0.0.1', 47800)); d, _ = u.recvfrom(1024); a = json.loads(d)
assert a['n8cps'] == 1 and a['model'] == 'T-Embed CC1101', a; print('  udp search:', a['app'], a['model'])
s, i = req('GET', '/cps/info'); assert s == 200 and i['app'] == 'Embo Zero FRN'
s, j = req('GET', '/cps/codeplug'); assert s == 401, (s, j)
s, j = req('POST', '/cps/session', {'name': 'Rechner <Daniel>'}); assert s == 200 and j['pin'] is True, j
time.sleep(0.2); pin = open(pin_file).read().strip(); assert len(pin) == 6
s, e = req('POST', '/cps/pin', {'challenge': j['challenge'], 'pin': '000000' if pin != '000000' else '111111'}); assert s == 401, (s, e)
s, t = req('POST', '/cps/pin', {'challenge': j['challenge'], 'pin': pin}); assert s == 200, t
tok = t['token']
s, cp = req('GET', '/cps/codeplug', token=tok); assert s == 200 and cp['settings']['account']['callsign'] == 'DO1ADN'
cp['settings']['account']['callsign'] = 'DL9NEU'
s, w = req('PUT', '/cps/codeplug', cp, token=tok); assert s == 200 and w['ok'], w
s, w = req('GET', '/cps/wifi?scan=1', token=tok); assert s == 200 and 'nets' in w
s, w = req('POST', '/cps/learn', {'on': True}, token=tok); assert s == 404
s, w = req('POST', '/cps/end', token=tok); assert s == 200
s, w = req('GET', '/cps/codeplug', token=tok); assert s == 401
print('  n8 cps flow: ok')
