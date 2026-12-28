"""Give made-up Token Monitor answers to usage-feed.py and pass the result to the firmware's own reader."""
import importlib.util
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
spec = importlib.util.spec_from_file_location("usage_feed", HERE / "usage-feed.py")
feed = importlib.util.module_from_spec(spec)
spec.loader.exec_module(feed)


def windows(now, *items):
    return [{"id": i, "label": i, "used_percent": used, "resets_at": left and now + left} for i, used, left in items]


now = int(time.time())
usage = {"claude": {"ok": True, "plan": "claude_max_20x", "windows": windows(now, ("5h", 54.5, 4560), ("weekly", 99.6, 600000), ("weekly_opus", 3, None))},
         "claude_b": {"ok": True, "plan": "max", "windows": windows(now, ("5h", 100, 18000), ("weekly", 100, 604800))},
         "codex": {"ok": True, "plan": "plus", "windows": windows(now, ("5h", 0, None), ("weekly", 100, 604800))},
         "accounts": [{"key": "claude", "provider": "claude", "label": "主帳號"}, {"key": "claude_b", "provider": "claude", "label": "B"},
                      {"key": "codex", "provider": "codex", "label": "Codex long name"}], "updated_at": now}
body = feed.page(usage, now)
assert [c["name"] for c in body["cards"]] == ["Claude", "B", "Codex long n"], body["cards"]
assert [(w["kind"], w["used"], w["left"]) for w in body["cards"][0]["windows"]] == [(0, 55, 4560), (1, 100, 600000)]
assert body["cards"][2]["windows"][0]["left"] is None
failed = feed.page({"claude": {"ok": False, "error": "offline"}, "codex": None, "updated_at": now}, now)
assert failed["cards"] == [{"name": "Claude", "ok": False, "windows": []}]
if len(sys.argv) > 1:
    with tempfile.TemporaryDirectory(prefix="kn-usage-") as folder:
        path = Path(folder) / "body.json"
        for body in (body, failed):
            path.write_text(json.dumps(body, separators=(",", ":")), encoding="utf-8")
            subprocess.run([sys.argv[1], "--check", str(path)], check=True)
print("PASS: Token Monitor answers become pages that the firmware accepts")
