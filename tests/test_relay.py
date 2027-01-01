import json, pathlib, sys, threading, unittest, urllib.error, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "relay"), str(ROOT / "tools")]
import make_site, relay

TOKEN = "t" * 20


def serve(h):
    s = ThreadingHTTPServer(("127.0.0.1", 0), h)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return s, f"http://127.0.0.1:{s.server_port}"


class FakeStockDash(BaseHTTPRequestHandler):
    calls = []

    def do_POST(self):
        d = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        self.calls.append((d["params"]["name"], self.path))
        a = d["params"]["arguments"]
        if a["ticker"] == "BAD":
            r = {"isError": True, "content": [{"type": "text", "text": "조회 실패"}]}
        else:
            p = {"name": "삼성전자", "price": 176500, "change_pct": -2.54}
            r = {"content": [{"type": "text", "text": json.dumps(p)}], "structuredContent": p}
        b = json.dumps({"jsonrpc": "2.0", "id": 1, "result": r}).encode()
        self.send_response(200); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)

    def log_message(self, *a): pass


class RelayTest(unittest.TestCase):
    def setUp(self):
        self.sd, url = serve(FakeStockDash)
        FakeStockDash.calls.clear()
        self.t = 1000.0
        self.state = relay.State({"token": TOKEN, "stockdash": {"url": url, "token": "sd"}, "stocks": [
            {"market": "KRX", "ticker": "005930"}, {"market": "NYSE", "ticker": "BAD"}, {"market": "NASDAQ", "ticker": "X", "name": "엑스"}]}, now=lambda: self.t)
        self.srv, self.url = serve(relay.handler(self.state))

    def tearDown(self):
        for s in (self.sd, self.srv): s.shutdown(); s.server_close()

    def req(self, path, body=None, token=TOKEN):
        r = urllib.request.Request(self.url + path, None if body is None else json.dumps(body).encode(), {"Authorization": "Bearer " + token})
        try:
            with urllib.request.urlopen(r) as f: return f.status, json.load(f)
        except urllib.error.HTTPError as e:
            with e: return e.code, json.load(e)

    def test_auth(self):
        self.assertEqual(self.req("/status.json", token="x")[0], 401)
        self.assertEqual(self.req("/task", {"title": "a"}, token="")[0], 401)
        self.assertEqual(self.req("/config.json")[0], 404)

    def test_prices(self):
        self.state.refresh_prices()
        self.t += 30
        d = self.req("/status.json")[1]
        self.assertEqual([(s["name"], s["price"], s["currency"]) for s in d["stocks"]], [("삼성전자", 176500, "KRW"), ("엑스", 176500, "USD")])
        self.assertEqual(d["stocks_age"], 30)
        self.assertEqual(set(FakeStockDash.calls), {("get_price", "/mcp/sd")})

    def test_tasks(self):
        for t in ({"title": "빌드", "pct": 140}, {"title": "끝", "state": "done"}, {"id": "c", "title": "확인", "state": "wait"}):
            self.assertEqual(self.req("/task", t)[0], 200)
        d = self.req("/status.json")[1]["tasks"]
        self.assertEqual([(t["title"], t["pct"], t["state"]) for t in d], [("확인", None, "wait"), ("빌드", 100, "run"), ("끝", None, "done")])
        self.req("/task", {"id": "c", "state": "clear"})
        self.t += 3700
        self.assertEqual([t["title"] for t in self.req("/status.json")[1]["tasks"]], ["빌드"])

    def test_bad_tasks(self):
        for t in ({}, [], {"title": "a", "state": "?"}, {"title": "a", "pct": "x"}, {"title": "a" * 5000}):
            self.assertEqual(self.req("/task", t)[0], 400, t)

    def test_image(self):
        d = make_site.image(b"B" * 10, b"P" * 10, b"A" * 10, b"APP")
        self.assertEqual((d[0:1], d[0x8000:0x8001], d[0x9000:0xE000], d[0xE000:0xE001], d[0x10000:]), (b"B", b"P", b"\xff" * 0x5000, b"A", b"APP"))


if __name__ == "__main__":
    unittest.main()
