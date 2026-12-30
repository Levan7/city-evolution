#!/usr/bin/env python3
"""Run the real Linux game or packaged AppImage with isolated user files.

Uses the compiled native UI exercise (LINCITYNG_EVOLUTION_CHECKS=ON).
No display server, audio device or existing city save is required.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("executable", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--data", type=Path, help="Data directory for an unpackaged binary")
args = parser.parse_args()
if not args.executable.is_file():
    parser.error(f"Game not built: {args.executable}")
output = args.output.resolve()
output.mkdir(parents=True, exist_ok=True)
game = str(args.executable.resolve())
with tempfile.TemporaryDirectory(prefix="ce-smoke-") as tmp:
    user = Path(tmp)
    env = dict(os.environ, LC_ALL="C", SDL_VIDEO_DRIVER="offscreen",
               SDL_RENDER_DRIVER="software", SDL_AUDIO_DRIVER="dummy",
               APPIMAGE_EXTRACT_AND_RUN="1", CE_UI_SCREENSHOT_DIR=str(output),
               HOME=str(user), XDG_CONFIG_HOME=str(user / "config"),
               XDG_DATA_HOME=str(user / "data"))
    for name in ("CITY_EVOLUTION_CONFIG_FILE", "CITY_EVOLUTION_USER_DATA_DIR"):
        env.pop(name, None)
    command = [game, "--sdl", "--window", "--size", "1280x720", "--mute"]
    if args.data:
        command += ["--app-data", str(args.data.resolve())]
    log = output / "launch.log"
    try:
        with log.open("w") as stream:
            subprocess.run(command, env=env, stdout=stream, stderr=subprocess.STDOUT,
                           check=True, timeout=180)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
        print(log.read_text(errors="replace")[-12000:])
        raise
    for name in ("overview-150.png", "overview-400.png", "advisors.png", "village-snow.png",
                 "city-paper-history.png", "city-paper-focused.png", "marine-fishing.png"):
        if not (output / name).is_file():
            raise RuntimeError(f"Native smoke did not capture {name}; use a checks-enabled build.")
    if "PASS cached native overviews" not in log.read_text(errors="replace"):
        raise RuntimeError("Native overview regression did not complete.")
    if not (user / "config" / "city-evolution.conf").is_file() or not (user / "data" / "city-evolution" / "quicksave.scn.gz").is_file():
        raise RuntimeError("Missing City Evolution first-run paths")
    print("PASS real packaged game, UI lifecycle, failing save, snow and large-map overview")
