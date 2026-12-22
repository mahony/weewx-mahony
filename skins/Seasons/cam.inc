## Camera snapshot widget
#errorCatcher Echo
#encoding UTF-8
#import os
#import time
#import json

#set $cam_img_path = "/var/www/html/weewx/cam_snapshot.jpg"
#set $cam_mtime = 0
#set $cam_age_min = None
#set $cam_mtime_str = ""
#if os.path.isfile($cam_img_path)
  #set $cam_mtime = int(os.path.getmtime($cam_img_path))
  #set $cam_age_min = int((time.time() - $cam_mtime) / 60)
  #set $cam_mtime_str = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime($cam_mtime))
#end if

#set $cam_snapshots_dir = "/var/www/html/weewx/cam_snapshots"
#set $cam_cutoff = time.time() - 24 * 60 * 60
#set $cam_frame_epochs = sorted([int(fn[:-4]) for fn in os.listdir($cam_snapshots_dir) if fn.endswith(".jpg") and fn[:-4].isdigit() and int(fn[:-4]) >= $cam_cutoff]) if os.path.isdir($cam_snapshots_dir) else []
#set $cam_frames = ["cam_snapshots/%d.jpg" % e for e in $cam_frame_epochs]

## Battery indicator: the latest row of the history that check_stale.py keeps.
#set $cam_batt_file = "/var/www/html/weewx/cam_battery.json"
#set $cam_batt = None
#if os.path.isfile($cam_batt_file)
  #try
    #set $cam_batt_rows = json.loads(open($cam_batt_file).read())["samples"]
    #set $cam_batt = $cam_batt_rows[-1] if $cam_batt_rows else None
  #except
    #pass
  #end try
#end if
#set $cam_batt_pct = 0
#set $cam_batt_chg = False
#set $cam_batt_fresh = False
#if $cam_batt
  #set $cam_batt_pct = max(0, min(100, int($cam_batt[1])))
  #set $cam_batt_chg = int($cam_batt[2]) == 1
  #set $cam_batt_fresh = (time.time() - $cam_batt[0]) <= 30 * 60
#end if
#set $cam_batt_class = "stale" if not $cam_batt_fresh else ("low" if $cam_batt_pct <= 20 else "ok")
#set $cam_batt_w = (max(1.5, round($cam_batt_pct * 0.48, 1)) if $cam_batt_pct else 0)
#set $cam_batt_text = str($cam_batt_pct) if $cam_batt_fresh else "?"
#set $cam_batt_label = ("Camera battery %d%%%s" % ($cam_batt_pct, ", charging" if $cam_batt_chg else "")) if $cam_batt_fresh else "Camera battery: no recent reading"
#set $cam_batt_rx = min(4, $cam_batt_w / 2)
#set $cam_batt_tx = 33 if ($cam_batt_chg and $cam_batt_fresh) else 27

#raw
<style>
  .cam_batt { background: none; border: 0; padding: 0 2px; margin: 0 0 0 10px; vertical-align: middle; cursor: pointer; line-height: 0; }
  .cam_batt svg { display: block; }
  .cam_batt .batt_body { fill: #e4e4e4; stroke: #787878; stroke-width: 1.5; }
  .cam_batt .batt_nub { fill: #787878; }
  .cam_batt .batt_fill { fill: #0aac23; }
  .cam_batt.low .batt_fill { fill: #dc3c3d; }
  .cam_batt.stale .batt_fill { fill: #9c9c9c; }
  /* Black number with a white outline: legible over the colored fill, the grey track and the border alike. */
  .cam_batt .batt_text { font: 800 15px -apple-system, "Helvetica Neue", Arial, sans-serif; fill: #000000; stroke: #ffffff; stroke-width: 3px; stroke-linejoin: round; paint-order: stroke; }
  .cam_batt .batt_bolt { fill: #000000; stroke: #ffffff; stroke-width: 1.5px; stroke-linejoin: round; paint-order: stroke; }
  .cam_batt:focus-visible, .cb_bar button:focus-visible, .cb_svg:focus-visible { outline: 2px solid #4282b4; outline-offset: 2px; border-radius: 4px; }

  .cam_batt_panel { max-width: 640px; margin: 0 0 12px 0; padding: 8px 10px; border: 1px solid #aaaaaa; border-radius: 6px; background: #ffffff; color: #191919; }
  .cam_batt_panel[hidden] { display: none; }
  .cb_bar { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; margin-bottom: 6px; }
  .cb_title { font-weight: bold; flex: 1 1 auto; }
  .cb_ranges { display: inline-flex; }
  .cb_bar button { font: inherit; font-size: 85%; padding: 3px 10px; border: 1px solid #bbbbbb; background: #f4f4f4; color: #191919; cursor: pointer; }
  .cb_ranges button + button { margin-left: -1px; }
  .cb_ranges button:first-child { border-radius: 6px 0 0 6px; }
  .cb_ranges button:last-child { border-radius: 0 6px 6px 0; }
  .cb_ranges button[aria-pressed="true"] { background: #4282b4; border-color: #4282b4; color: #ffffff; }
  .cb_bar .cb_close { border-radius: 6px; font-size: 120%; line-height: 1; padding: 2px 9px; }
  .cb_plot { position: relative; }
  .cb_svg { display: block; width: 100%; touch-action: pan-y; }
  .cb_svg text { font: 12px -apple-system, "Helvetica Neue", Arial, sans-serif; fill: #666666; }
  .cb_svg .cb_grid { stroke: #e4e4e4; stroke-width: 1; }
  .cb_svg .cb_ref { stroke: #666666; stroke-width: 1.5; stroke-dasharray: 6 4; }
  .cb_svg .cb_line { fill: none; stroke: #257de0; stroke-width: 2; stroke-linejoin: round; stroke-linecap: round; }
  .cb_svg .cb_dot { fill: #257de0; }
  .cb_svg .cb_band { fill: #0aac23; fill-opacity: 0.18; }
  .cb_svg .cb_cross { stroke: #666666; stroke-width: 1; }
  .cb_svg .cb_hit { fill: #257de0; stroke: #ffffff; stroke-width: 2; }
  .cb_tip { position: absolute; top: 4px; pointer-events: none; padding: 4px 8px; border: 1px solid #bbbbbb; border-radius: 6px; background: #ffffff; box-shadow: 0 1px 4px rgba(0, 0, 0, 0.2); font-size: 12px; color: #666666; white-space: nowrap; }
  .cb_tip[hidden] { display: none; }
  .cb_tip b { display: block; font-size: 16px; color: #191919; }
  .cb_legend { display: flex; flex-wrap: wrap; gap: 14px; font-size: 80%; color: #666666; margin-top: 2px; }
  .cb_legend i { display: inline-block; vertical-align: middle; margin-right: 5px; }
  .cb_legend .k_line { width: 14px; height: 0; border-top: 2px solid #257de0; }
  .cb_legend .k_band { width: 12px; height: 10px; background: rgba(10, 172, 35, 0.18); border: 1px solid #0aac23; box-sizing: border-box; }
  .cb_summary { margin: 4px 0 0 0; }
</style>
#end raw

<div id='cam_widget' class="widget">
  <div class="widget_title">
    Armory Cam
    #if $cam_batt
    <button type="button" id="cam_batt" class="cam_batt $cam_batt_class" aria-label="$cam_batt_label. Show battery history"
            aria-expanded="false" aria-controls="cam_batt_panel" title="Battery history">
      <svg viewBox="0 0 58 22" width="68" height="26" aria-hidden="true" focusable="false">
        <rect class="batt_body" x="1" y="1" width="52" height="20" rx="6"/>
        <rect class="batt_fill" x="3" y="3" width="$cam_batt_w" height="16" rx="$cam_batt_rx"/>
        <rect class="batt_nub" x="54.5" y="7" width="3" height="8" rx="1.5"/>
        #if $cam_batt_chg and $cam_batt_fresh
        <path class="batt_bolt" d="M13.5 4.5 L8 12.5 H12 L10.5 18 L16.5 9.5 H12.5 Z"/>
        #end if
        <text class="batt_text" x="$cam_batt_tx" y="16.2" text-anchor="middle">$cam_batt_text</text>
      </svg>
    </button>
    #end if
    <a class="widget_control"
      onclick="toggle_widget('cam')">&diams;</a>
  </div>

  <div class="widget_contents">
#raw
    <div id="cam_batt_panel" class="cam_batt_panel" hidden>
      <div class="cb_bar">
        <span class="cb_title">Camera battery</span>
        <span class="cb_ranges" role="group" aria-label="Time range">
          <button type="button" data-hours="24" aria-pressed="true">24 h</button>
          <button type="button" data-hours="168" aria-pressed="false">7 d</button>
          <button type="button" data-hours="720" aria-pressed="false">30 d</button>
        </span>
        <button type="button" class="cb_close" aria-label="Close battery chart">&times;</button>
      </div>
      <div class="cb_plot">
        <svg class="cb_svg" tabindex="0" role="img" aria-label="Battery charge history"></svg>
        <div class="cb_tip" hidden></div>
      </div>
      <div class="cb_legend"><span><i class="k_line"></i>Battery charge</span><span><i class="k_band"></i>Charging</span></div>
      <p class="footnote cb_summary"></p>
    </div>
    <script>
    (function() {
      var button = document.getElementById('cam_batt');
      var panel = document.getElementById('cam_batt_panel');
      if (!button || !panel) {
        return;
      }
      var svg = panel.querySelector('.cb_svg');
      var plot = panel.querySelector('.cb_plot');
      var tip = panel.querySelector('.cb_tip');
      var summary = panel.querySelector('.cb_summary');
      var NS = 'http://www.w3.org/2000/svg';
      // Built in code: weewx turns non-ASCII characters in the generated page into HTML entities, which show up literally inside JS strings.
      var SEP = ' ' + String.fromCharCode(183) + ' ';
      var GAP_S = 20 * 60;        // readings further apart than this are an outage: drawn as a break
      var WARN_PCT = 25;          // the low battery email threshold in check_stale.py
      var H = 200, ML = 42, MR = 12, MT = 12, MB = 26;
      var rows = null, loadedAt = 0, hours = 24, view = [], geom = null, hoverIdx = -1;

      function el(name, attrs, text) {
        var node = document.createElementNS(NS, name);
        for (var k in attrs) {
          node.setAttribute(k, attrs[k]);
        }
        if (text !== undefined) {
          node.textContent = text;
        }
        return node;
      }

      function fmtTime(t) {
        return new Date(t * 1000).toLocaleString([], {weekday: 'short', month: 'short', day: 'numeric', hour: 'numeric', minute: '2-digit'});
      }

      // Axis ticks at local clock boundaries: every 6 h for 24 h, daily for 7 d, every 5 days for 30 d.
      function xTicks(t0) {
        var out = [], d = new Date(t0 * 1000), opts;
        if (hours <= 24) {
          d.setMinutes(0, 0, 0);
          while (d.getTime() / 1000 < t0 || d.getHours() % 6 !== 0) {
            d.setHours(d.getHours() + 1);
          }
          opts = {hour: 'numeric'};
        } else {
          d.setHours(0, 0, 0, 0);
          if (d.getTime() / 1000 < t0) {
            d.setDate(d.getDate() + 1);
          }
          opts = hours <= 168 ? {weekday: 'short', day: 'numeric'} : {month: 'short', day: 'numeric'};
        }
        while (d.getTime() / 1000 <= geom.t1) {
          out.push({t: d.getTime() / 1000, label: d.toLocaleString([], opts)});
          if (hours <= 24) {
            d.setHours(d.getHours() + 6);
          } else {
            d.setDate(d.getDate() + (hours <= 168 ? 1 : 5));
          }
        }
        return out;
      }

      function render() {
        var W = Math.max(280, plot.clientWidth);
        var pw = W - ML - MR, ph = H - MT - MB;
        var t1 = Date.now() / 1000;
        if (rows && rows.length && rows[rows.length - 1][0] > t1) {
          t1 = rows[rows.length - 1][0];
        }
        var t0 = t1 - hours * 3600;
        view = (rows || []).filter(function(r) { return r[0] >= t0; });
        var g = geom = {t0: t0, t1: t1, pw: pw, ph: ph, W: W};
        g.x = function(t) { return ML + (t - t0) / (t1 - t0) * pw; };
        g.y = function(p) { return MT + (100 - p) / 100 * ph; };
        hoverIdx = -1;
        tip.hidden = true;

        svg.setAttribute('viewBox', '0 0 ' + W + ' ' + H);
        svg.setAttribute('height', H);
        while (svg.firstChild) {
          svg.removeChild(svg.firstChild);
        }

        // Charging periods, behind everything else.
        var bandStart = null;
        for (var i = 1; i <= view.length; i++) {
          var charging = i < view.length && view[i - 1][2] === 1 && view[i][0] - view[i - 1][0] <= GAP_S;
          if (charging && bandStart === null) {
            bandStart = view[i - 1][0];
          } else if (!charging && bandStart !== null) {
            svg.appendChild(el('rect', {'class': 'cb_band', x: g.x(bandStart), y: MT, width: Math.max(1, g.x(view[i - 1][0]) - g.x(bandStart)), height: ph}));
            bandStart = null;
          }
        }

        // Y axis: hairline gridlines (the 25 line is the dashed warning reference instead).
        [0, 25, 50, 75, 100].forEach(function(p) {
          if (p !== WARN_PCT) {
            svg.appendChild(el('line', {'class': 'cb_grid', x1: ML, x2: ML + pw, y1: g.y(p), y2: g.y(p)}));
          }
          svg.appendChild(el('text', {x: ML - 6, y: g.y(p) + 4, 'text-anchor': 'end'}, p + '%'));
        });
        svg.appendChild(el('line', {'class': 'cb_ref', x1: ML, x2: ML + pw, y1: g.y(WARN_PCT), y2: g.y(WARN_PCT)}));
        svg.appendChild(el('text', {x: ML + pw, y: g.y(WARN_PCT) - 5, 'text-anchor': 'end'}, WARN_PCT + '% warning'));

        // X axis.
        xTicks(t0).forEach(function(tick) {
          var px = g.x(tick.t);
          if (px >= ML + 8 && px <= ML + pw - 8) {
            svg.appendChild(el('text', {x: px, y: H - 8, 'text-anchor': 'middle'}, tick.label));
          }
        });

        // The line, broken wherever readings are missing.
        var seg = [];
        function flush() {
          if (seg.length === 1) {
            svg.appendChild(el('circle', {'class': 'cb_dot', cx: g.x(seg[0][0]), cy: g.y(seg[0][1]), r: 3}));
          } else if (seg.length > 1) {
            svg.appendChild(el('path', {'class': 'cb_line', d: seg.map(function(r, j) {
              return (j ? 'L' : 'M') + g.x(r[0]).toFixed(1) + ' ' + g.y(r[1]).toFixed(1);
            }).join(' ')}));
          }
          seg = [];
        }
        view.forEach(function(r, j) {
          if (j && r[0] - view[j - 1][0] > GAP_S) {
            flush();
          }
          seg.push(r);
        });
        flush();

        // Hover layer.
        g.cross = el('line', {'class': 'cb_cross', y1: MT, y2: MT + ph, visibility: 'hidden'});
        g.hit = el('circle', {'class': 'cb_hit', r: 4, visibility: 'hidden'});
        svg.appendChild(g.cross);
        svg.appendChild(g.hit);

        var label;
        if (view.length) {
          var pcts = view.map(function(r) { return r[1]; });
          var last = view[view.length - 1];
          var span = hours === 24 ? '24 hours' : (hours === 168 ? '7 days' : '30 days');
          summary.textContent = 'Latest ' + last[1] + '% (' + (last[2] === 1 ? 'charging' : 'not charging') + ') at ' + fmtTime(last[0]) +
              SEP + 'low ' + Math.min.apply(null, pcts) + '%' + SEP + 'high ' + Math.max.apply(null, pcts) + '% over the last ' + span + '.';
          label = 'Battery charge over the last ' + span + ', from ' + view[0][1] + '% to ' + last[1] + '%. Use the left and right arrow keys to step through readings.';
        } else if (rows) {
          summary.textContent = 'No readings in this range yet. The chart fills in as readings arrive, one every 5 minutes.';
          label = 'Battery charge history: no readings in this range yet.';
        }
        if (label) {
          svg.setAttribute('aria-label', label);
        }
      }

      function showAt(idx) {
        if (idx < 0 || idx >= view.length) {
          return hideTip();
        }
        hoverIdx = idx;
        var r = view[idx], px = geom.x(r[0]), py = geom.y(r[1]);
        geom.cross.setAttribute('x1', px);
        geom.cross.setAttribute('x2', px);
        geom.cross.setAttribute('visibility', 'visible');
        geom.hit.setAttribute('cx', px);
        geom.hit.setAttribute('cy', py);
        geom.hit.setAttribute('visibility', 'visible');
        tip.textContent = '';
        var value = document.createElement('b');
        value.textContent = r[1] + '%';
        tip.appendChild(value);
        tip.appendChild(document.createTextNode(fmtTime(r[0]) + SEP + (r[2] === 1 ? 'Charging' : 'Not charging')));
        tip.hidden = false;
        var w = tip.offsetWidth;
        tip.style.left = Math.max(0, Math.min(geom.W - w, px + 12 + w > geom.W ? px - 12 - w : px + 12)) + 'px';
      }

      function hideTip() {
        hoverIdx = -1;
        tip.hidden = true;
        if (geom && geom.cross) {
          geom.cross.setAttribute('visibility', 'hidden');
          geom.hit.setAttribute('visibility', 'hidden');
        }
      }

      function nearest(clientX) {
        var px = clientX - svg.getBoundingClientRect().left;
        if (!geom || !view.length || px < ML - 4 || px > ML + geom.pw + 4) {
          return -1;
        }
        var t = geom.t0 + (px - ML) / geom.pw * (geom.t1 - geom.t0), best = -1, bestD = Infinity;
        for (var i = 0; i < view.length; i++) {
          var d = Math.abs(view[i][0] - t);
          if (d < bestD) {
            bestD = d;
            best = i;
          }
        }
        return bestD <= GAP_S / 2 ? best : -1;   // pointer in an outage: no reading to show
      }

      function pointer(e) {
        showAt(nearest(e.clientX));
      }
      svg.addEventListener('pointermove', pointer);
      svg.addEventListener('pointerdown', pointer);
      svg.addEventListener('pointerleave', function(e) {
        if (e.pointerType === 'mouse') {
          hideTip();
        }
      });

      function load() {
        if (rows && Date.now() - loadedAt < 60000) {
          render();
          return;
        }
        if (!rows) {
          summary.textContent = 'Loading...';
        }
        fetch('cam_battery.json', {cache: 'no-cache'}).then(function(resp) {
          if (!resp.ok) {
            throw new Error('HTTP ' + resp.status);
          }
          return resp.json();
        }).then(function(data) {
          rows = data.samples;
          loadedAt = Date.now();
          render();
        }).catch(function() {
          if (!rows) {
            summary.textContent = 'Could not load the battery history.';
          }
        });
      }

      function setOpen(open) {
        panel.hidden = !open;
        button.setAttribute('aria-expanded', open ? 'true' : 'false');
        window.camBattOpen = open;   // holds off the page's 5-minute auto reload
        if (open) {
          if (rows) {
            render();
          }
          load();
        }
      }

      button.addEventListener('click', function() { setOpen(panel.hidden); });
      panel.querySelector('.cb_close').addEventListener('click', function() {
        setOpen(false);
        button.focus();
      });
      Array.prototype.forEach.call(panel.querySelectorAll('.cb_ranges button'), function(b) {
        b.addEventListener('click', function() {
          hours = parseInt(b.getAttribute('data-hours'), 10);
          Array.prototype.forEach.call(panel.querySelectorAll('.cb_ranges button'), function(o) {
            o.setAttribute('aria-pressed', o === b ? 'true' : 'false');
          });
          render();
        });
      });
      // Only a real width change redraws (and clears the hover): mobile browsers also fire resize when their toolbars move.
      window.addEventListener('resize', function() {
        if (!panel.hidden && rows && geom && plot.clientWidth !== geom.W) {
          render();
        }
      });

      // Keys inside the panel stay here, so they don't also step or reset the webcam photo.
      panel.addEventListener('keydown', function(e) {
        if (e.key === 'Escape') {
          setOpen(false);
          button.focus();
        } else if (e.target === svg && (e.key === 'ArrowLeft' || e.key === 'ArrowRight' || e.key === 'Home' || e.key === 'End')) {
          var i = hoverIdx < 0 ? view.length - 1 : hoverIdx;
          i = e.key === 'ArrowLeft' ? i - 1 : (e.key === 'ArrowRight' ? i + 1 : (e.key === 'Home' ? 0 : view.length - 1));
          showAt(Math.max(0, Math.min(view.length - 1, i)));
        } else {
          return;
        }
        e.preventDefault();
        e.stopPropagation();
      });
    })();
    </script>
#end raw
    #if $cam_mtime
    <img id="cam_photo" src="cam_snapshot.jpg?t=$cam_mtime" alt="Camera snapshot"
         style="width:100%;height:auto;display:block;cursor:pointer" onclick="camToggle()" />
    <p class="footnote" id="cam_caption" style="text-align:center">
      click photo for 24h timelapse
    </p>
    <p class="footnote" style="text-align:center">
      <a href="cam_archive.html">View archived days &amp; timelapses</a>
    </p>
    <script>
    (function() {
      var camFrames = $json.dumps($cam_frames);
      var camLatestSrc = "cam_snapshot.jpg?t=$cam_mtime";
      var camLatestEpoch = $cam_mtime;
      // Browsable list: archived 24h frames, plus the latest snapshot if it is newer than the last frame.
      var camList = camFrames.map(function(src) {
        return {src: src, epoch: parseInt(src.split('/').pop(), 10)};
      });
      if (!camList.length || camList[camList.length - 1].epoch < camLatestEpoch) {
        camList.push({src: camLatestSrc, epoch: camLatestEpoch});
      }
      var camCaptionHtml = document.getElementById('cam_caption').innerHTML;
      var camPhoto = document.getElementById('cam_photo');
      var camCaption = document.getElementById('cam_caption');
      var camPlaying = false;            // timelapse running (possibly stalled, buffering)
      var camTimer = null;               // pending playback tick; null while buffering or paused
      var camBuffering = false;
      var camIdx = camList.length - 1;   // index of displayed frame; last = latest snapshot
      var camWant = null;                // browse target waiting for its image to arrive
      var camDir = 1;                    // direction of the last browse step (for prefetching)
      var camSettle = null;
      var camBrowsed = false;            // true once the user has frozen/stepped away from the default view

      // Frames are fetched through Image objects we keep alive, so a frame is only shown once it
      // has fully arrived (assigning img.src every tick cancels the previous in-flight request,
      // which starves playback on a slow link). Playback waits for the buffer instead.
      var CAM_PARALLEL = 4, CAM_BUFFER = 8, CAM_LOOKAHEAD = 40, CAM_FRAME_MS = 150;
      var CAM_HOLD_MS = CAM_FRAME_MS / 1.5;   // held arrow / swipe: 50% faster than the timelapse
      var CAM_IDLE_AHEAD = 16, CAM_IDLE_BEHIND = 12;   // frames warmed while not playing
      var camCache = {};
      var camInflight = 0;
      var camBehindInflight = 0;          // the slow, one-at-a-time stream

      function camReady(i) {
        var e = camCache[camList[i].src];
        return !!(e && e.done);
      }

      function camRequest(i, behind) {
        var src = camList[i].src;
        if (camCache[src]) {
          return;
        }
        var e = camCache[src] = {img: new Image(), done: false, bad: false};
        if (behind) { camBehindInflight++; } else { camInflight++; }
        var fin = function() {
          e.done = true;
          if (behind) { camBehindInflight--; } else { camInflight--; }
          camKick();
        };
        e.img.onload = fin;
        e.img.onerror = function() { e.bad = true; fin(); };
        e.img.src = src;
      }

      function camLoadAhead(dir, count) {
        var n = camList.length;
        for (var k = 1; k <= count && camInflight < CAM_PARALLEL; k++) {
          camRequest(((camIdx + dir * k) % n + n) % n);
        }
      }

      // While paused, warm the frames on both sides of the current one. "Ahead" is the direction
      // last browsed (forward until the user steps back) and goes first, several at a time;
      // "behind" starts only once all of those are requested, and loads one at a time.
      function camPrefetch() {
        if (camPlaying) {
          camLoadAhead(1, CAM_LOOKAHEAD);
          return;
        }
        if (document.hidden) {
          return;
        }
        var n = camList.length, k;
        camLoadAhead(camDir, CAM_IDLE_AHEAD);
        for (k = 1; k <= CAM_IDLE_AHEAD; k++) {
          if (!camCache[camList[((camIdx + camDir * k) % n + n) % n].src]) {
            return;
          }
        }
        for (k = 1; k <= CAM_IDLE_BEHIND && !camBehindInflight; k++) {
          camRequest(((camIdx - camDir * k) % n + n) % n, true);
        }
      }

      function camAheadReady(limit) {
        var n = camList.length, c = 0;
        while (c < limit && camReady((camIdx + 1 + c) % n)) {
          c++;
        }
        return c;
      }

      function camKick() {
        if (camPlaying) {
          camLoadAhead(1, CAM_LOOKAHEAD);
          if (!camTimer) {
            camPlayTick();
          }
        } else {
          camFlush();
          camPrefetch();
        }
      }

      function camPlayTick() {
        camTimer = null;
        if (!camPlaying) {
          return;
        }
        var n = camList.length;
        var next = (camIdx + 1) % n;
        var need = Math.min(CAM_BUFFER, n - 1);
        if (camBuffering ? camAheadReady(need) < need : !camReady(next)) {
          // Out of buffered frames: wait until a few are ready so playback doesn't stutter.
          camBuffering = true;
          camCaption.innerHTML = 'Buffering timelapse&hellip; ' + camAheadReady(need) + '/' + need +
                                 '<br/>click photo to freeze';
          camLoadAhead(1, CAM_LOOKAHEAD);
          return;
        }
        if (camBuffering) {
          camBuffering = false;
          camCaption.innerHTML = 'Playing 24h timelapse<br/>click photo to freeze';
        }
        camIdx = next;
        if (!camCache[camList[next].src].bad) {
          camPhoto.src = camList[next].src;
        }
        camLoadAhead(1, CAM_LOOKAHEAD);
        camTimer = setTimeout(camPlayTick, CAM_FRAME_MS);
      }

      function camStop() {
        camPlaying = false;
        camBuffering = false;
        clearTimeout(camTimer);
        camTimer = null;
      }

      function camCaptionFor(i) {
        return new Date(camList[i].epoch * 1000).toLocaleString() +
               ' (' + (i + 1) + '/' + camList.length + ')<br/>' +
               (camReady(i) ? '&larr; &rarr; to browse the past 24 hrs, click photo to play' : 'loading&hellip;');
      }

      // Show the browse target once its image has arrived; until then the previous photo stays.
      function camFlush() {
        if (camWant === null || !camReady(camWant)) {
          return;
        }
        var i = camWant;
        camWant = null;
        if (!camCache[camList[i].src].bad) {
          camPhoto.src = camList[i].src;
        }
        if (i === camIdx) {
          camCaption.innerHTML = camCaptionFor(i);
        }
      }

      function camGo(i) {
        camIdx = i;
        camWant = i;
        camBrowsed = true;
        camCaption.innerHTML = camCaptionFor(i);
        camFlush();
        // Brief settle delay so a held arrow key doesn't request every frame it passes over.
        clearTimeout(camSettle);
        camSettle = setTimeout(function() {
          camRequest(camIdx);
          camPrefetch();
        }, 60);
      }

      window.camToggle = function() {
        if (camPlaying) {
          // Freeze on the currently displayed frame.
          camStop();
          camBrowsed = true;
          camCaption.innerHTML = camCaptionFor(camIdx);
          camPrefetch();
          return;
        }
        if (camList.length < 2) {
          return;
        }
        // Resume from the frozen frame; from the default (latest) view start at the beginning.
        if (!camBrowsed) {
          camIdx = camList.length - 1;   // next tick wraps to frame 0
        }
        clearTimeout(camSettle);
        camWant = null;
        camDir = 1;
        camPlaying = true;
        camBuffering = true;
        camLoadAhead(1, CAM_LOOKAHEAD);
        camPlayTick();
      };

      var lastStep = 0;
      function step(delta, repeat) {
        if (camPlaying) {
          return;
        }
        // A held key or swipe steps at most 50% faster than the timelapse, and not until the
        // previous frame is on screen. Separate presses are not limited.
        if (repeat && (camWant !== null || Date.now() - lastStep < CAM_HOLD_MS - 10)) {
          return;
        }
        lastStep = Date.now();
        var next = camIdx + delta;
        if (next >= camList.length) {
          next = 0;   // forward from the current snapshot loops to 24h ago
        }
        if (next < 0) {
          next = camList.length - 1;   // back from the oldest frame loops to the current snapshot
        }
        camDir = delta < 0 ? -1 : 1;
        camGo(next);
      }

      document.addEventListener('keydown', function(e) {
        if (e.key !== 'Escape') {
          return;
        }
        // Return to the current (latest) snapshot, whether playing or browsing.
        camStop();
        clearTimeout(camSettle);
        camBrowsed = false;
        camWant = null;
        camIdx = camList.length - 1;
        camPhoto.src = camList[camIdx].src;
        camCaption.innerHTML = camCaptionHtml;
        camDir = 1;
        camPrefetch();
      });

      document.addEventListener('keydown', function(e) {
        if (camPlaying || e.altKey || e.ctrlKey || e.metaKey || e.shiftKey) {
          return;
        }
        var t = e.target && e.target.tagName;
        if (t === 'INPUT' || t === 'SELECT' || t === 'TEXTAREA' || (e.target && e.target.isContentEditable)) {
          return;
        }
        if (e.key === 'ArrowLeft') {
          step(-1, e.repeat);
        } else if (e.key === 'ArrowRight') {
          step(1, e.repeat);
        } else {
          return;
        }
        e.preventDefault();
      });

      document.addEventListener('keydown', function(e) {
        if (e.key !== ' ' || e.repeat || e.altKey || e.ctrlKey || e.metaKey || e.shiftKey) {
          return;
        }
        var t = e.target && e.target.tagName;
        if (t === 'INPUT' || t === 'SELECT' || t === 'TEXTAREA' || t === 'BUTTON' || t === 'A' || (e.target && e.target.isContentEditable)) {
          return;
        }
        e.preventDefault();   // don't scroll the page
        window.camToggle();
      });

      // Touch: swipe left = right arrow (next), swipe right = left arrow (previous).
      // Holding after the swipe auto-repeats like a held key (500ms delay, then 1.5x timelapse speed).
      var swipeX = null, swipeY = null, swipeDir = 0, repeatDelay = null, repeatTimer = null;
      function swipeStop() {
        swipeX = null;
        swipeDir = 0;
        clearTimeout(repeatDelay);
        clearInterval(repeatTimer);
      }
      var swipeImg = document.getElementById('cam_photo');
      swipeImg.style.touchAction = 'pan-y';
      swipeImg.addEventListener('touchstart', function(e) {
        swipeStop();
        if (e.touches.length === 1) {
          swipeX = e.touches[0].clientX;
          swipeY = e.touches[0].clientY;
        }
      }, {passive: true});
      swipeImg.addEventListener('touchmove', function(e) {
        if (swipeX === null || swipeDir || camPlaying) { return; }
        var dx = e.touches[0].clientX - swipeX;
        var dy = e.touches[0].clientY - swipeY;
        if (Math.abs(dx) >= 40 && Math.abs(dx) > 1.5 * Math.abs(dy)) {
          swipeDir = dx < 0 ? 1 : -1;
          step(swipeDir);
          repeatDelay = setTimeout(function() {
            repeatTimer = setInterval(function() { step(swipeDir, true); }, CAM_HOLD_MS);
          }, 500);
        }
      }, {passive: true});
      swipeImg.addEventListener('touchend', swipeStop);
      swipeImg.addEventListener('touchcancel', swipeStop);

      // Reload every 5 minutes (matches the snapshot cron and the weewx report cycle), but not
      // while a timelapse plays or the user has browsed away from the latest frame, and not in
      // a hidden tab (it reloads as soon as the tab is shown again if the page is stale).
      var pageLoaded = Date.now();
      function maybeReload() {
        if (Date.now() - pageLoaded < 300000 || document.hidden || camPlaying || camBrowsed || window.camBattOpen) {
          return;
        }
        location.reload();
      }
      // Start warming once the page itself has loaded, so it doesn't compete with the charts.
      window.addEventListener('load', camPrefetch);
      document.addEventListener('visibilitychange', camPrefetch);

      setInterval(maybeReload, 15000);
      document.addEventListener('visibilitychange', maybeReload);
    })();
    </script>
    #else
    <p class="footnote">No snapshot available yet</p>
    #end if
  </div>
</div>
