#!/usr/bin/env python3
"""Render repeatable SDL screens and compare the UI regions to approved captures."""
import argparse
import os
import shutil
import subprocess
import sys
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
    parser.add_argument("executable", type=Path, nargs="?", default=REFERENCE.parent.parent / "build/linux/bin/city-evolution")
    parser.add_argument("data", type=Path, nargs="?", default=REFERENCE.parent.parent / "build/linux/share/city-evolution")
    parser.add_argument("output", type=Path, nargs="?", default=REFERENCE.parent.parent / "build/ui-screenshots")
    parser.add_argument("--update-baselines", action="store_true")
    args = parser.parse_args()
    if not args.executable.is_file():
        parser.error(f"game not built at {args.executable}; build first or pass the executable")
    failures = []
    with tempfile.TemporaryDirectory(prefix="city-evolution-ui-") as tmp:
        for width, height in RESOLUTIONS:
            # The Windows launcher seeds CityEvolutionData/config.xml from this file.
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
            # Test both portable settings and a new XDG home with missing
            # parent paths. The latter must create config and save folders.
            if (width, height) == RESOLUTIONS[0]:
                paths = ["--user-data", str(user), "--config", str(user / "config.xml")]
            else:
                env.update(HOME=str(user), XDG_CONFIG_HOME=str(user / "config" / "nested"),
                           XDG_DATA_HOME=str(user / "data" / "nested"))
                for key in ("CITY_EVOLUTION_CONFIG_FILE", "CITY_EVOLUTION_USER_DATA_DIR"):
                    env.pop(key, None)
                paths = []
            log_path = output / "launch.log"
            try:
                with log_path.open("w") as log:
                    subprocess.run([
                        str(args.executable.resolve()), "--sdl", "--window", "--mute",
                        "--size", dimensions, "--app-data", str(args.data.resolve()),
                        *paths,
                    ], env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                # Retain the complete artifact and expose the actual native
                # exception/diagnostics in the Actions log, not just SIGABRT.
                print(f"--- {dimensions} native UI launch log (tail) ---", file=sys.stderr)
                print("\n".join(log_path.read_text(errors="replace").splitlines()[-120:]),
                      file=sys.stderr, flush=True)
                raise
            if not paths:
                if not (user / "config" / "nested" / "city-evolution.conf").is_file():
                    failures.append(f"{dimensions} config file not created on first run")
                if not (user / "data" / "nested" / "city-evolution" / "quicksave.scn.gz").is_file():
                    failures.append(f"{dimensions} save directory not created on first run")
            # A controlled clear-water fixture differs only in wave phase.
            with Image.open(output / "shore-early.png") as first, Image.open(
                output / "shore-late.png"
            ) as second:
                x, y = width // 2, height // 2
                box = (x-190,y-160,x+190,y+160)
                delta = ImageChops.difference(first.convert("RGB").crop(box),
                                              second.convert("RGB").crop(box))
                if sum(delta.convert("L").histogram()[5:]) < 200:
                    failures.append(f"{dimensions} shoreline animation not visible")
            # Mountain silhouettes may not collapse back to the flat overview.
            with Image.open(output / "terrain-overview.png") as relief, Image.open(
                output / "terrain-overview-flat.png"
            ) as flat:
                delta = ImageChops.difference(relief.convert("RGB"), flat.convert("RGB"))
                if sum(delta.convert("L").histogram()[12:]) < 500:
                    failures.append(f"{dimensions} overview lost mountain relief")
            # Coverage must change thousands of ground pixels away from the
            # build cursor itself, including at overview zoom and after
            # switching off relief. This catches a lost range draw even if the
            # small blue/red footprint is still visible.
            x, y = width // 2, height // 2
            for stem in [*(f"coverage-{n}" for n in range(4)),
                         "coverage-overview", "coverage-planning", "coverage-existing"]:
                with Image.open(output / f"{stem}-clear.png") as base:
                    before = base.convert("RGB")
                for building in ("market",) if stem == "coverage-existing" else ("market", "warehouse"):
                    with Image.open(output / f"{stem}-{building}.png") as preview:
                        after = preview.convert("RGB")
                    # Two side bands omit the central footprint and all HUD.
                    inner = 18 if stem == "coverage-overview" else 112
                    changed = 0
                    for bounds in ((x-240, y-100, x-inner, y+100),
                                   (x+inner, y-100, x+240, y+100)):
                        delta = ImageChops.difference(before.crop(bounds), after.crop(bounds))
                        changed += sum(delta.convert("L").histogram()[10:])
                    if changed < (180 if stem == "coverage-overview" else 500):
                        failures.append(f"{dimensions} missing {building} radius in {stem}")
            # Actual downhill waterfall frames, captured on the same camera.
            with Image.open(output / "waterfall-early.png") as first, Image.open(
                output / "waterfall-late.png"
            ) as second:
                x, y = width // 2, height // 2
                box = (x-100,y-85,x+100,y+85)
                delta = ImageChops.difference(first.convert("RGB").crop(box),
                                              second.convert("RGB").crop(box))
                if sum(delta.convert("L").histogram()[8:]) < 20:
                    failures.append(f"{dimensions} waterfall animation not visible")
            # Identical camera and weather. The added fireworks must be visible.
            with Image.open(output / "holiday-park.png") as park, Image.open(
                output / "new-year.png"
            ) as show:
                delta = ImageChops.difference(park.convert("RGB"), show.convert("RGB"))
                if sum(delta.convert("L").histogram()[20:]) < 100:
                    failures.append(f"{dimensions} missing New Year fireworks")
            # Same village, daylight and weather. Vegetation alone must change.
            palettes = set()
            for season in range(4):
                with Image.open(output / f"season-{season}.png") as scene:
                    center = scene.crop((width//2-240, height//2-140, width//2+240, height//2+140))
                    palettes.add(center.convert("RGB").tobytes())
            if len(palettes) != 4:
                failures.append(f"{dimensions} seasonal foliage")
            # Fixed camera and daylight in the early-village fixture. Each
            # rectangle is a distinct surface at the default tile zoom,
            # relative to the center at both resolutions. Check that cover
            # visibly accumulates, leaves fine detail, and vanishes on thaw.
            x, y = width // 2, height // 2
            snow_failures_before = len(failures)
            captures = []
            for stage in ("clear", "half-snow", "snow", "thawed"):
                with Image.open(output / f"village-{stage}.png") as screen:
                    captures.append(screen.convert("L"))
            # min/max luminance gain at full cover; ground should be snowier
            # than pavement and rooftops, while open water stays open.
            samples = {
                "grass": (128, -240, 24, 18, 48, 110),
                "soil": (-256, 0, 16, 8, 18, 65),
                "road": (0, 0, 14, 7, 7, 34),
                "tree canopy": (-384, 20, 30, 35, 25, 85),
                "market roof": (-80, 25, 25, 10, 8, 44),
                "farm field": (222, -40, 28, 15, 10, 60),
                "open water": (64, -96, 8, 4, -3, 8),
            }
            stats = {}
            for surface, (dx, dy, rx, ry, lower, upper) in samples.items():
                bounds = (x + dx - rx, y + dy - ry, x + dx + rx, y + dy + ry)
                before, half, full, thawed = [image.crop(bounds) for image in captures]
                old, partial, winter = [ImageStat.Stat(image) for image in (before, half, full)]
                gain = winter.mean[0] - old.mean[0]
                halfway = partial.mean[0] - old.mean[0]
                stats[surface] = winter.mean[0]
                if not lower <= gain <= upper:
                    failures.append(f"{dimensions} {surface} snow gain {gain:.1f}")
                if surface != "open water" and not 0.30 * gain <= halfway <= 0.70 * gain:
                    failures.append(f"{dimensions} {surface} accumulation {halfway:.1f}/{gain:.1f}")
                if surface in ("grass", "road", "market roof", "farm field", "tree canopy"):
                    if winter.stddev[0] < old.stddev[0] * 0.45:
                        failures.append(f"{dimensions} {surface} texture obscured")
                if ImageStat.Stat(ImageChops.difference(before, thawed)).mean[0] > 1:
                    failures.append(f"{dimensions} {surface} snow remained after thaw")
            if stats["grass"] - stats["road"] < 8:
                failures.append(f"{dimensions} snowy road blends into terrain")
            # Clouds and snow use the same lighting. At full cover the
            # only relevant difference is the falling flakes, not the ground.
            with Image.open(output / "village-cloudy.png") as cloudy, Image.open(
                output / "village-snowfall.png"
            ) as falling:
                gain = ImageChops.subtract(falling.convert("L"), cloudy.convert("L"))
                fraction = sum(gain.histogram()[25:]) / (width * height)
                if not 0.0004 <= fraction <= 0.008:
                    failures.append(f"{dimensions} snowfall visibility {fraction:.3%}")
            print(f"PASS {dimensions} snow surface checks" if len(failures) == snow_failures_before
                  else f"FAIL {dimensions} snow surface checks")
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
                    if name == "options":
                        # The music track title is intentionally dynamic. Mask only
                        # the existing title's text rectangle, preserving both
                        # track navigation buttons and all other settings.
                        cell = (186, 239, 500, 266) if width == 1280 else (246, 365, 550, 392)
                        expected.paste(actual.crop(cell), cell)
                        # The added selector shares the last row with OK. Check it
                        # changes when clicked, then compare the rest to the baseline.
                        selector = (112, 661, 440, 707) if width == 1280 else (170, 999, 500, 1055)
                        with Image.open(output / "options-classic.png") as alternate:
                            different = ImageChops.difference(actual.crop(selector),
                                alternate.convert("RGB").crop(selector)).getbbox()
                        expected.paste(actual.crop(selector), selector)
                        matched = bool(different) and compare(expected, actual)
                    elif name == "new-world":
                        # Only the terrain selector is changed; native test cycles all four presets.
                        cell = (0, 132, 440, 194) if width == 1280 else (0, 198, 660, 291)
                        changed = not compare(expected.crop(cell), actual.crop(cell))
                        expected.paste(actual.crop(cell), cell)
                        matched = changed and compare(expected, actual)
                    elif name == "climate-goals":
                        # Only the season caption changed. The native test clicks all modes.
                        cell = (60, 278, 354, 305)
                        changed = not compare(expected.crop(cell), actual.crop(cell))
                        expected.paste(actual.crop(cell), cell)
                        matched = changed and compare(expected, actual)
                    elif name == "city-paper":
                        # Only dynamic newspaper copy and the newly named
                        # action caption differ. Keep the frame, illustration,
                        # masthead, dividers and control geometry checked.
                        for cell in ((17,137,783,186),(16,195,265,425),
                                     (277,195,523,425),(17,474,783,523),
                                     (53,540,224,560)):
                            expected.paste(actual.crop(cell),cell)
                        matched = compare(expected, actual)
                    elif name == "homes-drawer":
                        # Preview 35 adds exactly one card to the previously empty
                        # fifth-row middle cell. Preserve every other pixel region.
                        # Its real sprite/button is separately validated by the asset
                        # checks, and the screenshot is uploaded for visual review.
                        cell = (226, 380, 318, 460)
                        changed = not compare(expected.crop(cell), actual.crop(cell))
                        expected.paste(actual.crop(cell), cell)
                        matched = changed and compare(expected, actual)
                    else:
                        matched = compare(expected, actual)
                    if matched:
                        print(f"PASS {dimensions} {name}")
                    else:
                        if expected.size == actual.size:
                            ImageChops.difference(expected, actual).save(output / f"{name}-diff.png")
                        failures.append(f"{dimensions} {name}")
    if failures:
        raise SystemExit("UI changed: " + ", ".join(failures))


if __name__ == "__main__":
    main()
