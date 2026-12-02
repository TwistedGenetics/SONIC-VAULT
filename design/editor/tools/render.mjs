// Render the editor mockups to PNG at 1x (1680 x 1050) and 2x (3360 x 2100) with headless Chromium.
// Mockup tooling only (Stream C, D-31).
//
//   PLAYWRIGHT_BROWSERS_PATH=/opt/pw-browsers node design/editor/tools/render.mjs [variant ...]
//
// Uses Playwright 1.63 (the copy at /opt/npm-tools/node_modules/playwright, or PLAYWRIGHT_MODULE=<path>).
// Waits for html[data-ready="1"] (set after fonts load and every canvas is drawn), then saves
// design/editor/<variant>.png (1x) and design/editor/<variant>@2x.png (2x). It also prints a layout
// check: any element whose text is cut off (content wider or taller than its box with overflow hidden,
// or reaching outside a clipping container), any element that sticks out of the window, and text under
// 13.5 px. Ruler labels are exempt (the ruler clips its edge labels on purpose). The check is a help for review, not a guarantee.
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { createRequire } from "node:module";

const here = path.dirname(fileURLToPath(import.meta.url));
const dir = path.resolve(here, "..");
const require = createRequire(import.meta.url);
const { chromium } = require(process.env.PLAYWRIGHT_MODULE || "/opt/npm-tools/node_modules/playwright");
const all = ["variant-a-studio", "variant-b-modular", "variant-c-break"];
const names = process.argv.slice(2).length ? process.argv.slice(2) : all;

const browser = await chromium.launch();
for (const name of names) {
  for (const scale of [1, 2]) {
    const page = await browser.newPage({ viewport: { width: 1680, height: 1050 }, deviceScaleFactor: scale });
    const errors = [];
    page.on("pageerror", (e) => errors.push(String(e)));
    page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
    await page.goto(pathToFileURL(path.join(dir, name + ".html")).href);
    await page.waitForSelector('html[data-ready="1"]', { timeout: 30000 });
    const out = path.join(dir, name + (scale === 2 ? "@2x" : "") + ".png");
    await page.screenshot({ path: out, clip: { x: 0, y: 0, width: 1680, height: 1050 } });
    if (scale === 1) {
      const report = await page.evaluate(() => {
        const issues = [];
        const desc = (el) => (el.id ? "#" + el.id : el.className ? "." + String(el.className).trim().split(/\s+/).join(".") : el.tagName) + " “" + (el.textContent || "").trim().slice(0, 40) + "”";
        for (const el of document.querySelectorAll("body *")) {
          const cs = getComputedStyle(el);
          if (cs.display === "none" || el.tagName === "CANVAS" || el.closest("svg")) continue;
          const r = el.getBoundingClientRect();
          if (!r.width || !r.height) continue;
          const hasText = [...el.childNodes].some((n) => n.nodeType === 3 && n.textContent.trim());
          if (hasText && (cs.overflow !== "visible" || cs.textOverflow === "ellipsis") && (el.scrollWidth > el.clientWidth + 1 || el.scrollHeight > el.clientHeight + 2))
            issues.push("clipped text: " + desc(el) + ` (${el.scrollWidth}x${el.scrollHeight} in ${el.clientWidth}x${el.clientHeight})`);
          if (hasText && (r.right > 1681 || r.bottom > 1051)) issues.push("outside the window: " + desc(el));
          // text hidden by a clipping ancestor (for example a list pushed under the next card)
          if (hasText && !el.closest(".ruler")) {
            for (let a = el.parentElement; a && a !== document.body; a = a.parentElement) {
              const ac = getComputedStyle(a);
              if (ac.overflow === "visible") continue;
              const ar = a.getBoundingClientRect();
              if (r.bottom > ar.bottom + 1 || r.right > ar.right + 1 || r.top < ar.top - 1 || r.left < ar.left - 1) { issues.push("cut off by its container: " + desc(el)); break; }
            }
          }
          const fs = parseFloat(cs.fontSize);
          if (hasText && fs < 13.5 && !el.closest(".kb")) issues.push("small text " + fs + " px: " + desc(el));
        }
        return issues;
      });
      console.log(`${name}: ${report.length ? report.length + " layout notes" : "no clipped or out-of-window text"}`);
      report.forEach((l) => console.log("   " + l));
    }
    if (errors.length) console.log(`${name} @${scale}x page errors:\n   ` + errors.join("\n   "));
    await page.close();
  }
  console.log(`rendered ${name}.png and ${name}@2x.png`);
}
await browser.close();
