// Run from a clean directory after installing the release tarball.
import assert from "node:assert/strict";
import { createRequire } from "node:module";
import koredb from "@koredb/koredb-wasm";

const require = createRequire(import.meta.url);
assert.equal(koredb, require("@koredb/koredb-wasm/nodejs"));
assert.equal(require("@koredb/koredb-wasm/sync"), require("@koredb/koredb-wasm/nodejs/sync"));
for (const prefix of ["", "multithreaded/"]) {
  require.resolve(`@koredb/koredb-wasm/${prefix}koredb_wasm_worker.js`);
}

const db = new koredb.Database(":memory:", 64 * 1024 * 1024, 2);
const conn = new koredb.Connection(db);
try {
  await Promise.all([koredb.init(), koredb.init(), conn.init()]);
  await conn.setQueryTimeout(10000);
  const result = await conn.query("RETURN 42 AS answer");
  assert.equal(Number((await result.getAllObjects())[0].answer), 42);
  await result.close();
} finally {
  await conn.close();
  await db.close();
  await koredb.close();
}
assert.ok(await koredb.getVersion());
await koredb.close();
