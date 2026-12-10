# Spike: webcam timelapse on slow connections

Reminders:
- `skins/Seasons/*` and `cam-snapshot/{fetch_snapshot,check_stale}.py` are symlinked from
  their live paths, so **editing (or switching branches) here changes the live site** at
  the next WeeWX report run (~5 min).
- Over SSH the login keyring may be locked, which makes `git push` / `gh` hang silently.
  Check: `timeout 10 gh auth token >/dev/null && echo OK`.

## What we did

- Root cause of "timelapse does nothing" on a 16 Mbps West Coast link: `img.src` was set
  every 150 ms, cancelling the in-flight request, so no frame ever finished.
- `cam.inc` + `cam_archive.inc` (PR #1): preload via `Image` objects, advance only when the
  next frame has arrived (re-buffer to 8). While paused, prefetch 16 ahead (up to 4 at once),
  then 12 behind (one at a time); priorities follow the last browse direction.
- Held arrow / swipe-hold steps at 1.5x timelapse speed (`HOLD_MS`) and waits for each frame.
  Separate presses are not throttled.
- Archive page cross-day prefetch (PR #2): warms the adjacent day near either end, reuses its
  frame list (5 min TTL), keeps three days of images cached. Playback still loops one day.
- nginx (PR #3): `nginx/wx_cam.conf` installed as a snippet on both weather sites: HTTP/2,
  year-long cache on archived frames. Verified live with `curl`.
- Pushed `check_stale.py` (stale-snapshot email alert) and documented it in the README.
- Tested by hand by Tod (before the nginx change) and with throwaway `gjs` stub-DOM
  harnesses (not committed). Headless Chrome would not run the test page here; no node.
- Frame size check from the last spike: 24h set is ~95 KB average, within the expected range.

## Next steps

- Try the site from the West Coast again since the nginx change; no feedback on it yet.
- If still slow: a smaller playback copy of each frame in `fetch_snapshot.py` (e.g. 960px,
  roughly half the bytes). Also costs ~3 MB of idle prefetch per main-page visit
  (`CAM_IDLE_AHEAD` / `CAM_IDLE_BEHIND`).
- If phones get sluggish after playing several archive days: have `prune` keep only the
  neighbouring days' frames near the boundary.
- `cam.inc` and `cam_archive.inc` duplicate the loader/player logic. Before the next change
  there, consider a shared JS file (skin.conf copy list + symlink) with a committed test.
- Deferred: ffmpeg MP4 timelapse per day; thinning old archive days.
- Visitor map (optional): exclude own IPs; refresh `db.mmdb` monthly.
