"""Loopback HTTPS companion for disposable ESPGeneric previews. No external services."""
import argparse
import base64
from collections import deque
from datetime import datetime, timedelta, timezone
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ipaddress
import json
import os
from pathlib import Path
import re
import secrets
import ssl
import subprocess
import tempfile
import threading
import time
import webbrowser

ROOT = Path(__file__).resolve().parent
PAGE = ROOT / "studio.html"
if not PAGE.exists():
    PAGE = ROOT.parent / "components/eg_web_panel/studio.html"
CATEGORIES = {"view": "Share_display", "control": "Allow_gestures", "delete": "Delete_selected",
              "restore": "Restore_layout", "hint": "Location_hint", "update": "Trial_simulation",
              "addon": "Review_add-on", "automation": "Simulate_rule"}
SIZES = ["128x64", "240x320", "410x502", "480x800", "800x480"]


class Denied(Exception):
    pass


def check(ok, message="Not permitted"):
    if not ok:
        raise Denied(message)


def integer(n, top):
    check(type(n) is int and 0 <= n <= top, "Invalid value")
    return n


def path(name):
    check(isinstance(name, str) and len(name) <= 96, "Invalid path")
    parts = name.split("/")
    check(parts[0] in ("Internal", "SD") and 1 < len(parts) <= 5, "Outside workspace")
    for item in parts[1:]:
        check(re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9_. -]{0,39}", item) and ".." not in item
              and not item.endswith((".", " ")) and not item.lower().startswith(
                  ("eg-private", "vault", "wallet", "catima", "eg-preview")), "Reserved entry")
    return name


def payload(value):
    return json.dumps(value, separators=(",", ":"), sort_keys=True).encode()


def patch(old, frame):
    # Send one bounded changed rectangle. A lost base always forces a keyframe.
    w, h, pixels = frame["width"], frame["height"], bytes.fromhex(frame["frame"])
    check(len(pixels) == w*h*2)
    left, top, right, bottom = 0, 0, w, h
    if old and len(old) == len(pixels):
        if old == pixels:
            return [0, 0, 0, 0, ""], pixels
        while pixels[top*2*w:(top+1)*2*w] == old[top*2*w:(top+1)*2*w]:
            top += 1
        while pixels[(bottom-1)*2*w:bottom*2*w] == old[(bottom-1)*2*w:bottom*2*w]:
            bottom -= 1
    data = base64.b64encode(pixels[top*2*w:bottom*2*w]).decode()
    return [left, top, right, bottom-top, data], pixels


class Panel:
    def __init__(self, exe, port, size, ram, test=False, lvgl=False, headless=False):
        self.lock = threading.Lock()
        self.test, self.headless = test, headless
        self.events = deque(maxlen=32)
        self.jobs = deque(maxlen=8)
        self.epoch = 0
        self.seq = self.failed = self.retry = self.media = 0
        self.port = port
        self.token = None
        self.backup_key = secrets.token_bytes(32)
        self.reset()
        self.entries = {"Internal": None, "SD": None, "Internal/Tracks": None, "Internal/Notes": None,
                        "Internal/Notes/Welcome.txt": b"Disposable Panel workspace. No host files are mounted.",
                        "Internal/Tracks/Ridge.gpx": b"<gpx><trk>" + b"<trkpt/>"*3700 + b"</trk></gpx>",
                        "SD/Maps": None, "SD/Maps/Coverage.txt": b"Offline map fixture - zoom levels 9 to 16."}
        self.version = 1
        self.chunk = 0
        self.target = ("ESP32-P4" if ram > 8 else "ESP32-S3") + " / " + size
        args = [str(Path(exe).resolve()), "--panel", str(port), "--size", size, "--psram", str(ram)]
        if test:
            args.append("--pipe-test")
        if lvgl:
            args.append("--lvgl")
        self.proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        if not self.proc.stdout.readline().startswith(b"geometry="):
            self.close()
            raise Denied("Simulator startup failed")

    def close(self):
        self.reset()
        if self.proc.poll() is None:
            self.proc.terminate()
        self.proc.wait(timeout=5)
        self.proc.stdout.close()
        self.proc.stdin.close()

    def reset(self):
        self.token = self.pending = self.hint = self.previous = None
        self.seen = deque(maxlen=64)
        self.history = deque(maxlen=32)
        self.jobs.clear()
        self.trial = "Idle"
        self.events.clear()
        self.seq += 1

    def log(self, item):
        self.events.appendleft([time.strftime("%H:%M:%S"), item])

    def pipe(self, op, n=0, value="", epoch=None):
        check(re.fullmatch(r"[A-Za-z0-9_-]{0,128}", value))
        self.proc.stdin.write(f"{op} {self.epoch if epoch is None else epoch} {n} {value}\n".encode())
        self.proc.stdin.flush()
        result = json.loads(self.proc.stdout.readline(2_000_000))
        check(result.get("result", "ok") == "ok", result.get("result", "Unavailable"))
        return result

    def local(self, action, value=0):
        check(self.test)
        with self.lock:
            return self.pipe("local", value, epoch=action)

    def pair(self, code):
        check(time.monotonic() >= self.retry, "Wait before retrying")
        try:
            check(isinstance(code, str) and re.fullmatch("[0-9a-f]{8}|[0-9a-f]{64}", code))
            status = self.pipe("pair", value=code, epoch=0)
        except Denied:
            self.failed = min(self.failed+1, 8)
            self.retry = time.monotonic() + min(30, 2**self.failed/4)
            raise Denied("Pairing rejected or expired")
        self.reset()
        self.epoch = status["epoch"]
        self.media = status["media"]
        self.chunk = status["chunk"]
        self.token = secrets.token_hex(32)
        self.failed = 0
        self.log("Local session started")
        return {"token": self.token}

    def entry(self, name, status):
        name = path(name)
        check(status["sd"] or not name.startswith("SD/"), "SD unavailable")
        return name

    def advance_job(self, s):
        job = next((j for j in self.jobs if j["state"] == "Running"), None)
        if not job:
            return
        if s.get("private") or s.get("pressure") or s.get("media") != job["media"] or job["rev"] != self.version:
            return self.finish(job, "Interrupted")
        end = min(job["size"], job["done"] + self.chunk)
        job["staged"].extend(job["data"][job["done"]:end])
        job["done"] = end
        if job["done"] < job["size"]:
            return
        if job["target"] in self.entries or not hmac.compare_digest(
                hashlib.sha256(job["staged"]).digest(), job["digest"]):
            return self.finish(job, "Conflict")
        # Publication is serialized with cancellation and the last owner check.
        live = self.pipe("status")
        if live["epoch"] != self.epoch or not live["state"] & 2 or live["private"] or live["pressure"] or live["media"] != self.media:
            return self.finish(job, "Interrupted")
        self.entries[job["target"]] = bytes(job["staged"])
        if job["kind"] == "move":
            del self.entries[job["source"]]
        self.version += 1
        self.finish(job, "Verified")
        for other in self.jobs:
            if other["state"] == "Running" and other["rev"] == self.version-1:
                other["rev"] += 1

    def finish(self, job, state):
        job["state"] = state
        job.pop("data", None)
        job.pop("staged",None)
        job.pop("digest", None)
        self.log("Transfer " + state.lower())

    def files(self, op, d, s):
        check(d.get("version") == self.version, "File list changed")
        source = self.entry(d.get("source"), s)
        if op == "download":
            data = self.entries.get(source)
            check(data is not None, "File missing")
            return {"data": base64.b64encode(data).decode()}
        target = source if op in ("mkdir", "upload") else self.entry(d.get("target"), s)
        parent = target.rsplit("/", 1)[0]
        check(parent in self.entries and self.entries[parent] is None, "Folder missing")
        running = [j for j in self.jobs if j["state"]=="Running"]
        check(target.casefold() not in {n.casefold() for n in self.entries} and
              target.casefold() not in {j["target"].casefold() for j in running} and
              len(self.entries)+len(running) < 64, "Name in use or full")
        if op == "mkdir":
            self.entries[target] = None
            self.version += 1
            return {}
        if op == "upload":
            data = base64.b64decode(d["data"], validate=True)
        else:
            data = self.entries.get(source)
            check(data is not None, "Select a file")
        check(len(data) <= 65536, "64 KiB fixture limit")
        check(sum(len(x or b"") for x in self.entries.values()) +
              sum(j["size"] for j in self.jobs if j["state"] == "Running") + len(data) <= 262144, "Quota exceeded")
        check(not any(j["state"] == "Running" and (target in (j["target"], j["source"]) or
                  source in (j["target"], j["source"])) for j in self.jobs), "File busy")
        if len(self.jobs) == 8:
            done = next((j for j in self.jobs if j["state"] != "Running"), None)
            check(done, "Queue full")
            self.jobs.remove(done)
        self.seq += 1
        self.jobs.appendleft(dict(id=self.seq, state="Running", kind=op, source=source, target=target,
                                  media=self.media, rev=self.version, size=len(data), done=0, data=data, staged=bytearray(),
                                  digest=hashlib.sha256(data).digest()))
        self.log("Transfer queued")
        return {"job": self.seq}

    def apply(self, d):
        values = d["layout"] + d["controls"]
        check(len(values) == 18 and sorted(values[:3]) == [0,1,2] and sorted(values[6:]) == list(range(12)))
        result = self.pipe("layout", integer(d["revision"], 2**32-1), "".join(format(integer(x,11),"x") for x in values))
        self.log("Layout applied")
        return {"revision": result["revision"]}

    def approved(self, pending, s):
        kind, d = pending["kind"], pending["data"]
        check(not s["pressure"] and s["revision"] == pending["rev"] and s["media"] == pending["media"], "State changed")
        self.pipe("view" if kind == "view" else "approve", pending["id"], kind)
        if kind == "delete":
            check(self.version == d["version"])
            paths = [self.entry(x, s) for x in d["paths"]]
            check(0 < len(paths) <= 16 and len(set(paths)) == len(paths))
            check(all(p in self.entries and not any(n.startswith(p+"/") for n in self.entries) for p in paths))
            for p in paths:
                del self.entries[p]
            self.version += 1
        elif kind == "restore":
            self.apply(dict(d["backup"]["config"], revision=s["revision"]))
        elif kind == "hint":
            # A fixed synthetic waypoint. Never sample the host or publish a fix.
            self.hint = (time.monotonic()+120-d["age"], 47620000, -122349000, d["accuracy"])
        elif kind == "update":
            self.trial = "Trial pending local decision"
            self.log("Simulated trial staged locally")
        elif kind == "automation":
            self.log("Dry run: dim to 30%" if s["battery"] < 20 else "Dry run: no action")
        elif kind == "addon":
            self.log("Display card signature verified. Installation stays local.")
        self.log(kind.capitalize() + " approved locally")

    def interrupt(self):
        self.pending = self.previous = self.hint = None
        for job in self.jobs:
            if job["state"] == "Running":
                self.finish(job, "Interrupted")

    def dispatch(self, token, d):
        with self.lock:
            check(isinstance(d, dict))
            op = d.get("op")
            if op == "pair":
                return self.pair(d.get("code"))
            check(self.token and isinstance(token,str) and token.isascii() and hmac.compare_digest(token, self.token), "expired")
            s = self.pipe("status")
            if s["epoch"] != self.epoch or not s["state"]:
                self.reset()
                raise Denied("expired")
            if s["state"] == 16 or s["private"]:
                self.interrupt()
                if op == "stop":
                    self.pipe("stop")
                    self.reset()
                return {"private": 1, "state": s["state"], "seconds": s["seconds"]}
            manager = bool(s["state"] & 2)
            if s["media"] != self.media:
                self.entries = {k:v for k,v in self.entries.items() if not k.startswith("SD/")}
                self.version += 1
                self.media = s["media"]
                self.log("Media changed")
            if op == "status":
                if self.pending:
                    p = self.pending
                    if time.monotonic() >= p["until"]:
                        self.pending = None
                        self.pipe("cancel")
                        self.log("Approval expired")
                    elif s["approval"] == p["id"]:
                        self.pending = None
                        try:
                            self.approved(p,s)
                        except Denied:
                            self.pipe("cancel")
                            self.log("Approval invalidated")
                        s = self.pipe("status")
                        check(s["state"] & 1 and not s["private"], "expired")
                self.trial = ("Idle","Trial pending local decision","Trial accepted","Rolled back")[s["decision"]]
                self.advance_job(s)
                if self.hint and self.hint[0]<=time.monotonic():
                    self.hint=None
                self.history.append(s["free"])
                s.update(trial=self.trial,board=self.target, simulated=True, headless=self.headless, history=list(self.history),
                         events=list(self.events), pending=self.pending["kind"] if self.pending else "",
                         hint=bool(self.hint), version=self.version)
                s["jobs"] = [{k:v for k,v in j.items() if k not in ("digest","data","staged")} for j in self.jobs] if manager and not self.headless else []
                s["files"] = [[k, len(v) if v is not None else -1] for k,v in self.entries.items()
                              if "/" in k and (s["sd"] or not k.startswith("SD/"))] if manager and not self.headless else []
                if not s["state"] & 4 or s["pressure"]:
                    self.previous = None
                return s
            if op == "frame":
                check(s["state"] & 4 and not s["pressure"] and not self.headless)
                frame = self.pipe("frame")
                base = self.previous if d.get("seq") == self.seq else None
                frame["patch"], self.previous = patch(base,frame)
                frame.pop("frame")
                current = self.pipe("status")
                if (current["epoch"] != self.epoch or not current["state"] & 4 or
                        current["private"] or current["pressure"] or current["serial"] != frame["serial"]):
                    self.previous = None
                    raise Denied("Sharing changed")
                self.seq += 1
                frame["seq"] = self.seq
                return frame
            key = d.get("request")
            check(isinstance(key,str) and re.fullmatch("[a-zA-Z0-9-]{1,48}",key) and key not in self.seen, "Duplicate request")
            self.seen.append(key)
            if op == "stop":
                self.pipe("stop")
                self.reset()
                return {}
            if op in ("release", "dismiss"):
                self.pending = self.previous = None
                self.pipe("release" if op=="release" else "cancel")
                return {}
            check(manager or op == "view")
            check(not s["pressure"] or op in ("cancel","clear"), "Device under memory pressure")
            if op in CATEGORIES:
                check(not self.headless and not self.pending, "Local approval unavailable")
                check(op != "control" or s["state"] & 4)
                if op == "delete":
                    check(d.get("version")==self.version and isinstance(d.get("paths"),list) and 0<len(d["paths"])<=16)
                    for name in d["paths"]:
                        check(self.entry(name,s) in self.entries)
                if op == "restore":
                    backup = d["backup"]
                    config = backup["config"]
                    check(config["target"] == self.target and config["schema"] == 1 and
                          hmac.compare_digest(backup["tag"],hmac.digest(self.backup_key,payload(config),"sha256").hex()),
                          "Backup incompatible or modified")
                if op == "hint":
                    integer(d["accuracy"],1000)
                    integer(d["age"],120)
                if op == "update":
                    self.pipe("package",value=d["package"])
                self.seq += 1
                self.pipe("ask",self.seq,CATEGORIES[op]+("_"+str(len(d["paths"])) if op=="delete" else ""))
                self.pending = dict(kind=op, id=self.seq, data=d, rev=s["revision"], media=s["media"], until=time.monotonic()+30)
                return {}
            self.pipe("touch")
            if self.headless:
                raise Denied("No display owner")
            if op=="gesture":
                self.pipe("gesture",integer(d["serial"],2**32-1),d["direction"])
            elif op=="layout":
                return self.apply(d)
            elif op in ("light","policy"):
                self.pipe(op,integer(d["revision"],2**32-1),str(integer(d["value"],100)))
                self.log("Device setting changed")
            elif op=="cancel":
                job = next((j for j in self.jobs if j["id"]==d["id"] and j["state"]=="Running"),None)
                check(job, "Job finished")
                self.finish(job,"Canceled")
            elif op in ("upload","download","mkdir","move","copy"):
                return self.files(op,d,s)
            elif op=="backup":
                config = dict(target=self.target,schema=1,layout=s["layout"],controls=s["controls"])
                return dict(config=config,tag=hmac.digest(self.backup_key,payload(config),"sha256").hex())
            elif op=="clear":
                self.hint = None
            else:
                raise Denied("Unsupported operation")
            return {}

def certificate(directory):
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    key = ec.generate_private_key(ec.SECP256R1())
    name = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, "ESPGeneric simulator")])
    now = datetime.now(timezone.utc)
    cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name).public_key(key.public_key())
            .serial_number(x509.random_serial_number()).not_valid_before(now-timedelta(minutes=1))
            .not_valid_after(now+timedelta(days=1)).add_extension(
                x509.SubjectAlternativeName([x509.IPAddress(ipaddress.ip_address("127.0.0.1"))]),critical=False)
            .sign(key,hashes.SHA256()))
    pem = Path(directory)/"loopback.pem"
    pem.write_bytes(cert.public_bytes(serialization.Encoding.PEM) + key.private_bytes(
        serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(pem)
    return ctx, cert.fingerprint(hashes.SHA256()).hex()


class LoopbackServer(ThreadingHTTPServer):
    """Keep slow clients away from the UI thread and bound TLS workers."""
    def __init__(self, *args):
        self.slots = threading.BoundedSemaphore(8)
        super().__init__(*args)

    def process_request(self, request, client_address):
        if not self.slots.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except BaseException:
            self.slots.release()
            raise

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.slots.release()

    def service_actions(self):
        # A tab may disappear without disconnecting. Revoke staged work even
        # when nobody is polling, without counting a read as activity.
        app = self.panel
        if not app.token or not app.lock.acquire(blocking=False):
            return
        try:
            if not app.token:
                return
            s = app.pipe("status")
            if s["epoch"] != app.epoch or not s["state"]:
                app.reset()
            elif s["private"] or s["state"] == 16 or s["pressure"]:
                app.interrupt()
            elif not s["state"] & 4:
                app.previous = None
        except (OSError, ValueError, Denied):
            app.reset()
        finally:
            app.lock.release()


class Handler(BaseHTTPRequestHandler):
    timeout = 5

    def handle(self):
        try:
            super().handle()
        except (ssl.SSLError, ConnectionError, TimeoutError):
            pass

    def log_message(self,*args):
        pass

    def reply(self, value, code=200):
        html = isinstance(value,bytes)
        data = value if html else payload(value)
        self.send_response(code)
        self.send_header("Cache-Control","no-store")
        self.send_header("Referrer-Policy","no-referrer")
        self.send_header("X-Content-Type-Options","nosniff")
        if html:
            script = data.split(b"<script>")[1].split(b"</script>")[0]
            digest = base64.b64encode(hashlib.sha256(script).digest()).decode()
            self.send_header("Content-Security-Policy", "default-src 'none'; script-src 'sha256-"+digest+
                             "'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'")
        self.send_header("Content-Type","text/html; charset=utf-8" if html else "application/json")
        self.send_header("Content-Length",str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path != "/" or self.headers.get("Host") != self.server.host:
            return self.reply({},404)
        self.reply(self.server.html)

    def do_POST(self):
        if (self.path!="/studio" or self.headers.get("Host") != self.server.host or
            self.headers.get("Origin") != "https://"+self.server.host or
            self.headers.get("Content-Type")!="application/json" or "Transfer-Encoding" in self.headers):
            return self.reply({},403)
        try:
            size = int(self.headers.get("Content-Length","0"))
            check(0 < size <= 92000, "Invalid length")
            value = json.loads(self.rfile.read(size))
            token = self.headers.get("Authorization","")
            self.reply(self.server.panel.dispatch(token[7:] if token.startswith("Bearer ") else "",value))
        except Denied as error:
            self.reply({"error":str(error)},401 if str(error)=="expired" else 409)
        except (ValueError,TypeError,IndexError,KeyError,RecursionError,AttributeError):
            self.reply({"error":"Invalid request"},400)
        except (BrokenPipeError,EOFError):
            self.reply({"error":"Simulator stopped"},503)


def open_panel(exe, size="410x502", ram=8, test=False, lvgl=False, headless=False):
    with tempfile.TemporaryDirectory() as folder:
        ctx, fingerprint = certificate(folder)
    server = LoopbackServer(("127.0.0.1",0),Handler)
    server.host = "127.0.0.1:"+str(server.server_port)
    server.html = PAGE.read_bytes().replace(b"\r\n",b"\n").replace(b'data-platform="device"',b'data-platform="preview"')
    server.socket = ctx.wrap_socket(server.socket,server_side=True,do_handshake_on_connect=False)
    try:
        server.panel = Panel(exe, server.server_port, size, ram, test=test, lvgl=lvgl, headless=headless)
    except BaseException:
        server.server_close()
        raise
    server.fingerprint = fingerprint
    threading.Thread(target=server.serve_forever,daemon=True).start()
    return server


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe",type=Path,nargs="?",default=ROOT/"esp_preview.exe")
    parser.add_argument("--size",choices=SIZES,default="410x502")
    parser.add_argument("--psram",type=int,choices=(0,8,16,32),default=8)
    parser.add_argument("--lvgl",action="store_true")
    parser.add_argument("--headless",action="store_true",help="Restrict the preview to headless capabilities")
    args = parser.parse_args()
    server = open_panel(args.exe,args.size,args.psram,lvgl=args.lvgl,headless=args.headless)
    try:
        url = "https://"+server.host+"/"
        print(url, "\nLocal test certificate SHA-256", server.fingerprint,flush=True)
        webbrowser.open(url)
        server.panel.proc.wait()
    finally:
        server.shutdown()
        server.server_close()
        server.panel.close()
