/* Sonic Vault — organisation mockups: shared chrome (top bar, rail, sidebar tree, audition bar).
   Needs ../../mockups/shared/sv.js (waveforms, keyboard) and icons.js (generated from design/icons). */
(function () {
  "use strict";
  const ORG = (window.ORG = {});
  const T = { sel: "#33B9A9", amber: "#F2AE45", coral: "#F2806F", violet: "#A596F5", sky: "#6BBBF3", gold: "#D9C46A", ink3: "#A2A9B6" };
  ORG.T = T;
  ORG.catCol = { Bass: T.amber, Drums: T.sky, Loops: T.sel, Instruments: T.violet, Vocals: T.coral, FX: T.gold };

  ORG.icon = function (name, style) {
    const body = (window.ORG_ICONS || {})[name];
    if (!body) throw new Error("unknown icon " + name);
    return `<svg class="ic" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"${style ? ` style="${style}"` : ""} aria-hidden="true">${body}</svg>`;
  };
  const chevDown = '<svg class="ic" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" style="width:16px;height:16px"><path d="M6 9l6 6 6-6"/></svg>';
  const chevRight = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"><path d="M9 6l6 6-6 6"/></svg>';
  ORG.chevDown = chevDown;
  const MARK = '<svg viewBox="0 0 32 20" aria-hidden="true"><path d="M1 10C6 0 10 0 16 10S26 20 31 10M1 10C6 20 10 20 16 10S26 0 31 10" fill="none" stroke="currentColor" stroke-width="2.4"/><path d="M6 4.6v10.8M11 3.4v13.2M21 3.4v13.2M26 4.6v10.8" stroke="currentColor" stroke-width="1.4"/></svg>';
  ORG.mark = MARK;

  // ------------------------------------------------------------------ top bar and rail
  ORG.top = function (o = {}) {
    const tabs = ["Browse", "Collections", "Pack builder", "Review"].map((t) => `<span class="${t === (o.tab || "Browse") ? "on" : ""}">${t}</span>`).join("");
    const search = o.searchHtml || `<span class="ph">Search samples: names, categories, "breaks 165-180", "reese F#"</span>`;
    return `<header class="top"><div class="brand">${MARK}SONIC-VAULT</div><nav class="tabs">${tabs}</nav>
      <div class="search${o.searchFocus ? " focus" : ""}">${ORG.icon("ui.search", "color:var(--ink2)")}${search}</div>
      <div class="meta"><span>No MIDI device</span><span>Library up to date</span></div></header>`;
  };
  ORG.rail = function (on = 0) {
    const r = ["ui.libraries", "ui.folder", "ui.smart", "ui.favourites", "ui.duplicates", "ui.missing"];
    return `<nav class="rail" aria-label="Sections">${r.map((n, i) => `<span class="${i === on ? "on" : ""}">${ORG.icon(n, "width:22px;height:22px")}</span>`).join("")}</nav>`;
  };

  // ------------------------------------------------------------------ sidebar tree
  // Rows: { hd, open, add }  heading of a top-level group
  //       { l, d, ic | img | sw, c, n, tw: "open"|"closed", on, cls, badge, sub, style }
  ORG.tree = function (rows) {
    return `<div class="tree">${rows.map((r) => {
      if (r.ins != null) return `<div class="ins" style="top:${r.ins}px;left:${r.insLeft || 0}px"></div>`;
      if (r.hd) return `<div class="hd ${r.open === false ? "closed" : ""} ${r.cls || ""}">${r.hd}${r.extra || ""}<span class="chev">${r.open === false ? '<svg class="ic" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" style="width:16px;height:16px"><path d="M9 6l6 6-6 6"/></svg>' : chevDown}</span></div>`;
      const pad = 6 + (r.d || 0) * 18;
      const tw = r.tw ? `<span class="tw ${r.tw === "open" ? "open" : ""}">${chevRight}</span>` : `<span class="tw"></span>`;
      let mark = `<span class="slot"></span>`;
      if (r.ic) mark = ORG.icon(r.ic, `color:${r.c || "var(--ink2)"}`);
      else if (r.img) mark = `<img class="uic" src="${r.img}" alt="">`;
      else if (r.c) mark = `<span class="slot" style="display:grid;place-items:center"><span class="sw" style="background:${r.c};margin:0"></span></span>`;
      const badge = r.badge ? `<span class="badge">${r.badge}</span>` : "";
      const n = r.n != null ? `<span class="n"${r.badge ? ' style="margin-left:6px"' : ""}>${r.n}</span>` : "";
      return `<div class="row ${r.on ? "on" : ""} ${r.sub ? "sub" : ""} ${r.cls || ""}" style="padding-left:${pad}px;${r.style || ""}">${tw}${mark}<span class="lbl">${r.l}</span>${badge}${n}</div>`;
    }).join("")}</div>`;
  };

  // The sidebar used across the screens: groups, subgroups, nested folders, icons, colours, counts.
  ORG.standardTree = function (o = {}) {
    const on = "on" in o ? o.on : "Breaks";
    const mk = (l, extra) => Object.assign({ l, on: l === on }, extra);
    return [
      { l: "All Samples", d: 0, ic: "ui.libraries", n: "214,388" },
      { hd: "My projects", extra: "" },
      mk("Dark Jungle Track 001", { d: 0, tw: "open", ic: "ui.song-project", c: T.sel, n: 31 }),
      mk("Drums", { d: 1, tw: "open", ic: "category.drums", c: T.sky, n: 22 }),
      mk("Kicks", { d: 2, ic: "category.drums.kick", c: T.sky, n: 7 }),
      mk("Snares", { d: 2, ic: "category.drums.snare", c: T.sky, n: 9 }),
      mk("Breaks", { d: 2, ic: "category.loop", c: T.sel, n: 6 }),
      mk("Bass", { d: 1, tw: "open", ic: "category.bass", c: T.amber, n: 8 }),
      mk("Reese", { d: 2, n: 5 }),
      mk("Subs", { d: 2, ic: "category.bass.sub", c: T.amber, n: 3 }),
      mk("Atmospheres", { d: 1, img: "src/assets/user-record.png", n: 1 }),
      mk("Speed Garage Track 002", { d: 0, tw: "closed", ic: "ui.song-project", c: T.violet, n: 14 }),
      mk("Live sets", { d: 0, tw: "open", ic: "ui.group", c: T.ink3, sub: true }),
      mk("Rollers set", { d: 1, ic: "ui.collection", c: T.gold, n: 18 }),
      mk("Warm-up set", { d: 1, img: "src/assets/user-cassette.png", n: 12 }),
      { hd: "Sample pack projects" },
      mk("TG Jungle Vol. 1", { d: 0, tw: "closed", ic: "ui.pack-project", c: T.amber, n: 148 }),
      { hd: "Smart folders" },
      mk("Breaks 165–180 BPM", { d: 0, ic: "ui.smart", c: T.sky, n: 655 }),
      mk("Bass in F#", { d: 0, ic: "ui.smart", c: T.sky, n: "1,384" }),
      { hd: "Libraries", open: false },
    ];
  };

  // ------------------------------------------------------------------ browser list rows
  const kindIcon = { Loops: "category.loop", Bass: "category.bass", Drums: "category.drums", Instruments: "category.instrument", Vocals: "category.vocals", FX: "category.fx" };
  ORG.listRows = function (ids, o = {}) {
    return SV.pick(ids).map((s, i) => {
      const keyBpm = s.root || s.key || (s.bpm ? s.bpm + " BPM" : "—");
      const extra = (o.extra && o.extra[s.id]) || "";
      return `<tr class="${o.on === s.id ? "on" : ""} ${(o.ghost === s.id) ? "ghost" : ""}">${o.handles ? `<td class="hdl">${ORG.icon("ui.drag-handle")}</td><td class="num">${i + 1}</td>` : ""}
        <td class="ico" style="color:${ORG.catCol[s.cat]}">${ORG.icon(kindIcon[s.cat])}</td>
        <td>${SV.html(s.name)}.${s.ext}</td>
        <td><span class="cat" style="background:${ORG.catCol[s.cat]}">${s.sub}</span></td>
        <td>${keyBpm}</td><td>${s.dur}</td>${o.noRating ? "" : `<td class="r">${SV.stars(s.rating)}</td>`}<td>${extra}</td></tr>`;
    }).join("");
  };


  // The Browse screen's centre and inspector with the "Breaks" folder open (screens 01-03).
  ORG.breaksMain = function () {
    return `<main class="main" aria-label="Folder contents">
    <div class="gtool"><span class="crumb">My projects <i>›</i> Dark Jungle Track 001 <i>›</i> Drums <i>›</i> <b>Breaks</b></span>
      <span class="sortsel" style="margin-left:8px">Order: <b style="color:var(--ink)">Manual</b>${chevDown}</span>
      <div class="views"><span class="on">List</span><span>Compact</span><span>Waveforms</span><span>Grid</span><span>Cards</span></div></div>
    <table class="list"><thead><tr><th></th><th>#</th><th></th><th>Name</th><th>Category</th><th>Key / BPM</th><th>Length</th><th>Rating</th><th></th></tr></thead>
      <tbody>${ORG.listRows([8, 101, 102, 103, 9, 104], { on: 8, handles: true, extra: { 104: '<span class="tag off">' + ORG.icon("ui.missing", "width:14px;height:14px") + 'Archive HDD offline</span>' } })}</tbody></table>
    <div class="note" style="margin-top:14px">Drag rows to change the order. Drag from here or from any library into a folder in the sidebar to add a reference.</div>
  </main>`;
  };
  ORG.folderInspector = function () {
    return `<aside class="insp" aria-label="Inspector">
    <div class="itabs"><span class="on">Folder</span><span>Sample</span></div>
    <h2>${ORG.icon("category.loop", "color:" + T.sel + ";width:22px;height:22px")}Breaks</h2>
    <p class="sub">Folder in My projects › Dark Jungle Track 001 › Drums</p>
    <div class="box"><h4>Appearance</h4>
      <div class="kv"><span>Colour</span><span style="display:flex;align-items:center;gap:10px"><i class="sw-big" style="background:${T.sel}"></i>Teal</span>
        <span>Icon</span><span style="display:flex;align-items:center;gap:10px">${ORG.icon("category.loop", "width:24px;height:24px;color:" + T.sel)}Loops <span style="color:var(--ink3)">(built-in)</span></span></div></div>
    <div class="box"><h4>Contents</h4>
      <div class="kv"><span>Samples</span><span>6 originals, 0 virtual</span><span>Offline</span><span>1 (Archive HDD)</span><span>Order</span><span>Manual</span><span>Sub-folders</span><span>none</span></div></div>
    <div class="box"><h4>Description</h4><div class="note">Chopped and full breaks for the 174 version.</div></div>
    <div class="safe">${ORG.icon("ui.lock")}<span>Folders hold references. Moving, renaming, recolouring or deleting a folder never moves, renames or deletes your audio files.</span></div>
  </aside>`;
  };

  // ------------------------------------------------------------------ audition bar
  ORG.audition = function () {
    return `<section class="play" aria-label="Audition"><div class="tp"><span>▶</span><span>■</span><span>⟲</span><span class="tm">0.00 / 5.65 s</span></div>
      <div class="kbw"><div id="kb"></div></div><div class="midi"><b>MIDI in</b>No MIDI device</div></section>`;
  };


  // Extra generic samples for the organisation screens (names only; no pack names).
  ORG.extraSamples = function () {
    const add = [
      { id: 101, name: "Break_Rolling_Cut_172", ext: "wav", cat: "Loops", sub: "Breakbeat", root: "", key: "", bpm: "172", dur: "5.58 s", wave: "break", seed: 81, rating: 4 },
      { id: 102, name: "Break_Ghost_Snare_174", ext: "wav", cat: "Loops", sub: "Breakbeat", root: "", key: "", bpm: "174", dur: "2.76 s", wave: "break", seed: 83, rating: 3 },
      { id: 103, name: "Break_Dusty_Shuffle_168", ext: "aif", cat: "Loops", sub: "Breakbeat", root: "", key: "", bpm: "168", dur: "5.71 s", wave: "break", seed: 85, rating: 5 },
      { id: 104, name: "Break_Tight_Ride_170", ext: "wav", cat: "Loops", sub: "Breakbeat", root: "", key: "", bpm: "170", dur: "11.3 s", wave: "break", seed: 87, rating: 0 },
      { id: 105, name: "Reese_Rolling_Low_F#_174", ext: "wav", cat: "Bass", sub: "Reese", root: "F#1", key: "", bpm: "", dur: "3.40 s", wave: "reese", seed: 89, rating: 4 },
      { id: 106, name: "Reese_Sharp_Mid_F#", ext: "wav", cat: "Bass", sub: "Reese", root: "F#2", key: "", bpm: "", dur: "1.95 s", wave: "reese", seed: 91, rating: 3 },
    ];
    for (const a of add) if (!SV.byId(a.id)) SV.samples.push(a);
  };

  ORG.boot = function (fn) {
    ORG.extraSamples();
    SV.boot((sv) => {
      if (fn) fn(sv);
      const kb = document.getElementById("kb");
      if (kb) SV.keyboard(kb, { from: 36, to: 96 });
    });
  };
})();
