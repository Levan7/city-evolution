#!/usr/bin/env python3
"""Render repeatable SDL screens and compare the UI regions to approved captures."""
import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

RESOLUTIONS = ((1280, 720), (1920, 1080))
REFERENCE = Path(__file__).with_name("ui-baselines")
PORTABLE_SETTINGS = Path(__file__).resolve().parents[1] / "contrib/windows/default.xml"


def regions(width, height):
    x, y = width // 2, height // 2
    return {
        "options": (0, 0, width, height),
        "new-world": (0, 0, width, height),
        "food-drawer": (0, 0, 432, 386),
        "industry-drawer": (0, 0, 432, 466),
        "services-drawer": (0, 0, 432, 306),
        "mining-drawer": (0, 0, 432, 226),
        "freight-drawer": (0, 0, 432, 226),
        "climate-goals": (x - 400, y - 330, x + 400, y + 330),
        "wood-farm-help": (x - 250, y - 200, x + 250, y + 200),
        "port-trade": (x - 250, y - 304, x + 250, y + 304),
        "port-trade-bottom": (x - 250, y - 304, x + 250, y + 304),
        "homes-drawer": (0, 0, 432, 466),
        "city-paper": (x - 400, y - 302, x + 400, y + 302),
        "property-desk": (x - 350, y - 270, x + 350, y + 270),
        "market-prices": (x - 350, y - 270, x + 350, y + 270),
        "port-info": (width - 264, height - 440, width, height - 100),
    }


def compare(expected, actual):
    if expected.size != actual.size:
        return False
    diff = ImageChops.difference(expected, actual)
    red, green, blue = diff.split()
    changed = ImageChops.lighter(red, ImageChops.lighter(green, blue)).point(
        lambda value: 255 if value > 45 else 0
    )
    width, height = changed.size
    # Ignore harmless rasterization differences. Check each local block so
    # clipping in one row cannot be hidden by a large area of unchanged UI.
    for y in range(0, height, 16):
        for x in range(0, width, 16):
            block = changed.crop((x, y, min(x + 16, width), min(y + 16, height)))
            if block.histogram()[255] > block.width * block.height * 0.12:
                return False
    return changed.histogram()[255] <= width * height * 0.015


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--update-baselines", action="store_true")
    args = parser.parse_args()
    failures = []
    with tempfile.TemporaryDirectory(prefix="city-evolution-ui-") as tmp:
        for width, height in RESOLUTIONS:
            # The Windows launcher seeds PortableData/config.xml from this file.
            # Also exercise an installation that relies on the built-in defaults.
            user = Path(tmp) / f"{width}x{height}"
            user.mkdir()
            if (width, height) == RESOLUTIONS[0]:
                shutil.copyfile(PORTABLE_SETTINGS, user / "config.xml")
            dimensions = f"{width}x{height}"
            output = args.output.resolve() / dimensions
            output.mkdir(parents=True, exist_ok=True)
            env = dict(os.environ, LC_ALL="C", SDL_VIDEO_DRIVER="offscreen", SDL_RENDER_DRIVER="software",
                       SDL_AUDIO_DRIVER="dummy", CE_UI_SCREENSHOT_DIR=str(output))
            with (output / "launch.log").open("w") as log:
                subprocess.run([
                    str(args.executable.resolve()), "--sdl", "--window", "--mute",
                    "--size", dimensions, "--app-data", str(args.data.resolve()),
                    "--user-data", str(user), "--config", str(user / "config.xml"),
                ], env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
            # Compare the same neighborhood before and after snow settles.
            x, y = width // 2, height // 2
            neighborhood = (x - 140, y - 100, x + 140, y + 40)
            with Image.open(output / "new-neighborhood.png") as bare, Image.open(
                output / "snowy-neighborhood.png"
            ) as winter:
                bare_l = bare.convert("L").crop(neighborhood)
                winter_l = winter.convert("L").crop(neighborhood)
                gain = ImageChops.subtract(winter_l, bare_l)
                bright_pixels = sum(gain.histogram()[25:])
                fraction = bright_pixels / (gain.width * gain.height)
                mean_gain = ImageStat.Stat(gain).mean[0]
                # Roof patches and sparse decorations must be visible without
                # whitening the entire landscape. Full-map haze is a regression.
                if fraction < 0.003 or mean_gain > 16 or fraction > 0.30:
                    failures.append(f"{dimensions} subtle snow cover ({fraction:.1%}, gain {mean_gain:.1f})")
                # Detect opaque snow diamonds in the terrain and at the edge
                # of the generated map. Sparse lights/actors are allowed.
                bare_rgb, winter_rgb = bare.convert("RGB"), winter.convert("RGB")
                white_frost = sum(1 for (r,g,b),(rr,gg,bb) in zip(bare_rgb.getdata(),winter_rgb.getdata())
                                  if g>r+10 and g>b+10 and min(rr,gg,bb)>175 and gg-g>65)
                if white_frost > width*height*0.0015:
                    failures.append(f"{dimensions} opaque frost on vegetation ({white_frost} pixels)")
            for name, bounds in regions(width, height).items():
                path = output / f"{name}.png"
                with Image.open(path) as screen:
                    assert screen.size == (width, height), f"Wrong capture size for {path}"
                    actual = screen.convert("RGB").crop(bounds)
                reference = REFERENCE / dimensions / path.name
                if args.update_baselines:
                    reference.parent.mkdir(parents=True, exist_ok=True)
                    actual.save(reference, optimize=True)
                else:
                    with Image.open(reference) as baseline:
                        expected = baseline.convert("RGB")
                    if compare(expected, actual):
                        print(f"PASS {dimensions} {name}")
                    else:
                        if expected.size == actual.size:
                            ImageChops.difference(expected, actual).save(output / f"{name}-diff.png")
                        failures.append(f"{dimensions} {name}")
    if failures:
        raise SystemExit("UI changed: " + ", ".join(failures))


if __name__ == "__main__":
    main()
