// Draws SVGs to PNGs with a transparent background (branding/make_icons.py):
//   node branding/render.js jobs.json   ([{ svg, size, out }, ...])
const fs = require('fs');
const { chromium } = require('playwright');

(async () => {
  const jobs = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
  const browser = await chromium.launch();
  const page = await browser.newPage({ deviceScaleFactor: 1 });
  for (const job of jobs) {
    const svg = fs.readFileSync(job.svg, 'utf8').replace('<svg ', `<svg width="${job.size}" height="${job.size}" `);
    await page.setViewportSize({ width: job.size, height: job.size });
    await page.setContent(`<!doctype html><style>html,body{margin:0;background:transparent}svg{display:block}</style>${svg}`);
    await page.screenshot({ path: job.out, omitBackground: true, clip: { x: 0, y: 0, width: job.size, height: job.size } });
  }
  await browser.close();
})();
