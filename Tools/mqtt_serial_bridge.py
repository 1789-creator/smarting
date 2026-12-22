#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""PC-side MQTT gateway for the smarting STM32 project (fallback when ESP8266 is not wired).

It reads the firmware's USART1 telemetry and forwards it to MQTT, so the same
MQTT topics/dashboard can be used without the onboard WiFi module.

Requirements:  pip install -r Tools/requirements-mqtt.txt
Usage:         python Tools/mqtt_serial_bridge.py --port COM5
               python Tools/mqtt_serial_bridge.py --prefix smarting/249051191072
"""
import argparse
import datetime as _dt
import json
import re
import sys
import threading
import time
from pathlib import Path

try:
    import paho.mqtt.client as mqtt
    import serial
    from serial.tools import list_ports
except ImportError as exc:  # pragma: no cover
    print("Missing dependency:", exc)
    print("Run: pip install -r Tools/requirements-mqtt.txt")
    sys.exit(2)


def find_port(explicit):
    if explicit:
        return explicit
    ports = list(list_ports.comports())
    for p in ports:
        txt = f"{p.device} {p.description} {p.hwid}".upper()
        if any(k in txt for k in ("CH340", "CH341", "1A86", "CP210", "USB-SERIAL")):
            return p.device
    if len(ports) == 1:
        return ports[0].device
    if not ports:
        return None
    print("Multiple serial ports found:", ", ".join(p.device for p in ports))
    print("Please choose one with --port COMx")
    sys.exit(2)


class Bridge:
    def __init__(self, args):
        self.args = args
        self.ser = None
        self.ser_lock = threading.Lock()
        self.stop = threading.Event()
        self.state = {"temp": None, "humi": None, "steps": 0,
                      "time": _dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")}
        self.port_name = None
        self.mqtt = self.make_mqtt_client()

    def make_mqtt_client(self):
        client_id = self.args.client_id or f"smarting-bridge-{int(time.time()) % 100000}"
        try:
            c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=client_id,
                            protocol=mqtt.MQTTv311, clean_session=True)
        except Exception:
            c = mqtt.Client(client_id=client_id, protocol=mqtt.MQTTv311, clean_session=True)
        if self.args.username:
            c.username_pw_set(self.args.username, self.args.password or None)
        if self.args.tls:
            if self.args.ca_cert:
                c.tls_set(ca_certs=self.args.ca_cert)
            else:
                c.tls_set()
            if self.args.insecure:
                c.tls_insecure_set(True)
        c.will_set(self.args.prefix + "/status", "offline", qos=0, retain=True)
        c.on_connect = self.on_connect
        c.on_disconnect = self.on_disconnect
        c.on_message = self.on_message
        return c

    # ---------- MQTT callbacks ----------
    def on_connect(self, client, userdata, flags, rc, properties=None):
        code = int(getattr(rc, "value", rc))
        if code != 0:
            print("MQTT connect failed rc=", rc)
            return
        print("MQTT connected:", self.args.broker, self.args.broker_port)
        client.subscribe(self.args.prefix + "/cmd", qos=0)
        client.publish(self.args.prefix + "/status", "online", qos=0, retain=True)
        self.publish_telemetry()

    def on_disconnect(self, client, userdata, *args):
        print("MQTT disconnected")

    def on_message(self, client, userdata, msg):
        if msg.topic != self.args.prefix + "/cmd":
            return
        try:
            cmd = msg.payload.decode("utf-8", errors="replace").strip()
        except Exception:
            return
        print("MQTT cmd:", cmd)
        self.handle_command(cmd)

    # ---------- helpers ----------
    def publish_telemetry(self):
        st = dict(self.state)
        t = st["temp"]
        h = st["humi"]
        payload = {
            "device": self.args.device,
            "temp_c": t,
            "humi_pct": h,
            "steps": st["steps"],
            "step_ok": None,
            "page": None,
            "time": st["time"],
        }
        # Re-format to match the firmware's JSON shape closely (temp_c/humi_pct numbers).
        self.mqtt.publish(self.args.prefix + "/telemetry", json.dumps(payload, ensure_ascii=False), qos=0)

    def publish_response(self, text):
        self.mqtt.publish(self.args.prefix + "/response", str(text), qos=0)

    def send_serial(self, line):
        with self.ser_lock:
            if self.ser and self.ser.is_open:
                try:
                    self.ser.write((line + "\n").encode("ascii"))
                except Exception as exc:
                    print("serial write failed:", exc)

    def handle_command(self, cmd):
        upper = cmd.upper()
        if upper == "PING":
            self.publish_response("PONG")
        elif upper == "STATUS":
            st = dict(self.state)
            self.publish_response(json.dumps(st, ensure_ascii=False))
        elif upper == "HELP":
            self.publish_response("Bridge commands: PING, STATUS, STEPS?, STEPS=0, TIME?, TIME=YYYY-MM-DD HH:MM:SS")
        elif upper == "STEPS?":
            self.publish_response("STEPS=%s" % self.state["steps"])
        elif upper == "STEPS=0":
            self.state["steps"] = 0
            self.send_serial("STEPS=0")
            self.publish_response("OK STEPS=0")
        elif upper == "TIME?":
            self.publish_response("TIME=" + self.state["time"])
        elif upper.startswith("TIME="):
            self.send_serial(cmd)
            self.publish_response("TIME SENT")
        else:
            self.publish_response("ERR UNKNOWN (serial bridge supports PING, STATUS, STEPS?, STEPS=0, TIME?, TIME=...)")

    # ---------- serial reader ----------
    def open_serial(self):
        if self.port_name is None:
            self.port_name = find_port(self.args.port)
        if not self.port_name:
            return False
        try:
            self.ser = serial.Serial(self.port_name, self.args.baud, timeout=0.5)
            print("Serial opened:", self.port_name)
            return True
        except Exception as exc:
            print("Serial open failed:", exc)
            self.ser = None
            return False

    def serial_loop(self):
        while not self.stop.is_set():
            if self.ser is None or not self.ser.is_open:
                if not self.open_serial():
                    time.sleep(1.0)
                    continue
            try:
                raw = self.ser.readline()
                if not raw:
                    continue
                line = raw.decode("utf-8", errors="ignore").strip()
                if not line:
                    continue
                print("SER:", line)
                m = re.search(r"T:(\d+)\.(\d+)C\s+H:(\d+)\.(\d+)%", line)
                if m:
                    self.state["temp"] = float(f"{m.group(1)}.{m.group(2)}")
                    self.state["humi"] = float(f"{m.group(3)}.{m.group(4)}")
                    continue
                m = re.search(r"STEPS:\s*(\d+)", line)
                if m:
                    self.state["steps"] = int(m.group(1))
                    continue
                m = re.search(r"TIME:\s*(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})", line)
                if m:
                    self.state["time"] = m.group(1)
                    continue
            except Exception as exc:
                print("serial read failed:", exc)
                try:
                    self.ser.close()
                except Exception:
                    pass
                self.ser = None
                time.sleep(0.5)

    def run(self):
        threading.Thread(target=self.serial_loop, daemon=True).start()
        self.mqtt.connect(self.args.broker, self.args.broker_port, keepalive=60)
        self.mqtt.loop_start()
        last = 0.0
        try:
            while True:
                now = time.time()
                # Poll DHT-independent values each period; the firmware prints T/H every 2s.
                if now - last >= self.args.interval:
                    last = now
                    self.send_serial("STEPS?")
                    self.send_serial("TIME?")
                    time.sleep(0.15)
                    self.publish_telemetry()
                time.sleep(0.1)
        except KeyboardInterrupt:
            print("Stopping...")
        finally:
            self.stop.set()
            try:
                self.mqtt.publish(self.args.prefix + "/status", "offline", qos=0, retain=True)
                time.sleep(0.2)
                self.mqtt.loop_stop()
                self.mqtt.disconnect()
            except Exception:
                pass
            if self.ser:
                try:
                    self.ser.close()
                except Exception:
                    pass


def main():
    ap = argparse.ArgumentParser(description="smarting STM32 USART1 -> MQTT bridge")
    ap.add_argument("--port", default=None, help="COM port (default: auto-detect CH340)")
    ap.add_argument("--baud", type=int, default=None)
    ap.add_argument("--broker", default=None)
    ap.add_argument("--broker-port", type=int, default=None)
    ap.add_argument("--tls", action="store_true", default=None, help="use TLS (EMQX Cloud Serverless port 8883)")
    ap.add_argument("--ca-cert", default=None, help="optional CA certificate file")
    ap.add_argument("--insecure", action="store_true", help="skip TLS certificate verification")
    ap.add_argument("--prefix", default=None)
    ap.add_argument("--client-id", default=None)
    ap.add_argument("--device", default=None)
    ap.add_argument("--username", default=None)
    ap.add_argument("--password", default=None)
    ap.add_argument("--interval", type=float, default=None, help="telemetry publish period seconds")
    ap.add_argument("--config", default=None, help="local JSON config (default Tools/mqtt_bridge_config.json)")
    args = ap.parse_args()
    cfg_path = Path(args.config) if args.config else Path(__file__).with_name("mqtt_bridge_config.json")
    cfg = {}
    if cfg_path.exists():
        try:
            cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
        except Exception as exc:
            print("Config load failed:", exc)
    defaults = {
        "port": None, "baud": 115200, "broker": "broker.emqx.io", "broker_port": 1883,
        "tls": False, "username": "", "password": "", "prefix": "smarting/249051191072",
        "device": "smarting_249051191072", "interval": 5.0, "client_id": "",
    }
    for k, v in defaults.items():
        cur = getattr(args, k, None)
        if cur is None:
            setattr(args, k, cfg.get(k, v))
    args.tls = bool(args.tls)
    args.interval = float(args.interval)
    args.baud = int(args.baud)
    args.broker_port = int(args.broker_port)
    Bridge(args).run()


if __name__ == "__main__":
    main()
