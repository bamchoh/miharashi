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
SPEED = 120.0  # 定格のライン速度(本/分)
HISTORY = 121

# 自動で起きるアラーム: 設備、重さ、文言、ラインが止まるか
SCENARIOS = {
    "tank_hot": ("tank", "critical", "タンク温度が上限を超えました", False),
    "filler_low": ("filler", "warning", "充填圧力が低下しています", False),
    "capper_torque": ("capper", "warning", "キャップの締付トルクが不安定です", False),
    "inspect_ng": ("inspector", "warning", "不良品が続いています", False),
    "label_empty": ("labeler", "warning", "ラベルの残りがわずかです", False),
    "robot_stop": ("robot", "critical", "ロボットが非常停止しました", True),
}


class Plant:
    """飲料の充填ラインの簡単な模擬。1 秒ごとに step() する。"""

    def __init__(self):
        self.lock = threading.Lock()
        self.running, self.setpoint, self.fault, self.auto = True, 60.0, False, True
        self.temp, self.speed, self.level = 56.0, SPEED, 72.0
        self.pressure, self.power = 0.45, 38.0
        self.count, self.ng = 5280.0, 31
        self.history = {k: deque(maxlen=HISTORY) for k in ("temp", "pressure", "speed", "power")}
        self.events = deque(maxlen=30)
        self.alarms, self.until = {}, {}
        self.order, self.next_alarm = [], float("inf")
        self.tick, self.hour = 0, time.localtime().tm_hour
        self.hours = [round(random.uniform(5900, 7100)) for _ in range(24)]
        self.seed_events()
        self.log("サーバーを起動しました")
        for i in range(HISTORY):
            self.step(time.time() - HISTORY + i)
        self.next_alarm = time.time() + 25

    def log(self, text, level="info"):
        self.events.appendleft({"t": time.time(), "text": text, "level": level})

    def seed_events(self):
        """起動直後の履歴が空にならないよう、過去の分を作っておく"""
        t = time.time() - 7200
        for machine, level, text, _ in random.sample(list(SCENARIOS.values()), 5):
            t += random.uniform(600, 1300)
            self.events.appendleft({"t": t, "text": text, "level": level})
            self.events.appendleft({"t": t + random.uniform(20, 90), "text": f"復旧: {text}", "level": "good"})

    def raise_alarm(self, key, seconds=None):
        if key in self.alarms:
            return
        machine, level, text, _ = SCENARIOS[key]
        self.alarms[key] = {"id": key, "machine": machine, "level": level, "text": text,
                            "t": time.time(), "ack": False}
        if seconds:
            self.until[key] = time.time() + seconds
        self.log(text, level)

    def clear_alarm(self, key):
        alarm = self.alarms.pop(key, None)
        self.until.pop(key, None)
        if alarm:
            self.log(f"復旧: {alarm['text']}", "good")

    def drive_alarms(self, now):
        for key in [k for k, t in self.until.items() if now >= t]:
            self.clear_alarm(key)
        if self.auto and self.running and not self.alarms and now >= self.next_alarm:
            if not self.order:
                self.order = random.sample(list(SCENARIOS), len(SCENARIOS))
            self.raise_alarm(self.order.pop(), random.uniform(16, 24))
        if self.alarms:
            self.next_alarm = now + random.uniform(40, 65)

    def step(self, now=None):
        with self.lock:
            now = now or time.time()
            self.tick += 1
            self.drive_alarms(now)
            stopped = not self.running or any(SCENARIOS[k][3] for k in self.alarms)
            hot = self.fault or "tank_hot" in self.until
            target = 97.0 if hot else (self.setpoint if self.running else 25.0)
            self.temp += (target - self.temp) * (0.2 if hot else 0.08) + random.uniform(-0.35, 0.35)
            slow = 0.75 if self.alarms else 1.0
            self.speed += ((0.0 if stopped else SPEED * slow) - self.speed) * 0.35
            self.speed = max(0.0, self.speed + (0 if stopped else random.uniform(-1.5, 1.5)))
            rate = self.speed / SPEED
            low = 0.16 if "filler_low" in self.alarms else 0.0
            self.pressure += (0.12 + 0.33 * rate - low + 0.015 * math.sin(self.tick / 7) - self.pressure) * 0.4
            self.power += (9 + 27 * rate + 5 * math.sin(self.tick / 11) + random.uniform(-1.2, 1.2) - self.power) * 0.5
            self.level = 70 + 14 * math.sin(self.tick / 40)
            hour = time.localtime(now).tm_hour
            if hour != self.hour:
                self.hours[self.hour], self.hour = int(self.count), hour
                self.count, self.ng = 0.0, 0
            self.count += self.speed / 60
            if self.speed > 20 and random.random() < (0.5 if "inspect_ng" in self.alarms else 0.012):
                self.ng += 1
            # 過熱の模擬中は、解除するまで温度に合わせてアラームを出す
            if self.fault and self.temp >= ALARM_TEMP:
                self.raise_alarm("tank_hot")
            elif not self.fault and "tank_hot" not in self.until and self.temp < ALARM_TEMP:
                self.clear_alarm("tank_hot")
            for key, value in (("temp", round(self.temp, 1)), ("pressure", round(self.pressure, 3)),
                               ("speed", round(self.speed, 1)), ("power", round(self.power, 1))):
                self.history[key].append(value)

    def snapshot(self):
        with self.lock:
            hour = time.localtime().tm_hour
            good = 1 - self.ng / max(1.0, self.count)
            speeds = self.history["speed"]
            performance = sum(speeds) / len(speeds) / SPEED
            return {
                "time": time.time(), "tick": self.tick, "running": self.running, "setpoint": self.setpoint,
                "fault": self.fault, "auto": self.auto, "alarm_temp": ALARM_TEMP, "speed_max": SPEED,
                "temp": round(self.temp, 1), "pressure": round(self.pressure, 2), "level": round(self.level, 1),
                "speed": round(self.speed), "power": round(self.power, 1),
                "count": int(self.count), "ng": self.ng, "plan": 7200,
                "availability": 0.94, "performance": round(min(1.0, performance), 3), "quality": round(good, 4),
                "hours": [[(hour - 8 + i) % 24, self.hours[(hour - 8 + i) % 24]] for i in range(8)]
                + [[hour, int(self.count)]],
                "history": {k: list(v) for k, v in self.history.items()},
                "alarms": sorted(self.alarms.values(), key=lambda a: (a["level"] != "critical", -a["t"])),
                "events": list(self.events),
            }

    def command(self, body):
        with self.lock:
            if isinstance(body.get("running"), bool):
                self.running = body["running"]
                self.log("運転を開始しました" if self.running else "運転を停止しました")
            elif isinstance(body.get("fault"), bool):
                self.fault = body["fault"]
                self.log("過熱の模擬を開始しました" if self.fault else "過熱の模擬を解除しました")
            elif isinstance(body.get("auto"), bool):
                self.auto = body["auto"]
                self.next_alarm = time.time() + 10
                self.log("アラームの自動発生を" + ("始めました" if self.auto else "止めました"))
            elif isinstance(body.get("trigger"), str) and body["trigger"] in SCENARIOS:
                self.raise_alarm(body["trigger"], 20)
            elif body.get("ack") is True:
                for alarm in self.alarms.values():
                    alarm["ack"] = True
                self.log("アラームを確認しました")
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
