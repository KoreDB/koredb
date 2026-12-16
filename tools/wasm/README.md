# KoreDB-Wasm
KoreDB-Wasm is the official WebAssembly build of KoreDB in-process property graph database management system. 
KoreDB is an embeddable property graph database management system built for query speed and scalability. 
Please visit [KoreDB website](https://koredb.github.io/docs/) for more information. KoreDB-Wasm enables the following:

- Fast, in-browser graph analysis without ever sending data to a server
- Strong data privacy guarantees, as the data never leaves the browser
- Real-time interactive dashboards
- Lightweight, portable solutions that leverage graphs within web applications

## Installation

```bash
npm i @koredb/koredb-wasm
```

The package root selects the browser bundle in web builds and the Node.js
worker in Node.js. Serve `koredb_wasm_worker.js` beside the browser entry point
or call `setWorkerPath()` before the first query.

```js
import koredb from "@koredb/koredb-wasm";

const db = new koredb.Database(":memory:");
const conn = new koredb.Connection(db);
const result = await conn.query("RETURN 42 AS answer");
console.log(await result.getAllObjects());
await result.close();
await conn.close();
await db.close();
await koredb.close();
```

## Example usage

We provide a simple example to demonstrate how to use KoreDB-Wasm. In this example, we will create a simple graph and run a few simple queries.

We provide three versions of this example: 
- `browser_in_memory`: This example demonstrates how to use KoreDB-Wasm in a web browser with an in-memory filesystem.
- `browser_persistent`: This example demonstrates how to use KoreDB-Wasm in a web browser with a persistent IDBFS filesystem.
- `nodejs`: This example demonstrates how to use KoreDB-Wasm in Node.js.

The example can be found in [the examples directory](https://github.com/KoreDB/koredb/tree/0.11/tools/wasm/examples).

## Understanding the package

In this package, three different variants of WebAssembly modules are provided:
- **Default**: This is the default build of the WebAssembly module. It does not support multi-threading and uses Emscripten's default filesystem. This is the smallest browser build. It has the best compatibility and does not require cross-origin isolation. However, the performance maybe limited due to the lack of multithreading support. This build is located at the root level of the package.
- **Multi-threaded**: This build supports multi-threading and uses Emscripten's default filesystem. This build has a larger size compared to the default build and only requires [cross-origin isolation](https://web.dev/articles/cross-origin-isolation-guide) in the browser environment. This build is located in the `multithreaded` directory.
- **Node.js**: This build is optimized for Node.js and uses Node.js's filesystem instead of Emscripten's default filesystem (`NODERAWFS` flag is enabled). This build also supports multi-threading. It is distributed as a CommonJS module rather than an ES module to maximize compatibility. This build is located in the `nodejs` directory. Note that this build only works in Node.js and does not work in the browser environment.

In each variant, there are two different versions of the WebAssembly module:
- **Async**: This version of the module is the default version and each function call returns a Promise. This version dispatches all the function calls to the WebAssembly module to a Web Worker or Node.js worker thread to prevent blocking the main thread. However, this version may have a slight overhead due to the serialization and deserialization of the data required by the worker threads. This version is located at the root level of each variant (e.g., `@koredb/koredb-wasm`, `@koredb/koredb-wasm/multithreaded`, `@koredb/koredb-wasm/nodejs`).
- **Sync**: This version of the module is synchronous and does not require any callbacks (other than the module initialization). This version is good for scripting / CLI / prototyping purposes but is not recommended to be used in GUI applications or web servers because it may block the main thread and cause unexpected freezes. This alternative version is located in the `sync` directory of each variant (e.g., `@koredb/koredb-wasm/sync`, `@koredb/koredb-wasm/multithreaded/sync`, `@koredb/koredb-wasm/nodejs/sync`).

Note that you cannot mix and match the variants and versions. For example, a `Database` object created with the default variant cannot be passed to a function in the multithreaded variant. Similarly, a `Database` object created with the async version cannot be passed to a function in the sync version.

### Loading the Worker script

The multithreaded synchronous browser build uses the worker script to
start pthreads. Keep it next to the multithreaded async entry point or call
`await koredb.init("/assets/koredb_wasm_worker.js")` with the multithreaded
worker URL. Prefer the async API on the browser main thread.

In each variant, the main module is bundled as one script file. However, the worker script is located in a separate file. The worker script is required to run the WebAssembly module in a Web Worker or Node.js worker thread. If you are using a build tool like Webpack, the worker script needs to be copied to the output directory. For example, in Webpack, you can use the `copy-webpack-plugin` to copy the worker script to the output directory. 

By default, the worker script is resolved under the same directory / URL prefix as the main module. If you want to change the location of the worker script, you can use pass the optional worker path parameter to the `setWorkerPath` function. For example:
```javascript
import koredb from "@koredb/koredb-wasm";
koredb.setWorkerPath('path/to/worker.js');
```

Note that this function must be called before any other function calls to the WebAssembly module. After the initialization is started, the worker script path cannot be changed and not finding the worker script will cause an error.

For the Node.js variant, the worker script can be resolved automatically and you do not need to set the worker path.

## API documentation
The API documentation can be found here:

**Synchronous** version: [API documentation](https://koredb.github.io/docs/client-apis/wasm)

**Asynchronous** version: [API documentation](https://koredb.github.io/docs/client-apis/wasm)

## Local development

This section is relevant if you are interested in contributing to KoreDB's Wasm API. Note that you need to have Emscripten installed on your machine to build the WebAssembly module. You can follow the instructions [here](https://emscripten.org/docs/getting_started/downloads.html) to install Emscripten. You also need to have a C++ 20 compatible compiler installed on your machine to build the C++ code.

All the instructions below assume that you are in the `tools/wasm` directory.

### Install dependencies

```bash
npm ci
```

### Build the WebAssembly module

```bash
npm run build
```

This will build the WebAssembly module in the `package` directory and create a tarball ready for publishing under the current directory. The version comes from the top-level CMake project. Verify the archive before publishing it.

```bash
npm publish ./koredb-wasm.tar.gz --access public --dry-run
```

Pushing a `v<package version>` tag builds the WebAssembly package with
Emscripten 4.0.23. After the API, installation and Chrome tests pass, the
workflow attaches `koredb-wasm.tar.gz` to the GitHub Release and publishes
the same tarball to npm as `@koredb/koredb-wasm` using `NPM_JS_TOKEN`.
Stable releases use `latest` and development releases use `next`. Reruns
skip the npm upload if that version is already published.

**Build and Deploy** selects WebAssembly, Node.js and Python by default.
For WebAssembly alone, leave `includeWasm` checked and clear `includeNodejs`
and `includePython`. Clear `githubRelease` to skip uploading release assets.
Manual runs of **Build and Deploy** and **Build WebAssembly module** publish
to npm by default. Clear `isDeploy` for an npm dry run. Set the Actions
variable `AUTO_PUBLISH_WASM` to `false` for manual-only npm uploads.

### Run API tests

Initialize the dataset submodule from the repository root with
`git submodule update --init dataset` before running the tests.

```bash
npm test
```

With Google Chrome installed, run `npm run test:browser` to check both
browser builds. The test server enables cross-origin isolation only for
the multithreaded pages.
