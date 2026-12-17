import json
import socket
import struct
import subprocess
import sys
import threading
import unittest
import urllib.request
from datetime import datetime
from pathlib import Path
from tempfile import TemporaryDirectory
from http.server import ThreadingHTTPServer

import teacher_bridge as t

def exact(sock,n):
    buf=b""
    while len(buf)<n:
        b=sock.recv(n-len(buf))
        if not b:
            raise EOFError("socket closed")
        buf+=b
    return buf
def recv(sock):
    h=exact(sock,1)[0]
    size=0
    for k in range(4):
        b=exact(sock,1)[0]
        size+=(b&127)<<(7*k)
        if b<128:
            return h,exact(sock,size)
    raise ValueError("bad remaining length")
def send(sock,head,body=b""):
    sock.sendall(bytes([head])+t.varint(len(body))+body)

class TestBridge(unittest.TestCase):
    def test_freshness_and_missing(self):
        now=datetime.fromisoformat("2026-12-17T19:00:00+08:00")
        with TemporaryDirectory() as d:
            p=Path(d)/"cards.json"
            p.write_text(json.dumps({"bus":dict(label="617",value="5 min",source="TDX",observed_at="2026-12-17T18:59:50+08:00"),"weather":dict(value="25 C",source="CWA",observed_at="2026-12-17T08:00:00+08:00")}),encoding="utf-8")
            cards=t.build_cards(p,False,now)
            self.assertFalse(cards["bus"]["stale"])
            self.assertTrue(cards["weather"]["stale"])
            self.assertTrue(cards["air"]["stale"])
            self.assertEqual(t.build_cards(None,True,now)["air"]["kind"],"sample")
            p.write_text(json.dumps({"weather":{"kind":"sample","value":"TEST","source":"Fixture","observed_at":"2020-01-01T00:00:00Z"}}),encoding="utf-8")
            from_file=t.build_cards(p,False,now)["weather"]
            self.assertEqual(from_file["kind"],"sample")
            self.assertTrue(from_file["stale"])
    def test_drops_retained_and_bad_json(self):
        topic="mc12/g01/light/set"
        content=t.field(topic)+b'{"id":"cmd-1","power":true}'
        self.assertIsNone(t.parse_command((0x31,content)))
        self.assertIsNone(t.parse_command((0x30,t.field(topic)+b'{"id":"t","power":"false"}')))
        self.assertEqual(t.parse_command((0x30,content)),(topic,"cmd-1",True))
    def test_camera_fixture(self):
        server=ThreadingHTTPServer(("127.0.0.1",0),t.Snapshot)
        thread=threading.Thread(target=server.serve_forever,daemon=True)
        thread.start()
        try:
            url=f"http://127.0.0.1:{server.server_port}/capture"
            with urllib.request.urlopen(url,timeout=2) as r:
                b=r.read()
                self.assertEqual(r.headers["X-Lesson-Mode"],"sample")
                self.assertEqual(len(b),int(r.headers["Content-Length"]))
                self.assertTrue(b.startswith(b"\xff\xd8") and b.endswith(b"\xff\xd9"))
        finally:
            server.shutdown();server.server_close()
    def test_bridge_entry_point_over_tcp(self):
        with socket.socket() as listener:
            listener.bind(("127.0.0.1",0));listener.listen();listener.settimeout(4)
            cmd=[sys.executable,str(t.HERE/"teacher_bridge.py"),"--host","127.0.0.1","--port",str(listener.getsockname()[1]),"--simulate-group","g01"]
            proc=subprocess.Popen(cmd,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
            try:
                conn,_=listener.accept()
                with conn:
                    conn.settimeout(4)
                    h,_=recv(conn)
                    self.assertEqual(h,0x10)
                    send(conn,0x20,b"\x00\x00")
                    h,body=recv(conn)
                    self.assertEqual(h,0x82)
                    self.assertIn(b"mc12/g01/light/set",body)
                    send(conn,0x90,body[:2]+b"\x00")
                    send(conn,0x30,t.field("mc12/g01/light/set")+b'{"id":"check-1","power":true}')
                    records={}
                    for _ in range(6):
                        h,body=recv(conn)
                        self.assertEqual(h,0x30)
                        n=struct.unpack("!H",body[:2])[0]
                        k,v=body[2:2+n].decode(),body[2+n:]
                        records[k]=v
                    self.assertEqual(json.loads(records["mc12/g01/light/state"]),dict(id="check-1",power=True,kind="sample"))
                    self.assertEqual(json.loads(records["mc12/open/bus"])["kind"],"sample")
            finally:
                proc.terminate()
                proc.communicate(timeout=3)

if __name__=="__main__":
    unittest.main()

