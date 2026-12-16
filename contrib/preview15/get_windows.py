from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
from verified_debs import packages, get_package

root = Path("preview15-work").resolve()
dest = root / "win-tools"
dest.mkdir(parents=True, exist_ok=True)
with ThreadPoolExecutor(3) as pool:
    downloaded = list(pool.map(lambda item: get_package(item, root / "win-debs"),
                               packages(root / "win-uris.txt")))
# Extract only after every package has been checked.
for file in downloaded:
    subprocess.run(["dpkg-deb", "-x", str(file), str(dest)], check=True)
for compiler in ("gcc", "g++"):
    path = dest / "usr/bin" / ("x86_64-w64-mingw32-" + compiler)
    if not path.exists():
        path.symlink_to("x86_64-w64-mingw32-" + compiler + "-posix")
