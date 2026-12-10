## Camera archive browsing widget
#errorCatcher Echo
#encoding UTF-8

<div id='cam_archive_widget' class="widget">
  <div class="widget_title">
    Camera Archive
    <a class="widget_control"
      onclick="toggle_widget('cam_archive')">&diams;</a>
  </div>

  <div class="widget_contents">
    <p class="footnote">
      <label for="cam_archive_date">Date:</label>
      <select id="cam_archive_date"></select>
    </p>
    <img id="cam_archive_photo" alt="Archived camera snapshot"
         style="width:100%;height:auto;display:block;cursor:pointer" onclick="camArchiveToggle()" />
    <p class="footnote" id="cam_archive_caption" style="text-align:center">
      Loading&hellip;
    </p>
    <script>
    (function() {
      var frames = [];
      var idx = 0;
      var photo = document.getElementById('cam_archive_photo');
      var captionEl = document.getElementById('cam_archive_caption');
      var playing = false;     // timelapse running (possibly stalled, buffering)
      var timer = null;        // pending playback tick; null while buffering or paused
      var buffering = false;
      var want = null;         // browse target waiting for its image to arrive
      var dir = 1;             // direction of the last browse step (for prefetching)
      var settle = null;

      // Frames are fetched through Image objects we keep alive, so a frame is only shown once it
      // has fully arrived (assigning img.src every tick cancels the previous in-flight request,
      // which starves playback on a slow link). Playback waits for the buffer instead.
      var PARALLEL = 4, BUFFER = 8, LOOKAHEAD = 40, FRAME_MS = 150;
      var HOLD_MS = FRAME_MS / 1.5;   // held arrow / swipe: 50% faster than the timelapse
      var IDLE_AHEAD = 16, IDLE_BEHIND = 12;   // frames warmed while not playing
      var cache = {};
      var inflight = 0;
      var behindInflight = 0;   // the slow, one-at-a-time stream
      var lists = {};           // date -> {frames, at} | {loading} | {failedAt}
      var LIST_TTL_MS = 5 * 60 * 1000;   // the newest day still gains frames
      var loadSeq = 0;

      function ready(i) {
        var e = cache[frames[i]];
        return !!(e && e.done);
      }

      function request(src, behind) {
        if (cache[src]) {
          return;
        }
        var e = cache[src] = {img: new Image(), done: false, bad: false};
        if (behind) { behindInflight++; } else { inflight++; }
        var fin = function() {
          e.done = true;
          if (behind) { behindInflight--; } else { inflight--; }
          kick();
        };
        e.img.onload = fin;
        e.img.onerror = function() { e.bad = true; fin(); };
        e.img.src = src;
      }

      function loadAhead(d, count) {
        var n = frames.length;
        for (var k = 1; k <= count && inflight < PARALLEL; k++) {
          request(frames[((idx + d * k) % n + n) % n]);
        }
      }

      function fetchList(date) {
        return fetch('cam_archive/' + date + '/frames.json', {cache: 'no-store'})
          .then(function(resp) { return resp.json(); })
          .then(function(data) {
            var list = (data.epochs || []).map(function(e) {
              return 'cam_archive/' + date + '/' + e + '.jpg';
            });
            lists[date] = {frames: list, at: Date.now()};
            return list;
          });
      }

      function freshList(date) {
        var l = lists[date];
        return l && l.frames && Date.now() - l.at < LIST_TTL_MS ? l.frames : null;
      }

      // The list if we have it; otherwise start fetching it and prefetch again once it arrives.
      function wantList(date) {
        var l = lists[date];
        if (freshList(date)) {
          return l.frames;
        }
        if (!l || !(l.loading || Date.now() - l.failedAt < LIST_TTL_MS)) {
          lists[date] = {loading: true};
          fetchList(date)
            .then(function() { prefetch(); })
            .catch(function() { lists[date] = {failedAt: Date.now()}; });
        }
        return null;
      }

      // The day stepDay(d) would move to.
      function neighbourDate(d) {
        var select = document.getElementById('cam_archive_date');
        var n = select.options.length;
        return n ? select.options[((select.selectedIndex - d) % n + n) % n].value : null;
      }

      // The frame the arrows would reach after 'off' steps, which may be in a neighbouring day.
      function srcAt(off) {
        var i = idx + off, n = frames.length;
        if (i >= 0 && i < n) {
          return frames[i];
        }
        var date = neighbourDate(i < 0 ? -1 : 1);
        var list = date && wantList(date);
        return (list && list[i < 0 ? list.length + i : i - n]) || null;
      }

      // Drop cached images except the shown day and its two neighbours.
      function prune(date) {
        var keep = [date, neighbourDate(-1), neighbourDate(1)];
        Object.keys(cache).forEach(function(src) {
          if (keep.indexOf(src.split('/')[1]) < 0) {
            delete cache[src];
          }
        });
      }

      // While paused, warm the frames on both sides of the current one. "Ahead" is the direction
      // last browsed (forward until the user steps back) and goes first, several at a time;
      // "behind" starts only once all of those are requested, and loads one at a time.
      // Unlike playback, which loops one day, this continues into the neighbouring days.
      function prefetch() {
        if (!frames.length) {
          return;
        }
        if (playing) {
          loadAhead(1, LOOKAHEAD);
          return;
        }
        if (document.hidden) {
          return;
        }
        var k, src;
        for (k = 1; k <= IDLE_AHEAD; k++) {
          src = srcAt(dir * k);
          if (!src || cache[src]) {
            continue;
          }
          if (inflight >= PARALLEL) {
            return;
          }
          request(src);
        }
        for (k = 1; k <= IDLE_BEHIND && !behindInflight; k++) {
          src = srcAt(-dir * k);
          if (src) {
            request(src, true);
          }
        }
      }

      function aheadReady(limit) {
        var n = frames.length, c = 0;
        while (c < limit && ready((idx + 1 + c) % n)) {
          c++;
        }
        return c;
      }

      function kick() {
        if (!frames.length) {
          return;
        }
        if (playing) {
          loadAhead(1, LOOKAHEAD);
          if (!timer) {
            playTick();
          }
        } else {
          flush();
          prefetch();
        }
      }

      function playTick() {
        timer = null;
        if (!playing) {
          return;
        }
        var n = frames.length;
        var next = (idx + 1) % n;
        var need = Math.min(BUFFER, n - 1);
        if (buffering ? aheadReady(need) < need : !ready(next)) {
          // Out of buffered frames: wait until a few are ready so playback doesn't stutter.
          buffering = true;
          captionEl.innerHTML = 'Buffering timelapse&hellip; ' + aheadReady(need) + '/' + need +
                                '<br/>click photo to freeze';
          loadAhead(1, LOOKAHEAD);
          return;
        }
        if (buffering) {
          buffering = false;
          captionEl.innerHTML = 'Playing timelapse<br/>click photo to freeze';
        }
        idx = next;
        if (!cache[frames[next]].bad) {
          photo.src = frames[next];
        }
        loadAhead(1, LOOKAHEAD);
        timer = setTimeout(playTick, FRAME_MS);
      }

      function stopPlaying() {
        playing = false;
        buffering = false;
        clearTimeout(timer);
        timer = null;
      }

      // Show the browse target once its image has arrived; until then the previous photo stays.
      function flush() {
        if (want === null || !ready(want)) {
          return;
        }
        var i = want;
        want = null;
        if (!cache[frames[i]].bad) {
          photo.src = frames[i];
        }
        if (i === idx) {
          captionEl.innerHTML = frameCaption();
        }
      }

      function go(i) {
        idx = i;
        want = i;
        captionEl.innerHTML = frameCaption();
        flush();
        // Brief settle delay so a held arrow key doesn't request every frame it passes over.
        clearTimeout(settle);
        settle = setTimeout(function() {
          if (frames.length) {
            request(frames[idx]);
            prefetch();
          }
        }, 60);
      }

      function setStatic(src, caption) {
        document.getElementById('cam_archive_photo').src = src;
        document.getElementById('cam_archive_caption').innerHTML = caption;
      }

      // dir: 0 = user picked the day (show its first frame); 1 / -1 = arrived by stepping
      // forward / backward from a neighbouring day (land on its first / last frame).
      function loadDate(date, arrive) {
        arrive = arrive || 0;
        stopPlaying();
        clearTimeout(settle);
        want = null;
        frames = [];
        idx = 0;
        var seq = ++loadSeq;
        function show(list) {
          if (seq !== loadSeq) {
            return;   // another day was picked meanwhile
          }
          frames = list;
          prune(date);
          if (!frames.length) {
            if (arrive) {
              stepDay(arrive);   // skip an empty day
            } else {
              setStatic('', 'No frames archived for ' + date);
            }
          } else if (arrive) {
            dir = arrive;
            go(arrive > 0 ? 0 : frames.length - 1);
          } else {
            setStatic(frames[0], frames.length + ' frames on ' + date + '<br/>click photo to play');
            dir = 1;
            prefetch();
          }
        }

        // Arriving by arrow or swipe, a prefetched list means no wait at the day boundary.
        var prefetched = arrive && freshList(date);
        if (prefetched) {
          show(prefetched);
          return;
        }
        if (arrive) {
          // Keep the current photo on screen while the neighbouring day loads.
          document.getElementById('cam_archive_caption').innerHTML = 'Loading ' + date + '&hellip;';
        } else {
          setStatic('', 'Loading&hellip;');
        }
        fetchList(date)
          .then(show)
          .catch(function() {
            if (seq === loadSeq) {
              setStatic('', 'Could not load frames for ' + date);
            }
          });
      }

      // Move to the next (dir = 1, newer) or previous (dir = -1, older) archived day,
      // wrapping around at the ends of the archive. The date list is newest first.
      function stepDay(d) {
        var select = document.getElementById('cam_archive_date');
        var n = select.options.length;
        if (n < 1) {
          return;
        }
        select.selectedIndex = ((select.selectedIndex - d) % n + n) % n;
        loadDate(select.value, d);
      }

      function frameCaption() {
        return new Date(parseInt(frames[idx].split('/').pop(), 10) * 1000).toLocaleString() +
               ' (' + (idx + 1) + '/' + frames.length + ')<br/>' +
               (ready(idx) ? '&larr; &rarr; to browse, click photo to play' : 'loading&hellip;');
      }

      window.camArchiveToggle = function() {
        if (playing) {
          // Freeze on the currently displayed frame.
          stopPlaying();
          captionEl.innerHTML = frameCaption();
          prefetch();
          return;
        }
        if (!frames.length) {
          return;
        }
        clearTimeout(settle);
        want = null;
        dir = 1;
        playing = true;
        buffering = true;
        loadAhead(1, LOOKAHEAD);
        playTick();
      };

      document.addEventListener('keydown', function(e) {
        if (e.key !== 'Escape' || !frames.length) {
          return;
        }
        // Return to the day's first frame, whether playing or browsing.
        stopPlaying();
        clearTimeout(settle);
        want = null;
        idx = 0;
        setStatic(frames[0], frames.length + ' frames on ' + document.getElementById('cam_archive_date').value + '<br/>click photo to play');
        dir = 1;
        prefetch();
      });

      var lastStep = 0;
      function step(delta, repeat) {
        var next = idx + delta;
        if (playing || !frames.length) {
          return;
        }
        // A held key or swipe steps at most 50% faster than the timelapse, and not until the
        // previous frame is on screen. Separate presses are not limited.
        if (repeat && (want !== null || Date.now() - lastStep < HOLD_MS - 10)) {
          return;
        }
        lastStep = Date.now();
        if (next < 0 || next >= frames.length) {
          stepDay(delta);
          return;
        }
        dir = delta < 0 ? -1 : 1;
        go(next);
      }

      document.addEventListener('keydown', function(e) {
        if (playing || !frames.length || e.altKey || e.ctrlKey || e.metaKey || e.shiftKey) {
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
        window.camArchiveToggle();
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
      var swipeImg = document.getElementById('cam_archive_photo');
      swipeImg.style.touchAction = 'pan-y';
      swipeImg.addEventListener('touchstart', function(e) {
        swipeStop();
        if (e.touches.length === 1) {
          swipeX = e.touches[0].clientX;
          swipeY = e.touches[0].clientY;
        }
      }, {passive: true});
      swipeImg.addEventListener('touchmove', function(e) {
        if (swipeX === null || swipeDir || playing) { return; }
        var dx = e.touches[0].clientX - swipeX;
        var dy = e.touches[0].clientY - swipeY;
        if (Math.abs(dx) >= 40 && Math.abs(dx) > 1.5 * Math.abs(dy)) {
          swipeDir = dx < 0 ? 1 : -1;
          step(swipeDir);
          repeatDelay = setTimeout(function() {
            repeatTimer = setInterval(function() { step(swipeDir, true); }, HOLD_MS);
          }, 500);
        }
      }, {passive: true});
      swipeImg.addEventListener('touchend', swipeStop);
      swipeImg.addEventListener('touchcancel', swipeStop);

      document.addEventListener('visibilitychange', prefetch);

      var select = document.getElementById('cam_archive_date');
      select.addEventListener('change', function() {
        loadDate(select.value);
      });

      fetch('cam_archive/index.json', {cache: 'no-store'})
        .then(function(resp) { return resp.json(); })
        .then(function(data) {
          var dates = data.dates || [];
          if (!dates.length) {
            setStatic('', 'No archived days yet');
            return;
          }
          dates.forEach(function(date) {
            var opt = document.createElement('option');
            opt.value = date;
            opt.textContent = date;
            select.appendChild(opt);
          });
          loadDate(dates[0]);
        })
        .catch(function() {
          setStatic('', 'Could not load archive index');
        });
    })();
    </script>
  </div>
</div>
