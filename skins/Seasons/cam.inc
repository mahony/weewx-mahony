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

<div id='cam_widget' class="widget">
  <div class="widget_title">
    Armory Cam
    <a class="widget_control"
      onclick="toggle_widget('cam')">&diams;</a>
  </div>

  <div class="widget_contents">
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
        if (Date.now() - pageLoaded < 300000 || document.hidden || camPlaying || camBrowsed) {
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
