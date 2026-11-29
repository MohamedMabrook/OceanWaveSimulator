"""Bake film-stock data from spektrafilm for the real-time film pass.

For every stock listed below this script writes assets/film/<stock>/ with:
  lut.cube     spektrafilm's neutral negative -> print -> scan transform,
               ACEScct in, sRGB out (baked with `spektrafilm-lut build`)
  curve.txt    the stock's characteristic curves (log10 exposure -> R/G/B
               layer density), used by the grain model in film.frag
  LICENSE.txt  spektrafilm's CC BY-SA 4.0 licence for profiles and LUTs
  README.md    the bundle readme spektrafilm generates
and assets/film/stocks.txt listing the stocks in menu order.

Needs spektrafilm installed (Python 3.13):
  pip install git+https://github.com/andreavolpato/spektrafilm
Run from the project root:
  python tools/bake_film.py
"""
from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
from importlib import resources
from pathlib import Path

import numpy as np

# (stock slug, label shown in the app)
STOCKS = [
    ("kodak_portra_400", "Kodak Portra 400"),
    ("kodak_ektar_100", "Kodak Ektar 100"),
    ("kodak_gold_200", "Kodak Gold 200"),
    ("fujifilm_pro_400h", "Fujifilm Pro 400H"),
    ("kodak_vision3_250d", "Kodak Vision3 250D"),
    ("kodak_vision3_500t", "Kodak Vision3 500T"),
]
RESOLUTION = 33


def load_profile(stock: str) -> dict:
    path = resources.files("spektrafilm.data.profiles") / f"{stock}.json"
    with path.open("r", encoding="utf-8") as fh:
        return json.load(fh)


def find_lut_tool() -> str:
    exe = Path(sys.executable).parent / ("spektrafilm-lut.exe" if sys.platform == "win32" else "spektrafilm-lut")
    return str(exe) if exe.exists() else "spektrafilm-lut"


def bake(stock: str, label: str, out_root: Path, tool: str) -> None:
    profile = load_profile(stock)
    info = profile["info"]
    print_stock = info.get("target_print") or "kodak_portra_endura"

    dest = out_root / stock
    dest.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(
            [tool, "build", "--film", stock, "--print", print_stock,
             "--input", "acescct", "--output", "srgb",
             "--resolution", str(RESOLUTION), "--out", tmp],
            check=True,
        )
        bundle = next(Path(tmp).iterdir())
        cube = next(bundle.glob("*.cube"))
        shutil.copyfile(cube, dest / "lut.cube")
        shutil.copyfile(bundle / "SPEKTRAFILM_LICENSE.txt", dest / "LICENSE.txt")
        shutil.copyfile(bundle / "README.md", dest / "README.md")

    # characteristic curves straight from the profile (density above base)
    data = profile["data"]
    log_e = np.asarray(data["log_exposure"], dtype=np.float64)
    dens = np.asarray(data["density_curves"], dtype=np.float64)
    dens = np.nan_to_num(dens - np.nanmin(dens, axis=0), nan=0.0)
    with open(dest / "curve.txt", "w", encoding="utf-8") as fh:
        fh.write(f"# {label} ({stock}), type={info['type']}, print={print_stock}\n")
        fh.write("# from spektrafilm profile data, CC BY-SA 4.0, see LICENSE.txt\n")
        fh.write("# log10_exposure density_r density_g density_b\n")
        for le, d in zip(log_e, dens):
            fh.write(f"{le:.5f} {d[0]:.5f} {d[1]:.5f} {d[2]:.5f}\n")
    print(f"[film] {stock}: print={print_stock}, type={info['type']}")


def main() -> int:
    out_root = Path(__file__).resolve().parent.parent / "assets" / "film"
    out_root.mkdir(parents=True, exist_ok=True)
    tool = find_lut_tool()
    for stock, label in STOCKS:
        bake(stock, label, out_root, tool)
    with open(out_root / "stocks.txt", "w", encoding="utf-8") as fh:
        for stock, label in STOCKS:
            fh.write(f"{stock}|{label}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
