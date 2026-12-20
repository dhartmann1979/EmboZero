"""Software-Emulator des Geräts (Bridge-CLI + RPC) für Tests und Entwicklung.

Startet einen TCP-Server, der sich wie die qFlipper-Bridge der Firmware
verhält. Verbinden mit ``socket://127.0.0.1:<port>``:

    python -m portstudio.emulator --root /tmp/fake-sd --port 7777
    portstudio-cli --port socket://127.0.0.1:7777 ls /ext
"""

from __future__ import annotations

import argparse
import hashlib
import logging
import shutil
import socket
import socketserver
import threading
import time
from pathlib import Path

from .device.rpc import FrameDecoder, frame
from .proto import flipper_pb2, storage_pb2, system_pb2

PB = flipper_pb2
log = logging.getLogger("emulator")

DEVICE_INFO = {
    "hardware_name": "Emulator",
    "hardware_model": "T-Embed",
    "firmware_version": "1.3.4",
    "firmware_api.major": "87",
    "firmware_api.minor": "1",
    "firmware_esp32_version": "2.0.0",
    "firmware_esp32_name": "Emulator",
    "firmware_esp32_board": "lilygo_t_embed_cc1101",
    "firmware_esp32_chip": "esp32s3",
    "firmware_esp32_partition": "ota_0",
    "firmware_esp32_ota": "true",
    "protobuf_version_major": "0",
    "protobuf_version_minor": "25",
}


class FakeStorage:
    def __init__(self, root: Path):
        self.root = Path(root)
        for vol in ("ext", "int"):
            (self.root / vol).mkdir(parents=True, exist_ok=True)

    def path(self, p: str) -> Path:
        parts = [x for x in p.split("/") if x]
        if not parts or parts[0] not in ("ext", "int", "any"):
            raise KeyError(p)
        if parts[0] == "any":
            parts[0] = "ext"
        if any(x in ("..", ".") for x in parts):
            raise KeyError(p)
        return self.root.joinpath(*parts)


class Session:
    def __init__(self, sock: socket.socket, storage: FakeStorage, srv: "Emulator"):
        self.sock = sock
        self.fs = storage
        self.srv = srv
        self.write_buf: dict[int, bytearray] = {}
        self.streaming = False
        self.lock = threading.Lock()

    def send(self, msg: "PB.Main") -> None:
        with self.lock:
            self.sock.sendall(frame(msg))

    def reply(self, req, status=PB.OK, has_next=False, **content):
        m = PB.Main(command_id=req.command_id, command_status=status, has_next=has_next)
        for k, v in content.items():
            getattr(m, k).CopyFrom(v)
        self.send(m)

    def empty(self, req, status=PB.OK):
        m = PB.Main(command_id=req.command_id, command_status=status)
        m.empty.SetInParent()
        self.send(m)

    # ── Handler ──
    def handle(self, req: "PB.Main") -> bool:
        kind = req.WhichOneof("content")
        self.srv.requests.append(kind)
        fn = getattr(self, "h_" + (kind or ""), None)
        if fn is None:
            self.empty(req, PB.ERROR_NOT_IMPLEMENTED)
            return True
        try:
            return fn(req) is not False
        except KeyError:
            self.empty(req, PB.ERROR_STORAGE_INVALID_NAME)
        except FileNotFoundError:
            self.empty(req, PB.ERROR_STORAGE_NOT_EXIST)
        except FileExistsError:
            self.empty(req, PB.ERROR_STORAGE_EXIST)
        except IsADirectoryError:
            self.empty(req, PB.ERROR_STORAGE_INVALID_PARAMETER)
        except OSError:
            self.empty(req, PB.ERROR_STORAGE_INTERNAL)
        return True

    def h_stop_session(self, req):
        self.empty(req)
        return False

    def h_system_ping_request(self, req):
        r = system_pb2.PingResponse(data=req.system_ping_request.data)
        self.reply(req, system_ping_response=r)

    def h_system_device_info_request(self, req):
        items = list(DEVICE_INFO.items())
        for i, (k, v) in enumerate(items):
            self.reply(req, has_next=i < len(items) - 1,
                       system_device_info_response=system_pb2.DeviceInfoResponse(key=k, value=v))

    def h_system_power_info_request(self, req):
        items = [("charge_level", "87"), ("battery_voltage", "4.01")]
        for i, (k, v) in enumerate(items):
            self.reply(req, has_next=i < len(items) - 1,
                       system_power_info_response=system_pb2.PowerInfoResponse(key=k, value=v))

    def h_system_set_datetime_request(self, req):
        self.empty(req)

    def h_system_reboot_request(self, req):
        self.srv.reboots.append(req.system_reboot_request.mode)

    def h_system_update_request(self, req):
        path = req.system_update_request.update_manifest
        ok = self.fs.path(path).exists()
        code = system_pb2.UpdateResponse.OK if ok else system_pb2.UpdateResponse.ManifestPathInvalid
        self.reply(req, system_update_response=system_pb2.UpdateResponse(code=code))

    def h_storage_info_request(self, req):
        total, _used, free = shutil.disk_usage(self.fs.root)
        self.reply(req, storage_info_response=storage_pb2.InfoResponse(total_space=total, free_space=free))

    def _file(self, p: Path, md5=False) -> "storage_pb2.File":
        f = storage_pb2.File(name=p.name)
        if p.is_dir():
            f.type = storage_pb2.File.DIR
        else:
            f.size = p.stat().st_size
            if md5:
                f.md5sum = hashlib.md5(p.read_bytes()).hexdigest()
        return f

    def h_storage_list_request(self, req):
        lr = req.storage_list_request
        if lr.path in ("/", ""):
            names = [storage_pb2.File(name=n, type=storage_pb2.File.DIR) for n in ("ext", "int")]
        else:
            d = self.fs.path(lr.path)
            if not d.is_dir():
                raise FileNotFoundError(lr.path)
            names = [self._file(p, lr.include_md5) for p in sorted(d.iterdir())]
        chunks = [names[i:i + 8] for i in range(0, len(names), 8)] or [[]]
        for i, ch in enumerate(chunks):
            self.reply(req, has_next=i < len(chunks) - 1,
                       storage_list_response=storage_pb2.ListResponse(file=ch))

    def h_storage_stat_request(self, req):
        p = self.fs.path(req.storage_stat_request.path)
        if not p.exists():
            raise FileNotFoundError(p)
        self.reply(req, storage_stat_response=storage_pb2.StatResponse(file=self._file(p)))

    def h_storage_md5sum_request(self, req):
        p = self.fs.path(req.storage_md5sum_request.path)
        self.reply(req, storage_md5sum_response=storage_pb2.Md5sumResponse(
            md5sum=hashlib.md5(p.read_bytes()).hexdigest()))

    def h_storage_mkdir_request(self, req):
        p = self.fs.path(req.storage_mkdir_request.path)
        if p.exists():
            raise FileExistsError(p)
        p.mkdir()
        self.empty(req)

    def h_storage_delete_request(self, req):
        dr = req.storage_delete_request
        p = self.fs.path(dr.path)
        if not p.exists():
            raise FileNotFoundError(p)
        if p.is_dir():
            if any(p.iterdir()) and not dr.recursive:
                self.empty(req, PB.ERROR_STORAGE_DIR_NOT_EMPTY)
                return
            shutil.rmtree(p)
        else:
            p.unlink()
        self.empty(req)

    def h_storage_rename_request(self, req):
        rr = req.storage_rename_request
        src, dst = self.fs.path(rr.old_path), self.fs.path(rr.new_path)
        if dst.exists():
            raise FileExistsError(dst)
        src.rename(dst)
        self.empty(req)

    def h_storage_read_request(self, req):
        p = self.fs.path(req.storage_read_request.path)
        if p.is_dir():
            raise IsADirectoryError(p)
        data = p.read_bytes()
        chunks = [data[i:i + 512] for i in range(0, len(data), 512)] or [b""]
        for i, ch in enumerate(chunks):
            self.reply(req, has_next=i < len(chunks) - 1, storage_read_response=storage_pb2.ReadResponse(
                file=storage_pb2.File(data=ch)))

    def h_storage_write_request(self, req):
        wr = req.storage_write_request
        buf = self.write_buf.setdefault(req.command_id, bytearray())
        buf += wr.file.data
        if req.has_next:
            return
        del self.write_buf[req.command_id]
        p = self.fs.path(wr.path)
        if not p.parent.is_dir():
            raise FileNotFoundError(p.parent)
        if self.srv.fail_writes_over and len(buf) > self.srv.fail_writes_over:
            self.empty(req, PB.ERROR_STORAGE_INTERNAL)
            return
        p.write_bytes(bytes(buf))
        self.empty(req)

    def h_app_start_request(self, req):
        self.srv.started_apps.append(req.app_start_request.name)
        self.empty(req)

    def h_app_lock_status_request(self, req):
        from .proto import application_pb2
        self.reply(req, app_lock_status_response=application_pb2.LockStatusResponse(locked=False))

    def h_gui_start_screen_stream_request(self, req):
        # hd_format = 1 (Feld 1) kennt das kompilierte gui_pb2 nicht: steckt als unbekanntes Feld in den Rohdaten
        hd = req.gui_start_screen_stream_request.SerializeToString() == b"\x08\x01"
        self.empty(req)
        if self.streaming:
            return
        self.streaming = True
        target = self._stream_hd if hd and HD_FRAME.exists() else self._stream_frames
        threading.Thread(target=target, daemon=True).start()

    def _stream_hd(self):
        """Farbbild wie die Firmware ab 2.8.0: EHD1-Streifen von höchstens 96 Zeilen."""
        import struct
        px = HD_FRAME.read_bytes()
        first = True
        while self.streaming:
            if first:
                for y0 in range(0, 170, 96):
                    h = min(96, 170 - y0)
                    m = PB.Main(command_id=0)
                    m.gui_screen_frame.data = b"EHD1" + struct.pack("<4H", 0, y0, 320, h) + px[y0 * 640:(y0 + h) * 640]
                    try:
                        self.send(m)
                    except OSError:
                        return
                first = False
            time.sleep(0.2)

    def h_property_get_request(self, req):
        from .proto import property_pb2
        key = req.property_get_request.key
        top, _, sub = key.partition(".")
        if top == "embo":  # Studio-Job (z. B. SD-Abgleich) auf dem LED-Ring: progress.<n>|busy|end
            self.srv.led_jobs.append(sub)
            value = self.srv.embo.command(sub) if sub.startswith(("pet.", "env.")) else "ok"
            self.reply(req, has_next=True, property_get_response=property_pb2.GetResponse(key=key, value=value))
            self.empty(req)
            return
        props = {"stats": self.srv.stats_props, "theme": lambda: THEME_PROPS, "devinfo": lambda: DEVICE_INFO,
                 "embopet": self.srv.embo.props}.get(top)
        if props is None:
            self.empty(req, PB.ERROR_INVALID_PARAMETERS)
            return
        items = [(k, v) for k, v in props().items() if k.startswith(sub)]
        for k, v in items:
            self.reply(req, has_next=True, property_get_response=property_pb2.GetResponse(key=k, value=v))
        self.empty(req)

    def h_gui_stop_screen_stream_request(self, req):
        self.streaming = False
        self.empty(req)

    def h_gui_send_input_event_request(self, req):
        self.srv.inputs.append((req.gui_send_input_event_request.key, req.gui_send_input_event_request.type))
        self.empty(req)

    def _stream_frames(self):
        n = 0
        embo = Path(__file__).with_name("data") / "embo_hello.bin"  # Embo-Standbild (128x64, 1 bit) für Screenshots
        frames = embo.read_bytes() if embo.exists() else b""
        while self.streaming:
            if len(frames) >= 1024:
                k = (n // 2) % (len(frames) // 1024)
                data = bytearray(frames[k * 1024:(k + 1) * 1024])
            else:
                data = bytearray(1024)
                for x in range(128):  # wandernder Balken + Rahmen
                    data[x] |= 1
                    data[7 * 128 + x] |= 0x80
                    if (x + n) % 32 < 4:
                        for page in range(8):
                            data[page * 128 + x] = 0xFF
            m = PB.Main(command_id=0)
            m.gui_screen_frame.data = bytes(data)
            try:
                self.send(m)
            except OSError:
                return
            n += 2
            time.sleep(0.1)


HD_FRAME = Path(__file__).with_name("data") / "embo_hd.bin"  # 320x170 RGB565 (big endian)

THEME_PROPS = {
    "format.major": "1", "color.field": "34", "color.ink": "35", "color.profile_base": "32",
    "color.custom_index": "11", "display.hd": "1", "display.scale": "3", "display.menus": "1", "display.statusbar": "1",
    "led.color": "46D26E", "led.brightness": "60", "led.effect": "0", "led.speed": "2", "led.timeout": "0", "led.count": "8",
}


class Emulator:
    """TCP-Emulator; ``url`` für pyserial (socket://…)."""

    def stats_props(self) -> dict:
        """Hardware-Werte wie die Firmware-Eigenschaft „stats“ (leicht schwankend)."""
        import math
        n = self._stats_n = self._stats_n + 1
        w = lambda a, p: a * math.sin(n / p)
        tasks = [("GuiRpcWorker", 9.5, 2100, 1), ("gui", 6.2, 1500, 0), ("SubGhzWorker", 4.1, 1800, 1),
                 ("rpc_srv", 2.4, 2600, 0), ("wifi", 1.3, 3100, 0), ("Notification", 0.8, 900, -1)]
        p = {
            "format.major": "1", "uptime.s": str(5400 + n), "cpu.mhz": "240",
            "heap.free": str(int(118000 + w(6000, 7))), "heap.total": "331000", "heap.min": "86500", "heap.block": "61000",
            "psram.free": str(int(2980000 + w(90000, 11))), "psram.total": "8386000", "psram.min": "2650000",
            "temp.chip": f"{41.5 + w(1.2, 13):.1f}", "tasks.count": "34",
            "cpu.load0": f"{24 + w(9, 5):.1f}", "cpu.load1": f"{37 + w(14, 4):.1f}",
            "wifi.connected": "1", "wifi.ssid": "N8-Heim", "wifi.rssi": str(int(-58 + w(5, 6))), "wifi.channel": "6",
            "wifi.ip": "192.168.178.42",
        }
        for i, (name, cpu, stack, core) in enumerate(tasks):
            p[f"task.{i}.name"] = name
            p[f"task.{i}.cpu"] = f"{max(0.0, cpu + w(cpu / 3, 3 + i)):.1f}"
            p[f"task.{i}.stack"] = str(stack)
            p[f"task.{i}.core"] = str(core)
        p["end.ok"] = "1"
        return p

    def __init__(self, root: Path, port: int = 0):
        self.storage = FakeStorage(root)
        self.requests: list[str] = []
        self.reboots: list[int] = []
        self.started_apps: list[str] = []
        self.inputs: list[tuple[int, int]] = []
        self.led_jobs: list[str] = []  # empfangene embo.progress-Befehle
        self.embo = EmboPetEmu()  # Embo-Abteilung (Property „embopet“, Befehle embo.pet.*/embo.env.*)
        self.fail_writes_over = 0
        self._stats_n = 0
        # Wie eine Bridge, die noch in der RPC-Sitzung eines früheren Programms steckt: kein Prompt, gleich Protobuf.
        self.rpc_mode = False
        emu = self

        class Handler(socketserver.BaseRequestHandler):
            def handle(self):
                emu._serve(self.request)

        socketserver.ThreadingTCPServer.allow_reuse_address = True
        self.server = socketserver.ThreadingTCPServer(("127.0.0.1", port), Handler)
        self.server.daemon_threads = True
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)

    @property
    def url(self) -> str:
        return f"socket://127.0.0.1:{self.server.server_address[1]}"

    def start(self) -> "Emulator":
        self.thread.start()
        return self

    def stop(self) -> None:
        self.server.shutdown()
        self.server.server_close()

    def _serve(self, sock: socket.socket) -> None:
        if self.rpc_mode:
            return self._serve_rpc(sock, skip_junk=True)
        sock.sendall(b"\r\n\r\nESP32 Port Emulator\r\n\r\n>: ")
        line = bytearray()
        while True:  # Mini-CLI wie in qflipper_bridge.c
            ch = sock.recv(1)
            if not ch:
                return
            sock.sendall(ch if ch != b"\r" else b"\r\n")
            if ch == b"\r":
                cmd = line.decode(errors="replace").strip()
                line.clear()
                if cmd == "start_rpc_session":
                    break
                if cmd:
                    sock.sendall(f"`{cmd}` command not found\r\n".encode())
                sock.sendall(b">: ")
            else:
                line += ch
        self._serve_rpc(sock)

    def _serve_rpc(self, sock: socket.socket, skip_junk: bool = False) -> None:
        session = Session(sock, self.storage, self)
        dec = FrameDecoder()
        while True:
            data = sock.recv(4096)
            if data and skip_junk:
                # Die Firmware startet die Sitzung nach CLI-Resten (CR/LF) per Dekodierfehler neu.
                data = data.lstrip(b"\r\n")
                skip_junk = not data
                if not data:
                    continue
            if not data:
                session.streaming = False
                return
            for msg in dec.feed(data):
                if not session.handle(msg):
                    session.streaming = False
                    return



class EmboPetEmu:
    """Embo wie die Firmware ab 3.1.0 ihn meldet: Werte, Orte, letzter Scan, 24-h-Verlauf."""

    def __init__(self):
        import math
        import time
        self.now = int(time.time())
        self.satiety, self.mood, self.energy, self.sleeping = 62, 81, 58, False
        self.born = self.now - 23 * 86400
        night = [40, 38, 41, 39, 37, 30, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 20, 34, 41, 45, 52, 48]
        day = [0, 0, 0, 0, 0, 0, 0, 6, 38, 52, 55, 50, 34, 51, 54, 49, 30, 8, 0, 0, 0, 0, 0, 0]
        cafe = [0] * 15 + [44, 20] + [0] * 7
        club = [0] * 18 + [52, 58, 31] + [0] * 3
        self.places = [
            dict(name="FRITZ!Box 7590 KL", named=False, hours=night, visits=23, networks=9),
            dict(name="Werkstatt-Gast", named=True, hours=day, visits=17, networks=6),
            dict(name="OV Funk-Club", named=False, hours=club, visits=5, networks=4),
            dict(name="Cafe Mokka", named=False, hours=cafe, visits=3, networks=3),
        ]
        for i, p in enumerate(self.places):
            p["minutes"] = sum(p["hours"]) * (12 if i < 2 else 3)
            p["first"] = self.born + i * 86400 * 2
            p["last"] = self.now - (0 if i == 0 else 3600 * (i * 5))
        self.current = 0
        self.scan = [("FRITZ!Box 7590 KL", -41, 6), ("Vodafone-2A", -63, 1), ("Nachbar", -70, 11), ("", -74, 6),
                     ("o2-WLAN", -79, 13), ("DIRECT-Drucker", -84, 3)]
        n = 96
        self.hist = [(int(55 + 30 * math.sin(i / 9)), int(70 + 18 * math.sin(i / 13 + 1)),
                      int(60 + 35 * math.sin(i / 16 - 0.5)), 0 if (i % 96) < 40 else 1) for i in range(n)]

    def props(self) -> dict:
        look = 4 if self.sleeping else 1 if self.satiety < 30 else 2 if self.energy < 25 else 3 if self.mood < 30 else 0
        p = {"format.major": "1", "time.now": str(self.now),
             "pet.satiety": str(self.satiety), "pet.mood": str(self.mood), "pet.energy": str(self.energy),
             "pet.sleeping": "1" if self.sleeping else "0", "pet.look": str(look), "pet.born": str(self.born),
             "pet.last_pet": "0", "env.wifi": "1", "env.busy": "0", "env.current": str(self.current),
             "env.home": "0", "env.arrived": str(self.now - 2 * 3600 - 900), "env.last_scan": str(self.now - 240),
             "env.last_aps": str(len(self.scan)), "env.scans": "1184", "env.count": str(len(self.places))}
        p["env.label"] = self.label(self.current)
        for i, pl in enumerate(self.places):
            p.update({f"place.{i}.name": pl["name"], f"place.{i}.label": self.label(i),
                      f"place.{i}.named": "1" if pl["named"] else "0", f"place.{i}.minutes": str(pl["minutes"]),
                      f"place.{i}.visits": str(pl["visits"]), f"place.{i}.scans": str(pl["minutes"] // 10),
                      f"place.{i}.first": str(pl["first"]), f"place.{i}.last": str(pl["last"]),
                      f"place.{i}.networks": str(pl["networks"]),
                      f"place.{i}.hours": ",".join(str(x) for x in pl["hours"])})
        for i, (ssid, rssi, ch) in enumerate(self.scan):
            p.update({f"scan.{i}.ssid": ssid, f"scan.{i}.rssi": str(rssi), f"scan.{i}.ch": str(ch)})
        p.update({"hist.step": "900", "hist.end": str(self.now - 300),
                  "hist.satiety": ",".join(str(h[0]) for h in self.hist),
                  "hist.mood": ",".join(str(h[1]) for h in self.hist),
                  "hist.energy": ",".join(str(h[2]) for h in self.hist),
                  "hist.place": ",".join(str(h[3]) for h in self.hist), "hist.count": str(len(self.hist))})
        return p

    def label(self, i: int) -> str:
        if i < 0 or i >= len(self.places):
            return "unterwegs"
        p = self.places[i]
        return "Zuhause" if i == 0 and not p["named"] else p["name"]

    def command(self, cmd: str) -> str:
        if cmd == "pet.feed":
            if self.satiety > 90:
                return "full"
            self.satiety = min(100, self.satiety + 35)
        elif cmd == "pet.pet":
            self.mood = min(100, self.mood + 8)
        elif cmd == "pet.play":
            if self.energy < 15:
                return "too_tired"
            self.mood, self.energy = min(100, self.mood + 15), max(0, self.energy - 10)
        elif cmd == "pet.sleep":
            self.sleeping = not self.sleeping
            return "fell_asleep" if self.sleeping else "woke_up"
        elif cmd == "env.scan":
            return "ok"
        elif cmd.startswith(("env.rename.", "env.forget.")):
            rest = cmd[11:]
            idx, _, name = rest.partition(".")
            if not idx.isdigit() or int(idx) >= len(self.places):
                return "invalid"
            i = int(idx)
            if cmd.startswith("env.rename."):
                self.places[i]["name"] = name or self.places[i]["name"]
                self.places[i]["named"] = bool(name)
            else:
                del self.places[i]
                self.current = -1 if self.current == i else self.current - (self.current > i)
        else:
            return "unknown"
        return "ok"


def main() -> None:
    ap = argparse.ArgumentParser(description="ESP32-Port-Geräteemulator (RPC über TCP)")
    ap.add_argument("--root", default="./emulator-sd", help="Ordner, der als SD-Karte dient")
    ap.add_argument("--port", type=int, default=7777)
    ap.add_argument("--rpc-mode", action="store_true", help="ohne CLI-Prompt gleich in der RPC-Sitzung (Test)")
    a = ap.parse_args()
    logging.basicConfig(level=logging.INFO)
    emu = Emulator(Path(a.root), a.port)
    emu.rpc_mode = a.rpc_mode
    emu.start()
    print(f"Emulator läuft: {emu.url}  (SD = {Path(a.root).resolve()}/ext)", flush=True)
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        emu.stop()


if __name__ == "__main__":
    main()

