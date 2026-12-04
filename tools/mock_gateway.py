#!/usr/bin/env python3
"""
NR_Com Device-Gateway - Mock-Server (API v1, siehe docs/device-gateway-api.md)

Zum Testen des Bodypacks, bevor das echte Gateway in NR_Com fertig ist.
Nur Python-Standardbibliothek. Start (Windows):  py tools\\mock_gateway.py
                                     (Linux):    python3 tools/mock_gateway.py

- HTTP auf Port 3002 (/device/v1/hello, login, state, cmd, profile, logout)
- Benutzer: PIN 1234 (ohne Passwort, mit --pin aenderbar) und PIN 5678 mit Passwort 'geheim'
- Ein Bodypack je Benutzer: zweites Geraet mit derselben PIN -> 409 in-use, mit force: das alte bekommt 401 replaced
- RTP auf Port 40000: Was das Bodypack beim Sprechen schickt, kommt als "Mix" zurueck (Echo),
  sofern das Bodypack in mindestens einem Kanal ist. So hoert man sich selbst mit voller Funk-Latenz.
- Server-Suche: antwortet auf "NRCOM_DISCOVER" an UDP 3010 (Bodypack: Server "automatisch")
- Simulierte Sprecher in den Kanaelen (Aktivitaetsanzeige am Display), abschaltbar mit --no-sim
- Windows-Firewall: Python beim ersten Start fuer "Private Netzwerke" erlauben.
"""
import argparse
import json
import random
import secrets
import socket
import struct
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

CHANNELS = [
    {"id": 1, "name": "Regie", "color": "#ef4444"},
    {"id": 2, "name": "Ton", "color": "#3b82f6"},
    {"id": 3, "name": "Licht", "color": "#eab308"},
    {"id": 4, "name": "Bühne", "color": "#22c55e"},
    {"id": 5, "name": "Kamera", "color": "#a855f7"},
    {"id": 6, "name": "Video", "color": "#f97316"},
]

lock = threading.Condition()
rev = 1
sessions = {}           # token -> session
talkers = {c["id"]: 0 for c in CHANNELS}
# Nachgestellte andere Benutzer je Kanal: [Name, spricht, Mikro zu, Headset stumm]
NAMES = ["Anna", "Bernhard", "Christoph (Licht)", "Daniela", "Emil", "Franziska Kamera 2", "Gregor", "Hannah"]
others = {c["id"]: [[n, False, True, False] for n in NAMES[i % 3:i % 3 + 3 + i]] for i, c in enumerate(CHANNELS)}
F_SPEAKING, F_MIC_MUTED, F_HS_MUTED, F_ME, F_DEVICE = 1, 2, 4, 8, 16
# Externe Ein-/Ausgaenge am Server-PC (Audio-I/O). st: 0 bereit, 1 Geraet fehlt, 2 deaktiviert
IO_IN = [{"id": 4, "name": "Regie Rückweg", "st": 0}, {"id": 5, "name": "Dante Saal L/R", "st": 0},
         {"id": 9, "name": "Line-In Pult", "st": 1}]
IO_OUT = [{"id": 7, "name": "PA Saal", "st": 0, "busy": ""}, {"id": 8, "name": "Durchsage Foyer", "st": 0, "busy": ""},
          {"id": 11, "name": "Lautsprecher Büro", "st": 2, "busy": ""}, {"id": 12, "name": "Gesperrt (kein Recht)", "st": 0, "busy": ""}]
args = None


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


def bump():
    global rev
    rev += 1
    lock.notify_all()


# Benutzer des Projekts (wie NR_Com: PIN eindeutig, Passwort optional). PIN aus --pin wird beim Start eingetragen.
USERS = [
    {"id": 7, "name": "Michael (Mock)", "role": "Regie", "pin": "1234", "password": None},
    {"id": 12, "name": "Anna (Mock)", "role": "Bühne", "pin": "5678", "password": "geheim"},
]


replaced = {}          # Token eines abgeloesten Geraets -> Name des Geraets, das uebernommen hat


def user_json(u):
    return {"id": u["id"], "name": u["name"], "role": u["role"], "hasPassword": bool(u["password"])}


def new_session(dev_id, name, ip, rtp_port, ssrc, user=None):
    return {
        "user": user,
        "deviceId": dev_id, "name": name, "ip": ip, "rtpPort": rtp_port, "ssrc": ssrc,
        "last": time.time(),
        "ch": {c["id"]: {"joined": False, "talk": False, "volume": 100} for c in CHANNELS},
        "rx": 0, "tx": 0,
        "io": False,                                   # &io=1 gesehen: gilt fuer die ganze Sitzung
        "in": {e["id"]: {"on": False, "vol": 100} for e in IO_IN},
        "out": {e["id"]: {"talk": False, "vol": 100} for e in IO_OUT},
    }


def state_of(s):
    chans = []
    for c in CHANNELS:
        st = s["ch"][c["id"]]
        speaking = [o[0] for o in others[c["id"]] if o[1]]
        ch = {**c, "joined": st["joined"], "talk": st["talk"], "volume": st["volume"],
              "talkers": len(speaking), "speaker": speaking[0] if speaking else ""}
        if s.get("watch") == c["id"]:                 # Teilnehmer nur fuer den beobachteten Kanal (cmd "watch")
            mem = [{"name": o[0], "flags": (F_SPEAKING if o[1] else 0) | (F_MIC_MUTED if o[2] else 0)
                    | (F_HS_MUTED if o[3] else 0)} for o in others[c["id"]]]
            if st["joined"]:
                mem.append({"name": f'{s["name"]} (Mock)',
                            "flags": F_ME | F_DEVICE | (0 if st["talk"] else F_MIC_MUTED)})
            ch["members"] = sorted(mem, key=lambda m: m["name"].lower())[:20]
        chans.append(ch)
    st = {"rev": rev, "user": s["user"]["name"] if s.get("user") else f'{s["name"]} (Mock)', "channels": chans}
    if s.get("io"):
        st["io"] = {"in": [{"id": e["id"], "name": e["name"], "on": s["in"][e["id"]]["on"], "vol": s["in"][e["id"]]["vol"],
                            "st": e["st"]} for e in IO_IN],
                    "out": [{"id": e["id"], "name": e["name"], "talk": s["out"][e["id"]]["talk"],
                             "vol": s["out"][e["id"]]["vol"], "busy": e["busy"], "st": e["st"]} for e in IO_OUT]}
    return st


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *a):      # leise; wir loggen selbst
        pass

    def send_json(self, code, obj):
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        try:
            return json.loads(self.rfile.read(n) or b"{}")
        except ValueError:
            return {}

    def no_session(self, token):
        by = replaced.get(token)
        if by:
            return self.send_json(401, {"error": "replaced", "by": by})
        return self.send_json(401, {"error": "token"})

    def session(self, token):
        with lock:
            s = sessions.get(token)
            if s:
                s["last"] = time.time()
            return s

    def do_GET(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        if u.path == "/device/v1/hello":
            return self.send_json(200, {"api": 1, "name": "NR_Com (Mock)", "project": {"id": 1, "name": "Mock-Projekt"}})
        if u.path == "/device/v1/state":
            token = (q.get("token") or [""])[0]
            since = int((q.get("since") or ["0"])[0] or 0)
            wait = min(int((q.get("wait") or ["0"])[0] or 0), 5000) / 1000.0
            s = self.session(token)
            if not s:
                return self.no_session(token)
            with lock:
                end = time.time() + wait
                while rev == since and time.time() < end:
                    lock.wait(end - time.time())
                if (q.get("io") or ["0"])[0] == "1":
                    s["io"] = True
                st = state_of(s)
            return self.send_json(200, st)
        self.send_json(404, {"error": "not-found"})

    def do_POST(self):
        u = urlparse(self.path)
        b = self.body()
        ip = self.client_address[0].replace("::ffff:", "")
        if u.path == "/device/v1/login":
            user = next((u for u in USERS if u["pin"] == str(b.get("pin", ""))), None)
            if not user:
                log(f"Login abgelehnt von {ip}: falsche PIN '{b.get('pin')}'")
                return self.send_json(401, {"error": "pin"})
            if user["password"]:
                pw = b.get("password")
                if not pw:
                    log(f"Login {user['name']}: Passwort fehlt")
                    return self.send_json(401, {"error": "password-required"})
                if pw != user["password"]:
                    log(f"Login {user['name']}: Passwort falsch")
                    return self.send_json(401, {"error": "password"})
            with lock:
                other = [(t, o) for t, o in sessions.items()
                         if o.get("user") is user and o["deviceId"] != b.get("deviceId")]
            if other and not b.get("force"):
                log(f"Login {user['name']}: schon auf {other[0][1]['name']} angemeldet -> 409")
                return self.send_json(409, {"error": "in-use", "device": {"name": other[0][1]["name"]}})
            with lock:
                for t, o in other:                     # force: das andere Bodypack abloesen
                    sessions.pop(t, None)
                    replaced[t] = b.get("deviceName", "Bodypack")
                    log(f"Login {user['name']}: {o['name']} abgeloest")
            token = secrets.token_hex(16)
            with lock:
                old = None
                for t in [t for t, s in sessions.items() if s["deviceId"] == b.get("deviceId")]:
                    old = sessions.pop(t)              # gleiche deviceId: Sitzung UEBERNEHMEN, nicht neu
                s = new_session(b.get("deviceId", "?"), b.get("deviceName", "Bodypack"), ip,
                                int(b.get("rtpPort", 5004)), int(b.get("ssrc", 0)), user)
                if old:
                    s["ch"] = old["ch"]
                    s["in"] = old["in"]                # on/vol bleiben je Benutzer gespeichert, talk nie
                    for k, v in old["out"].items():
                        s["out"][k]["vol"] = v["vol"]
                    s["watch"] = old.get("watch")
                    log(f"Login {s['name']}: bestehende Sitzung uebernommen (kein Ab-/Anmelden)")
                if args.autojoin:
                    s["ch"][1]["joined"] = True
                sessions[token] = s
                bump()
            log(f"Login: {s['name']} {ip} RTP-Port {s['rtpPort']} SSRC {s['ssrc']:#x}")
            return self.send_json(200, {"token": token, "user": user_json(user),
                                        "rtp": {"port": args.rtp_port}, "pollMs": 5000})
        s = self.session(b.get("token", ""))
        if not s:
            return self.no_session(b.get("token", ""))
        if u.path == "/device/v1/resume":
            with lock:
                old_ip = s["ip"]
                s["ip"], s["rtpPort"] = ip, int(b.get("rtpPort", s["rtpPort"]))
                s["ssrc"] = int(b.get("ssrc", s["ssrc"]))
                s["suspended"] = False
            log(f"Resume {s['name']}: {old_ip} -> {ip} (Kanaele bleiben, kein Ab-/Anmelden)")
            return self.send_json(200, {"token": b.get("token"), "user": user_json(s["user"]),
                                        "rtp": {"port": args.rtp_port}, "pollMs": 5000, "resumed": True})
        if u.path == "/device/v1/profile":            # eigenes Profil aendern (wie PUT /api/projects/users/:id/self)
            user = s["user"]
            with lock:
                if "name" in b:
                    name = str(b["name"]).strip()
                    if not name or len(name) > 60:
                        return self.send_json(400, {"error": "name"})
                    user["name"] = name
                if "pin" in b:
                    pin = str(b["pin"])
                    if not pin.isdigit() or len(pin) != 4:
                        return self.send_json(400, {"error": "pin"})
                    if any(u is not user and u["pin"] == pin for u in USERS):
                        return self.send_json(400, {"error": "pin-taken"})
                    user["pin"] = pin
                if b.get("removePassword"):
                    user["password"] = None
                elif "password" in b:
                    pw = str(b["password"])
                    if len(pw) < 4:
                        return self.send_json(400, {"error": "password"})
                    user["password"] = pw
                bump()
            log(f"Profil {user['name']}: {', '.join(k for k in b if k != 'token')} geaendert")
            return self.send_json(200, {"ok": True, "user": user_json(user)})
        if u.path == "/device/v1/logout":
            with lock:
                sessions.pop(b.get("token"), None)
                bump()
            log(f"Logout: {s['name']}")
            return self.send_json(200, {"ok": True})
        if u.path == "/device/v1/cmd":
            cmd, ch, val = b.get("cmd"), b.get("channel"), b.get("value")
            if cmd == "speaking":                       # Sprech-Anzeige, ohne Kanal
                log(f"{s['name']}: spricht {'JA' if val else 'nein'}")
                return self.send_json(200, {"ok": True, "rev": rev})
            if cmd == "watch":                          # Teilnehmerliste fuer einen Kanal bestellen / abbestellen
                want = ch if val and ch in s["ch"] else None
                with lock:
                    if s.get("watch") != want:
                        s["watch"] = want
                        bump()
                        log(f"{s['name']}: beobachtet Kanal {want}")
                return self.send_json(200, {"ok": True, "rev": rev})
            if cmd in ("in", "invol", "out", "outvol"):   # externe Ein-/Ausgaenge: channel = id aus io
                is_out = cmd.startswith("out")
                lst = IO_OUT if is_out else IO_IN
                e = next((x for x in lst if x["id"] == ch), None)
                if not e:
                    return self.send_json(404, {"error": "channel"})
                try:
                    v = int(val)
                except (TypeError, ValueError):
                    return self.send_json(400, {"error": "value"})
                if cmd in ("in", "out") and v not in (0, 1) or cmd == "invol" and not 0 <= v <= 100 \
                        or cmd == "outvol" and not 0 <= v <= 200:
                    return self.send_json(400, {"error": "value"})
                if "kein Recht" in e["name"]:
                    log(f"{s['name']}: {cmd} {e['name']} -> 403 (zum Testen)")
                    return self.send_json(403, {"error": "forbidden"})
                if e["st"] == 2 and not (cmd in ("in", "out") and v == 0):
                    return self.send_json(409, {"error": "disabled"})
                if e["st"] == 1 and cmd in ("in", "out") and v == 1:
                    return self.send_json(503, {"error": "audio"})
                with lock:
                    mine = s["out" if is_out else "in"][ch]
                    mine[{"in": "on", "out": "talk"}.get(cmd, "vol")] = bool(v) if cmd in ("in", "out") else v
                    bump()
                    r = rev
                log(f"{s['name']}: {cmd} {e['name']} = {v}")
                return self.send_json(200, {"ok": True, "rev": r})
            if ch not in s["ch"]:
                return self.send_json(404, {"error": "channel"})
            name = next(c["name"] for c in CHANNELS if c["id"] == ch)
            with lock:
                st = s["ch"][ch]
                if cmd == "join":
                    st["joined"], st["talk"] = True, False
                elif cmd == "leave":
                    st["joined"], st["talk"] = False, False
                elif cmd == "talk":
                    if not st["joined"]:
                        return self.send_json(400, {"error": "not-joined"})
                    st["talk"] = bool(val)
                elif cmd == "volume":
                    st["volume"] = max(0, min(100, int(val or 0)))
                else:
                    return self.send_json(400, {"error": "cmd"})
                bump()
                r = rev
            log(f"{s['name']}: {cmd} {name}" + (f" = {val}" if val is not None else ""))
            return self.send_json(200, {"ok": True, "rev": r})
        self.send_json(404, {"error": "not-found"})


def rtp_loop():
    """Echo: Pakete vom Bodypack mit eigener SSRC und PT 100 (wie mediasoup) zuruecksenden."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", args.rtp_port))
    log(f"RTP: UDP-Port {args.rtp_port} (Echo des eigenen Mikrofons, PT 100)")
    last_report = time.time()
    while True:
        data, addr = sock.recvfrom(2048)
        if len(data) < 12:
            continue
        ssrc = struct.unpack("!I", data[8:12])[0]
        with lock:
            s = next((s for s in sessions.values() if s["ssrc"] == ssrc), None)
            if not s:
                continue
            s["rx"] += 1
            joined = any(st["joined"] for st in s["ch"].values())
            dst = (s["ip"], s["rtpPort"])
        if joined:
            out = bytes([data[0], 100]) + data[2:8] + struct.pack("!I", 0xABCDEF01) + data[12:]
            sock.sendto(out, dst)
            s["tx"] += 1
        if time.time() - last_report > 5:
            last_report = time.time()
            log(f"RTP {s['name']}: empfangen {s['rx']}, zurueck {s['tx']}" + ("" if joined else " (in keinem Kanal -> kein Echo)"))


def discovery_loop():
    """Server-Suche: Bodypacks rufen per Broadcast 'NRCOM_DISCOVER 1' an UDP 3010."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        sock.bind(("0.0.0.0", args.disc_port))
    except OSError as e:
        log(f"Server-Suche: UDP {args.disc_port} nicht verfuegbar ({e})")
        return
    log(f"Server-Suche: UDP-Port {args.disc_port}")
    reply = json.dumps({"nrcom": 1, "api": 1, "name": "NR_Com (Mock)",
                        "project": {"id": 1, "name": "Mock-Projekt"}, "port": args.port}).encode()
    while True:
        data, addr = sock.recvfrom(512)
        if data.startswith(b"NRCOM_DISCOVER"):
            sock.sendto(reply, addr)
            log(f"Server-Suche von {addr[0]} beantwortet")


def sim_loop():
    """Zufaellig sprechende und stumme Benutzer in den Kanaelen (Sprechpunkt, Mute-Symbole)."""
    while True:
        time.sleep(random.uniform(0.8, 3))
        c = random.choice(CHANNELS)["id"]
        with lock:
            o = random.choice(others[c])
            r = random.random()
            if o[1]:                                    # hoert auf zu sprechen, Mikro wieder zu
                o[1], o[2] = False, True
            elif r < 0.7:                               # Talk auf und spricht
                o[1], o[2], o[3] = True, False, False
            elif r < 0.78:                              # jemand spricht auf einen externen Ausgang / hoert auf
                e = random.choice(IO_OUT[:2])
                e["busy"] = "" if e["busy"] else random.choice(NAMES)
            elif r < 0.85:
                o[3] = not o[3]                         # Headset stumm / wieder an
            else:
                o[2] = not o[2]                         # Mikro offen, aber still
            bump()


def reaper():
    """15 s ohne Lebenszeichen: Sitzung ruht (bleibt in den Kanaelen, kein Abmelden).
    Erst nach der Gnadenfrist (Standard 60 s) wird wirklich abgemeldet."""
    while True:
        time.sleep(1)
        with lock:
            for s in sessions.values():
                if not s.get("suspended") and time.time() - s["last"] > 15:
                    s["suspended"] = True
                    log(f"{s['name']}: keine Verbindung - Sitzung ruht, wartet bis {args.grace} s")
            dead = [t for t, s in sessions.items() if time.time() - s["last"] > args.grace]
            for t in dead:
                log(f"Gnadenfrist vorbei: {sessions[t]['name']} abgemeldet")
                del sessions[t]
            if dead:
                bump()


def local_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except OSError:
        return "?"


def main():
    global args
    p = argparse.ArgumentParser(description="NR_Com Device-Gateway Mock")
    p.add_argument("--port", type=int, default=3002, help="HTTP-Port (Standard 3002)")
    p.add_argument("--rtp-port", type=int, default=40000, help="RTP-Port (Standard 40000)")
    p.add_argument("--disc-port", type=int, default=3010, help="UDP-Port der Server-Suche (Standard 3010)")
    p.add_argument("--pin", default="1234", help="PIN fuer den Login (Standard 1234)")
    p.add_argument("--grace", type=int, default=60, help="Sekunden, die eine unterbrochene Sitzung wartet (Standard 60)")
    p.add_argument("--no-sim", action="store_true", help="keine simulierten Sprecher")
    p.add_argument("--autojoin", action="store_true", help="nach dem Login automatisch in Kanal 'Regie'")
    args = p.parse_args()
    USERS[0]["pin"] = args.pin

    threading.Thread(target=rtp_loop, daemon=True).start()
    threading.Thread(target=reaper, daemon=True).start()
    threading.Thread(target=discovery_loop, daemon=True).start()
    if not args.no_sim:
        threading.Thread(target=sim_loop, daemon=True).start()
    srv = ThreadingHTTPServer(("0.0.0.0", args.port), Handler)
    srv.daemon_threads = True
    log(f"Mock-Gateway laeuft: http://{local_ip()}:{args.port}/device/v1  (PIN {args.pin})")
    log(f"Am Bodypack: Intercom-Server -> 'Server im Netzwerk suchen' (oder von Hand {local_ip()}, Port {args.port})")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
