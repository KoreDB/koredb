import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { after, before, test } from "node:test";
import { chromium } from "playwright-core";

const server = createServer(async ({ url }, res) => {
  if (url.startsWith("/multithreaded/")) {
    res.setHeader("Cross-Origin-Opener-Policy", "same-origin");
    res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
  }
  if (url === "/" || url === "/multithreaded/") {
    res.setHeader("Content-Type", "text/html");
    return res.end("<!doctype html>");
  }
  if (/^\/(multithreaded\/)?((sync\/)?index|koredb_wasm_worker)\.js$/.test(url)) {
    try {
      const source = await readFile("package" + url);
      res.setHeader("Content-Type", "text/javascript");
      return res.end(source);
    } catch {
      // A missing bundle should fail the import.
    }
  }
  res.writeHead(404).end();
});

let browser;
before(async () => {
  await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
  browser = await chromium.launch({ channel: "chrome" });
});
after(async () => {
  await browser?.close();
  server.close();
});

for (const base of ["/", "/multithreaded/"]) {
  for (const entry of ["index.js", "sync/index.js"]) {
    test(base + entry, { timeout: 60000 }, async (t) => {
      const page = await browser.newPage();
      t.after(() => page.close());
      await page.goto("http://127.0.0.1:" + server.address().port + base);
      const answer = await page.evaluate(async (entry) => {
        const { default: koredb } = await import("./" + entry);
        await koredb.init();
        const db = new koredb.Database(":memory:", 64 * 1024 * 1024, 2);
        const conn = new koredb.Connection(db);
        const result = await conn.query("RETURN 42 AS answer");
        const rows = await result.getAllObjects();
        await result.close();
        await conn.close();
        await db.close();
        await koredb.close?.();
        return Number(rows[0].answer);
      }, entry);
      assert.equal(answer, 42);
    });
  }
}

test("IDBFS example persists relationships across page loads", { timeout: 90000 }, async (t) => {
  const page = await browser.newPage();
  t.after(() => page.close());
  const html = await readFile("examples/browser_persistent/public/index.html", "utf8");
  const origin = "http://127.0.0.1:" + server.address().port;
  for (const expected of ["Database persisted to IDBFS.", "User Adam follows"]) {
    await page.goto(origin);
    await page.setContent(html);
    await page.getByText("IDBFS unmounted.", { exact: false }).waitFor({ timeout: 40000 });
    assert.ok((await page.locator("#output").innerText()).includes(expected));
  }
});
