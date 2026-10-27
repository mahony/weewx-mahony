#!/usr/bin/env python3
"""Email an alert via Resend when the webcam snapshot goes stale, and again
when it recovers. Meant to run from cron every 5 minutes.

Config comes from alert.env beside this script (kept out of the repo and the
crontab, like cam.env): RESEND_API_KEY, ALERT_FROM, ALERT_TO.

The "alerted" state is only recorded after Resend accepts the message. If the
host's network is the thing that's down, the send fails, nothing is recorded,
and the alert goes out on the first run after connectivity returns.
"""
from __future__ import annotations

import json
import sys
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).absolute().parent  # not resolve(): the live path is a symlink into the repo, and alert.env sits beside the symlink
ENV_FILE = HERE / "alert.env"
STATE_FILE = HERE / "stale_state.json"

SNAPSHOT = Path("/var/www/html/weewx/cam_snapshot.jpg")
STALE_AFTER_S = 30 * 60
REMIND_EVERY_S = 6 * 60 * 60
HTTP_TIMEOUT_S = 20


def load_env() -> dict[str, str]:
    env = {}
    for line in ENV_FILE.read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#") and "=" in line:
            k, v = line.split("=", 1)
            env[k.strip()] = v.strip().strip("'\"")
    return env


def load_state() -> dict:
    try:
        return json.loads(STATE_FILE.read_text())
    except (OSError, ValueError):
        return {}


def save_state(state: dict) -> None:
    tmp = STATE_FILE.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(state))
    tmp.replace(STATE_FILE)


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


def main() -> int:
    if not ENV_FILE.is_file():
        print(f"Missing {ENV_FILE} (needs RESEND_API_KEY, ALERT_FROM, ALERT_TO).", file=sys.stderr)
        return 1
    env = load_env()
    now = time.time()
    state = load_state()

    try:
        age = now - SNAPSHOT.stat().st_mtime
    except OSError:
        age = float("inf")
    stale = age > STALE_AFTER_S

    if stale:
        since = state.get("alerted_at")
        if since is not None and now - since < REMIND_EVERY_S:
            return 0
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
    return 0


if __name__ == "__main__":
    sys.exit(main())
