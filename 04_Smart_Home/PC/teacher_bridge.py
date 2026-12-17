#!/usr/bin/env python3
"""Chapter 04 teacher helper: sample cards, a camera fixture, and optional simulation/IR.
MQTT 3.1.1, QoS 0, private classroom broker only. Python standard library by default.
"""
import argparse
from collections import deque
import json
import os
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import select
import socket
import struct
import threading
import time
import uuid

HERE = Path(__file__).resolve().parent
KEYS = ("bus", "weather", "air")
MAX_TTL = {"bus": 120, "weather": 21600, "air": 7200}
SAMPLE = {
    "bus": ("617 / Zhongyuan Rd 1", "6 min", "07:24 SAMPLE"),
    "weather": ("New Taipei", "24 C / rain 40%", "07:20 SAMPLE"),
    "air": ("Example station", "AQI 45 / Good", "07:00 SAMPLE"),
}

def varint(n):
    out = bytearray()
    while True:
        q, r = divmod(n, 128)
        out.append(r | (128 if q else 0))
        if not q:
            return out
        n = q

def field(s):
    b = s.encode("utf-8")
    return struct.pack("!H", len(b)) + b

class MQTT:
    def __init__(self, host, port, username="", password=""):
        self.sock = socket.create_connection((host, port), timeout=3)
        self.sock.settimeout(2)
        self.buf = bytearray()
        self.serial = 0
        self.last_out = time.monotonic()
        self.last_in = time.monotonic()
        self.ping = False
        flags = 0x02 | (0xC0 if username else 0)
        payload = field("mc12-teacher-" + uuid.uuid4().hex[:8])
        if username:
            payload += field(username) + field(password)
        try:
            self.send(0x10, field("MQTT") + bytes([4, flags, 0, 18]) + payload)
            end = time.monotonic() + 3
            while time.monotonic() < end:
                msg = self.get(0.35)
                if msg == (0x20, b"\x00\x00"):
                    return
                if msg is not None:
                    raise OSError("Broker rejected CONNECT: " + repr(msg))
            raise TimeoutError("No MQTT CONNACK")
        except BaseException:
            self.sock.close()
            raise

    def close(self):
        try:
            self.send(0xE0)
        except OSError:
            pass
        finally:
            self.sock.close()

    def send(self, head, data=b""):
        self.sock.sendall(bytes([head]) + varint(len(data)) + data)
        self.last_out = time.monotonic()

    def subscribe(self, topic):
        self.serial = (self.serial % 65535) + 1
        self.send(0x82, struct.pack("!H", self.serial) + field(topic) + b"\x00")

    def publish(self, topic, obj):
        b = obj.encode() if isinstance(obj, str) else json.dumps(obj, separators=(",", ":")).encode()
        self.send(0x30, field(topic) + b)

    def get(self, timeout):
        if self.ping and time.monotonic() - self.last_out > 6:
            raise TimeoutError("No MQTT PINGRESP")
        if not self.ping and time.monotonic() - self.last_out > 8:
            self.send(0xC0)
            self.ping = True
        until = time.monotonic() + timeout
        while True:
            if len(self.buf) >= 2:
                n, offset = 0, 1
                for k in range(4):
                    if offset >= len(self.buf):
                        break
                    digit = self.buf[offset]
                    n += (digit & 127) << (7 * k)
                    offset += 1
                    if digit < 128:
                        if n > 4096:
                            raise OSError("Oversized MQTT packet")
                        if len(self.buf) >= offset + n:
                            head = self.buf[0]
                            raw = bytes(self.buf[offset:offset+n])
                            del self.buf[:offset+n]
                            self.last_in = time.monotonic()
                            if head == 0xD0:
                                self.ping = False
                            if head == 0x90 and (len(raw) < 3 or raw[2] == 0x80):
                                raise OSError("Broker rejected a subscription")
                            return head, raw
                        break
                else:
                    raise OSError("Malformed MQTT length")
            left = until - time.monotonic()
            if left <= 0 or not select.select([self.sock], [], [], left)[0]:
                return None
            data = self.sock.recv(4096)
            if not data:
                raise OSError("MQTT peer closed")
            self.buf.extend(data)

def parse_command(msg):
    if not msg:
        return None
    head, raw = msg
    if head != 0x30 or len(raw) < 4:  # QoS 0, no RETAIN. Do not replay retained commands.
        return None
    n = struct.unpack("!H", raw[:2])[0]
    if not 1 <= n <= 96 or len(raw) <= 2+n:
        return None
    try:
        topic = raw[2:2+n].decode()
        cmd = json.loads(raw[2+n:])
    except (ValueError, UnicodeError):
        return None
    if not isinstance(cmd, dict):
        return None
    key = cmd.get("id")
    power = cmd.get("power")
    if not isinstance(key, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,60}", key) or type(power) is not bool:
        return None
    return topic, key, power

def ascii_short(obj, limit):
    return str(obj).encode("ascii", "replace").decode()[:limit]

def build_cards(path, sample, now=None):
    now = now or datetime.now(timezone.utc)
    items = {}
    if path:
        try:
            with open(path, encoding="utf-8") as f:
                items = json.load(f)
            if not isinstance(items, dict):
                items = {}
        except (OSError, ValueError):
            pass
    out = {}
    for key in KEYS:
        info = items.get(key)
        if isinstance(info, dict):
            try:
                t = datetime.fromisoformat(info["observed_at"])
                if t.tzinfo is None:
                    raise ValueError("Missing time offset")
                age = (now-t).total_seconds()
                ttl = min(MAX_TTL[key], max(1, int(info.get("max_age_s", MAX_TTL[key]))))
                out[key] = {
                    "label": ascii_short(info.get("label",key),31),
                    "value": ascii_short(info["value"],22),
                    "time": ascii_short(info.get("time",t.strftime("%m-%d %H:%M")),26),
                    "source": ascii_short(info["source"],42),
                    "kind":"sample" if info.get("kind")=="sample" else "live",
                    "stale": not(-15 <= age <= ttl) or bool(info.get("stale",False)),
                }
                continue
            except (ValueError, TypeError, KeyError, OverflowError):
                pass
        if sample:
            a,b,c = SAMPLE[key]
            out[key] = dict(label=a,value=b,time=c,source="Classroom fixture",kind="sample",stale=False)
        else:
            out[key] = dict(label="No current source",value="--",time="",source="",kind="live",stale=True)
    return out

class Snapshot(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path.split("?",1)[0] != "/capture":
            self.send_error(404)
            return
        payload = (HERE/"sample_scene.jpg").read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", "image/jpeg")
        self.send_header("Content-Length", str(len(payload)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Lesson-Mode", "sample")
        self.end_headers()
        self.wfile.write(payload)

def options():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port",type=int,default=1883)
    p.add_argument("--prefix",default="mc12")
    p.add_argument("--simulate-group",action="append",default=[])
    p.add_argument("--snapshot-http-port",type=int)
    p.add_argument("--snapshot-host",default="127.0.0.1")
    p.add_argument("--live-file",type=Path)
    p.add_argument("--no-sample",action="store_true")
    p.add_argument("--no-data",action="store_true")
    p.add_argument("--ir-host")
    p.add_argument("--ir-group",default="teacher")
    p.add_argument("--ir-on-file",type=Path)
    p.add_argument("--ir-off-file",type=Path)
    args=p.parse_args()
    for value in [args.prefix,args.ir_group,*args.simulate_group]:
        if not re.fullmatch(r"[a-zA-Z0-9_-]{1,16}",value):
            p.error("unsafe prefix/group name")
    if args.ir_host and (not args.ir_on_file or not args.ir_off_file):
        p.error("Provide two verified distinct IR packets")
    if not args.ir_host and (args.ir_on_file or args.ir_off_file):
        p.error("IR host not configured")
    return args

def run_connection(client,a,powers,ir):
    prefix=a.prefix
    fake = {f"{prefix}/{g}/light/set":g for g in powers}
    for topic in fake: client.subscribe(topic)
    ir_topic = f"{prefix}/{a.ir_group}/fan/set"
    if ir: client.subscribe(ir_topic)
    next_publish=0
    seen=deque(maxlen=128)
    while True:
        if time.monotonic() >= next_publish:
            next_publish=time.monotonic()+5
            if not a.no_data:
                for key,reading in build_cards(a.live_file,not a.no_sample).items():
                    client.publish(f"{prefix}/open/{key}",reading)
            for g,power in powers.items():
                base=f"{prefix}/{g}/light"
                client.publish(base+"/availability","online")
                client.publish(base+"/state",{"id":"","power":power,"kind":"sample"})
        item=parse_command(client.get(.4))
        if not item:
            continue
        topic, key, power=item
        if topic in fake:
            g=fake[topic];powers[g]=power
            client.publish(f"{prefix}/{g}/light/state",{"id":key,"power":power,"kind":"sample"})
            print(f"[SAMPLE] {g} light: {'ON' if power else 'OFF'}",flush=True)
        if ir and topic==ir_topic and key not in seen:
            seen.append(key)
            result="sent"
            try:
                ir[0].send_data(ir[1] if power else ir[2])
            except Exception as ex:
                print(f"IR error: {type(ex).__name__}",flush=True)
                result="error"
            client.publish(f"{prefix}/{a.ir_group}/fan/result",{"id":key,"result":result})

def main():
    a=options()
    ir=None
    if a.ir_host:
        import broadlink
        on=bytes.fromhex(a.ir_on_file.read_text(encoding="ascii"))
        off=bytes.fromhex(a.ir_off_file.read_text(encoding="ascii"))
        if not on or not off or on==off:
            raise ValueError("Use two distinct learned IR buttons, not one power toggle")
        remote=broadlink.hello(a.ir_host)
        if not remote.auth():
            raise OSError("RM4 authorization failed; verify local control settings.")
        ir=(remote,on,off)
    server=None
    if a.snapshot_http_port:
        server=ThreadingHTTPServer((a.snapshot_host,a.snapshot_http_port),Snapshot)
        threading.Thread(target=server.serve_forever,daemon=True).start()
        print(f"[SAMPLE CAMERA] http://{a.snapshot_host}:{a.snapshot_http_port}/capture",flush=True)
    powers={g:False for g in a.simulate_group}
    try:
        while True:
            client=None
            try:
                client=MQTT(a.host,a.port,os.getenv("MQTT_USER",""),os.getenv("MQTT_PASSWORD",""))
                print(f"MQTT connected: {a.host}:{a.port}",flush=True)
                run_connection(client,a,powers,ir)
            except OSError as ex:
                print(f"MQTT reconnect in 3 s: {ex}",flush=True)
                time.sleep(3)
            finally:
                if client:
                    client.close()
    except KeyboardInterrupt:
        pass
    finally:
        if server:
            server.shutdown();server.server_close()

if __name__=="__main__":
    main()

