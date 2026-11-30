/* Sonic Vault mockups — shared content and drawing helpers.
   Everything here is deterministic (seeded) so screenshots are stable for visual-regression baselines.
   Colours come from CSS custom properties on the element or its ancestors, so each concept styles them. */
(function () {
  "use strict";
  const SV = (window.SV = {});

  // ------------------------------------------------------------------ deterministic PRNG
  function rng(seed) {
    let a = (seed * 2654435761) >>> 0;
    return function () {
      a = (a + 0x6d2b79f5) | 0;
      let t = Math.imul(a ^ (a >>> 15), 1 | a);
      t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
  }
  SV.rng = rng;

  // ------------------------------------------------------------------ representative library content
  // conf = classification confidence; src = where the category came from; bpmSrc 'name' = filename only (not meaningful)
  SV.samples = [
    { id: 1, name: "Dark_Jungle_Reese_Bass_F#_174", ext: "wav", cat: "Bass", sub: "Reese", root: "F#1", key: "", bpm: "", bpmName: 174, dur: "2.00 s", ms: 2000, fmt: "WAV 24-bit 44.1 kHz", ch: "Stereo", conf: 0.93, src: "AI + name", wave: "reese", seed: 11, pack: "TG Jungle Vol. 1", rating: 4, fav: true, chars: ["dark", "gritty", "analogue-style"], lufs: "−9.4", peak: "−0.8" },
    { id: 2, name: "Reese_Wide_Detuned_G_172", ext: "wav", cat: "Bass", sub: "Reese", root: "G1", key: "", bpm: "", bpmName: 172, dur: "3.10 s", ms: 3100, fmt: "WAV 24-bit 48 kHz", ch: "Stereo", conf: 0.88, src: "AI + name", wave: "reese", seed: 23, pack: "Rollers Essentials", rating: 3, fav: false, chars: ["dark", "wide"], lufs: "−10.1", peak: "−1.2" },
    { id: 3, name: "Reese_Hollow_Rolling_F#", ext: "aif", cat: "Bass", sub: "Reese", root: "F#1", key: "", bpm: "", dur: "4.25 s", ms: 4250, fmt: "AIFF 24-bit 44.1 kHz", ch: "Stereo", conf: 0.84, src: "AI", wave: "reese", seed: 31, pack: "Warehouse 93", rating: 0, fav: false, chars: ["dark", "hollow"], lufs: "−11.3", peak: "−2.0" },
    { id: 4, name: "Dread_Bass_Donk_G_172", ext: "wav", cat: "Bass", sub: "Distorted", root: "G1", key: "", bpm: "", bpmName: 172, dur: "0.95 s", ms: 950, fmt: "WAV 16-bit 44.1 kHz", ch: "Mono", conf: 0.71, src: "AI", wave: "donk", seed: 5, pack: "Dubplate Pressure", rating: 5, fav: true, chars: ["punchy", "distorted"], lufs: "−8.2", peak: "−0.1" },
    { id: 5, name: "Neuro_Growl_E_174", ext: "wav", cat: "Bass", sub: "Neuro", root: "E1", key: "", bpm: "", bpmName: 174, dur: "1.60 s", ms: 1600, fmt: "WAV 24-bit 44.1 kHz", ch: "Stereo", conf: 0.58, src: "AI (review)", wave: "growl", seed: 41, pack: "Warehouse 93", rating: 0, fav: false, chars: ["aggressive", "metallic"], lufs: "−7.9", peak: "0.0", review: true },
    { id: 6, name: "Sub_Bass_808_Long_A", ext: "wav", cat: "Bass", sub: "808 bass", root: "A1", key: "", bpm: "", dur: "3.20 s", ms: 3200, fmt: "WAV 24-bit 44.1 kHz", ch: "Mono", conf: 0.81, src: "AI + DSP", wave: "sub", seed: 3, pack: "TG Jungle Vol. 1", rating: 4, fav: false, chars: ["clean", "long"], lufs: "−12.0", peak: "−1.5" },
    { id: 7, name: "Acid_Bass_303_Squelch_C", ext: "wav", cat: "Bass", sub: "Acid", root: "C2", key: "", bpm: "", dur: "0.70 s", ms: 700, fmt: "WAV 24-bit 44.1 kHz", ch: "Mono", conf: 0.90, src: "AI + name", wave: "stab", seed: 77, pack: "Warehouse 93", rating: 3, fav: false, chars: ["bright", "rhythmic"], lufs: "−10.8", peak: "−1.0" },
    { id: 8, name: "Amen_Break_Chopped_170", ext: "wav", cat: "Loops", sub: "Breakbeat", root: "", key: "", bpm: "170", dur: "5.65 s", ms: 5650, fmt: "WAV 16-bit 44.1 kHz", ch: "Mono", conf: 0.97, src: "AI + DSP", wave: "break", seed: 8, pack: "Analogue Breaks Archive", rating: 5, fav: true, chars: ["rhythmic", "gritty"], lufs: "−11.0", peak: "−0.3" },
    { id: 9, name: "Think_Break_Dusty_136", ext: "wav", cat: "Loops", sub: "Breakbeat", root: "", key: "", bpm: "136", dur: "7.06 s", ms: 7060, fmt: "WAV 16-bit 44.1 kHz", ch: "Mono", conf: 0.95, src: "DSP + name", wave: "break", seed: 19, pack: "Analogue Breaks Archive", rating: 4, fav: false, chars: ["rhythmic", "lo-fi"], lufs: "−12.4", peak: "−0.9" },
    { id: 10, name: "909_Kick_Tuned_C", ext: "wav", cat: "Drums", sub: "909 kick", root: "C2", key: "", bpm: "", dur: "0.42 s", ms: 420, fmt: "WAV 24-bit 44.1 kHz", ch: "Mono", conf: 0.96, src: "AI + name", wave: "kick", seed: 2, pack: "TG Jungle Vol. 1", rating: 4, fav: false, chars: ["punchy", "short"], lufs: "−8.8", peak: "−0.5" },
    { id: 11, name: "Jungle_Snare_Crispy_07", ext: "wav", cat: "Drums", sub: "Jungle snare", root: "", key: "", bpm: "", dur: "0.21 s", ms: 210, fmt: "WAV 24-bit 44.1 kHz", ch: "Mono", conf: 0.90, src: "AI + name", wave: "snare", seed: 13, pack: "Dubplate Pressure", rating: 5, fav: true, chars: ["bright", "punchy"], lufs: "−9.9", peak: "−0.4" },
    { id: 12, name: "Closed_Hat_Shuffled_03", ext: "wav", cat: "Drums", sub: "Closed hi-hat", root: "", key: "", bpm: "", dur: "0.09 s", ms: 90, fmt: "WAV 24-bit 44.1 kHz", ch: "Stereo", conf: 0.94, src: "AI + name", wave: "hat", seed: 17, pack: "Rollers Essentials", rating: 3, fav: false, chars: ["bright", "short"], lufs: "−16.2", peak: "−3.1" },
    { id: 13, name: "Rave_Hoover_Stab_F", ext: "wav", cat: "Instruments", sub: "Stab", root: "F3", key: "", bpm: "", dur: "0.85 s", ms: 850, fmt: "WAV 24-bit 44.1 kHz", ch: "Stereo", conf: 0.86, src: "AI + name", wave: "stab", seed: 29, pack: "Warehouse 93", rating: 4, fav: false, chars: ["aggressive", "analogue-style"], lufs: "−9.1", peak: "−0.6" },
    { id: 14, name: "Rhodes_Chord_Dm9", ext: "wav", cat: "Instruments", sub: "Electric piano", root: "", key: "D minor", bpm: "", dur: "2.40 s", ms: 2400, fmt: "WAV 24-bit 48 kHz", ch: "Stereo", conf: 0.79, src: "AI", wave: "chord", seed: 37, pack: "Dubplate Pressure", rating: 3, fav: false, chars: ["warm", "tonal"], lufs: "−14.6", peak: "−2.8" },
    { id: 15, name: "Atmos_Pad_Warm_Am_90", ext: "wav", cat: "Instruments", sub: "Pad", root: "", key: "A minor", bpm: "90", dur: "10.7 s", ms: 10700, fmt: "WAV 24-bit 44.1 kHz", ch: "Stereo", conf: 0.83, src: "AI + name", wave: "pad", seed: 43, pack: "TG Jungle Vol. 1", rating: 5, fav: true, chars: ["atmospheric", "warm", "long"], lufs: "−18.5", peak: "−6.2" },
    { id: 16, name: "Ragga_Vox_Shout_01", ext: "wav", cat: "Vocals", sub: "Shout", root: "", key: "", bpm: "", dur: "1.10 s", ms: 1100, fmt: "WAV 24-bit 44.1 kHz", ch: "Mono", conf: 0.92, src: "AI + Apple SA", wave: "vocal", seed: 47, pack: "Dubplate Pressure", rating: 4, fav: false, chars: ["dry", "aggressive"], lufs: "−10.2", peak: "−0.7" },
    { id: 17, name: "Riser_Noise_8bar_174", ext: "wav", cat: "FX", sub: "Riser", root: "", key: "", bpm: "174", dur: "11.0 s", ms: 11000, fmt: "WAV 24-bit 44.1 kHz", ch: "Stereo", conf: 0.89, src: "AI + name", wave: "riser", seed: 53, pack: "Rollers Essentials", rating: 3, fav: false, chars: ["textural"], lufs: "−15.0", peak: "−1.9" },
    { id: 18, name: "Vinyl_Crackle_Texture", ext: "wav", cat: "FX", sub: "Texture", root: "", key: "", bpm: "", dur: "8.00 s", ms: 8000, fmt: "WAV 16-bit 44.1 kHz", ch: "Stereo", conf: 0.77, src: "AI", wave: "texture", seed: 59, pack: "Analogue Breaks Archive", rating: 2, fav: false, chars: ["lo-fi", "textural"], lufs: "−31.0", peak: "−9.5" },
    { id: 19, name: "Speed_Garage_Organ_Bass_G#_135", ext: "wav", cat: "Loops", sub: "Bass loop", root: "G#1", key: "G# minor", bpm: "135", dur: "3.56 s", ms: 3560, fmt: "WAV 24-bit 44.1 kHz", ch: "Mono", conf: 0.74, src: "AI + name", wave: "organbass", seed: 61, pack: "Warehouse 93", rating: 4, fav: false, chars: ["rhythmic", "warm"], lufs: "−9.6", peak: "−0.8" },
    { id: 20, name: "Ride_Cymbal_Acoustic_02", ext: "wav", cat: "Drums", sub: "Ride", root: "", key: "", bpm: "", dur: "2.80 s", ms: 2800, fmt: "WAV 24-bit 96 kHz", ch: "Stereo", conf: 0.93, src: "AI", wave: "ride", seed: 67, pack: "Analogue Breaks Archive", rating: 3, fav: false, chars: ["metallic", "acoustic"], lufs: "−19.8", peak: "−4.4" },
    { id: 21, name: "Kick_Bass_Layer_A", ext: "wav", cat: "Drums", sub: "Kick", root: "A1", key: "", bpm: "", dur: "0.62 s", ms: 620, fmt: "WAV 24-bit 44.1 kHz", ch: "Mono", conf: 0.52, src: "conflict: name says bass", wave: "kick", seed: 71, pack: "Rollers Essentials", rating: 0, fav: false, chars: ["punchy"], lufs: "−8.5", peak: "−0.2", review: true }
  ];
  SV.byId = (id) => SV.samples.find((s) => s.id === id);
  SV.pick = (ids) => ids.map(SV.byId);

  SV.sidebar = {
    libraries: [
      { name: "SAMPLES SSD", count: "214,388", state: "online" },
      { name: "Archive HDD", count: "96,120", state: "offline" },
      { name: "MacBook — Music", count: "12,004", state: "online" }
    ],
    projects: [
      { name: "Dark Jungle Track 001", kind: "song", tempo: 174, children: ["Kicks", "Snares", "Breaks", "Bass", "Atmospheres", "Vocals"] },
      { name: "Speed Garage Track 002", kind: "song", tempo: 135, children: ["Drums", "Bass", "Stabs", "Vocals"] }
    ],
    packs: [{ name: "Twisted Genetics Jungle Vol. 1", children: ["Kicks", "Snares", "Breakbeats", "Reese Bass", "Sub Bass", "FX"] }],
    smart: [
      { name: "Unprocessed 909 kicks", count: 212 },
      { name: "Bass in F#", count: 1384 },
      { name: "Breaks 165–180 BPM", count: 655 }
    ],
    system: [
      { name: "Favourites", count: "1,092" },
      { name: "Recently added", count: "2,315" },
      { name: "Recently played", count: "50" },
      { name: "Needs review", count: "312" },
      { name: "Unclassified", count: "1,204" },
      { name: "Duplicates", count: "88" },
      { name: "Missing files", count: "14" }
    ]
  };

  // ------------------------------------------------------------------ waveform synthesis (overview columns)
  // Returns { hi:[], lo:[], c:[] } with n columns; hi/lo in -1..1; c = spectral brightness 0..1 per column.
  const env = {
    kick: (t, r) => [Math.exp(-t * 7.5) * (t < 0.004 ? t / 0.004 : 1), 0.12 + 0.25 * Math.exp(-t * 40)],
    snare: (t, r) => [Math.min(1, Math.exp(-t * 16) * 1.05 + Math.exp(-t * 5) * 0.32 * (0.7 + 0.6 * r())), 0.62],
    hat: (t, r) => [Math.exp(-t * 9) * (0.7 + 0.5 * r()), 0.9],
    ride: (t, r) => [Math.exp(-t * 1.4) * (0.55 + 0.45 * r()) * 0.75, 0.86],
    reese: (t, r) => {
      const a = Math.min(1, t / 0.02), rel = t > 0.9 ? Math.max(0, (1 - t) / 0.1) : 1;
      return [a * rel * (0.72 + 0.2 * Math.sin(2 * Math.PI * 3.1 * t) + 0.06 * r()), 0.22 + 0.06 * Math.sin(2 * Math.PI * 3.1 * t)];
    },
    growl: (t, r) => {
      const a = Math.min(1, t / 0.01), rel = t > 0.85 ? Math.max(0, (1 - t) / 0.15) : 1;
      return [a * rel * (0.55 + 0.4 * Math.abs(Math.sin(2 * Math.PI * 7 * t)) + 0.08 * r()), 0.35 + 0.3 * Math.abs(Math.sin(2 * Math.PI * 7 * t))];
    },
    donk: (t, r) => [Math.exp(-t * 3.2) * (t < 0.01 ? t / 0.01 : 1) * (0.92 + 0.08 * r()), 0.3 + 0.3 * Math.exp(-t * 6)],
    sub: (t, r) => [(t < 0.01 ? t / 0.01 : 1) * Math.exp(-t * 1.1) * 0.95 * (t > 0.95 ? (1 - t) / 0.05 : 1), 0.06],
    stab: (t, r) => [(t < 0.005 ? t / 0.005 : 1) * (0.45 + 0.55 * Math.exp(-t * 6)) * (t > 0.7 ? Math.max(0, (1 - t) / 0.3) : 1) * (0.9 + 0.1 * r()), 0.55 * Math.exp(-t * 2) + 0.2],
    chord: (t, r) => [(t < 0.01 ? t / 0.01 : 1) * Math.exp(-t * 2.4) * (0.85 + 0.1 * r()), 0.4 * Math.exp(-t * 1.5) + 0.2],
    pad: (t, r) => [Math.pow(Math.sin(Math.PI * t), 0.8) * (0.55 + 0.12 * Math.sin(2 * Math.PI * 1.5 * t) + 0.05 * r()), 0.35 + 0.1 * Math.sin(2 * Math.PI * 0.7 * t)],
    vocal: (t, r) => {
      const syl = [[0.03, 0.22], [0.28, 0.52], [0.58, 0.95]];
      let v = 0;
      syl.forEach(([a, b], i) => { if (t >= a && t <= b) v = Math.sin(Math.PI * (t - a) / (b - a)) * (0.95 - i * 0.15); });
      return [v * (0.75 + 0.25 * r()), 0.45 + 0.25 * r()];
    },
    riser: (t, r) => [Math.pow(t, 1.6) * (0.75 + 0.25 * r()) * (t > 0.97 ? (1 - t) / 0.03 : 1), 0.25 + 0.7 * t],
    texture: (t, r) => [0.12 + 0.05 * r() + (r() > 0.985 ? 0.5 * r() : 0), 0.75],
    organbass: (t, r) => {
      const step = (t * 8) % 1;
      return [(step < 0.02 ? step / 0.02 : 1) * (0.35 + 0.55 * Math.exp(-step * 3)) * (0.92 + 0.08 * r()), 0.28];
    },
    break: (t, r, seed) => {
      // 2 bars of 16ths: K . . . S . . k . . K . S . . .  with ghosts and hats
      const steps = 32, pos = t * steps, i = Math.floor(pos), f = pos - i;
      const pat = "K.h.S.hkh.K.S.h.K.h.S.hkh.KhS.hh";
      const ch = pat[i % pat.length];
      let amp = 0.18 + 0.1 * r(), c = 0.75;
      if (ch === "K") { amp = Math.exp(-f * 3) * 0.95; c = 0.15 + 0.5 * f; }
      else if (ch === "S") { amp = Math.exp(-f * 2.2) * 0.9; c = 0.6; }
      else if (ch === "k") { amp = Math.exp(-f * 3.5) * 0.55; c = 0.2; }
      else if (ch === "h") { amp = Math.exp(-f * 6) * 0.38 + 0.08; c = 0.92; }
      else amp = Math.exp(-f * 4) * 0.25 + 0.06;
      return [Math.min(1, amp * (0.85 + 0.15 * r())), c];
    }
  };

  SV.wave = function (type, seed, n) {
    const r = rng(seed || 1), f = env[type] || env.reese;
    const hi = new Array(n), lo = new Array(n), c = new Array(n);
    for (let x = 0; x < n; x++) {
      const t = x / n;
      const [a, br] = f(t, r, seed);
      const jit = 0.92 + 0.08 * r();
      hi[x] = Math.max(0, Math.min(1, a * jit));
      lo[x] = -Math.max(0, Math.min(1, a * (0.86 + 0.14 * r())));
      c[x] = Math.max(0, Math.min(1, br + (r() - 0.5) * 0.08));
    }
    return { hi, lo, c };
  };

  // spectral colour: low = deep red, mid = amber/green, high = blue (readable on light and dark)
  const SPEC = [[0.0, [196, 40, 44]], [0.3, [226, 118, 20]], [0.5, [164, 160, 20]], [0.7, [34, 150, 110]], [1.0, [44, 92, 214]]];
  SV.specColour = function (v, alpha) {
    v = Math.max(0, Math.min(1, v));
    for (let i = 1; i < SPEC.length; i++) {
      if (v <= SPEC[i][0]) {
        const [p0, c0] = SPEC[i - 1], [p1, c1] = SPEC[i], k = (v - p0) / (p1 - p0);
        const col = c0.map((a, j) => Math.round(a + (c1[j] - a) * k));
        return `rgba(${col[0]},${col[1]},${col[2]},${alpha == null ? 1 : alpha})`;
      }
    }
    return "rgb(44,92,214)";
  };

  function cssVar(el, name, fallback) {
    const v = getComputedStyle(el).getPropertyValue(name).trim();
    return v || fallback;
  }

  function fitCanvas(cv) {
    const dpr = Math.max(1, window.devicePixelRatio || 1);
    const w = Math.max(1, Math.round(cv.clientWidth)), h = Math.max(1, Math.round(cv.clientHeight));
    cv.width = w * dpr; cv.height = h * dpr;
    const g = cv.getContext("2d");
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { g, w, h };
  }

  // opts (all optional, data-* attributes map to these): type, seed, style (mirror|top|bars|line|spectral),
  // playhead 0..1, sel "a,b", loop "a,b", fadein, fadeout (fractions), markers "a,b,c", lanes 1|2, grid (n), gain
  SV.drawWave = function (cv, o) {
    const { g, w, h } = fitCanvas(cv);
    const col = o.color || cssVar(cv, "--wave", "#333");
    const col2 = o.color2 || cssVar(cv, "--wave2", col);
    const mid = cssVar(cv, "--wave-mid", "rgba(128,128,128,.35)");
    const selc = cssVar(cv, "--wave-sel", "rgba(60,120,220,.18)");
    const playc = cssVar(cv, "--wave-play", "#e33");
    const loopc = cssVar(cv, "--wave-loop", "rgba(230,160,0,.25)");
    const gridc = cssVar(cv, "--wave-grid", "rgba(128,128,128,.18)");
    const fadec = cssVar(cv, "--wave-fade", "rgba(0,0,0,.5)");
    const style = o.style || "mirror", lanes = +(o.lanes || 1), gain = +(o.gain || 1);
    const n = Math.max(8, Math.floor(style === "bars" ? w / 4 : w));
    g.clearRect(0, 0, w, h);
    if (o.grid) {
      g.fillStyle = gridc;
      for (let i = 1; i < +o.grid; i++) g.fillRect(Math.round((w * i) / o.grid), 0, 1, h);
    }
    if (o.sel) { const [a, b] = String(o.sel).split(",").map(Number); g.fillStyle = selc; g.fillRect(a * w, 0, (b - a) * w, h); }
    if (o.loop) { const [a, b] = String(o.loop).split(",").map(Number); g.fillStyle = loopc; g.fillRect(a * w, 0, (b - a) * w, Math.max(4, h * 0.06)); g.fillRect(a * w, h - Math.max(4, h * 0.06), (b - a) * w, Math.max(4, h * 0.06)); }
    for (let lane = 0; lane < lanes; lane++) {
      const top = (h / lanes) * lane, lh = h / lanes, cy = top + (style === "top" ? lh * 0.96 : lh / 2);
      const amp = style === "top" ? lh * 0.92 : lh * 0.46;
      const d = SV.wave(o.type, (+o.seed || 1) + lane * 101, n);
      g.fillStyle = mid; g.fillRect(0, Math.round(top + lh / 2), w, 1);
      const fi = +(o.fadein || 0), fo = +(o.fadeout || 0);
      for (let x = 0; x < n; x++) {
        const t = x / n;
        let k = gain;
        if (fi && t < fi) k *= t / fi;
        if (fo && t > 1 - fo) k *= (1 - t) / fo;
        const hi = d.hi[x] * k, lo = d.lo[x] * k;
        const fill = style === "spectral" ? SV.specColour(d.c[x]) : o.played != null && t < +o.played ? col2 : col;
        g.fillStyle = fill;
        if (style === "bars") {
          const bw = w / n, bh = Math.max(1, (hi - lo) * amp);
          g.fillRect(x * bw + 0.5, cy - bh / 2, Math.max(1, bw - 1.5), bh);
        } else if (style === "top") {
          const bh = Math.max(1, hi * amp);
          g.fillRect((x * w) / n, cy - bh, Math.max(1, w / n), bh);
        } else if (style === "line") {
          g.fillRect((x * w) / n, cy - hi * amp, Math.max(1, w / n), Math.max(1.2, (hi - lo) * amp * 0.08 + 1));
          g.fillRect((x * w) / n, cy - lo * amp, Math.max(1, w / n), 1.2);
        } else {
          g.fillRect((x * w) / n, cy - hi * amp, Math.max(1, w / n + 0.3), Math.max(1, (hi - lo) * amp));
        }
      }
    }
    if (o.fadein || o.fadeout) {
      g.strokeStyle = fadec; g.lineWidth = 1.5; g.beginPath();
      if (+o.fadein) { g.moveTo(0, h); g.lineTo(+o.fadein * w, 0); }
      if (+o.fadeout) { g.moveTo((1 - o.fadeout) * w, 0); g.lineTo(w, h); }
      g.stroke();
    }
    if (o.markers) {
      g.fillStyle = cssVar(cv, "--wave-marker", playc);
      String(o.markers).split(",").map(Number).forEach((m) => g.fillRect(Math.round(m * w), 0, 1, h));
    }
    if (o.playhead != null && o.playhead !== "") {
      g.fillStyle = playc; g.fillRect(Math.round(+o.playhead * w) - 1, 0, 2, h);
    }
  };

  // small spectrum curve (log frequency 20 Hz – 20 kHz)
  const SPECTRA = {
    reese: (f) => -6 - 14 * Math.max(0, Math.log2(f / 120)) * 0.9 + 8 * Math.exp(-Math.pow(Math.log2(f / 55), 2) * 2),
    kick: (f) => -4 - 22 * Math.max(0, Math.log2(f / 80)) + 6 * Math.exp(-Math.pow(Math.log2(f / 52), 2) * 3),
    snare: (f) => -14 + 8 * Math.exp(-Math.pow(Math.log2(f / 200), 2)) - 3 * Math.abs(Math.log2(f / 3000)),
    hat: (f) => -40 + 30 * Math.exp(-Math.pow(Math.log2(f / 9000), 2) * 0.6),
    pad: (f) => -12 - 9 * Math.abs(Math.log2(f / 500)),
    break: (f) => -10 - 5 * Math.abs(Math.log2(f / 300)) + 4 * Math.exp(-Math.pow(Math.log2(f / 4000), 2))
  };
  SV.drawSpectrum = function (cv, o) {
    const { g, w, h } = fitCanvas(cv);
    const col = cssVar(cv, "--spec", "#3a7"), fill = cssVar(cv, "--spec-fill", "rgba(60,160,120,.18)"), grid = cssVar(cv, "--wave-grid", "rgba(128,128,128,.2)");
    const fn = SPECTRA[o.type] || SPECTRA.reese, r = rng(+o.seed || 9);
    g.clearRect(0, 0, w, h);
    g.fillStyle = grid;
    [100, 1000, 10000].forEach((f) => { const x = (Math.log10(f / 20) / 3) * w; g.fillRect(Math.round(x), 0, 1, h); });
    const pts = [];
    for (let x = 0; x <= w; x += 2) {
      const f = 20 * Math.pow(1000, x / w);
      const db = fn(f) + (r() - 0.5) * 2.2;
      pts.push([x, Math.min(h - 1, Math.max(2, (-db / 60) * h))]);
    }
    g.beginPath(); g.moveTo(0, h); pts.forEach(([x, y]) => g.lineTo(x, y)); g.lineTo(w, h); g.closePath(); g.fillStyle = fill; g.fill();
    g.beginPath(); pts.forEach(([x, y], i) => (i ? g.lineTo(x, y) : g.moveTo(x, y))); g.strokeStyle = col; g.lineWidth = 2; g.stroke();
  };

  // pitch track around a note with confidence shading
  SV.drawPitch = function (cv, o) {
    const { g, w, h } = fitCanvas(cv);
    const col = cssVar(cv, "--spec", "#36c"), grid = cssVar(cv, "--wave-grid", "rgba(128,128,128,.25)"), tgt = cssVar(cv, "--wave-play", "#e44");
    const r = rng(+o.seed || 4);
    g.clearRect(0, 0, w, h);
    g.fillStyle = grid; for (let i = 1; i < 4; i++) g.fillRect(0, Math.round((h * i) / 4), w, 1);
    g.fillStyle = tgt; g.fillRect(0, Math.round(h / 2), w, 2);
    g.beginPath();
    for (let x = 0; x < w; x += 2) {
      const t = x / w;
      const cents = -14 + 6 * Math.sin(2 * Math.PI * 1.3 * t) + (t < 0.05 ? 40 * (0.05 - t) * 20 : 0) + (r() - 0.5) * 2;
      const y = h / 2 - (cents / 100) * (h / 2);
      x ? g.lineTo(x, y) : g.moveTo(x, y);
    }
    g.strokeStyle = col; g.lineWidth = 2.2; g.stroke();
  };

  // ------------------------------------------------------------------ piano keyboard
  const NOTE = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
  SV.noteName = (m) => NOTE[m % 12] + (Math.floor(m / 12) - 1); // C4 = 60 convention
  SV.keyboard = function (el, o) {
    const from = o.from || 24, to = o.to || 84, root = o.root, on = new Set(o.on || []), range = o.range;
    el.classList.add("kb");
    el.innerHTML = "";
    const whites = [];
    for (let m = from; m <= to; m++) if (![1, 3, 6, 8, 10].includes(m % 12)) whites.push(m);
    const ww = 100 / whites.length;
    whites.forEach((m, i) => {
      const k = document.createElement("div");
      k.className = "wk" + (m === root ? " root" : "") + (on.has(m) ? " on" : "") + (range && (m < range[0] || m > range[1]) ? " out" : "");
      k.style.left = i * ww + "%"; k.style.width = ww + "%";
      if (m % 12 === 0 && o.labels !== false) { const s = document.createElement("span"); s.textContent = SV.noteName(m); k.appendChild(s); }
      if (m === root && o.rootLabel) { const s = document.createElement("b"); s.textContent = o.rootLabel; k.appendChild(s); }
      el.appendChild(k);
    });
    for (let m = from; m <= to; m++) {
      if (![1, 3, 6, 8, 10].includes(m % 12)) continue;
      const leftWhite = whites.indexOf(m - 1);
      if (leftWhite < 0) continue;
      const k = document.createElement("div");
      k.className = "bk" + (m === root ? " root" : "") + (on.has(m) ? " on" : "");
      k.style.left = (leftWhite + 1) * ww - ww * 0.31 + "%"; k.style.width = ww * 0.62 + "%";
      if (m === root && o.rootLabel) { const s = document.createElement("b"); s.textContent = o.rootLabel; k.appendChild(s); }
      el.appendChild(k);
    }
  };

  // ------------------------------------------------------------------ knobs (SVG arc)
  SV.knobs = function (root) {
    (root || document).querySelectorAll("i.knob").forEach((k) => {
      const v = +k.dataset.v, bip = k.dataset.bipolar === "1";
      const a0 = -135, a1 = 135, ang = a0 + (a1 - a0) * v, start = bip ? 0 : a0;
      const arc = (from, to, r) => {
        const p = (a) => [50 + r * Math.sin((a * Math.PI) / 180), 50 - r * Math.cos((a * Math.PI) / 180)];
        const [x0, y0] = p(from), [x1, y1] = p(to), large = Math.abs(to - from) > 180 ? 1 : 0, sweep = to > from ? 1 : 0;
        return `M${x0.toFixed(2)} ${y0.toFixed(2)} A${r} ${r} 0 ${large} ${sweep} ${x1.toFixed(2)} ${y1.toFixed(2)}`;
      };
      const [px, py] = [50 + 30 * Math.sin((ang * Math.PI) / 180), 50 - 30 * Math.cos((ang * Math.PI) / 180)];
      k.innerHTML = `<svg viewBox="0 0 100 100" aria-hidden="true"><path d="${arc(a0, a1, 42)}" class="k-track"/><path d="${arc(Math.min(start, ang), Math.max(start, ang), 42)}" class="k-val"/><circle cx="50" cy="50" r="30" class="k-cap"/><line x1="50" y1="50" x2="${px.toFixed(2)}" y2="${py.toFixed(2)}" class="k-ind"/></svg>`;
    });
  };

  // ------------------------------------------------------------------ boot: draw every canvas with data-* options
  SV.render = function () {
    document.querySelectorAll("canvas[data-wave]").forEach((cv) => {
      const d = cv.dataset;
      SV.drawWave(cv, { type: d.wave, seed: d.seed, style: d.style, playhead: d.playhead, sel: d.sel, loop: d.loop, fadein: d.fadein, fadeout: d.fadeout, markers: d.markers, lanes: d.lanes, grid: d.grid, gain: d.gain, played: d.played });
    });
    document.querySelectorAll("canvas[data-spectrum]").forEach((cv) => SV.drawSpectrum(cv, { type: cv.dataset.spectrum, seed: cv.dataset.seed }));
    document.querySelectorAll("canvas[data-pitch]").forEach((cv) => SV.drawPitch(cv, { seed: cv.dataset.seed }));
    SV.knobs();
  };
  SV.boot = function (fn) {
    const go = () => { if (fn) fn(SV); SV.render(); document.documentElement.dataset.ready = "1"; };
    if (document.fonts && document.fonts.ready) document.fonts.ready.then(() => requestAnimationFrame(go));
    else window.addEventListener("load", go);
  };
  SV.html = (s) => s.replace(/[&<>]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;" })[c]);
  SV.stars = (n) => "★★★★★".slice(0, n) + "☆☆☆☆☆".slice(0, 5 - n);
})();
