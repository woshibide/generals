"""Run the first-person art exporter from the game's pinned asset checkout."""
from pathlib import Path
import runpy


if __name__ == "__main__":
    exporter = Path(__file__).resolve().parents[2] / "assets/first-person/tools/build_first_person_art.py"
    if not exporter.is_file():
        raise SystemExit("Initialize the art checkout with git submodule update --init -- assets/first-person")
    runpy.run_path(str(exporter), run_name="__main__")
