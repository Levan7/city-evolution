#!/usr/bin/env python3
"""Download only locked build inputs; verify SHA-256 before extraction/execution."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile

# Ref and hash are updated together after reviewing the upstream version.
# Archives were retrieved from the stated immutable tags/commit over HTTPS.
GITHUB = "https://codeload.github.com/"
LOCK = {
    "SDL": ("libsdl-org/SDL/tar.gz/refs/tags/release-3.4.0",
            "9614b9696abc4597ffce6b888829dc6537ae500423474c342ac4a67222c5654c"),
    "SDL_image": ("libsdl-org/SDL_image/tar.gz/refs/tags/release-3.2.4",
                  "6a2f263e69d5cf0f218615e061f0d6cc1ae708e847ffe5372af98d5dd96bd037"),
    "SDL_ttf": ("libsdl-org/SDL_ttf/tar.gz/refs/tags/release-3.2.2",
                "ff6b81d3dc39d843cc3ead6dedd68043a79513d266792ea89445547ef4e9b073"),
    "SDL_mixer": ("libsdl-org/SDL_mixer/tar.gz/77e8f0f9e588bd8ad56132dc604a66719d7caba4",
                  "b0a800393d8c013ea50c56605074337238a9c8b7b502307410af9663b4b93239"),
    "freetype-ttf": ("libsdl-org/freetype/tar.gz/9973564cfa63763a3e4ac67c09147899539b1e07",
                     "026a05a49d114a1235d2926f4c03a9330e4b1a6efe7c217ec9607904c32907d4"),
    "freetype-win": ("freetype/freetype/tar.gz/refs/tags/VER-2-13-3",
                     "bc5c898e4756d373e0d991bab053036c5eb2aa7c0d5c67e8662ddc6da40c4103"),
    "zlib": ("madler/zlib/tar.gz/refs/tags/v1.3.1",
             "17e88863f3600672ab49182f217281b6fc4d3c762bde361935e436a95214d05c"),
    "libxml2": ("GNOME/libxml2/tar.gz/refs/tags/v2.12.9",
                "7e0a3853033b6e4c9cbf74e8994b6c07c76b1f5c1ca7886785e9f2b722d30d0e"),
    "appimagetool": (
        "https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage",
        "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"),
}


def verify(path, expected):
    with path.open("rb") as source:
        actual = hashlib.file_digest(source, "sha256").hexdigest()
    if actual != expected:
        raise RuntimeError(f"SHA-256 mismatch for {path.name}: expected {expected}, got {actual}")


def fetch(key, destination):
    ref, digest = LOCK[key]
    executable = key == "appimagetool"
    url = ref if executable else GITHUB + ref
    destination = destination.resolve()
    destination.parent.mkdir(parents=True, exist_ok=True)
    stamp = destination / ".city-evolution-source.sha256"
    if executable and destination.is_file():
        verify(destination, digest)
        return
    if not executable and stamp.is_file() and stamp.read_text().strip() == digest:
        return
    # Do not silently trust or overwrite existing, unverified source trees.
    if destination.exists() and (not destination.is_dir() or any(destination.iterdir())):
        raise RuntimeError(f"Move {destination} aside before fetching the locked input.")
    with tempfile.TemporaryDirectory(prefix=".verified-", dir=destination.parent) as tmp:
        root = Path(tmp)
        archive = root / "download"
        subprocess.run(["curl", "--fail", "--location", "--silent", "--show-error",
                        "--retry", "3", "--max-time", "300", url, "-o", str(archive)],
                       check=True)
        verify(archive, digest)
        if executable:
            archive.chmod(0o755)
            os.replace(archive, destination)
        else:
            unpacked = root / "unpacked"
            unpacked.mkdir()
            with tarfile.open(archive, "r:gz") as bundle:
                bundle.extractall(unpacked, filter="data")
            children = list(unpacked.iterdir())
            if len(children) != 1 or not children[0].is_dir():
                raise RuntimeError("Dependency archive has an unexpected directory structure")
            (children[0] / stamp.name).write_text(digest + "\n")
            if destination.exists():
                destination.rmdir()
            os.replace(children[0], destination)
    print(f"Verified {key}: {digest}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("key", choices=LOCK)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    fetch(args.key, args.destination)
