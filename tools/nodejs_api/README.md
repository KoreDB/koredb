
# KoreDB Node.js API

A high-performance graph database for knowledge-intensive applications. This Node.js wrapper enables interaction with the KoreDB database via JavaScript or TypeScript using either **CommonJS** or **ES Modules**.

---

## Built-in extensions

The native addon includes `algo`, `fts`, `json`, and `vector` by default, including
Release builds. They are statically linked and load automatically when a database
opens, so no extension server, download, `INSTALL`, or `LOAD` is required.

Existing `INSTALL fts` and `LOAD EXTENSION fts` queries succeed with an informational
result and skip any download or duplicate loading. The same applies to the other
three built-in extensions, through both sync and async APIs, including prepared
statements and multi-statement queries. Verify the loaded set with
`CALL SHOW_LOADED_EXTENSIONS() RETURN *;` (source: `STATIC LINK`).

Run `npm run test:extensions` after building to check this behavior and an actual
FTS index search. The test is also run on each platform's Release addon before upload.

## 📦 Installation

```bash
npm install @koredb/koredb
```

The `@koredb/koredb` package is pure JavaScript. The native addon lives in a separate
package per platform and architecture, declared as `optionalDependencies`, so a
normal install downloads exactly one binary — the one matching your machine:

| Package | Contents |
| ------- | -------- |
| `@koredb/koredb` | JavaScript API and the addon loader (~60 KB) |
| `@koredb/koredb-linux-x64` | prebuilt addon for `linux-x64` |
| `@koredb/koredb-linux-arm64` | prebuilt addon for `linux-arm64` |
| `@koredb/koredb-darwin-x64` | prebuilt addon for `darwin-x64` |
| `@koredb/koredb-darwin-arm64` | prebuilt addon for `darwin-arm64` |
| `@koredb/koredb-win32-x64` | prebuilt addon for `win32-x64` |
| `@koredb/koredb-win32-arm64` | prebuilt addon for `win32-arm64` |

Never depend on a `@koredb/*` package directly — npm, yarn and pnpm select the
right one from the `os` and `cpu` fields.

There is no install script and no compilation step. Platforms outside that
matrix (musl-based Linux such as Alpine, armv7, FreeBSD) have no prebuilt
binary; see [Building from source](#🛠-building-from-source).

## 🚀 Quick Start

### Example (ES Modules)

```js
// Import the KoreDB module (ESM)
import { Database, Connection } from "@koredb/koredb";

const main = async () => {
  // Initialize database and connection
  const db = new Database("./test");
  const conn = new Connection(db);

  // Define schema
  await conn.query(`
    CREATE NODE TABLE User(name STRING, age INT64, PRIMARY KEY (name));
  `);
  await conn.query(`
    CREATE NODE TABLE City(name STRING, population INT64, PRIMARY KEY (name));
  `);
  await conn.query(`
    CREATE REL TABLE Follows(FROM User TO User, since INT64);
  `);
  await conn.query(`
    CREATE REL TABLE LivesIn(FROM User TO City);
  `);

  // Load data from CSV files
  await conn.query(`COPY User FROM "user.csv"`);
  await conn.query(`COPY City FROM "city.csv"`);
  await conn.query(`COPY Follows FROM "follows.csv"`);
  await conn.query(`COPY LivesIn FROM "lives-in.csv"`);

  // Run a query
  const result = await conn.query("MATCH (u:User) RETURN u.name, u.age;");

  // Fetch all results
  const rows = await result.getAll();

  // Output results
  for (const row of rows) {
    console.log(row);
  }
};

main().catch(console.error);
```
 ✅ The dataset used in this example can be found in the [official KoreDB repository](https://github.com/KoreDB/koredb/tree/main/dataset/demo-db/csv).

---

## ⚡ Electron

The native addon is built against **Node-API (`NAPI_VERSION=6`)**, which is ABI-stable
across both Node.js and Electron. The addon package installed for your platform is
therefore loaded as-is by Electron &ge; 11 — there is **no** `electron-rebuild` step and
no separate Electron build. Neither the main package nor the addon packages contain a
`binding.gyp` or an install script, so `@electron/rebuild` and `electron-builder`'s
`npmRebuild` skip them, which is exactly what you want.

Prebuilt binaries are published for all six supported targets:

| Platform | x64 | arm64 | Minimum |
| -------- | --- | ----- | ------- |
| Windows  | ✅ | ✅ | Windows 10 |
| macOS    | ✅ | ✅ | macOS 11 |
| Linux    | ✅ | ✅ | glibc 2.28 (RHEL 8 / Ubuntu 20.04) |

These floors are at or below Electron's own platform requirements, so any Electron
version that runs on a machine can load the addon on it.

### What makes one binary work in both runtimes

Node-API stability is necessary but not sufficient — the link step has to cooperate,
and on Windows it does not by default:

* **Windows.** The addon reaches the `napi_*` symbols through an import library
  generated from `node-api-headers`' `.def`, which names `NODE.EXE`. Left as a normal
  import that is a hard requirement for a module called `node.exe`, which `electron.exe`
  is not: the load fails with *"The specified module could not be found"* on a clean
  machine, and on a machine that happens to have Node on `PATH` the loader maps a
  second Node image into the process and takes the host down with it. The addon is
  therefore linked with `/DELAYLOAD:NODE.EXE` and `delayimp`, which activates cmake-js's
  `win_delay_load_hook` — it answers with `GetModuleHandle(NULL)`, the running host,
  whatever it is called. The Windows build also uses the **static CRT**
  (`-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`) so the addon does not need the VC++
  redistributable, which is missing on a fresh machine.
* **Linux.** The `napi_*` symbols stay undefined and are resolved from the host at
  `dlopen` time, so nothing needs to link against Node. Building inside
  `manylinux_2_28` keeps the glibc and libstdc++ floors below what Electron itself
  requires.
* **macOS.** Linked with `-undefined dynamic_lookup` (same flat lookup as Linux) and a
  deployment target of macOS 11, the oldest release supported Electron versions run on.

None of this is observable from a passing Node.js test suite — every way of losing it
still works under plain `node`. `scripts/verify-addon.ts` reads the produced binary and
asserts the invariants directly, and every build workflow runs it on the addon it is
about to upload:

```bash
npm run verify:addon -- build/koredbjs.node
```

It reports the object format and architecture, the imports and symbol-version floors,
and fails on a normal `node.exe` import, a VC++ runtime dependency, a link against the
host runtime, a glibc/libstdc++ floor above the promised one, or a deployment target
that is too new. The Electron smoke test additionally launches Electron on Windows with
`node.exe` removed from `PATH`, which is the only way the delay-load regression shows up
on a machine that has Node installed.

### Packaging for another platform or architecture

An Electron app is routinely packaged for a target other than the build machine.
Because the addon is chosen at *install* time, install the dependency tree for
the target before packaging:

```bash
# building a macOS arm64 app from any machine
npm install --os=darwin --cpu=arm64
```

`--os` / `--cpu` redirect optional-dependency resolution at the requested target
(npm &ge; 10.6). The equivalents for other package managers:

| Package manager | How to select a foreign target |
| --------------- | ------------------------------ |
| npm &ge; 10.6 | `npm install --os=darwin --cpu=arm64` |
| pnpm | `pnpm.supportedArchitectures` in `package.json` |
| yarn &ge; 3 | `supportedArchitectures` in `.yarnrc.yml` |

For a macOS universal build, or any build that needs two architectures at once,
install both addon packages explicitly and let the loader pick at runtime:

```bash
npm install --os=darwin --cpu=x64
npm install --os=darwin --cpu=arm64
```

### Packaging an Electron app

Unpack the addon from the `asar` archive. Electron *can* load a `.node` from
inside an archive by extracting it to a temporary directory first, but that is
slower and breaks under hardened sandboxes and read-only temp directories.

`electron-builder`:

```json
{
  "build": {
    "asarUnpack": ["**/node_modules/@koredb/**"]
  }
}
```

`electron-forge` (`forge.config.js`):

```js
module.exports = {
  packagerConfig: {
    asar: { unpack: "**/node_modules/@koredb/**" },
  },
};
```

Nothing needs excluding: the main package is JavaScript only, and the single
addon package that gets installed contains just the binary.

### Bundlers

The addon is loaded with `process.dlopen()` against a path derived from `__dirname`, so
`@koredb/koredb` must stay **external**. A bundler that inlines it will emit code that looks for
`koredbjs.node` next to the bundle instead of inside the package.

| Bundler | Configuration |
| ------- | ------------- |
| webpack | `externals: { "@koredb/koredb": "commonjs @koredb/koredb" }` |
| Vite / electron-vite | `build.rollupOptions.external: ["@koredb/koredb"]` |
| esbuild | `--external:@koredb/koredb` |

### Main process vs. renderer process

Use KoreDB from the **main process** (or a `utilityProcess`) and expose the results to
renderers over IPC. Loading a native addon in a renderer requires `nodeIntegration: true`
together with `contextIsolation: false`, which Electron discourages for security reasons.
Queries run on a libuv worker thread, so they do not block the main process event loop.

### Running the Electron smoke test

`test/electron` is a minimal Electron app that loads the published package and runs a
query in the main process. Two GitHub Actions workflows drive it:

* **`Node.js Electron CI`** runs on every push and pull request. It builds the addon
  from source on Linux x64, packages it, and runs the smoke test — the fast guard on
  the addon, the packaging layout and the JS entry points.
* **`Node.js Electron Test`** runs the same smoke test on all six
  platform/architecture combinations against the prebuilt release binaries. It is the
  gate the release pipeline must pass before anything is published.

Both share the `.github/actions/electron-smoke-test` composite action, so what runs
locally, on every commit, and before a release is the same sequence:

```bash
cd test/electron
npm install
node install-local.js ../../dist   # installs the locally packaged tarballs
npm test
```

`install-local.js` reads `dist/packages.json`, then installs the main package
together with the addon package for the current target. It records both in this
app’s `package.json`; run `git checkout package.json` afterwards to discard
that.

On headless Linux, run it under `xvfb-run -a npm test`.

---

## 📈 Benchmarking

```bash
npm install --include=dev
npm run build          # build the addon into ../build
npm run bench:gen      # generate bench/bench.koredb (KOREDB_BENCH_SCALE=1 by default)
KOREDB_BENCH_DB=bench/bench.koredb npm run bench -- --isolated
```

`--isolated` forks one process per query so each query gets a clean RSS baseline;
omit it to reuse a single process. Add `--materialize` to measure full `getAll()`
client-side materialization instead of streaming.

The `Node.js Benchmark` GitHub Actions workflow runs exactly this sequence and uploads
the report as an artifact.

---

## 📚 API Overview

The `@koredb/koredb` package exposes the following primary classes:

* `Database` – Initializes a database from a file path.
* `Connection` – Executes queries on a connected database.
* `QueryResult` – Provides methods like `getAll()` to retrieve results.

Both CommonJS (`require`) and ES Modules (`import`) are fully supported.

---

## 🛠️ Local Development (for Contributors)

### Install Dev Dependencies

```bash
npm install --include=dev
```

### Build Project

```bash
npm run build
```

### Run Tests

```bash
npm test
```

---

## 🛠 Building from source

If your platform has no prebuilt binary, build the addon and link it:

```bash
git clone https://github.com/KoreDB/koredb.git
cd koredb
make nodejs
npm link tools/nodejs_api/build
```

`make nodejs` writes the addon and the JavaScript files to
`tools/nodejs_api/build/`. The loader prefers a `koredbjs.node` sitting next to
its own JavaScript, so a linked build is used ahead of any installed
`@koredb/*` package.

Requirements: **CMake** (≥ 3.15), **Python 3**, and a **C++20** compiler.

---

## 📦 Packaging and Binary Distribution

The npm artifacts are produced by `node package`, which reads the prebuilt
binaries from `prebuilt/` and writes tarballs to `dist/`:

1. Place the binaries in `prebuilt/`, named `koredbjs-${platform}-${arch}.node`.
2. Run the packaging script:

   ```bash
   node package
   ```

That emits one tarball per platform binary found, one tarball for the main
package, and a `dist/packages.json` manifest. The main package declares exactly
the platform packages that were built, pinned to the exact version read from
the root `CMakeLists.txt`, so a partial build never advertises a package that
does not exist.

The `Release Node.js Packages` GitHub Actions workflow builds all six binaries, runs
`node package`, and gates publication on the Electron smoke test. It runs automatically
when a `v*` tag is pushed, and can also be dispatched by hand.

It also attaches the build output to a GitHub Release: the six raw
`koredbjs-<platform>-<arch>.node` files, for apps that vendor a binary directly instead
of installing from npm, plus the `.tgz` tarballs for offline or `npm install <url>`
installs. On a tag build the assets land on that tag's release; on a dispatch, leaving
the tag input empty derives `v<project version>` from the root `CMakeLists.txt`. This
step is independent of the npm publish — either can happen without the other.

Each platform workflow (`Build Windows Node.js Module` and friends) takes the same
`uploadToRelease` / `releaseTag` inputs, so a single platform's addon can be rebuilt and
attached to an existing release on its own.

---

## 🚀 Publishing

```bash
node publish.js --tag latest            # or --tag next for nightlies
node publish.js --tag latest --dry-run
```

`publish.js` reads `dist/packages.json` and publishes the platform packages
**before** the main package, so `@koredb/koredb` is never resolvable on the registry
before the addon it pins as an optional dependency is.

Pushing a matching `v<package version>` tag automatically publishes the Node.js
packages to npm after all six Electron tests pass. Stable releases use `latest`
and development releases use `next`. Reruns skip already published versions
and resume with any missing platform packages before publishing the main package.

Run **Release Node.js Packages** for Node.js alone or **Build and Deploy** for
any combination of WebAssembly, Node.js and Python. All three are selected by
default. Clear `includeNodejs` to skip Node.js.

Both workflows publish by default. Clear `isDeploy` for a registry dry run
and clear `githubRelease` to skip release assets. Set the
Actions variable `AUTO_PUBLISH_NODEJS` to `false` for manual-only npm uploads.

Select the same tag for a manual publish to reuse its compiler cache. The build
log reports cache hits and misses for each platform. Standalone CLI and library
packages have separate manual workflows.

---

## 🔗 Resources

* [KoreDB GitHub](https://github.com/KoreDB/koredb)
* [KoreDB Documentation](https://koredb.github.io/docs/)
* [Issue Tracker](https://github.com/KoreDB/koredb/issues)
