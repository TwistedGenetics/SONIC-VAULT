/* Sonic Vault - sample editor mockups (Stream C, D-31): drawing helpers shared by variants A, B and C.
   Draws from window.SVED (src/editor-data.js, written by tools/gen_editor_data.py): per-channel min/max
   envelopes of synthesised audio, slice frames found in that audio, raw samples for the sample-level views.
   Deterministic: no randomness, no clock. Colours are read from the CSS custom properties. */
(function () {
  "use strict";
  const D = window.SVED;
  const SVE = (window.SVE = { data: D });
  const cache = {};

  // ------------------------------------------------------------------ data
  function env(key) {
    if (cache[key]) return cache[key];
    cache[key] = D[key].env.map((b64) => {
      const bin = atob(b64), u8 = new Uint8Array(bin.length);
      for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i);
      return new Int16Array(u8.buffer);
    });
    return cache[key];
  }
  // [min, max] of a channel (or both when ch < 0) over source frames [a, b)
  function span(key, ch, a, b) {
    const s = D[key], C = s.columns, n = s.frames, e = env(key);
    let c0 = Math.max(0, Math.floor((a / n) * C)), c1 = Math.min(C, Math.max(c0 + 1, Math.ceil((b / n) * C)));
    let lo = 0, hi = 0;
    const chans = ch < 0 ? [0, 1] : [ch];
    for (const c of chans) {
      const v = e[c];
      for (let k = c0; k < c1; k++) { if (v[2 * k] < lo) lo = v[2 * k]; if (v[2 * k + 1] > hi) hi = v[2 * k + 1]; }
    }
    return [lo / 32767, hi / 32767];
  }
  SVE.span = span;

  // ------------------------------------------------------------------ formatting
  SVE.int = (n) => Math.round(n).toLocaleString("en-GB");
  SVE.sec = (frames, rate) => (frames / (rate || 44100)).toFixed(3) + " s";
  SVE.ms = (frames, rate) => Math.round((frames / (rate || 44100)) * 1000) + " ms";
  SVE.clock = (frames, rate) => {
    const t = frames / (rate || 44100), m = Math.floor(t / 60), s = t - m * 60;
    return m + ":" + (s < 10 ? "0" : "") + s.toFixed(3);
  };
  // bar.beat.sixteenth (1-based) of a position in frames at a tempo
  SVE.bbs = (frames, bpm, rate) => {
    const six = Math.floor((frames / (rate || 44100)) * (bpm / 60) * 4 + 1e-9);
    return Math.floor(six / 16) + 1 + "." + (Math.floor(six / 4) % 4 + 1) + "." + (six % 4 + 1);
  };
  const NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
  // D-12: C3 = MIDI 60 by default (display only; MIDI numbers are what is stored)
  SVE.note = (m, conv) => NOTES[((m % 12) + 12) % 12] + (Math.floor(m / 12) - (conv === "C4" ? 1 : 2));
  SVE.pct = (f, from, to) => (((f - from) / (to - from)) * 100).toFixed(4) + "%";

  function css(el, name, fb) { const v = getComputedStyle(el).getPropertyValue(name).trim(); return v || fb; }
  function fit(cv) {
    const dpr = Math.max(1, window.devicePixelRatio || 1);
    const w = cv.clientWidth, h = cv.clientHeight;
    cv.width = Math.round(w * dpr); cv.height = Math.round(h * dpr);
    const g = cv.getContext("2d");
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { g, w, h, dpr };
  }

  // ------------------------------------------------------------------ main waveform
  // o: key, from, to, lanes ([0, 1] stereo, [-1] mid/both), region [a,b], loop [a,b], fadeIn [a,b], fadeOut [a,b],
  //    slices [frames], sliceEnd, sel (index of the selected slice), shade (alternate slice tint), playhead, grid (true),
  //    selColour (draw the selected slice's waveform in the accent), vzoom
  SVE.wave = function (cv, o) {
    const { g, w, h, dpr } = fit(cv);
    const s = D[o.key], from = o.from, to = o.to, X = (f) => ((f - from) / (to - from)) * w;
    const ink = css(cv, "--wave-ov", "#DDE3EC"), sel = css(cv, "--sel", "#33B9A9"), amber = css(cv, "--amber", "#F2AE45");
    const coral = css(cv, "--coral", "#F2806F"), dimWave = "#6E7682";
    const lanes = o.lanes || [0, 1], lh = h / lanes.length, vz = o.vzoom || 1;
    const slices = o.slices || [], sEnd = o.sliceEnd || (o.region ? o.region[1] : to);
    // beat and bar grid at the source tempo
    if (o.grid !== false) {
      const beat = (60 / s.bpm) * s.rate;
      for (let b = Math.ceil(from / beat); b * beat < to; b++) {
        g.fillStyle = b % 4 === 0 ? "rgba(255,255,255,.16)" : "rgba(255,255,255,.06)";
        g.fillRect(Math.round(X(b * beat)), 0, 1, h);
      }
    }
    // slice shading
    slices.forEach((a, i) => {
      const b = i + 1 < slices.length ? slices[i + 1] : sEnd;
      if (i === o.sel) { g.fillStyle = "rgba(51,185,169,.22)"; g.fillRect(X(a), 0, X(b) - X(a), h); }
      else if (o.shade && i % 2 === 1) { g.fillStyle = "rgba(255,255,255,.035)"; g.fillRect(X(a), 0, X(b) - X(a), h); }
    });
    // lanes
    const px = 1 / dpr, cols = Math.round(w * dpr);
    lanes.forEach((ch, li) => {
      const cy = li * lh + lh / 2, amp = (lh / 2 - 6) * vz;
      g.fillStyle = "rgba(255,255,255,.12)"; g.fillRect(0, Math.round(cy), w, 1);
      if (li > 0) { g.fillStyle = "rgba(255,255,255,.10)"; g.fillRect(0, Math.round(li * lh), w, 1); }
      for (let c = 0; c < cols; c++) {
        const a = from + ((to - from) * c) / cols, b = from + ((to - from) * (c + 1)) / cols;
        if (b <= 0 || a >= s.frames) continue;
        let [lo, hi] = span(o.key, ch, Math.max(0, a), Math.min(s.frames, b));
        const outside = o.region && (b <= o.region[0] || a >= o.region[1]);
        let colour = outside ? dimWave : ink;
        if (!outside && o.selColour && o.sel != null && slices.length) {
          const sa = slices[o.sel], sb = o.sel + 1 < slices.length ? slices[o.sel + 1] : sEnd;
          if (a >= sa && b <= sb) colour = sel;
        }
        g.fillStyle = colour;
        const y0 = cy - Math.min(1, hi) * amp, y1 = cy - Math.max(-1, lo) * amp;
        g.fillRect(c * px, y0, px, Math.max(px, y1 - y0));
      }
    });
    // outside the region: darken
    if (o.region) {
      g.fillStyle = "rgba(20,22,26,.55)";
      if (o.region[0] > from) g.fillRect(0, 0, X(o.region[0]), h);
      if (o.region[1] < to) g.fillRect(X(o.region[1]), 0, w - X(o.region[1]), h);
      g.fillStyle = css(cv, "--ink", "#F3F5F8");
      [o.region[0], o.region[1]].forEach((f) => { if (f >= from && f <= to) g.fillRect(Math.round(X(f)) - 1, 0, 2, h); });
    }
    // loop: amber band top and bottom plus a light tint
    if (o.loop) {
      const a = X(o.loop[0]), b = X(o.loop[1]);
      g.fillStyle = "rgba(242,174,69,.07)"; g.fillRect(a, 0, b - a, h);
      g.fillStyle = amber; g.fillRect(a, 0, b - a, 5); g.fillRect(a, h - 5, b - a, 5);
      g.fillRect(Math.round(a), 0, 2, h); g.fillRect(Math.round(b) - 2, 0, 2, h);
    }
    // fades: shaded wedge and the gain curve (equal power) per lane
    const fade = (rng, out) => {
      if (!rng) return;
      const a = X(rng[0]), b = X(rng[1]);
      lanes.forEach((_, li) => {
        const top = li * lh, bot = top + lh;
        g.beginPath();
        for (let k = 0; k <= 40; k++) {
          const t = k / 40, gain = out ? Math.cos((t * Math.PI) / 2) : Math.sin((t * Math.PI) / 2);
          const x = a + (b - a) * t, y = bot - (bot - top) * gain;
          k ? g.lineTo(x, y) : g.moveTo(x, y);
        }
        g.lineTo(b, top); g.lineTo(a, top);
        g.closePath(); g.fillStyle = "rgba(20,22,26,.45)"; g.fill();
        g.beginPath();
        for (let k = 0; k <= 40; k++) {
          const t = k / 40, gain = out ? Math.cos((t * Math.PI) / 2) : Math.sin((t * Math.PI) / 2);
          const x = a + (b - a) * t, y = bot - (bot - top) * gain;
          k ? g.lineTo(x, y) : g.moveTo(x, y);
        }
        g.strokeStyle = coral; g.lineWidth = 2; g.stroke();
      });
    };
    fade(o.fadeIn, false); fade(o.fadeOut, true);
    // slice lines
    slices.forEach((f, i) => {
      if (f < from || f > to) return;
      g.fillStyle = i === o.sel || i === o.sel + 1 ? sel : "rgba(243,245,248,.62)";
      g.fillRect(Math.round(X(f)) - (o.sliceLine || 1) / 2, 0, o.sliceLine || 1, h);
    });
    if (o.playhead != null) { g.fillStyle = amber; g.fillRect(Math.round(X(o.playhead)) - 1, 0, 2, h); }
  };

  // ------------------------------------------------------------------ overview strip (whole file)
  SVE.overview = function (cv, o) {
    const { g, w, h, dpr } = fit(cv);
    const s = D[o.key], X = (f) => (f / s.frames) * w;
    const ink = css(cv, "--wave-tile", "#B9C3D3"), sel = css(cv, "--sel", "#33B9A9");
    const cols = Math.round(w * dpr), px = 1 / dpr, cy = h / 2, amp = h / 2 - 3;
    g.fillStyle = "rgba(255,255,255,.10)"; g.fillRect(0, Math.round(cy), w, 1);
    for (let c = 0; c < cols; c++) {
      const a = (s.frames * c) / cols, b = (s.frames * (c + 1)) / cols;
      const [lo, hi] = span(o.key, -1, a, b);
      const inside = !o.region || (a >= o.region[0] && b <= o.region[1]);
      g.fillStyle = inside ? ink : "#6E7682";
      g.fillRect(c * px, cy - hi * amp, px, Math.max(px, (hi - lo) * amp));
    }
    if (o.slices) { g.fillStyle = "rgba(243,245,248,.55)"; o.slices.forEach((f) => g.fillRect(Math.round(X(f)), 0, 1, h)); }
    if (o.region) {
      g.strokeStyle = sel; g.lineWidth = 2;
      g.strokeRect(X(o.region[0]) + 1, 1, X(o.region[1]) - X(o.region[0]) - 2, h - 2);
    }
    if (o.view) {
      g.fillStyle = "rgba(20,22,26,.5)";
      g.fillRect(0, 0, X(o.view[0]), h); g.fillRect(X(o.view[1]), 0, w - X(o.view[1]), h);
      g.strokeStyle = css(cv, "--ink", "#F3F5F8"); g.lineWidth = 2;
      g.strokeRect(X(o.view[0]) + 1, 1, X(o.view[1]) - X(o.view[0]) - 2, h - 2);
    }
    if (o.playhead != null) { g.fillStyle = css(cv, "--amber", "#F2AE45"); g.fillRect(Math.round(X(o.playhead)) - 1, 0, 2, h); }
  };

  // ------------------------------------------------------------------ sample-level view (reads raw samples, one dot per frame)
  SVE.inset = function (cv, o) {
    const { g, w, h } = fit(cv);
    const ins = D[o.key].inset[String(o.slice)], n = ins.frames[0].length;
    const ink = css(cv, "--ink", "#F3F5F8"), sky = css(cv, "--sky", "#6BBBF3"), sel = css(cv, "--sel", "#33B9A9");
    const lanes = o.lanes || [0, 1], lh = o.overlay ? h : h / lanes.length, step = w / n;
    let peak = 1e-6;
    lanes.forEach((c) => ins.frames[c].forEach((v) => (peak = Math.max(peak, Math.abs(v)))));
    const k = o.scale || 0.86 / peak;
    lanes.forEach((c, li) => {
      const top = o.overlay ? 0 : li * lh, cy = top + lh / 2, amp = lh / 2 - 6;
      g.fillStyle = "rgba(255,255,255,.18)"; g.fillRect(0, Math.round(cy), w, 1);
      if (li && !o.overlay) { g.fillStyle = "rgba(255,255,255,.10)"; g.fillRect(0, Math.round(li * lh), w, 1); }
      const col = li ? sky : ink, ys = ins.frames[c].map((v) => cy - v * k * amp);
      g.strokeStyle = col; g.lineWidth = 1.6; g.beginPath();
      ys.forEach((y, i) => { const x = step * (i + 0.5); i ? g.lineTo(x, y) : g.moveTo(x, y); }); g.stroke();
      ys.forEach((y, i) => { g.fillStyle = col; g.beginPath(); g.arc(step * (i + 0.5), y, o.dot || 2.6, 0, 7); g.fill(); });
    });
    const mx = step * (ins.marker - ins.from); // the marker sits on the boundary before its frame
    g.fillStyle = sel; g.fillRect(Math.round(mx) - 1.5, 0, 3, h);
  };

  // ------------------------------------------------------------------ onset strength lane (break only)
  SVE.onsets = function (cv, o) {
    const { g, w, h } = fit(cv);
    const s = D[o.key], od = s.odf, X = (f) => ((f - o.from) / (o.to - o.from)) * w, top = o.max || 24;
    const Y = (v) => h - 3 - (Math.min(v, top) / top) * (h - 8);
    g.beginPath(); g.moveTo(0, h);
    od.values.forEach((v, i) => { const f = i * od.hop + od.win / 2; if (f >= o.from - od.hop && f <= o.to + od.hop) g.lineTo(X(f), Y(v)); });
    g.lineTo(w, h); g.closePath(); g.fillStyle = "rgba(107,187,243,.30)"; g.fill();
    g.beginPath(); let first = true;
    od.values.forEach((v, i) => { const f = i * od.hop + od.win / 2; if (f >= o.from - od.hop && f <= o.to + od.hop) { first ? g.moveTo(X(f), Y(v)) : g.lineTo(X(f), Y(v)); first = false; } });
    g.strokeStyle = css(cv, "--sky", "#6BBBF3"); g.lineWidth = 1.6; g.stroke();
    g.setLineDash([7, 5]); g.strokeStyle = css(cv, "--amber", "#F2AE45"); g.lineWidth = 2;
    g.beginPath(); g.moveTo(0, Y(od.threshold)); g.lineTo(w, Y(od.threshold)); g.stroke(); g.setLineDash([]);
    (o.slices || []).forEach((f) => { g.fillStyle = "rgba(243,245,248,.55)"; g.fillRect(Math.round(X(f)), 0, 1, h); });
  };

  // ------------------------------------------------------------------ overlays: markers placed by frame
  SVE.marks = function (el, from, to, items) {
    items.forEach((it) => {
      const m = document.createElement("span");
      m.className = "mk " + (it.cls || "");
      m.innerHTML = it.text;
      m.style.left = SVE.pct(it.f, from, to);
      if (it.top != null) m.style.top = it.top + "px";
      if (it.bottom != null) m.style.bottom = it.bottom + "px";
      m.style.transform = it.align === "right" ? "translateX(-100%)" : it.align === "left" ? "none" : "translateX(-50%)";
      if (it.dx) m.style.marginLeft = it.dx + "px";
      el.appendChild(m);
    });
  };

  // ------------------------------------------------------------------ ruler (bars and beats at the source tempo)
  SVE.ruler = function (el, key, from, to, opt) {
    const s = D[key], beat = (60 / s.bpm) * s.rate, every = (opt && opt.every) || 1;
    for (let b = Math.ceil(from / beat); b * beat < to; b++) {
      const f = b * beat, bar = Math.floor(b / 4) + 1, bt = (b % 4) + 1;
      if (bt !== 1 && b % every) continue;
      const sp = document.createElement("span");
      sp.style.left = SVE.pct(f, from, to);
      if (bt === 1) { sp.className = "bar"; sp.innerHTML = bar + (opt && opt.time === false ? "" : "<em>" + SVE.clock(f, s.rate) + "</em>"); }
      else sp.textContent = bar + "." + bt;
      el.appendChild(sp);
    }
  };

  // ------------------------------------------------------------------ keyboard with root, zone, slice keys and the C3/C4 display convention
  // o: from, to (MIDI), root, on [notes], zone [lo, hi], slices {start, count}, conv "C3" | "C4", labels: notes to label (default all C)
  SVE.keyboard = function (el, o) {
    el.classList.add("kb"); el.innerHTML = "";
    const black = (m) => [1, 3, 6, 8, 10].includes(((m % 12) + 12) % 12);
    const whites = []; for (let m = o.from; m <= o.to; m++) if (!black(m)) whites.push(m);
    const ww = 100 / whites.length, on = new Set(o.on || []);
    const isSlice = (m) => o.slices && m >= o.slices.start && m < o.slices.start + o.slices.count;
    const cls = (m) => (m === o.root ? " root" : "") + (on.has(m) ? " on" : "") + (isSlice(m) ? " slk" : "") +
      (o.zone && (m < o.zone[0] || m > o.zone[1]) ? " out" : "");
    whites.forEach((m, i) => {
      const k = document.createElement("div");
      k.className = "wk" + cls(m); k.style.left = i * ww + "%"; k.style.width = ww + "%";
      if (m % 12 === 0) { const s = document.createElement("span"); s.textContent = SVE.note(m, o.conv); k.appendChild(s); }
      el.appendChild(k);
    });
    for (let m = o.from; m <= o.to; m++) {
      if (!black(m)) continue;
      const lw = whites.indexOf(m - 1); if (lw < 0) continue;
      const k = document.createElement("div");
      k.className = "bk" + cls(m); k.style.left = (lw + 1) * ww - ww * 0.31 + "%"; k.style.width = ww * 0.62 + "%";
      el.appendChild(k);
    }
    if (o.slices) {
      // slice numbers in a strip above the keys, centred on each key
      for (let m = o.slices.start; m < o.slices.start + o.slices.count && m <= o.to; m++) {
        const n = document.createElement("i"); n.className = "knum" + (on.has(m) ? " on" : "");
        const lw = black(m) ? whites.indexOf(m - 1) + 1 : whites.indexOf(m) + 0.5;
        n.style.left = lw * ww + "%"; n.textContent = m - o.slices.start + 1;
        el.appendChild(n);
      }
    }
    if (o.zone && o.zoneBar !== false) {
      // a bar above the keys over the playable zone
      const zi = whites.findIndex((m) => m >= o.zone[0]), zj = whites.length - 1 - [...whites].reverse().findIndex((m) => m <= o.zone[1]);
      const z = document.createElement("div"); z.className = "kzone";
      z.style.left = zi * ww + "%"; z.style.width = (zj - zi + 1) * ww + "%";
      el.appendChild(z);
    }
    (o.tags || []).forEach((t) => {
      const idx = whites.indexOf(black(t.m) ? t.m - 1 : t.m);
      const b = document.createElement("b"); b.className = "kbtag"; b.textContent = t.text;
      b.style.left = (idx + (black(t.m) ? 1 : 0.5)) * ww + "%";
      if (t.colour) b.style.color = t.colour;
      el.appendChild(b);
    });
  };

  // ------------------------------------------------------------------ small slice waveform (pads, lists)
  SVE.mini = function (cv, key, a, b, colour) {
    const { g, w, h, dpr } = fit(cv);
    const cols = Math.round(w * dpr), px = 1 / dpr, cy = h / 2, amp = h / 2 - 1;
    g.fillStyle = colour || css(cv, "--wave-tile", "#B9C3D3");
    for (let c = 0; c < cols; c++) {
      const [lo, hi] = span(key, -1, a + ((b - a) * c) / cols, a + ((b - a) * (c + 1)) / cols);
      g.fillRect(c * px, cy - hi * amp, px, Math.max(px, (hi - lo) * amp));
    }
  };

  // ------------------------------------------------------------------ derived numbers used by the pages
  SVE.derive = function () {
    const out = {};
    ["break", "reese"].forEach((k) => {
      const s = D[k], [a, b] = s.region, len = b - a;
      out[k] = { len, start: a, end: b, slices: s.slices, ends: s.slices.slice(1).concat([b]) };
    });
    return out;
  };

  SVE.boot = function (fn) {
    const go = () => { fn(SVE); if (window.SV && SV.knobs) SV.knobs(); document.documentElement.dataset.ready = "1"; };
    if (document.fonts && document.fonts.ready) document.fonts.ready.then(() => requestAnimationFrame(go));
    else window.addEventListener("load", go);
  };
  SVE.MARK = '<svg class="mark" viewBox="0 0 32 20" aria-hidden="true"><path d="M1 10C6 0 10 0 16 10S26 20 31 10M1 10C6 20 10 20 16 10S26 0 31 10" fill="none" stroke="currentColor" stroke-width="2.4"/><path d="M6 4.6v10.8M11 3.4v13.2M21 3.4v13.2M26 4.6v10.8" stroke="currentColor" stroke-width="1.4"/></svg>';
  SVE.LOCK = '<svg class="ico" viewBox="0 0 24 24" aria-hidden="true"><rect x="5" y="11" width="14" height="9" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/></svg>';
})();
