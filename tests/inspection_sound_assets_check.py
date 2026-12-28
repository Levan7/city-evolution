#!/usr/bin/env python3
"""Every registered building has inspection ambience or a special cue."""
from pathlib import Path
import re
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
sounds = root / "data/sounds"
manifest = ET.parse(sounds / "sounds.xml").getroot()
groups = {
    resource.attrib["name"]
    for group in manifest.findall("group") if group.findall("sound")
    for resource in group.findall("resourceID")
}
modules = root / "src/lincity/modules"
registered = set(re.findall(r'addResourceID\("([^"]+)"', (modules / "all_modules.cpp").read_text()))
registered.update(re.findall(r'\{GROUP_\w+,\s*"([^"]+)"', (modules / "river_industries.cpp").read_text()))
# Church bell is routed explicitly in Sound::playSound; the Click is a
# global fallback, not part of any single construction group.
assert not (registered - groups - {"GeorgianChurch"}), sorted(registered - groups - {"GeorgianChurch"})
global_samples = {s.attrib["file"] for s in manifest.findall("sound")}
assert {"Click.wav", "ChurchBell.wav"} <= global_samples
for group in manifest.findall("group"):
    for sample in group.findall("sound"):
        assert (sounds / sample.attrib["file"]).is_file(), sample.attrib["file"]
for filename in global_samples:
    assert (sounds / filename).is_file(), filename
print(f"PASS inspection sounds for {len(registered)} registered resource IDs (including church bell)")
