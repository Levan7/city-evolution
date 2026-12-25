#!/usr/bin/env python3
"""Verify shared placement sounds, Gothic artwork anchors, and early fire help."""
from pathlib import Path
from PIL import Image
import wave
from xml.etree import ElementTree as ET

root = Path(__file__).resolve().parents[1]
sounds = root / "data/sounds"
manifest = ET.parse(sounds / "sounds.xml").getroot()
# Build sounds are globally registered, not tied to any individual object.
builds = []
for group in manifest.findall("group"):
    if group.find("resourceID") is None:
        builds.extend(entry.attrib["file"] for entry in group.findall("sound")
                      if entry.attrib["file"].startswith("Build"))
assert set(builds) == {"Build1.wav", "Build2.wav"}, builds
for filename in builds:
    with wave.open(str(sounds / filename), "rb") as audio:
        frames = audio.readframes(audio.getnframes())
        assert len(frames) and len(set(frames)) > 2, f"Silent or empty {filename}"
tiles = root / "data/images/tiles"
images = ET.parse(tiles / "images.xml").getroot()
for file, size, group_name in [
    ("gothic-home.png", (384, 275), "GothicHome"),
    ("gothic-city-hall.png", (512, 393), "GothicCityHall"),
]:
    with Image.open(tiles / file) as image:
        assert image.size == size and image.mode == "RGBA", file
    group = next(g for g in images.findall("group")
                 if any(r.get("name") == group_name for r in g.findall("resourceID")))
    sprite = group.find("image")
    assert sprite.attrib == {"file": file, "x": str(size[0]//2), "y": str(size[1])}
assert "0% technology" in (root / "data/help/en/firestation.xml").read_text()
print("PASS global Build samples, compact Gothic sprites and early fire-station help")
