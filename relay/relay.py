#!/usr/bin/env python3
"""상태 표시기 중계 서버. 파이썬 3.9 이상, 추가 설치 없음.

    cp config.example.json config.json   # 토큰과 종목을 채운다
    python3 relay.py                     # 보드가 읽을 주소: http://<이 컴퓨터>:8787/status.json
    python3 relay.py send 빌드 40         # 작업 진행률 보내기 (제목, 0~100 또는 run/wait/done/fail/clear)

주가는 StockDash의 get_price(조회) 하나만 부른다. 주문 도구를 부르는 코드는 없다.
StockDash 토큰은 이 서버에만 두고, 보드에는 이 서버의 토큰만 넣는다.
"""
import hmac, json, math, os, pathlib, sys, threading, time, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

STATES = ("run", "wait", "done", "fail")
KEEP = {"run": 12 * 3600, "wait": 12 * 3600, "done": 3600, "fail": 12 * 3600}  # 소식이 없으면 이 시간 뒤에 지운다
PRICE_EVERY, WATCHED = 60, 300  # 시세는 60초마다, 보드가 5분 안에 물어봤을 때만


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a):  # 토큰이 다른 주소로 넘어가지 않게
        return None


OPEN = urllib.request.build_opener(NoRedirect).open


def call_get_price(url, token, market, ticker):
    """StockDash MCP의 get_price 한 번. {name, price, change_pct, ...}

    토큰은 claude.ai 커넥터처럼 경로(/mcp/<토큰>)로 보낸다. /mcp에 헤더로 보내면 307로 돌려보내져서다."""
    body = {"jsonrpc": "2.0", "id": 1, "method": "tools/call",
            "params": {"name": "get_price", "arguments": {"ticker": ticker, "market": market}}}
    req = urllib.request.Request(f"{url.rstrip('/')}/mcp/{token}", json.dumps(body).encode(), {
        "Content-Type": "application/json", "Accept": "application/json, text/event-stream"})
    with OPEN(req, timeout=20) as r:
        d = json.load(r)
    if "error" in d:
        raise RuntimeError(d["error"].get("message", "MCP 오류"))
    r = d["result"]
    text = r["content"][0]["text"] if r.get("content") else ""
    if r.get("isError"):
        raise RuntimeError(text[:200])
    return r.get("structuredContent") or json.loads(text)


class State:
    def __init__(self, cfg, now=time.time):
        self.cfg, self.now, self.lock = cfg, now, threading.Lock()
        self.prices, self.tasks, self.asked = {}, {}, 0.0

    def refresh_prices(self):
        sd = self.cfg.get("stockdash") or {}
        for s in self.cfg.get("stocks", []):
            key = (s["market"], s["ticker"])
            try:
                p = call_get_price(sd["url"], sd["token"], *key)
                row = {"name": s.get("name") or p.get("name") or s["ticker"], "price": float(p["price"]),
                       "change_pct": float(p.get("change_pct") or 0), "currency": "KRW" if s["market"] == "KRX" else "USD"}
                if not (math.isfinite(row["price"]) and math.isfinite(row["change_pct"])):
                    raise ValueError("숫자가 아님")
                with self.lock:
                    self.prices[key] = (row, self.now())
            except Exception as e:  # 한 종목이 안 돼도 나머지는 계속. 이전 값은 그대로 두고 나이만 먹는다
                print(f"{key[1]}: {type(e).__name__} {e}", file=sys.stderr)

    def put_task(self, d):
        title = str(d.get("title") or d.get("id") or "").strip()[:60]
        if not title:
            raise ValueError("title이 필요해요")
        state, pct, key = d.get("state", "run"), d.get("pct"), str(d.get("id") or title)[:100]
        if state not in STATES + ("clear",):
            raise ValueError(f"state는 {', '.join(STATES)}, clear 중 하나예요")
        if pct is not None:
            if isinstance(pct, bool) or not isinstance(pct, (int, float)) or not math.isfinite(pct):
                raise ValueError("pct는 0~100 숫자예요")
            pct = max(0, min(100, round(pct)))
        with self.lock:
            self.tasks.pop(key, None)
            if state != "clear":
                self.tasks[key] = {"title": title, "pct": pct, "state": state, "at": self.now()}
                while len(self.tasks) > 50:
                    self.tasks.pop(next(iter(self.tasks)))

    def status(self):
        with self.lock:
            now = self.asked = self.now()
            self.tasks = {k: t for k, t in self.tasks.items() if now - t["at"] < KEEP[t["state"]]}
            # 확인이 필요한 것부터, 같은 상태에서는 최근 소식부터
            order = {"wait": 0, "fail": 1, "run": 2, "done": 3}
            tasks = sorted(self.tasks.values(), key=lambda t: (order[t["state"]], -t["at"]))[:6]
            rows = [self.prices[k] for k in ((s["market"], s["ticker"]) for s in self.cfg.get("stocks", [])) if k in self.prices][:12]
        out = {"v": 1, "stocks": [r for r, _ in rows], "tasks": [{k: t[k] for k in ("title", "pct", "state")} for t in tasks]}
        if rows:
            out["stocks_age"] = max(0, int(now - min(at for _, at in rows)))
        return out

    def loop(self):
        last = 0.0
        while True:
            now = self.now()
            if now - self.asked < WATCHED and now - last >= PRICE_EVERY:
                last = now
                self.refresh_prices()
            time.sleep(1)


def handler(state):
    class H(BaseHTTPRequestHandler):
        timeout = 15

        def reply(self, code, obj):
            b = json.dumps(obj, ensure_ascii=False).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(b)))
            self.end_headers()
            self.wfile.write(b)

        def allowed(self):
            ok = hmac.compare_digest(self.headers.get("Authorization", "").encode("latin-1", "replace"), f"Bearer {state.cfg['token']}".encode())
            if not ok:
                self.reply(401, {"error": "토큰이 맞지 않아요"})
            return ok

        def do_GET(self):
            if self.path != "/status.json":
                return self.reply(404, {"error": "없는 주소예요"})
            if self.allowed():
                self.reply(200, state.status())

        def do_POST(self):
            if self.path != "/task":
                return self.reply(404, {"error": "없는 주소예요"})
            if not self.allowed():
                return
            try:
                n = int(self.headers.get("Content-Length", 0))
                if not 0 < n <= 4096:
                    raise ValueError("내용이 없거나 너무 길어요")
                d = json.loads(self.rfile.read(n))
                if not isinstance(d, dict):
                    raise ValueError("JSON 객체를 보내 주세요")
                state.put_task(d)
            except ValueError as e:
                return self.reply(400, {"error": str(e)})
            self.reply(200, {"ok": True})

        def log_message(self, *a):
            pass
    return H


def send(cfg, task):
    url = cfg.get("relay") or f"http://127.0.0.1:{cfg.get('port', 8787)}"
    req = urllib.request.Request(url + "/task", json.dumps(task).encode(), {"Content-Type": "application/json", "Authorization": f"Bearer {cfg['token']}"})
    with OPEN(req, timeout=5) as r:
        r.read()


def load_config():
    p = pathlib.Path(os.environ.get("DESK_RELAY_CONFIG") or pathlib.Path(__file__).with_name("config.json"))
    cfg = json.loads(p.read_text("utf-8"))
    if len(cfg.get("token", "")) < 16:
        raise SystemExit("config.json의 token을 16자 이상으로 정해 주세요. 예: python3 -c 'import secrets; print(secrets.token_urlsafe(18))'")
    return cfg


def main():
    cfg = load_config()
    if sys.argv[1:2] == ["send"]:
        if len(sys.argv) != 4:
            raise SystemExit("사용법: relay.py send <제목> <0~100 | run | wait | done | fail | clear>")
        v = sys.argv[3]
        return send(cfg, {"title": sys.argv[2], **({"state": v} if v in STATES + ("clear",) else {"pct": float(v)})})
    state = State(cfg)
    if cfg.get("stocks"):
        threading.Thread(target=state.loop, daemon=True).start()
    port = cfg.get("port", 8787)
    print(f"http://0.0.0.0:{port}/status.json")
    ThreadingHTTPServer(("", port), handler(state)).serve_forever()


if __name__ == "__main__":
    main()
