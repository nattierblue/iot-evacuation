#!/usr/bin/env python3
import argparse
import base64
import hmac
import json
import os
import socket
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

HERE = os.path.dirname(os.path.abspath(__file__))
STATIC = os.path.join(HERE, "static")
PASSWORD_FILE = os.path.join(HERE, "password.txt")
TYPES = {
    ".html": "text/html; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
}

NODE = ("127.0.0.1", 5000)
AUTH = b""


def ask_node(line):
    with socket.create_connection(NODE, timeout=2) as s:
        s.sendall((line + "\n").encode("utf-8"))
        data = b""
        while not data.endswith(b"\n"):
            chunk = s.recv(65536)
            if not chunk:
                break
            data += chunk
    return data.decode("utf-8").strip()


class Handler(BaseHTTPRequestHandler):

    def logged_in(self):
        got = self.headers.get("Authorization", "").encode("latin-1", "replace")
        if hmac.compare_digest(got, AUTH):
            return True
        self.send_response(401)
        self.send_header("WWW-Authenticate", 'Basic realm="evac", charset="UTF-8"')
        self.send_header("Content-Length", "0")
        self.end_headers()
        return False

    def send_json(self, code, obj):
        body = (
            obj
            if isinstance(obj, bytes)
            else json.dumps(obj, ensure_ascii=False).encode("utf-8")
        )
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def node_down(self, err):
        self.send_json(502, {"error": "node_down", "detail": str(err)})

    def do_GET(self):
        if not self.logged_in():
            return
        url = urlparse(self.path)
        try:
            if url.path == "/api/status":
                self.send_json(200, ask_node("STATUS").encode("utf-8"))
            elif url.path == "/api/history":
                q = parse_qs(url.query)
                n = int(q.get("n", ["50"])[0])
                text = q.get("q", [""])[0].replace(",", " ").replace("\n", " ")
                line = "HISTORY,%d" % n + ("," + text if text else "")
                self.send_json(200, ask_node(line).encode("utf-8"))
            elif url.path == "/favicon.ico":
                self.send_response(204)
                self.end_headers()
            else:
                self.send_file(url.path)
        except (OSError, ValueError) as err:
            self.node_down(err)

    def send_file(self, path):
        name = "index.html" if path == "/" else os.path.basename(path)
        full = os.path.join(STATIC, name)
        ext = os.path.splitext(name)[1]
        if ext not in TYPES or not os.path.isfile(full):
            self.send_error(404)
            return
        with open(full, "rb") as f:
            body = f.read()
        self.send_response(200)
        self.send_header("Content-Type", TYPES[ext])
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        if not self.logged_in():
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            req = json.loads(self.rfile.read(length) or b"{}")
            if self.path in ("/api/block", "/api/unblock"):
                word = "BLOCK" if self.path == "/api/block" else "UNBLOCK"
                line = "%s,%d,%d,%d,%d" % (
                    word,
                    int(req["x1"]),
                    int(req["y1"]),
                    int(req["x2"]),
                    int(req["y2"]),
                )
            elif self.path == "/api/clear":
                line = "CLEAR"
            elif self.path == "/api/reset":
                point = str(req["point"])
                if not point.replace("-", "").replace("_", "").isalnum():
                    raise ValueError("point")
                line = "RESET," + point
            else:
                self.send_error(404)
                return
        except (KeyError, ValueError, TypeError):
            self.send_json(400, {"ok": False, "msg": "요청 형식이 틀림"})
            return
        try:
            answer = ask_node(line)
        except OSError as err:
            self.node_down(err)
            return
        self.send_json(200, {"ok": answer == "OK", "msg": answer})

    def log_message(self, fmt, *args):
        if not self.path.startswith("/api/status"):
            super().log_message(fmt, *args)


def main():
    global NODE
    ap = argparse.ArgumentParser(description="대피 안내 관제 웹 서버")
    ap.add_argument("--node", default="127.0.0.1", help="경로·안내 노드(evacd)의 주소")
    ap.add_argument(
        "--node-port",
        type=int,
        default=5000,
        help="evacd 의 포트 (policy.conf 의 PORT)",
    )
    ap.add_argument("--port", type=int, default=8080, help="이 웹 서버의 포트")
    args = ap.parse_args()
    NODE = (args.node, args.node_port)

    global AUTH
    try:
        with open(PASSWORD_FILE, encoding="utf-8") as f:
            password = f.read().strip()
    except OSError:
        password = ""
    if not password:
        print("관리자 비밀번호 파일이 없거나 비어 있습니다: %s" % PASSWORD_FILE)
        raise SystemExit(1)
    AUTH = b"Basic " + base64.b64encode(("admin:" + password).encode("utf-8"))

    print(
        "관제 웹 서버: http://0.0.0.0:%d  ->  evacd %s:%d"
        % (args.port, args.node, args.node_port)
    )
    ThreadingHTTPServer(("0.0.0.0", args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
