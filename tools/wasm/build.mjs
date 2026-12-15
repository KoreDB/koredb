import { execFileSync } from "node:child_process";
import os from "node:os";
import path from "node:path";

const threads = process.env.NUM_THREADS || os.availableParallelism();
function build(singleThreaded, nodeFS = false) {
  execFileSync("make", ["wasm", `NUM_THREADS=${threads}`,
    `SINGLE_THREADED=${singleThreaded}`, `WASM_NODEFS=${nodeFS}`], {
    cwd: path.resolve("../.."),
    stdio: "inherit",
  });
}

execFileSync(process.execPath, ["clean.js"], { stdio: "inherit" });
build(true);
build(false);
// WASM_NODEFS only changes the link flags. Reuse the pthread object files.
build(false, true);
await import("./package.mjs");
