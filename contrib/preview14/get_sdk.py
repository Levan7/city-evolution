from pathlib import Path
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

r = Path("preview14-work").resolve()
(r / "deps").mkdir(parents=True, exist_ok=True)
fetch = Path(__file__).resolve().parents[1] / "build" / "fetch_dependency.py"


def get(item):
    key, folder = item
    subprocess.run([sys.executable, str(fetch), key, str(r / "deps" / folder)],
                   check=True)


with ThreadPoolExecutor(4) as pool:
    list(pool.map(get, [
        ("SDL", "SDL-release-3.4.0"),
        ("SDL_image", "SDL_image-release-3.2.4"),
        ("SDL_ttf", "SDL_ttf-release-3.2.2"),
        ("SDL_mixer", "SDL_mixer-main"),
    ]))
p = r / "appimagetool"
subprocess.run([sys.executable, str(fetch), "appimagetool", str(p)], check=True)
subprocess.run([str(p), "--appimage-extract"], cwd=r, check=True,
               stdout=subprocess.DEVNULL)
