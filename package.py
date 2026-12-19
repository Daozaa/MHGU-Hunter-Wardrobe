"""Build a clean, single-folder release. No game files or installed looks are read."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parent
PURPLE_R40 = "ccaa3720866ff2e638cbcb00f531bd62e61c893ef3d2431031b80652dfeb7be2"


def pack():
    args = argparse.ArgumentParser()
    args.add_argument("--zig", default="zig")
    args.add_argument("--purple", required=True, type=Path)
    args.add_argument("--out", type=Path, default=Path("build"))
    cfg = args.parse_args()
    if hashlib.sha256(cfg.purple.read_bytes()).hexdigest() != PURPLE_R40:
        raise SystemExit("Expected the unmodified purple-lib-r40.zip. See README.md")
    cfg.out.mkdir(exist_ok=True, parents=True)
    with TemporaryDirectory() as tmp:
        folder = Path(tmp) / "MHGU_Wardrobe_Forge"
        nx = folder / "romfs/nativeNX"
        plugins = nx / "plugins"
        data = nx / "wardrobe"
        looks = nx / "skin/mods"
        for sub in (plugins, data, looks):
            sub.mkdir(parents=True)
        subprocess.run([sys.executable, str(ROOT / "build.py"), "--zig", cfg.zig,
                        str(ROOT / "wardrobe.c"), str(plugins / "wardrobe.nro")], check=True)
        with ZipFile(cfg.purple) as lib:
            binary = lib.read("Purple-lib/romfs/nativeNX/plugins/purple_lib.nro")
        (plugins / "purple_lib.nro").write_bytes(binary)
        table = [ord(bytes([a, b]).decode("gbk", "ignore") or chr(0))
                 for a in range(129, 255) for b in range(64, 255)]
        (data / "cp936.bin").write_bytes(struct.pack("<%dH" % len(table), *table))
        (data / "choices.bin").write_bytes(bytes(21 * 4))
        (data / "paths.bin").write_bytes(bytes(8 + 200 * 256))
        (looks / "放置外观.txt").write_text("每套外观单独一个文件夹，保留里面的 romfs 目录。添加后重启游戏。\n", encoding="utf8")
        for doc in ("README.md", "LICENSE", "API-LICENSE.txt", "PURPLE-NOTICES.txt", "manifest.json"):
            shutil.copyfile(ROOT / doc, folder / doc)
        version = json.loads((folder / "manifest.json").read_text(encoding="utf8"))["version"]
        result = cfg.out / f"MHGU_Hunter_Wardrobe_v{version}.zip"
        with ZipFile(result, "w", ZIP_DEFLATED, compresslevel=9) as out:
            for f in sorted(folder.rglob("*")):
                if f.is_file():
                    out.write(f, f.relative_to(tmp).as_posix())
        with ZipFile(result) as out:
            if out.testzip():
                raise RuntimeError("Archive check failed")
        print(result, hashlib.sha256(result.read_bytes()).hexdigest())


if __name__ == "__main__":
    pack()
