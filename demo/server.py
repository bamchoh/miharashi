#!/usr/bin/env python3
"""miharashi 用のデモ HMI サーバー(標準ライブラリのみ)。値はすべて模擬データ。"""
import argparse
import json
import math
import random
import threading
import time
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PAGE = Path(__file__).with_name("index.html")
ALARM_TEMP = 85.0


class Plant:
    """加熱タンクの簡単な模擬。1 秒ごとに step() する。"""

    def __init__(self):
        self.lock = threading.Lock()
        self.running, self.setpoint, self.fault = True, 60.0, False
        self.temp, self.count, self.alarm = 56.0, 1280, False
        self.rpm = 1450.0
        self.history = deque(maxlen=120)
        self.events = deque(maxlen=6)
        self.log("サーバーを起動しました")
        for i in range(120):
            self.step(time.time() - 120 + i)

    def log(self, text):
        self.events.appendleft({"t": time.time(), "text": text})

    def step(self, now=None):
        with self.lock:
            now = now or time.time()
            target = 95.0 if self.fault else (self.setpoint if self.running else 25.0)
            self.temp += (target - self.temp) * 0.08 + random.uniform(-0.35, 0.35)
            self.rpm += ((1450.0 if self.running else 0.0) - self.rpm) * 0.3
            if self.running and int(now) % 3 == 0:
                self.count += 1
            alarm = self.temp >= ALARM_TEMP
            if alarm != self.alarm:
                self.alarm = alarm
                self.log("温度が上限を超えました" if alarm else "温度が正常に戻りました")
            self.history.append(round(self.temp, 1))

    def snapshot(self):
        with self.lock:
            rpm = max(0.0, self.rpm + (random.uniform(-4, 4) if self.running else 0))
            return {
                "time": time.time(), "running": self.running, "setpoint": self.setpoint,
                "fault": self.fault, "alarm": self.alarm, "alarm_temp": ALARM_TEMP,
                "temp": round(self.temp, 1), "rpm": round(rpm),
                "pressure": round(0.2 + 0.25 * rpm / 1450 + 0.01 * math.sin(time.time() / 7), 2),
                "count": self.count, "history": list(self.history), "events": list(self.events),
            }

    def command(self, body):
        with self.lock:
            if isinstance(body.get("running"), bool):
                self.running = body["running"]
                self.log("運転を開始しました" if self.running else "運転を停止しました")
            elif isinstance(body.get("fault"), bool):
                self.fault = body["fault"]
                self.log("過熱の模擬を開始しました" if self.fault else "過熱の模擬を解除しました")
            elif type(body.get("setpoint")) in (int, float) and 30 <= body["setpoint"] <= 80:
                self.setpoint = float(body["setpoint"])
                self.log(f"設定温度を {self.setpoint:.0f} ℃ に変更")
            else:
                return False
            return True


plant = Plant()


class Handler(BaseHTTPRequestHandler):
    def reply(self, status, body=b"", ctype="application/json"):
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/":
            self.reply(200, PAGE.read_bytes(), "text/html; charset=utf-8")
        elif self.path == "/api/stream":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            try:
                while True:
                    self.wfile.write(f"data: {json.dumps(plant.snapshot())}\n\n".encode())
                    self.wfile.flush()
                    time.sleep(0.5)
            except OSError:
                pass  # 画面側が切断した
        else:
            self.reply(404)

    def do_POST(self):
        if self.path != "/api/command" or self.headers.get_content_type() != "application/json":
            return self.reply(404)
        try:
            length = int(self.headers.get("Content-Length", 0))
            body = json.loads(self.rfile.read(length)) if 0 < length <= 1024 else None
        except ValueError:
            body = None
        ok = isinstance(body, dict) and plant.command(body)
        self.reply(200 if ok else 400, b"{}")

    def log_message(self, *args):
        pass


def ticker():
    while True:
        time.sleep(1)
        plant.step()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--host", default="127.0.0.1", help="LAN に公開する場合は 0.0.0.0")
    ap.add_argument("--port", type=int, default=8080)
    args = ap.parse_args()
    server = ThreadingHTTPServer((args.host, args.port), Handler)
    threading.Thread(target=ticker, daemon=True).start()
    print(f"http://{args.host}:{args.port}/", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
