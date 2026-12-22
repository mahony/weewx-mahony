#!/usr/bin/env python3
"""Email an alert via Resend when the webcam snapshot goes stale, and again
when it recovers, plus a warning when the camera battery runs low. Meant to run
from cron every 5 minutes.

Config comes from alert.env beside this script (kept out of the repo and the
crontab, like cam.env): RESEND_API_KEY, ALERT_FROM, ALERT_TO. The battery level
comes from the camera hub, using the CAM_USER and CAM_PASS in cam.env.

The "alerted" state is only recorded after Resend accepts the message. If the
host's network is the thing that's down, the send fails, nothing is recorded,
and the alert goes out on the first run after connectivity returns.
"""
from __future__ import annotations

import json
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).absolute().parent  # not resolve(): the live path is a symlink into the repo, and alert.env sits beside the symlink
ENV_FILE = HERE / "alert.env"
STATE_FILE = HERE / "stale_state.json"

SNAPSHOT = Path("/var/www/html/weewx/cam_snapshot.jpg")
STALE_AFTER_S = 30 * 60
REMIND_EVERY_S = 6 * 60 * 60
HTTP_TIMEOUT_S = 20

CAM_ENV_FILE = HERE / "cam.env"
BATTERY_STATE_FILE = HERE / "battery_state.json"
# Every reading is logged here for the battery chart on the home page: rows of
# [epoch, percent, chargeStatus, adapterStatus], oldest first, public like the snapshot.
BATTERY_HISTORY = Path("/var/www/html/weewx/cam_battery.json")
BATTERY_HISTORY_DAYS = 30
HUB = "192.168.68.2"
CHANNEL = 0
BATTERY_LOW_PCT = 25
BATTERY_OK_PCT = 35  # must recover to this before a new warning, so a level hovering at the threshold doesn't repeat
BATTERY_REMIND_EVERY_S = 24 * 60 * 60


def load_env(path: Path = ENV_FILE) -> dict[str, str]:
    env = {}
    for line in path.read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#") and "=" in line:
            k, v = line.split("=", 1)
            env[k.strip()] = v.strip().strip("'\"")
    return env


def load_state(path: Path = STATE_FILE) -> dict:
    try:
        return json.loads(path.read_text())
    except (OSError, ValueError):
        return {}


def save_state(state: dict, path: Path = STATE_FILE) -> None:
    tmp = path.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(state))
    tmp.replace(path)


def send_email(env: dict[str, str], subject: str, body: str) -> bool:
    req = urllib.request.Request(
        "https://api.resend.com/emails",
        data=json.dumps({
            "from": env["ALERT_FROM"],
            "to": [a.strip() for a in env["ALERT_TO"].split(",")],
            "subject": subject,
            "text": body,
        }).encode(),
        headers={
            "Authorization": f"Bearer {env['RESEND_API_KEY']}",
            "Content-Type": "application/json",
            "User-Agent": "wx-cam-stale-check/1.0",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=HTTP_TIMEOUT_S):
            return True
    except OSError as exc:
        print(f"Resend send failed: {exc}", file=sys.stderr)
        return False


def fmt_age(seconds: float) -> str:
    if seconds == float("inf"):
        return "unknown time"
    h, m = divmod(int(seconds) // 60, 60)
    return f"{h}h {m}m" if h else f"{m}m"


def battery_reading() -> tuple[int, int, int] | None:
    """Ask the hub for the camera battery: (percent, chargeStatus, adapterStatus).
    None if it can't say (the hub refuses while the camera is offline)."""
    try:
        cam = load_env(CAM_ENV_FILE)
        query = urllib.parse.urlencode({"user": cam["CAM_USER"], "password": cam["CAM_PASS"]})
        # Must be a POST with action/param: a plain GET of this command gets "check err".
        body = [{"cmd": "GetBatteryInfo", "action": 0, "param": {"channel": CHANNEL}}]
        req = urllib.request.Request(
            f"http://{HUB}/cgi-bin/api.cgi?{query}", data=json.dumps(body).encode(),
            headers={"Content-Type": "application/json"})
        with urllib.request.urlopen(req, timeout=HTTP_TIMEOUT_S) as resp:
            reply = json.load(resp)[0]
        if reply.get("code") != 0:
            print(f"Battery level unavailable: {reply.get('error', {}).get('detail')}", file=sys.stderr)
            return None
        battery = reply["value"]["Battery"]
        return (int(battery["batteryPercent"]), int(battery.get("chargeStatus", 0)),
                int(battery.get("adapterStatus", 0)))
    except (OSError, ValueError, KeyError, IndexError, TypeError, AttributeError) as exc:
        # Only the exception type: the request URL holds the camera password.
        print(f"Battery check failed: {type(exc).__name__}", file=sys.stderr)
        return None


def record_battery(now: float, reading: tuple[int, int, int]) -> None:
    """Append a reading to the public history, dropping rows past the retention window.
    A failed read is never recorded, so outages show up as gaps in the chart."""
    try:
        try:
            samples = json.loads(BATTERY_HISTORY.read_text())["samples"]
        except (OSError, ValueError, KeyError):
            samples = []
        cutoff = now - BATTERY_HISTORY_DAYS * 24 * 60 * 60
        samples = [row for row in samples if row[0] >= cutoff]
        samples.append([int(now), *reading])
        tmp = BATTERY_HISTORY.with_suffix(".json.tmp")
        tmp.write_text(json.dumps({"retention_days": BATTERY_HISTORY_DAYS, "samples": samples},
                                  separators=(",", ":")))
        tmp.replace(BATTERY_HISTORY)
    except (OSError, TypeError, IndexError) as exc:
        print(f"Battery history not saved: {type(exc).__name__}", file=sys.stderr)


def check_battery(env: dict[str, str], now: float) -> None:
    reading = battery_reading()
    if reading is None:
        return
    record_battery(now, reading)
    pct = reading[0]
    state = load_state(BATTERY_STATE_FILE)
    if pct >= BATTERY_OK_PCT:
        if state:
            save_state({}, BATTERY_STATE_FILE)
    elif pct <= BATTERY_LOW_PCT:
        since = state.get("alerted_at")
        if since is not None and now - since < BATTERY_REMIND_EVERY_S:
            return
        if send_email(env, f"wx cam battery is low ({pct}%)",
                      f"The webcam battery is at {pct}% (warning threshold {BATTERY_LOW_PCT}%).\n"
                      "Charge it, or check the solar panel, before the camera drops offline.\n"):
            save_state({"alerted_at": now}, BATTERY_STATE_FILE)


def main() -> int:
    if not ENV_FILE.is_file():
        print(f"Missing {ENV_FILE} (needs RESEND_API_KEY, ALERT_FROM, ALERT_TO).", file=sys.stderr)
        return 1
    env = load_env()
    now = time.time()
    check_snapshot(env, now)
    check_battery(env, now)
    return 0


def check_snapshot(env: dict[str, str], now: float) -> None:
    state = load_state()

    try:
        age = now - SNAPSHOT.stat().st_mtime
    except OSError:
        age = float("inf")
    stale = age > STALE_AFTER_S

    if stale:
        since = state.get("alerted_at")
        if since is not None and now - since < REMIND_EVERY_S:
            return
        last = time.strftime("%Y-%m-%d %H:%M", time.localtime(now - age)) if age != float("inf") else "unknown"
        first = since is None
        subject = ("wx cam snapshot is stale" if first else "wx cam snapshot is STILL stale")
        body = (f"cam_snapshot.jpg was last updated {last} ({fmt_age(age)}{'' if age == float('inf') else ' ago'}; threshold {fmt_age(STALE_AFTER_S)}).\n"
                f"Check fetch.log in ~/.local/share/cam-snapshot/, the camera hub (192.168.68.2), "
                f"and the host's network link.\n")
        if send_email(env, subject, body):
            state["alerted_at"] = now
            state.setdefault("stale_since", now - (age if age != float("inf") else 0))
            save_state(state)
    elif "alerted_at" in state:
        down = now - state.get("stale_since", state["alerted_at"])
        if send_email(env, "wx cam snapshot recovered",
                      f"cam_snapshot.jpg is updating again (was stale for about {fmt_age(down)}).\n"):
            save_state({})
    else:
        if state:
            save_state({})


if __name__ == "__main__":
    sys.exit(main())
