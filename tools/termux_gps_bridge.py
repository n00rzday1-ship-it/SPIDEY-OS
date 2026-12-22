#!/usr/bin/env python3
"""SPIDEY OS Android foreground GPS bridge (requires Termux:API and termux-api)."""
import argparse
import json
import math
import subprocess
import sys
import time
from urllib.error import HTTPError, URLError
from urllib.request import Request, build_opener, ProxyHandler

def payload(location):
    """Normalize Termux location values to SPIDEY's existing GPS API."""
    lat, lon, acc = (float(location[k]) for k in ("latitude", "longitude", "accuracy"))
    if not all(map(math.isfinite, (lat, lon, acc))) or not (-90 <= lat <= 90 and -180 <= lon <= 180 and 0 <= acc <= 35):
        raise ValueError("waiting for an accurate GPS fix (35 m or better)")
    s = location.get("speed")
    a = location.get("altitude")
    return {"lat": lat, "lon": lon, "accuracy": acc,
            "speed": float(s) if s is not None and math.isfinite(float(s)) and float(s) >= 0 else -1,
            "altitude": float(a) if a is not None and math.isfinite(float(a)) else 0,
            "timestamp": int(time.time()*1000)}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--endpoint", default="http://192.168.4.1/api/gps")
    parser.add_argument("--interval", type=float, default=1.0)
    args = parser.parse_args()
    opener = build_opener(ProxyHandler({}))  # Keep device traffic on the local network.
    print("SPIDEY GPS bridge: connect to the ESP32 Wi-Fi. Ctrl+C stops local GPS forwarding.", flush=True)
    while True:
        try:
            # Request a fresh fix; do not forward stale last-known coordinates.
            result = subprocess.run(["termux-location", "-p", "gps", "-r", "once"], capture_output=True, text=True, timeout=40, check=True)
            data = payload(json.loads(result.stdout))
            req = Request(args.endpoint, data=json.dumps(data).encode(), headers={"Content-Type": "application/json"}, method="POST")
            with opener.open(req, timeout=5) as response:
                if response.status != 200:
                    raise ValueError(f"device returned HTTP {response.status}")
            print(f"GPS sent · accuracy {data['accuracy']:.1f} m", flush=True)
        except FileNotFoundError:
            sys.exit("termux-location not found. Install Termux:API and the termux-api package first.")
        except (HTTPError, URLError, subprocess.SubprocessError, ValueError, TypeError, KeyError) as exc:
            print(f"Waiting: {exc}", flush=True)
        time.sleep(max(0.5,args.interval))

if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: print("\nGPS forwarding stopped.")
