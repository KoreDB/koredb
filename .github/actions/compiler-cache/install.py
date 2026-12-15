"""Install a checksum-pinned ccache, including static binaries for manylinux."""

import hashlib
import os
from pathlib import Path
import subprocess
import tarfile
import zipfile

VERSION = "4.14.4"
ASSETS = {
    "Linux-X64": ("linux-x86_64-musl-static.tar.gz", "0bc8e7d2f7f23a9c31d824955d51e6b61eb4ffbe32ae2615696769d87c3a07a2"),
    "Linux-ARM64": ("linux-aarch64-musl-static.tar.gz", "9d0232495e07dc10ba498b33a3650db339b8970ed022f254af6d8270250be490"),
    "Windows-X64": ("windows-x86_64.zip", "e3084bd3660319dd27d561edb95e33a926b11ca1617985ea50ed8a2ec24fe80e"),
    "Windows-ARM64": ("windows-aarch64.zip", "e69a95ddc9772eb14dda60fd1e0cbb7b4b16f8a92f130654139f7f3edebc2b15"),
    "macOS": ("darwin.tar.gz", "de1429cbcd37d761c5b01153aa99f6f7df7b9a6796d0bd6661bea72782954c72"),
}

runner = os.environ["RUNNER_OS"]
platform = runner if runner == "macOS" else f"{runner}-{os.environ['RUNNER_ARCH']}"
suffix, digest = ASSETS[platform]
name = f"ccache-{VERSION}-{suffix}"
url = f"https://github.com/ccache/ccache/releases/download/v{VERSION}/{name}"
archive = Path(os.environ["RUNNER_TEMP"]) / name
subprocess.run(["curl", "-fsSL", "--retry", "3", url, "-o", archive], check=True)
if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
    raise SystemExit(f"Checksum mismatch for {name}")

local = Path(os.environ["GITHUB_WORKSPACE"]) / ".local"
bin_dir = local / "bin"
bin_dir.mkdir(parents=True, exist_ok=True)
if runner == "Windows":
    with zipfile.ZipFile(archive) as package:
        (bin_dir / "ccache.exe").write_bytes(package.read(f"{archive.stem}/ccache.exe"))
else:
    with tarfile.open(archive) as package:
        binary = bin_dir / "ccache"
        directory = name.removesuffix(".tar.gz")
        binary.write_bytes(package.extractfile(f"{directory}/ccache").read())
        binary.chmod(0o755)

with open(os.environ["GITHUB_PATH"], "a", encoding="utf-8") as paths:
    print(bin_dir, file=paths)
with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as env:
    print(f"CCACHE_DIR={local / 'ccache'}", file=env)
