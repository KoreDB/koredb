/**
 * @file koredb.js is the internal wrapper for the WebAssembly module.
 */
const koredb_wasm = require("../koredb/koredb_wasm.js");

class koredb {
  constructor() {
    this._koredb = null;
  }

  async init(workerPath) {
    // ES modules have no document.currentScript. Pthreads need a classic script
    // that can bootstrap Emscripten in a dedicated worker.
    if (!workerPath && typeof importMeta !== "undefined" && typeof document !== "undefined") {
      workerPath = new URL("../koredb_wasm_worker.js", importMeta.url).href;
    }
    this._koredb = await koredb_wasm(workerPath ? { mainScriptUrlOrBlob: workerPath } : {});
  }

  checkInit() {
    if (!this._koredb) {
      throw new Error("The WebAssembly module is not initialized.");
    }
  }

  getVersion() {
    this.checkInit();
    return this._koredb.getVersion();
  }

  getStorageVersion() {
    this.checkInit();
    return this._koredb.getStorageVersion();
  }

  getFS() {
    this.checkInit();
    return this._koredb.FS;
  }

  getWasmMemory() {
    this.checkInit();
    return this._koredb.wasmMemory;
  }
}

const koredbInstance = new koredb();
module.exports = koredbInstance;
