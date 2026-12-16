#!/usr/bin/env python3
"""Verify the downloader rejects corrupt contents without making a network request."""
from pathlib import Path
import hashlib
import importlib.util
import sys
sys.dont_write_bytecode = True
import tempfile

script = Path(__file__).resolve().parents[1] / "contrib/build/fetch_dependency.py"
spec = importlib.util.spec_from_file_location("fetch_dependency", script)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
with tempfile.TemporaryDirectory() as temp:
    sample = Path(temp) / "download"
    sample.write_bytes(b"original")
    digest = hashlib.sha256(sample.read_bytes()).hexdigest()
    module.verify(sample, digest)
    sample.write_bytes(b"corrupted")
    try:
        module.verify(sample, digest)
    except RuntimeError:
        pass
    else:
        raise RuntimeError("Checksum mismatch was accepted")
    existing = Path(temp) / "unverified"
    existing.mkdir()
    (existing / "unverified-file").write_text("untrusted")
    try:
        module.fetch("SDL", existing)
    except RuntimeError:
        pass
    else:
        raise RuntimeError("Unverified dependency directory was accepted")
print("PASS correct SHA-256 accepted; altered data and unstamped source rejected")

deb_spec = importlib.util.spec_from_file_location("verified_debs", script.with_name("verified_debs.py"))
deb_module = importlib.util.module_from_spec(deb_spec)
deb_spec.loader.exec_module(deb_module)
with tempfile.TemporaryDirectory() as temp:
    manifest = Path(temp) / "uris"
    row = "'https://archive.ubuntu.com/ubuntu/pool/test.deb' test.deb 1 "
    manifest.write_text(row + "SHA256:" + "a"*64 + "\n")
    assert deb_module.packages(manifest)[0][2:] == (1, "a"*64)
    manifest.write_text(row + "MD5Sum:" + "a"*32 + "\n")
    try:
        deb_module.packages(manifest)
    except RuntimeError:
        pass
    else:
        raise RuntimeError("Legacy MD5-only manifest was accepted")
print("PASS legacy package manifests require SHA-256")
