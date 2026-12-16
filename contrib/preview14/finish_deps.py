from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
from verified_debs import packages, get_package

root = Path("preview14-work")
with ThreadPoolExecutor(6) as pool:
    list(pool.map(lambda item: get_package(item, root / "debs"),
                  packages(root / "native-uris.txt")))
