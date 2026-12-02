// Shared frame for the export mockups: the dimmed app behind a sheet, and a text-size check.
// ?check=1 writes the smallest computed font size of any visible text into <html data-min-font>, and
// the offending elements into data-small (the render tool reads them; every page must report >= 14).
(function () {
  const MARK = '<svg class="mark" viewBox="0 0 32 20" aria-hidden="true"><path d="M1 10C6 0 10 0 16 10S26 20 31 10M1 10C6 20 10 20 16 10S26 0 31 10" fill="none" stroke="currentColor" stroke-width="2.4"/><path d="M6 4.6v10.8M11 3.4v13.2M21 3.4v13.2M26 4.6v10.8" stroke="currentColor" stroke-width="1.4"/></svg>';
  window.EX = {
    behind: () => `<div class="behind" aria-hidden="true"><div class="top">${MARK}Sonic Vault</div><div></div><div></div><div></div><div></div></div><div class="scrim"></div>`,
    mark: MARK,
    check: () => {
      let min = 1e9; const small = [];
      document.querySelectorAll("body *").forEach((el) => {
        const own = [...el.childNodes].some((n) => n.nodeType === 3 && n.textContent.trim());
        if (! own) return;
        const r = el.getBoundingClientRect();
        if (r.width === 0 || r.height === 0 || el.closest("[aria-hidden=true]")) return;
        const px = parseFloat(getComputedStyle(el).fontSize);
        min = Math.min(min, px);
        if (px < 14) small.push(el.tagName + ":" + el.textContent.trim().slice(0, 30) + "@" + px);
      });
      document.documentElement.dataset.minFont = String(min);
      document.documentElement.dataset.small = small.join(" | ");
    },
  };
  window.addEventListener("load", () => {
    const b = document.getElementById("behind");
    if (b) b.outerHTML = EX.behind();
    document.fonts.ready.then(() => { EX.check(); document.documentElement.dataset.ready = "1"; });
  });
})();
