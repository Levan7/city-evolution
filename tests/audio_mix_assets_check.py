#!/usr/bin/env python3
"""Verify packaged audio levels and conservative overlap protection.

Pass the compiled audio-mix-checks executable as the argument. The test uses
FFmpeg to measure the decoded samples, and the actual C++ gains rather than
duplicating the mixer configuration.
"""
import argparse
import concurrent.futures
import shutil
import math
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET


root = Path(__file__).resolve().parents[1] / "data"
music, effects = root / "music", root / "sounds"


def peak(path):
    result = subprocess.run(
        ["ffmpeg", "-nostdin", "-nostats", "-hide_banner", "-i", str(path),
         "-af", "ebur128=peak=true:framelog=verbose", "-f", "null", "-"],
        check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True
    )
    values = re.findall(r"Peak:\s+(-?(?:\d+(?:\.\d+)?|inf))\s+dBFS", result.stderr)
    if not values:
        raise RuntimeError(f"No true-peak result for {path}")
    return 10 ** (float(values[-1]) / 20)


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("binary", nargs="?", type=Path,
                    default=Path(__file__).resolve().parents[1] /
                    "build/linux/tests/city-evolution/audio-mix-checks")
args = parser.parse_args()
if not args.binary.is_file():
    if len(sys.argv)>1:
        parser.error(f"audio-mix-checks not found: {args.binary}")
    print("SKIP audio asset peak checks: build audio-mix-checks or pass its path.")
    sys.exit(0)
if not shutil.which("ffmpeg"):
    print("SKIP audio asset peak checks: FFmpeg not installed.")
    sys.exit(0)
binary = str(args.binary.resolve())
# Validate the helper before decoding any assets.
mg, sg, rg = map(float, subprocess.check_output([binary, "--gains"], text=True).split())

tracks = {
    (manifest.parent / entry.attrib["filename"]).resolve()
    for manifest in (music / "default/default.xml", music / "classic/classic.xml")
    for entry in ET.parse(manifest).getroot().findall("song")
}
sounds = {
    (effects / entry.attrib["file"]).resolve()
    for entry in ET.parse(effects / "sounds.xml").getroot().iter("sound")
}
rain = (effects / "RainAmbience.wav").resolve()
# The rain track and one sound-effect track can coexist with music.
samples = sorted(tracks | sounds | {rain})
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
    peaks = dict(zip(samples, pool.map(peak, samples)))
worst_music = max((peaks[p], p.name) for p in tracks)
worst_effect = max((peaks[p], p.name) for p in sounds)
worst = mg * worst_music[0] + sg * worst_effect[0] + rg * peaks[rain]
def protected(value):
    return float(subprocess.check_output([binary, "--limit-peak", str(value)], text=True))


for individual in (mg * worst_music[0], sg * worst_effect[0], rg * peaks[rain]):
    assert abs(protected(individual) - individual) < 1e-5, "A single track should not trigger limiting"
output = protected(worst)
assert 0 < output <= .96 and output < worst, "Overlapping samples must not clip"
assert worst * .55 < 1, "Fallback gain must have conservative headroom"
print(f"PASS {len(tracks)} music tracks and {len(sounds)} registered effects")
print(f"Worst peak assets: {worst_music[1]}, {worst_effect[1]}, {rain.name}")
print(f"Conservative overlap input: {20 * math.log10(worst):.2f} dBFS; limited sample: {20 * math.log10(output):.2f} dBFS")
