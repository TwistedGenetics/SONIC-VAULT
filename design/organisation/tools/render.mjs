// Renders every mockup page (NN-*.html) to png/NN-*.png at 1600 x 1000 with headless Chromium.
//   PLAYWRIGHT_BROWSERS_PATH=/opt/pw-browsers node design/organisation/tools/render.mjs [page-name ...]
// The pages are deterministic (no clock, seeded waveforms), so the images are stable.
import { readdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { createRequire } from "node:module";

const require = createRequire(import.meta.url);
const { chromium } = require(process.env.PLAYWRIGHT_MODULE || "/opt/npm-tools/node_modules/playwright");
const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const only = process.argv.slice(2);
const pages = readdirSync(root).filter((f) => /^\d\d-.*\.html$/.test(f)).filter((f) => !only.length || only.some((o) => f.startsWith(o)));
const browser = await chromium.launch();
const page = await browser.newPage({ viewport: { width: 1600, height: 1000 }, deviceScaleFactor: 1 });
for (const f of pages) {
  await page.goto(pathToFileURL(join(root, f)).href);
  await page.waitForFunction(() => document.documentElement.dataset.ready === "1", null, { timeout: 15000 });
  const out = join(root, "png", f.replace(/\.html$/, ".png"));
  await page.screenshot({ path: out });
  console.log("rendered", out);
}
await browser.close();
