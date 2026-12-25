#!/usr/bin/env python3
"""Check both soundtrack playlists and their packaged audio files."""
from pathlib import Path
import xml.etree.ElementTree as ET
import shutil
import subprocess
import json

root = Path(__file__).resolve().parents[1] / "data" / "music"
for theme in ("default", "classic"):
    playlist = root / theme / (theme + ".xml")
    songs = ET.parse(playlist).getroot()
    assert songs.tag == "musicTheme"
    count = 6 if theme == "default" else 3
    assert len(songs) == count, f"{theme}: expected {count} tracks"
    for field in ("title", "filename"):
        assert len({s.attrib[field] for s in songs}) == count, f"{theme}: duplicate {field}"
    if theme == "default":
        assert all(float(s.attrib["lowest-tech-level"]) == 0 for s in songs)
    assert any(float(song.get("lowest-tech-level", "0")) == 0 for song in songs), f"{theme}: no early-game music"
    for song in songs:
        target = (playlist.parent / song.attrib["filename"]).resolve()
        assert target.is_relative_to(root.resolve()), f"{target}: outside music folder"
        assert target.is_file(), f"{target}: missing track"
        with target.open("rb") as f:
            assert f.read(4) == b"OggS", f"{target}: invalid Ogg container"
        if shutil.which("ffprobe"):
            info = json.loads(subprocess.check_output([
                "ffprobe", "-v", "error", "-show_entries",
                "stream=codec_name,channels,sample_rate:format=duration",
                "-of", "json", str(target)
            ]))
            audio = info["streams"][0]
            assert audio["codec_name"] == "vorbis" and audio["channels"] == 2
            assert int(audio["sample_rate"]) >= 44100
            assert float(info["format"]["duration"]) >= 110
    print(f"PASS {theme}: {count} packaged stereo music tracks")
