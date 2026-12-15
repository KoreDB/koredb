const fs = require("fs");
const path = require("path");
const process = require("process");

const KOREDB_WASM_INDEX_PATH = path.join(__dirname, "node_modules", "@koredb/koredb-wasm", "index.js");
const KOREDB_WASM_WORKER_PATH = path.join(__dirname, "node_modules", "@koredb/koredb-wasm", "koredb_wasm_worker.js");
const DESTINATION_PATH = path.join(__dirname, "public");

if (!fs.existsSync(KOREDB_WASM_INDEX_PATH) || !fs.existsSync(KOREDB_WASM_WORKER_PATH)) {
    console.log("KoreDB WebAssembly module not found. Please run `npm i` to install the dependencies.");
    process.exit(1);
}

console.log("Copying KoreDB WebAssembly module to public directory...");
console.log(`Copying ${KOREDB_WASM_INDEX_PATH} to ${DESTINATION_PATH}...`);
fs.copyFileSync(KOREDB_WASM_INDEX_PATH, path.join(DESTINATION_PATH, "index.js"));
console.log(`Copying ${KOREDB_WASM_WORKER_PATH} to ${DESTINATION_PATH}...`);
fs.copyFileSync(KOREDB_WASM_WORKER_PATH, path.join(DESTINATION_PATH, "koredb_wasm_worker.js"));
console.log("Done.");
