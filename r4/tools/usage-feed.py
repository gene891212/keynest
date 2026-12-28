# /// script
# requires-python = ">=3.10"
# dependencies = ["pyserial>=3.5"]
# ///
"""Send the numbers of Token Monitor to the "AI usage" page of a KeyNest R4 screen.

Token Monitor (https://github.com/gene891212/token-monitor) must be running. Only percentages, reset
times and account names are sent; this program never sees a login token. The keyboard's port is open
for a moment each minute, so the KeyNest website can connect in between.

    uv run r4/tools/usage-feed.py
"""
import argparse
import json
import sys
import time
import urllib.request
from datetime import datetime
from keypad_usb import DeviceError, UsbDevice

KINDS = {"5h": 0, "weekly": 1}


def ascii_text(text, size, fallback=""):
    """The screen has no letters for other names."""
    text = str(text or "")
    good = text and all(32 <= ord(c) < 127 and c not in '"\\' for c in text)
    return (text if good else fallback)[:size]


def percent(value):
    return max(0, min(100, int(float(value) + .5)))


def page(usage, now):
    accounts = usage.get("accounts") or [{"key": k, "provider": k, "label": k.capitalize()} for k in ("claude", "codex")]
    cards = []
    for account in accounts:
        state = usage.get(account["key"])
        if not state or len(cards) == 3:  # Three rows fit.
            continue
        windows = {}
        for w in state.get("windows") or []:
            if w["id"] in KINDS:
                reset = w.get("resets_at")
                windows[w["id"]] = {"kind": KINDS[w["id"]], "used": percent(w["used_percent"]),
                                    "left": max(0, min(31 * 86400, int(reset - now))) if reset else None}
        cards.append({"name": ascii_text(account.get("label"), 12, account["provider"].capitalize()),
                      "ok": bool(state.get("ok")), "windows": list(windows.values())})
    if not cards:
        raise ValueError("Token Monitor 還沒有資料")
    return {"at": f"{datetime.fromtimestamp(usage.get('updated_at') or now):%H:%M}", "cards": cards}


def fetch(url, path):
    request = urllib.request.Request(url.rstrip("/") + path, headers={"User-Agent": "usage-feed"})
    with urllib.request.urlopen(request, timeout=20) as answer:
        return json.load(answer)


def send(port, body):
    device = UsbDevice(port)
    try:
        if device.rpc("/api/state").get("firmware", {}).get("usage") != 1:
            raise SystemExit("這把鍵盤的韌體沒有「AI 用量」畫面，請先更新到 v25 以上。")
        device.rpc("/api/usage", body)
    finally:
        device.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--url", default="http://127.0.0.1:8787", help="Address of Token Monitor")
    parser.add_argument("--every", type=int, default=60, help="Seconds between updates")
    parser.add_argument("--usb-port", help="For example COM15; found automatically with one keyboard")
    parser.add_argument("--once", action="store_true")
    parser.add_argument("--print", action="store_true", help="Show the data instead of sending it")
    args = parser.parse_args()
    last = None
    while True:
        try:
            usage = fetch(args.url, "/api/usage")
            now = int(time.time())
            # Old numbers must look old on the keyboard, so nothing is sent when Token Monitor stands still.
            if not usage.get("updated_at") or now - usage["updated_at"] > 900:
                raise ValueError("Token Monitor 的資料沒有更新")
            body = page(usage, now)
            if args.print:
                print(json.dumps(body, ensure_ascii=False))
            else:
                send(args.usb_port, body)
            note = "完成" if args.print else "已傳送"
        except (OSError, ValueError, KeyError, DeviceError) as error:
            note = f"這次沒有傳送：{error}"
        if note != last:
            print(f"{datetime.now():%H:%M:%S} {note}", file=sys.stderr, flush=True)
            last = note
        if args.once:
            return 0 if note in ("已傳送", "完成") else 1
        time.sleep(max(10, args.every))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        pass
