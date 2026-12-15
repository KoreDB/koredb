/**
 * @file dispatcher.js is the file for the internal Dispatcher class. 
 * Dispatcher is used to manage the worker thread for the wasm module.
 */
"use strict";

const { spawn, Thread, Worker } = require("threads");
const isNodeJs = typeof process === "object" && process + "" === "[object process]";

class Dispatcher {
  constructor() {
    this.worker = null;
    this.workerPath = null;
  }
  
  setWorkerPath(workerPath) {
    this.workerPath = workerPath;
  }

  getWorkerPath() {
    if (this.workerPath) {
      return this.workerPath;
    }
    if (isNodeJs) {
      return "./koredb_wasm_worker.js";
    }
    // Hack: importMeta will be replaced by esbuild with "import.meta"
    // This is a workaround for "This file is considered to be an ECMAScript 
    // module because of the use of "import.meta" here:"
    const scriptPath = importMeta.url;
    const basePath = scriptPath.substring(0, scriptPath.lastIndexOf("/"));
    return `${basePath}/koredb_wasm_worker.js`;
  }

  async startWorker() {
    const workerUrl = this.getWorkerPath();
    const worker = await spawn(new Worker(workerUrl), { timeout: 60000 });
    try {
      const res = await worker.init();
      if (!res.isSuccess) throw new Error(res.error);
      return worker;
    } catch (error) {
      await Thread.terminate(worker);
      throw error;
    }
  }

  async close() {
    const pending = this.worker;
    this.worker = null;
    if (pending) await Thread.terminate(await pending);
  }

  getWorker() {
    // Share startup across explicit init calls and lazy concurrent queries.
    if (!this.worker) {
      const pending = this.startWorker().catch((error) => {
        if (this.worker === pending) this.worker = null;
        throw error;
      });
      this.worker = pending;
    }
    return this.worker;
  }
}

const dispatcher = new Dispatcher();
module.exports = dispatcher;
