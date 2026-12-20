#!/usr/bin/env python3
"""Tiny FRN test server: login, client list, rooms, text, one voice burst, TX grant. Logs what the client sends."""
import socket, sys, threading, time, struct
port = int(sys.argv[1]); log = open(sys.argv[2], 'w')
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(('127.0.0.1', port)); srv.listen(1)
c, _ = srv.accept()
f = c.makefile('rb')
login = f.readline().decode('latin1').strip(); log.write('LOGIN ' + login + '\n'); log.flush()
c.sendall(b'2014003\r\n<MT>Willkommen<br>im Test</MT><SV>2022001</SV><AL>OK</AL><BN>backup.test</BN><BP>10025</BP><ID>~AB12~</ID>\r\n')
voice = bytes(325)
step = 0
tx1 = 0
buf = b''
c.settimeout(0.05)
t0 = time.time()
while time.time() - t0 < 8:
    try:
        d = c.recv(4096)
        if not d: break
        buf += d
    except socket.timeout:
        pass
    while b'\r\n' in buf:
        i = buf.index(b'\r\n'); line = buf[:i].decode('latin1'); buf = buf[i+2:]
        if line == 'TX1':
            while len(buf) < 325: buf += c.recv(4096)
            buf = buf[325:]; tx1 += 1; log.write('TX1 packet\n'); log.flush(); continue
        log.write('CMD ' + line + '\n'); log.flush()
        if line == 'P':
            step += 1
            if step == 1:
                rows = ['<S>0</S><M>0</M><NN>Germany</NN><BC>PC Only</BC><CL>2</CL><ON>DL2XYZ, Anke</ON><CT>Bielefeld - Mitte</CT><ID>~AA~</ID>',
                        '<S>2</S><M>1</M><NN>Germany</NN><BC>PC Only</BC><CL>0</CL><ON>DO1ADN, Daniel</ON><CT>Minden</CT><ID>~AB12~</ID>']
                c.sendall(bytes([3, 0, 0]) + ('%d\r\n' % len(rows)).encode() + ''.join(r + '\r\n' for r in rows).encode())
            elif step == 2:
                c.sendall(bytes([5]) + b'2\r\nNachtschicht\r\n<b>Plauderecke</b>\r\n')
            elif step == 3:
                c.sendall(bytes([4]) + b'3\r\n~AA~\r\nHallo Embo\r\nA\r\n')
            elif 4 <= step <= 6:
                c.sendall(bytes([2, 0, 1]) + voice)
            elif step == 7:
                c.sendall(bytes([10]) + b'\n')   # stray line end (lenient list)
                c.sendall(bytes([0]))
            else:
                c.sendall(bytes([0]))
        elif line == 'TX0':
            c.sendall(bytes([1, 0, 0]))
log.write('TX1 total %d\n' % tx1); log.close()
