#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Juerg Kuenzi
"""Sendet den Motorstatus wie der Ismé Tracker: PGN 127501 im YD-RAW-Format per UDP.

Zum Testen des Plugins ohne Tracker und Cerbo. In OpenCPN braucht es eine
Verbindung Netzwerk, UDP, Port 1459, Protokoll NMEA 2000.

    python3 engine_sender.py [--host 127.0.0.1] [--port 1459]

Eingabe + Enter: e = Motor läuft, a = Motor aus, x = Fehler (Cerbo-Eingang),
u = nicht verfügbar (Cerbo nicht erreichbar), s = Senden anhalten/fortsetzen,
q = Ende. Gesendet wird sofort bei einer Änderung, sonst alle 2 s.
Zusammen mit test_sender.py lässt sich so das Nachheizen bei stehendem Motor
und die Schonfrist nach dem Start durchspielen.
"""
import argparse
import datetime
import socket
import sys
import threading
import time

TEXT = {0: "Motor aus", 1: "Motor läuft", 2: "Fehler", 3: "nicht verfügbar"}
state = {"value": 0, "paused": False, "changed": True}


def raw_line(value: int, src: int = 230) -> str:
    can_id = (3 << 26) | (127501 << 8) | src
    data = [0x00, 0xFC | (value & 3), 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF]
    t = datetime.datetime.now(datetime.timezone.utc)
    return f"{t:%H:%M:%S}.{t.microsecond // 1000:03d} R {can_id:08X} " + " ".join(f"{b:02X}" for b in data) + "\r\n"


def sender(host: str, port: int):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    last = 0.0
    while True:
        now = time.time()
        if not state["paused"] and (state["changed"] or now - last >= 2.0):
            line = raw_line(state["value"])
            s.sendto(line.encode("ascii"), (host, port))
            state["changed"] = False
            last = now
        time.sleep(0.05)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=1459)
    args = ap.parse_args()
    threading.Thread(target=sender, args=(args.host, args.port), daemon=True).start()
    print(f"Sende an {args.host}:{args.port}: {TEXT[0]}. e/a/x/u/s/q + Enter")
    keys = {"a": 0, "e": 1, "x": 2, "u": 3}
    for line in sys.stdin:
        c = line.strip().lower()
        if c in keys:
            state.update(value=keys[c], changed=True)
            print(TEXT[keys[c]])
        elif c == "s":
            state["paused"] = not state["paused"]
            print("angehalten" if state["paused"] else "sende wieder")
        elif c == "q":
            break


if __name__ == "__main__":
    main()
