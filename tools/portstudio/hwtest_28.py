"""Hardware-Test Embo Zero 2.8.0: HD-Live-Bild in Streifen, Eigenschaften stats/theme.
Aufruf: python3 hwtest_28.py [PORT]   (Embo Zero Studio vorher schließen)"""
import struct, sys, time
from portstudio.device.ports import connect, open_rpc
from portstudio.proto import flipper_pb2 as PB, property_pb2

rpc = open_rpc(sys.argv[1]) if len(sys.argv) > 1 else connect()
rows, frames, sizes = set(), 0, []
def on_msg(m):
    global frames
    if m.WhichOneof("content") != "gui_screen_frame":
        return
    d = m.gui_screen_frame.data
    frames += 1
    sizes.append(len(d))
    if d[:4] == b"EHD1":
        x, y, w, h = struct.unpack("<4H", d[4:12])
        ok = len(d) >= 12 + w * h * 2
        if ok and x == 0 and w == 320:
            rows.update(range(y, y + h))
rpc.on_unsolicited = on_msg
def start(m):
    m.gui_start_screen_stream_request.ParseFromString(b"\x08\x01")  # hd_format = 1
rpc.call(start, what="stream")
time.sleep(4)
rpc.call(lambda m: m.gui_stop_screen_stream_request.SetInParent(), what="stop")
print(f"HD: {frames} Teilbilder, groesstes {max(sizes) if sizes else 0} B, Zeilen abgedeckt {len(rows)}/170",
      "-> OK" if len(rows) == 170 else "-> FEHLT")
for cat in ("stats", "theme"):
    for i in range(2 if cat == "stats" else 1):
        out = {}
        for m in rpc.stream(lambda m: setattr(m.property_get_request, "key", cat), what=cat):
            r = m.property_get_response
            if r.key:
                out[r.key] = r.value
        time.sleep(1)
    print(cat, out)
rpc.close()
