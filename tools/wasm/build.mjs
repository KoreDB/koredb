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

// CI builds the two object sets on separate runners and packages them together.
const variant = process.argv[2] ?? "all";
if (!["all", "single", "threaded"].includes(variant)) {
  throw new Error(`Unknown WASM build variant: ${variant}`);
}
execFileSync(process.execPath, ["clean.js"], { stdio: "inherit" });
if (variant !== "threaded") {
  build(true);
}
if (variant !== "single") {
  build(false);
  // WASM_NODEFS only changes the link flags. Reuse the pthread object files.
  build(false, true);
}
if (variant === "all") {
  await import("./package.mjs");
}
