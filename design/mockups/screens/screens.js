/* Theme selection for the secondary screens: ?theme=<concept> (default: session). Adds a small switcher unless ?shot=1. */
(function () {
  const THEMES = ["session", "modular", "wavetable", "foundry", "rack", "ledger", "obsidian", "spectrum"];
  const q = new URLSearchParams(location.search);
  const t = THEMES.includes(q.get("theme")) ? q.get("theme") : "session";
  document.documentElement.dataset.theme = t;
  if (q.get("shot") === "1") document.documentElement.classList.add("shot");
  window.addEventListener("DOMContentLoaded", () => {
    const bar = document.createElement("nav");
    bar.className = "themes"; bar.setAttribute("aria-label", "Palette");
    bar.innerHTML = THEMES.map((n, i) => `<a href="?theme=${n}" class="${n === t ? "on" : ""}" title="Concept ${i + 1}">${i + 1} ${n}</a>`).join("");
    document.body.appendChild(bar);
  });
  window.SV_MARK = '<svg class="mark" viewBox="0 0 32 20" aria-hidden="true"><path d="M1 10C6 0 10 0 16 10S26 20 31 10M1 10C6 20 10 20 16 10S26 0 31 10" fill="none" stroke="currentColor" stroke-width="2.4"/><path d="M6 4.6v10.8M11 3.4v13.2M21 3.4v13.2M26 4.6v10.8" stroke="currentColor" stroke-width="1.4"/></svg>';
})();
