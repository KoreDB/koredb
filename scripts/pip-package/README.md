# Install the Python package from release source

Use the [KoreDB 0.11.4 Release](https://github.com/KoreDB/koredb/releases/tag/v0.11.4)
as the package source. To build the Python source distribution for that release:

```bash
git clone --branch v0.11.4 --depth 1 https://github.com/KoreDB/koredb.git
cd koredb/scripts/pip-package
python -m pip install setuptools wheel
python package_tar.py
python -m pip install ./koredb-0.11.4.tar.gz
```

Run `package_tar.py` from `scripts/pip-package` in a Git checkout: it uses `git archive HEAD`
and reads packaging files relative to that directory. The generated tarball is a Python source
distribution, unlike GitHub's repository source archive.

Installing the current source requires standard CPython 3.12 or later, Git, Make,
CMake 3.26 or later, Python development headers,
and a C++20 compiler. See the [developer guide](https://koredb.github.io/docs/developer-guide/)
for platform setup. For other source versions, install the tarball name reported by the script.

## Publishing

The **Publish Python Package** workflow builds and tests six wheels from a
single source distribution. Pushing a version tag publishes the validated
archive and wheels to both the GitHub Release and PyPI. The tag must match
the version in the root `CMakeLists.txt`, with an optional `v` prefix.
A manual dispatch defaults to PyPI and applies the same version check when
a tag is selected. Selecting TestPyPI skips GitHub Release uploads. Reruns
skip existing files. Bump the version to publish changed distributions.

**Publish Packages** selects WebAssembly, Node.js and Python by default.
When `includePython` is checked, it starts **Publish Python Package** for the
same commit and waits for its result. Both publish by default. Clear
`isDeploy` to skip registry uploads and `githubRelease` to skip release assets.
Set the Actions variable `AUTO_PUBLISH_PYTHON` to `false` for manual-only PyPI uploads.

Each operating system and CPU architecture gets one `cp312-abi3` wheel. The
same wheel is installed and tested with each supported standard CPython minor
version. Free-threaded CPython builds require a different ABI and are not
currently supported.

Configure a PyPI Trusted Publisher for the `koredb` project (or a pending
publisher before the first release), repository `KoreDB/koredb`, workflow
`publish-python.yml`, and GitHub environment `pypi`. Configure the equivalent
publisher on TestPyPI with environment `testpypi` for test uploads. See the
[PyPI Trusted Publishing guide](https://docs.pypi.org/trusted-publishers/).
