#!/usr/bin/env python3
"""Helper for archived Preview 14/15 SDK recipes using apt's URI manifest.

Regenerate old MD5-only manifests with apt-get
-o Acquire::ForceHash=SHA256 --print-uris ... from validated apt indexes.
The maintained Linux and Windows build scripts use apt directly.
"""
import hashlib
from pathlib import Path
import re
import subprocess
from urllib.parse import unquote

ROW = re.compile(r"'([^']+)'\s+(\S+)\s+(\d+)\s+SHA256:([0-9a-fA-F]{64})\s*$")


def packages(manifest):
    result = []
    for line in manifest.read_text().splitlines():
        if not line.startswith("'"):
            continue
        row = ROW.fullmatch(line)
        if not row:
            raise RuntimeError(
                f"{manifest}: missing SHA256 in apt URI row. Regenerate with "
                "apt-get -o Acquire::ForceHash=SHA256 --print-uris ...")
        url, name, size, digest = row.groups()
        name = unquote(name)
        if Path(name).name != name or name in (".", ".."):
            raise RuntimeError("Unsafe package filename")
        result.append((url, name, int(size), digest.lower()))
    if not result:
        raise RuntimeError(f"{manifest}: no SHA256 package rows")
    return result


def valid(path, size, digest):
    if not path.is_file() or path.stat().st_size != size:
        return False
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest() == digest


def get_package(item, directory):
    url, name, size, digest = item
    out = directory / name
    directory.mkdir(parents=True, exist_ok=True)
    if valid(out, size, digest):
        return out
    temp = out.with_suffix(".download")
    try:
        mirror = "https://archive.ubuntu.com/ubuntu/pool/" + url.split("/pool/", 1)[1]
        # The URI manifest was created from trusted apt metadata. HTTPS and
        # SHA256 still protect a download when the mirror is substituted.
        for source in (mirror, url):
            if not source.startswith("https://"):
                continue
            process = subprocess.run(["curl", "-fLsS", "--retry", "2", "--max-time",
                                      "180", source, "-o", str(temp)])
            if process.returncode == 0 and valid(temp, size, digest):
                temp.replace(out)
                print(f"Verified {name}", flush=True)
                return out
        raise RuntimeError(f"Cannot verify {name}")
    finally:
        temp.unlink(missing_ok=True)
