import * as esbuild from "esbuild";
import { execFileSync } from "node:child_process";
import path from "node:path";
import fs from "node:fs";

const SRC_PATH = path.resolve("..", "..");
const ES_BUILD_CONFIG = {
  bundle: true,
  format: "esm",
  external: ["fs", "path", "ws", "crypto", "worker_threads", "os", "util"],
  logLevel: "info",
  define: {
    importMeta: "import.meta",
  }
};

async function bundleBrowser(src, outdir) {
  await esbuild.build({
    ...ES_BUILD_CONFIG,
    entryPoints: [path.join(src, "sync/index.js"), path.join(src, "index.js")],
    outdir,
  });
  // threads.js loads the worker with importScripts, which requires a classic script.
  await esbuild.build({
    ...ES_BUILD_CONFIG,
    entryPoints: [path.join(src, "koredb_wasm_worker.js")],
    format: "iife",
    define: { importMeta: "undefined" },
    outdir,
  });
}

fs.rmSync("package", { recursive: true, force: true });
await bundleBrowser("build/single", "package");
await bundleBrowser("build/multithreaded", "package/multithreaded");
fs.cpSync("build/nodejs", "package/nodejs", { recursive: true });

const cmake = fs.readFileSync(path.join(SRC_PATH, "CMakeLists.txt"), "utf8");
const match = cmake.match(/project\(KoreDB\s+VERSION\s+(\d+\.\d+\.\d+)(?:\.(\d+))?\s/);
if (!match) throw new Error("Missing KoreDB project version in CMakeLists.txt");
const manifest = JSON.parse(fs.readFileSync("package.json", "utf8"));
manifest.version = match[1] + (match[2] ? `-dev.${match[2]}` : "");
delete manifest.scripts;
delete manifest.devDependencies;
fs.writeFileSync("package/package.json", JSON.stringify(manifest, null, 2) + "\n");
fs.copyFileSync(path.join(SRC_PATH, "LICENSE"), "package/LICENSE");
fs.copyFileSync("README.md", "package/README.md");

console.log(`Packaging ${manifest.name}@${manifest.version}`);
execFileSync("tar", ["-czf", "koredb-wasm.tar.gz", "package"], { stdio: "inherit" });
